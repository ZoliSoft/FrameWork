"""Copies the Frame's recordings to the paired PC (Capture → Recording → Copy to PC).

Recordings are large, so each goes in pieces (CHUNK bytes) to the PC companion, which keeps it in
the Recordings folder of its FrameWork root (pc/framework_pc.py, POST /recordings). The PC says how
much of a file it already has, so a copy cut off (the PC away, Wi-Fi gone) carries on where it
stopped. It runs when a recording finishes and otherwise every few minutes while something is left
to send; the recording being made is never sent. The names sent are remembered in
`recordings_sent.json` beside the settings."""
import asyncio
import json
import os
import re
import time
from pathlib import Path

NAME = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._ -]{0,118}\.(mp4|mkv)$', re.IGNORECASE)
CHUNK = 8 * 1024 * 1024
MAX_REMEMBERED = 2000
RETRY_SECONDS = 300
SETTLED_SECONDS = 5  # a file changed more recently than this may still be being written


def pending(folder, sent, busy='', now=None):
    """The recordings in `folder` not yet sent, oldest first."""
    now = time.time() if now is None else now
    try:
        entries = list(os.scandir(folder))
    except OSError:
        return []
    files = []
    for entry in entries:
        try:
            if not NAME.match(entry.name) or entry.name in sent or entry.name == busy or not entry.is_file(follow_symlinks=False):
                continue
            info = entry.stat(follow_symlinks=False)
        except OSError:
            continue
        if info.st_size > 0 and now - info.st_mtime >= SETTLED_SECONDS:
            files.append((info.st_mtime, entry.name))
    return [name for _mtime, name in sorted(files)]


class RecordingCopier:
    def __init__(self, companion, state_path, settings):
        """`settings()`: (folder or None, copy on, name of the recording being made or '')."""
        self.companion = companion
        self.state_path = Path(state_path)
        self.settings = settings
        self.wake = asyncio.Event()
        self.sent = self._load()
        self.last_error = ''
        self.sending = ''
        self.progress = 0.0

    def _load(self):
        try:
            names = json.loads(self.state_path.read_text('utf-8'))
        except (OSError, ValueError):
            return []
        return [name for name in names if isinstance(name, str)][-MAX_REMEMBERED:] if isinstance(names, list) else []

    def _save(self):
        temp = self.state_path.with_name(self.state_path.name + '.tmp')
        try:
            temp.write_text(json.dumps(self.sent[-MAX_REMEMBERED:]), encoding='utf-8')
            os.replace(temp, self.state_path)
        except OSError:
            pass

    def nudge(self):
        self.wake.set()

    def status(self):
        return {'sending': self.sending, 'progress': round(self.progress, 3), 'error': self.last_error}

    def _send_one(self, folder, name):
        """Sends `name` from wherever the PC's copy ends."""
        path = Path(folder) / name
        total = path.stat().st_size
        extra = lambda offset: {'X-FrameWork-Offset': str(offset), 'X-FrameWork-Total': str(total)}
        reply = self.companion.send_file('/recordings', name, b'', extra(0))
        with open(path, 'rb') as source:
            while not reply.get('done'):
                have = int(reply.get('have', 0))
                if not 0 <= have <= total:
                    raise ValueError('The PC lost track of the recording')
                self.progress = have / total
                source.seek(have)
                reply = self.companion.send_file('/recordings', name, source.read(CHUNK), extra(have))
                if int(reply.get('have', 0)) <= have and not reply.get('done'):
                    raise ValueError('The PC did not take the recording')
        self.progress = 1.0

    async def copy_pending(self):
        """Sends what is waiting; False when the PC could not be reached (try later)."""
        folder, on, busy = self.settings()
        if not on or not folder or not self.companion.paired():
            return True
        for name in await asyncio.to_thread(pending, folder, set(self.sent), busy):
            self.sending, self.progress = name, 0.0
            try:
                await asyncio.to_thread(self._send_one, folder, name)
            except (ConnectionError, LookupError, OSError) as exc:
                self.last_error = str(exc)[:160]
                return False
            except ValueError as exc:
                self.last_error = str(exc)[:160]  # refused: skip it rather than retry forever
            finally:
                self.sending = ''
            self.sent.append(name)
            await asyncio.to_thread(self._save)
        self.last_error = ''
        return True

    async def run(self, stop):
        while not stop.is_set():
            reachable = await self.copy_pending()
            self.wake.clear()
            waiters = [asyncio.create_task(self.wake.wait()), asyncio.create_task(stop.wait())]
            try:
                await asyncio.wait(waiters, timeout=RETRY_SECONDS if not reachable else 1800,
                                   return_when=asyncio.FIRST_COMPLETED)
            finally:
                for waiter in waiters:
                    waiter.cancel()
            await asyncio.sleep(SETTLED_SECONDS + 1)

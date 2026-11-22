"""Copies the Frame's screenshots to the paired PC (Tweaks → Screenshots → Copy to PC).

Screenshots are saved on the Frame first (framework/input_worker.py); this sends each one the PC
has not had yet to the PC companion, which keeps it in the Screenshots folder of its FrameWork root
(pc/framework_pc.py, POST /screenshots). It runs when a screenshot is taken and otherwise every few
minutes while there is something left to send, so screenshots taken while the PC was away follow
once it is back. The names sent are remembered in `screenshots_sent.json` beside the settings."""
import asyncio
import json
import os
import re
from pathlib import Path

NAME = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._ -]{0,118}\.(png|jpg|jpeg)$', re.IGNORECASE)
MAX_FILE = 64 * 1024 * 1024
MAX_REMEMBERED = 4000
PER_PASS = 25
RETRY_SECONDS = 300  # the PC was unreachable: try again this much later (or at the next screenshot)
NEWEST_SECONDS = 2  # a file younger than this may still be being written


def pending(folder, sent, now=None):
    """The screenshots in `folder` not yet sent, oldest first (at most PER_PASS)."""
    import time
    now = time.time() if now is None else now
    try:
        entries = list(os.scandir(folder))
    except OSError:
        return []
    files = []
    for entry in entries:
        try:
            if (not NAME.match(entry.name) or entry.name in sent or not entry.is_file(follow_symlinks=False)):
                continue
            info = entry.stat(follow_symlinks=False)
        except OSError:
            continue
        if 0 < info.st_size <= MAX_FILE and now - info.st_mtime >= NEWEST_SECONDS:
            files.append((info.st_mtime, entry.name))
    return [name for _mtime, name in sorted(files)[:PER_PASS]]


class ScreenshotCopier:
    def __init__(self, companion, state_path, settings):
        """`settings()`: (folder or None, copy on) now, from Controls' screenshot settings."""
        self.companion = companion
        self.state_path = Path(state_path)
        self.settings = settings
        self.wake = asyncio.Event()
        self.sent = self._load()
        self.last_error = ''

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
        """A screenshot was just taken."""
        self.wake.set()

    def _send_one(self, folder, name):
        data = (Path(folder) / name).read_bytes()
        self.companion.send_file('/screenshots', name, data)

    async def copy_pending(self):
        """Sends what is waiting; False when the PC could not be reached (try later)."""
        folder, on = self.settings()
        if not on or not folder or not self.companion.paired():
            return True
        names = await asyncio.to_thread(pending, folder, set(self.sent))
        for name in names:
            try:
                await asyncio.to_thread(self._send_one, folder, name)
            except (ConnectionError, LookupError, OSError) as exc:
                self.last_error = str(exc)[:160]
                return False
            except ValueError as exc:
                # The PC refused this file (too large, bad name): skip it rather than retry forever.
                self.last_error = str(exc)[:160]
            self.sent.append(name)
            await asyncio.to_thread(self._save)
        self.last_error = ''
        # More waiting than one pass sends: carry on soon.
        return len(names) < PER_PASS or await self.copy_pending()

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
            await asyncio.sleep(3)  # let a fresh screenshot finish writing

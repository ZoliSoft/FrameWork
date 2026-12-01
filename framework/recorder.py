"""Capture → Recording: records what the wearer sees, with its sound, on the Frame.

The native panel reads SteamVR's composited view of the headset (native/overlay/capture.hpp) and
writes raw RGBA frames into a FIFO; ffmpeg turns them into H.265 (or H.264) on the Frame's hardware
encoder, with the Frame's sound (and the microphone, when chosen), into a fragmented MP4 that stays
playable even if the recording is cut off. The file goes in the Recordings folder in FrameWork's
root folder (or the chosen one), and to the paired PC when Copy to PC is on
(framework/recording_copy.py).

SteamVR's view has every layer the wearer sees, so leaving a FrameWork surface out of the recording
hides it from the wearer too while recording; Block Passthrough turns the room off for the length of
the recording (and keeps it off) so the room never shows in it.
"""
import asyncio
import copy
import logging
import os
import shutil
import signal
import time
from pathlib import Path

LOG = logging.getLogger('framework')
WIDTH, HEIGHT = 1920, 1056  # the middle of SteamVR's view (~1925 × 1075 used); the encoder wants height % 32
QUALITIES = {'high': 30, 'medium': 18, 'low': 10}  # Mbit/s at 30 fps (60 fps gets half again)
CODECS = {'hevc': 'hevc_v4l2m2m', 'h264': 'h264_v4l2m2m'}
FRAME_RATES = (30, 60)
DEFAULTS = {'fps': 30, 'quality': 'high', 'codec': 'hevc', 'audio': True, 'microphone': False, 'to_pc': False,
            'block_passthrough': True, 'hide_panel': False, 'hide_bracers': False, 'hide_visor': False, 'folder': ''}
MIN_FREE = 2 * 1024 ** 3      # to start
STOP_FREE = 1024 ** 3         # stops by itself below this
CHECK_SECONDS = 2
ROOM_SECONDS = 0.3   # Block Passthrough: how often it looks for the room
RETRY_OFF = 3        # and how often it asks SteamVR again to turn passthrough off
END_GRACE = 2.0      # ffmpeg ends by itself (-shortest) once the panel closes the FIFO; then it is asked


def recording_settings(capture):
    """modules.capture.recording with defaults filled in."""
    saved = (capture or {}).get('recording')
    return {**DEFAULTS, **(saved if isinstance(saved, dict) else {})}


def validate_capture(capture):
    """Raises ValueError unless `capture` is a valid modules.capture value."""
    if not isinstance(capture, dict) or set(capture) - {'enabled', 'recording'} or type(capture.get('enabled', True)) is not bool:
        raise ValueError('Invalid Capture settings')
    recording = capture.get('recording', {})
    if not isinstance(recording, dict) or set(recording) - set(DEFAULTS):
        raise ValueError('Invalid recording settings')
    merged = {**DEFAULTS, **recording}
    if merged['fps'] not in FRAME_RATES or type(merged['fps']) is not int:
        raise ValueError('Choose 30 or 60 frames a second')
    if merged['quality'] not in QUALITIES:
        raise ValueError('Choose a recording quality')
    if merged['codec'] not in CODECS:
        raise ValueError('Choose H.265 or H.264')
    for name in ('audio', 'microphone', 'to_pc', 'block_passthrough', 'hide_panel', 'hide_bracers', 'hide_visor'):
        if type(merged[name]) is not bool:
            raise ValueError('Invalid recording switch')
    folder = merged['folder']
    if (not isinstance(folder, str) or len(folder) > 512 or
            folder and (not folder.startswith(('~/', '/')) or any(part in ('.', '..') for part in folder.split('/')))):
        raise ValueError('Invalid recording folder')


def change_recording(capture, changes):
    """`capture` with `changes` made to its recording settings (validated; nothing changes when invalid)."""
    if not isinstance(changes, dict) or not changes or set(changes) - set(DEFAULTS):
        raise ValueError('Choose a recording setting to change')
    out = copy.deepcopy(capture if isinstance(capture, dict) else {'enabled': True})
    out['recording'] = {**(out.get('recording') or {}), **changes}
    if isinstance(out['recording'].get('folder'), str):
        out['recording']['folder'] = out['recording']['folder'].strip().rstrip('/')
    validate_capture(out)
    return out


def encoder_command(settings, fifo, target, ffmpeg='ffmpeg'):
    """ffmpeg's arguments: raw frames from `fifo` (and the sound) into `target`."""
    fps = settings['fps']
    rate = QUALITIES[settings['quality']] * (1.5 if fps == 60 else 1)
    command = [ffmpeg, '-hide_banner', '-loglevel', 'warning', '-nostdin',
               '-f', 'rawvideo', '-pix_fmt', 'rgba', '-video_size', f'{WIDTH}x{HEIGHT}', '-framerate', str(fps),
               '-thread_queue_size', '64', '-i', str(fifo)]
    sounds = []
    if settings['audio']:
        sounds.append('@DEFAULT_MONITOR@')  # what the Frame plays (the game's sound when streaming)
    if settings['microphone']:
        sounds.append('@DEFAULT_SOURCE@')
    for source in sounds:
        command += ['-f', 'pulse', '-thread_queue_size', '1024', '-i', source]
    command += ['-map', '0:v']
    if len(sounds) == 2:
        command += ['-filter_complex', '[1:a][2:a]amix=inputs=2:duration=first:dropout_transition=0:normalize=0[a]',
                    '-map', '[a]']
    elif sounds:
        command += ['-map', '1:a']
    command += ['-vf', 'format=nv12', '-c:v', CODECS[settings['codec']], '-b:v', f'{rate:g}M', '-g', str(fps * 2)]
    if settings['codec'] == 'hevc':
        command += ['-tag:v', 'hvc1']
    if sounds:
        # The sound (PulseAudio) never ends by itself: the file ends with the video, when the panel
        # closes the FIFO, and ffmpeg with it.
        command += ['-c:a', 'aac', '-b:a', '160k', '-shortest']
    # Fragmented: a recording cut off (power, a crash) still plays up to where it stopped. Not
    # empty_moov: the Frame's encoder gives its parameter sets (hvcC/avcC) only with the first frame,
    # and a header written before then leaves the file unreadable.
    command += ['-movflags', '+frag_keyframe+default_base_moof', '-y', str(target)]
    return command


class Recorder:
    """One recording at a time; `app` is the FrameWork service."""

    def __init__(self, app):
        self.app = app
        self.process = None
        self.target = None
        self.fifo = None
        self.started = 0.0
        self.since = 0.0        # when the recording started (wall clock), for the pages' timers
        self.error = ''
        self.last = ''          # the last finished recording's name
        self.lock = asyncio.Lock()
        self.watcher = None
        self.blocked_room = None  # passthrough was on when recording started (and is put back)
        self.blanked = False      # black frames go in while the room may still show
        self.asked_off = 0.0
        self.native_error = ''
        self.stopping = False   # Stop pressed: the file is being finished
        self.stopper = None

    def settings(self):
        return recording_settings(self.app.store.state['modules'].get('capture'))

    def folder(self):
        """Where recordings are saved (~/ form): the chosen folder, or Recordings in FrameWork's root."""
        chosen = self.settings()['folder']
        return chosen or self.app.content_root() + '/Recordings'

    def recording(self):
        return self.process is not None

    def status(self):
        # Stopping already reads as stopped, so the buttons change the moment Stop is pressed.
        return {'recording': self.recording() and not self.stopping, 'stopping': self.stopping,
                'seconds': int(time.monotonic() - self.started) if self.recording() else 0,
                'since': self.since if self.recording() else 0,
                'file': self.target.name if self.target and self.recording() else '', 'last': self.last,
                'error': self.error, 'folder': self.folder()}

    async def toggle(self):
        if self.stopping:  # already finishing this one
            return self.target.name
        return self.request_stop() if self.recording() else await self.start()

    async def start(self):
        async with self.lock:
            if self.recording():
                return self.target.name
            if not self.app.module_enabled('capture'):
                raise ValueError('Capture is switched off')
            ffmpeg = shutil.which('ffmpeg')
            if not ffmpeg:
                raise ValueError('ffmpeg is missing on the Frame')
            settings = self.settings()
            folder = Path(os.path.expanduser(self.folder()))
            await asyncio.to_thread(folder.mkdir, 0o755, True, True)
            if (await asyncio.to_thread(shutil.disk_usage, folder)).free < MIN_FREE:
                raise ValueError('Less than 2 GB free on the Frame')
            self.target = folder / time.strftime('FrameWork_%Y%m%d_%H%M%S.mp4')
            runtime = Path(os.environ.get('XDG_RUNTIME_DIR') or '/tmp')
            self.fifo = runtime / f'framework-capture-{os.getpid()}.rgba'
            try:
                self.fifo.unlink()
            except FileNotFoundError:
                pass
            os.mkfifo(self.fifo, 0o600)
            self.error = self.native_error = ''
            self.process = await asyncio.create_subprocess_exec(
                *encoder_command(settings, self.fifo, self.target, ffmpeg), stdin=asyncio.subprocess.DEVNULL,
                stdout=asyncio.subprocess.DEVNULL, stderr=asyncio.subprocess.PIPE)
            self.started, self.since = time.monotonic(), time.time()
            try:
                await self._cover(settings)
                await self.app.overlay.send({'type': 'capture_start', 'fifo': str(self.fifo), 'fps': settings['fps'],
                                             'width': WIDTH, 'height': HEIGHT, 'blank': self.blanked})
            except Exception:
                await self._finish('FrameWork could not start recording')
                raise
            self.watcher = asyncio.create_task(self._watch(settings))
            LOG.info('Recording to %s', self.target)
            self.app.recording_changed()
            return self.target.name

    async def _cover(self, settings):
        """Leaves out what the settings say: the room (Block Passthrough), and FrameWork's surfaces."""
        await self.app.overlay.send({'type': 'capture_veil', 'panel': settings['hide_panel'],
                                     'bracers': settings['hide_bracers'], 'visor': settings['hide_visor']})
        self.blocked_room = None
        # Block Passthrough starts on black frames, which stay until SteamVR says the room is gone.
        self.blanked = bool(settings['block_passthrough'])
        if settings['block_passthrough']:
            try:
                if await self.app.controls.room_view_now():
                    self.blocked_room = True
                    self.asked_off = time.monotonic()
                    await self.app.controls.passthrough(False)
                self.blanked = await self.app.controls.room_view_now()
            except (OSError, ConnectionError, TimeoutError, ValueError) as exc:
                LOG.warning('Recording: passthrough could not be blocked: %s', exc)
            if self.blanked:
                LOG.warning('Recording: the room still shows, so black frames go in until it is gone')

    async def _blank(self, on):
        if on == self.blanked:
            return
        self.blanked = on
        await self.app.overlay.send({'type': 'capture_blank', 'on': on})
        LOG.info('Recording: %s', 'the room shows, black frames go in' if on else 'the room is gone, the view goes in')

    async def _keep_room_out(self):
        """Black frames whenever the room shows (or SteamVR cannot say), and passthrough asked off again."""
        try:
            room = await self.app.controls.room_view_now()
        except (OSError, ConnectionError, TimeoutError, ValueError):
            room = None
        if room is False:
            await self._blank(False)
            return
        await self._blank(True)
        if room and time.monotonic() - self.asked_off >= RETRY_OFF:
            self.blocked_room = True
            self.asked_off = time.monotonic()
            try:
                await self.app.controls.passthrough(False)
            except (OSError, ConnectionError, TimeoutError, ValueError) as exc:
                LOG.debug('Recording: passthrough off: %s', exc)

    async def _uncover(self):
        self.blanked = False
        try:
            await self.app.overlay.send({'type': 'capture_veil', 'panel': False, 'bracers': False, 'visor': False})
        except (OSError, ConnectionError, RuntimeError) as exc:
            LOG.debug('Recording: veil not lifted: %s', exc)
        if self.blocked_room:
            self.blocked_room = None
            try:
                await self.app.controls.passthrough(True)
            except (OSError, ConnectionError, TimeoutError, ValueError) as exc:
                LOG.warning('Recording: passthrough not put back: %s', exc)

    async def _watch(self, settings):
        """Keeps the room out and stops when the disk fills or the encoder ends by itself."""
        process = self.process
        guard = settings['block_passthrough']
        checked = time.monotonic()
        while self.process is process:
            try:
                await asyncio.wait_for(asyncio.shield(process.wait()), ROOM_SECONDS if guard else CHECK_SECONDS)
            except TimeoutError:
                pass
            if self.process is not process or self.stopping:
                return
            if process.returncode is not None:
                await self.stop(self.native_error or 'The recording stopped by itself')
                return
            try:
                if guard:
                    await self._keep_room_out()
                if time.monotonic() - checked < CHECK_SECONDS and guard:
                    continue
                checked = time.monotonic()
                if (await asyncio.to_thread(shutil.disk_usage, self.target.parent)).free < STOP_FREE:
                    await self.stop('Stopped: the Frame is almost full')
                    return
            except (OSError, ConnectionError, TimeoutError, ValueError, RuntimeError) as exc:
                LOG.debug('Recording check: %s', exc)

    def native_state(self, message):
        """The native panel's report (capture_state): an error ends the recording."""
        if not message.get('running') and self.recording():
            self.native_error = str(message.get('error') or '')[:160]
            if self.native_error:
                LOG.warning('Recording: %s', self.native_error)

    async def stop(self, reason=''):
        if not self.recording():
            return self.last
        # Reads as stopped straight away (status()); the file is finished under the lock.
        if not self.stopping:
            self.stopping = True
            self.app.recording_changed()
        async with self.lock:
            try:
                if self.recording():
                    await self._finish(reason)
            finally:
                self.stopping = False
        self.app.recording_changed()
        return self.last

    def request_stop(self):
        """Stop pressed (a button, the Bracer, a binding): answers at once, finishes in the background."""
        if self.recording() and not self.stopping:
            self.stopping = True
            self.app.recording_changed()
            self.stopper = asyncio.get_running_loop().create_task(self.stop())
        return self.target.name if self.target else self.last

    async def _finish(self, reason=''):
        process, target = self.process, self.target
        try:
            await self.app.overlay.send({'type': 'capture_stop'})
        except (OSError, ConnectionError, RuntimeError) as exc:
            LOG.debug('Recording: stop not sent: %s', exc)
        # The panel closing its end of the FIFO ends the video, and ffmpeg (-shortest) with it; should
        # it not, it is asked to finish (SIGINT writes the file's end), and at last stopped.
        stderr = b''
        communicate = asyncio.ensure_future(process.communicate())
        try:
            _out, stderr = await asyncio.wait_for(asyncio.shield(communicate), END_GRACE)
        except TimeoutError:
            if process.returncode is None:
                process.send_signal(signal.SIGINT)
            try:
                _out, stderr = await asyncio.wait_for(asyncio.shield(communicate), 10)
            except TimeoutError:
                process.kill()
                _out, stderr = await communicate
        self.process = None
        if self.watcher and self.watcher is not asyncio.current_task():
            self.watcher.cancel()
        self.watcher = None
        try:
            self.fifo.unlink()
        except (FileNotFoundError, AttributeError):
            pass
        await self._uncover()
        size = target.stat().st_size if target and target.exists() else 0
        if size > 0:
            self.last = target.name
            self.app.recording_saved(target)
        elif target and target.exists():
            target.unlink()
        detail = (stderr or b'').decode('utf-8', 'replace').strip().splitlines()[-1:] if process.returncode else []
        self.error = reason if reason and not size else reason or (detail[0][:160] if detail and not size else '')
        LOG.info('Recording stopped (%s, %d MB)%s', target.name if target else '-', size // 1024 ** 2,
                 ': ' + self.error if self.error else '')
        self.app.recording_changed()

"""FrameBridge: the shared Frame UI's channel to the Frame through the PC app."""
import hashlib
import itertools
import json
import time
from PySide6.QtCore import QObject, QProcess, QTimer, QUrl, Slot
from PySide6.QtGui import QPixmap
from pathlib import Path
from urllib.parse import unquote, urlparse
import app_icon
from .common import FRAME_RPC_COMMAND, ICON_TEMPLATE, SPLASH_NAME, SSH_SHARED
from .files import FilesMixin
from .offline import SSH_FAILED, frame_away, offline_frame, offline_sync, queueable
from vrsettings import FRAME_SETTINGS, PC_SETTING_NAMES

# What this PC's own companion service answers: asked here rather than through the Frame, which can
# only reach this PC while it streams.
TWEAKS = ('settings_status', 'tweaks_status')
COMPANION = {'set_desktop_fix': '/prevention', 'repair_pc_desktop': '/repair', 'stop_pc_game': '/stop-game'}
REFRESH_ID, TWEAKS_ID = 2147483647, 2147483646


class FrameBridge(QObject):
    """Carry the existing headset UI's validated actions through SSH to the live daemon."""
    def __init__(self, window, view):
        super().__init__(view)
        self.window, self.view = window, view
        self.pending = set()
        self._state_loaded = False
        self._refresh_pending = False

    @Slot(bool)
    def previewMirror(self, enabled):
        view = self.window.preview_view
        if view:
            view.page().runJavaScript('window.FrameWorkUI?.setPreviewMirror?.(' + json.dumps(enabled) + ')')

    @Slot(str)
    def selectBracer(self, which):
        if which not in ('primary', 'secondary'):
            return
        for view in (self.window.frame_view, self.window.preview_view):
            if view:
                view.page().runJavaScript('window.FrameWorkUI?.selectBracer?.(' + json.dumps(which) + ')')

    @Slot(str)
    def request(self, raw):
        try:
            request = json.loads(raw)
            ident = request['id']
            if not isinstance(ident, int) or ident < 1 or len(raw) > 65536:
                raise ValueError('Invalid Frame request')
            if request.get('action') == 'menu_state':
                self._deliver(ident, {'ok': True, 'value': {'open': True}})
                return
            if request.get('action') == 'framework_icon':
                # FrameWork's icon from this PC's own copy (as the Frame's pages use the Frame's),
                # so it shows while the Frame is away too.
                try:
                    self._deliver(ident, {'ok': True, 'value': app_icon.cached(ICON_TEMPLATE)})
                except app_icon.IconError as exc:
                    self._deliver(ident, {'ok': False, 'error': str(exc)})
                return
            if self._on_this_pc(ident, request):
                return
            # Away (or with earlier changes still to send), settings changes wait on this PC.
            store = offline_frame(self.window)
            if (queueable(request.get('action'), request.get('arg')) and
                    (frame_away(self.window) or store.has_pending(self.window.frame_host)) and
                    self._queue(ident, request)):
                if not frame_away(self.window):
                    offline_sync(self.window).start()
                return
            self._run(request, ident)
        except (ValueError, KeyError, TypeError) as exc:
            self.window.message.setText('Frame request: ' + str(exc)[:150])

    def _on_this_pc(self, ident, request):
        """Answers from this PC's companion service what it owns; True when it did."""
        action, arg = request.get('action'), request.get('arg')
        if action in TWEAKS and frame_away(self.window):
            self._deliver_tweaks(ident)
            return True
        path, body = COMPANION.get(action), arg
        if action == 'set_vr_setting' and isinstance(arg, dict):
            if arg.get('name') in FRAME_SETTINGS:
                # At any time, streaming or not: the Frame keeps it until its SteamVR can take it.
                request['arg'] = {**arg, 'hold': True}
            elif arg.get('name') in PC_SETTING_NAMES:
                path, body = '/vr-setting', {'name': arg['name'], 'value': arg.get('value')}
        if path is None:
            return False
        def done(data, error):
            if error:
                self._deliver(ident, {'ok': False, 'error': error})
                return
            self._deliver(ident, {'ok': True, 'value': self._tweaks({'paired': True, 'status': data})})
            if action == 'set_desktop_fix':
                self.window.refresh_status()
        self.window.companion('POST', path, body, done)
        return True

    def _deliver_tweaks(self, ident, frame=None):
        """The Streaming, Eye Tracking and Tweaks settings: this PC's from its companion service, the
        Frame's from its reply (`frame`), or as remembered while it is away."""
        if frame:
            for part in (frame.get('frame_vr'), frame.get('frame_vr_saved')):
                if isinstance(part, dict) and isinstance(part.get('values'), dict):
                    offline_frame(self.window).remember_vr(self.window.frame_host, part['values'])
                    break
        self.window.companion('GET', '/status', None, lambda data, error: self._deliver(ident, {
            'ok': True, 'value': self._tweaks({'paired': True, **({'error': error} if error else {'status': data})}, frame)}))

    def _tweaks(self, pc, frame=None):
        away = frame_away(self.window)
        if frame:
            self._streaming = frame.get('streaming')
        values = offline_frame(self.window).shown_vr(self.window.frame_host)
        reason = ((frame or {}).get('frame_vr') or {}).get('reason') or 'Connect the Frame once to set these here'
        return {**pc, 'desktop': True, 'frame_away': away,
                'frame_vr': {'values': values} if values else {'values': None, 'reason': reason},
                'streaming': (not away and getattr(self, '_streaming', None)) or {'active': False, 'links': 0}}

    def _run(self, request, ident):
        process = QProcess(self)
        self.pending.add(process)
        process.setProgram('ssh')
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                              '-o', 'ConnectTimeout=3', '-o', 'ConnectionAttempts=1',
                              self.window.frame_host, FRAME_RPC_COMMAND])
        process.started.connect(lambda: (process.write((json.dumps(request) + '\n').encode()),
                                          process.closeWriteChannel()))
        process.finished.connect(lambda code, _status: self._finished(process, ident, code,
                                                                     request.get('action'), request))
        process.errorOccurred.connect(lambda _error: self._failed(process, ident))
        process.start()
        timeout = 190000 if request.get('action') == 'download_startup_movie' else 20000
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(timeout)

    def _failed(self, process, ident):
        if process in self.pending and process.state() == QProcess.ProcessState.NotRunning:
            if ident == REFRESH_ID:
                self._refresh_pending = False
            self.pending.remove(process)
            self._deliver(ident, {'ok': False, 'error': 'Could not start SSH to the Frame'})
            process.deleteLater()

    def _queue(self, ident, request):
        """Keeps a change for when the Frame answers, and shows it applied."""
        host = self.window.frame_host
        if not offline_frame(self.window).queue(host, request['action'], request.get('arg')):
            return False
        if request['action'] == 'set_vr_setting':
            self._deliver_tweaks(ident)
        else:
            self._deliver_remembered(ident, {'ok': True})
        return True

    def _deliver_remembered(self, ident, fallback):
        """The remembered state, with the changes waiting to be sent, as the answer to `ident`."""
        away = frame_away(self.window)
        shown = offline_frame(self.window).shown(self.window.frame_host, offline=away)
        if shown is None:
            self._deliver(ident, fallback)
            return
        reply = json.dumps({'ok': True, 'value': shown}, ensure_ascii=True)
        script = ('(()=>{if(!window.FrameWorkUI)return false;FrameWorkUI.receive(' + str(ident) + ',' + reply + ');' +
                  ('FrameWorkUI.receiveState(' + json.dumps(shown, ensure_ascii=True) + ');' if ident == REFRESH_ID else '') +
                  ('FrameWorkUI.connection?.(false);' if away else '') + 'return true;})()')
        self.view.page().runJavaScript(script, lambda delivered: setattr(self, '_state_loaded', True) if delivered else None)
        for other in (self.window.frame_view, self.window.preview_view):
            if other is not None and other is not self.view:
                other.page().runJavaScript('window.FrameWorkUI?.receiveState?.(' + json.dumps(shown, ensure_ascii=True) + ');' +
                                           ('window.FrameWorkUI?.connection?.(false);' if away else ''))

    def _finished(self, process, ident, code, action=None, request=None):
        if process not in self.pending:
            return
        self.pending.remove(process)
        if ident == REFRESH_ID:
            self._refresh_pending = False
        if code != 0 and action == 'get_state' or code == SSH_FAILED and request and \
                queueable(action, request.get('arg')):
            # The Frame did not answer: Frame Controls keeps working from what it last sent.
            self.window._frame_online = False
            if action == 'get_state' and offline_frame(self.window).shown(self.window.frame_host) is not None:
                process.deleteLater()
                self._deliver_remembered(ident, {})
                return
            if action != 'get_state' and self._queue(ident, request):
                process.deleteLater()
                return
        if code != 0 and action in TWEAKS:
            if code == SSH_FAILED:
                self.window._frame_online = False
            process.deleteLater()
            self._deliver_tweaks(ident)
            return
        try:
            if code != 0:
                raise RuntimeError('Frame connection unavailable or control service is not installed')
            raw = bytes(process.readAllStandardOutput())
            if len(raw) > 4 * 1024 * 1024:
                raise ValueError('Frame response is too large')
            reply = json.loads(raw)
            if not isinstance(reply, dict) or not isinstance(reply.get('ok'), bool):
                raise ValueError('Invalid Frame response')
        except (ValueError, RuntimeError) as exc:
            reply = {'ok': False, 'error': str(exc)}
        process.deleteLater()
        if (action in TWEAKS or action == 'set_vr_setting') and reply['ok'] and isinstance(reply.get('value'), dict):
            self._deliver_tweaks(ident, reply['value'])
            return
        self._deliver(ident, reply)

    def _local_splash(self):
        """PNG files in this PC's Splash_Images folder that are safe to offer to the Frame."""
        folder = Path(self.window.pc_content_folders['splash_images'])
        found = {}
        try:
            for path in itertools.islice(folder.iterdir(), 300):
                if (SPLASH_NAME.fullmatch(path.name) and path.is_file() and not path.is_symlink() and
                        0 < path.stat().st_size <= 20 * 1024 * 1024):
                    found[path.name] = path
        except OSError:
            pass
        return dict(sorted(found.items())[:40])

    @Slot(str, str)
    def importSplash(self, folder, present_json):
        """Copies this PC's splash PNGs that the Frame does not have yet, when the user asks."""
        def done(result):
            self.view.page().runJavaScript('window.FrameWorkDesktopSplashImported&&FrameWorkDesktopSplashImported(' +
                                           json.dumps(result) + ')')
        try:
            present = json.loads(present_json)
            if not isinstance(present, list) or not all(isinstance(name, str) for name in present):
                raise ValueError
        except (ValueError, TypeError):
            done({'error': 'Invalid splash image list'})
            return
        if not isinstance(folder, str) or not FilesMixin._valid_frame_folder(folder):
            done({'error': 'The Frame splash folder is not valid'})
            return
        local = self._local_splash()
        missing = [path for name, path in local.items() if name not in set(present)][:20]
        if not missing:
            done({'copied': 0, 'skipped': len(local)})
            return
        process = QProcess(self)
        self.pending.add(process)
        process.setProgram('scp')
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes', '-o', 'ConnectTimeout=3',
                              *[str(path) for path in missing], self.window.frame_host + ':' + folder[2:] + '/'])
        def copied(code, _status):
            if process in self.pending:
                self.pending.remove(process)
                if code == 0:
                    done({'copied': len(missing), 'skipped': len(local) - len(missing)})
                else:
                    error = bytes(process.readAllStandardError()).decode('utf-8', 'replace').strip().splitlines()
                    done({'error': 'Could not copy to the Frame' + (': ' + error[-1][:160] if error else '.')})
            process.deleteLater()
        process.finished.connect(copied)
        process.start()
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(120000)

    @Slot(str, str, int, int)
    def splashPreview(self, key, path, size, modified):
        """A copy of one Frame splash image to show here, cached by path, size and time."""
        def ready(url, error=''):
            self.view.page().runJavaScript('window.FrameWorkDesktopSplashReady&&FrameWorkDesktopSplashReady(' +
                                           ','.join(json.dumps(item) for item in (key, url, error)) + ')')
        if (not isinstance(key, str) or len(key) > 40 or not isinstance(path, str) or not path.startswith('/home/') or
                not path.lower().endswith('.png') or '..' in Path(path).parts or len(path) > 600 or
                not 0 < size <= 20 * 1024 * 1024):
            ready('', 'This Frame image cannot be previewed here.')
            return
        cache = Path.home() / '.cache/framework-pc/splash'
        cache.mkdir(mode=0o700, parents=True, exist_ok=True)
        target = cache / (hashlib.sha256(f'{path}|{size}|{modified}'.encode()).hexdigest()[:24] + '.png')
        if target.is_file() and target.stat().st_size == size:
            ready(QUrl.fromLocalFile(str(target)).toString())
            return
        part = target.with_suffix('.part')
        process = QProcess(self)
        process.setProgram('scp')
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                              '-o', 'ConnectTimeout=3', self.window.frame_host + ':' + path, str(part)])
        def copied(code, _status):
            try:
                if code != 0 or not part.is_file() or part.stat().st_size != size:
                    raise RuntimeError('Could not copy the image from the Frame.')
                if QPixmap(str(part)).isNull():
                    raise RuntimeError('The Frame image is not a readable PNG.')
                part.replace(target)
                ready(QUrl.fromLocalFile(str(target)).toString())
            except (OSError, RuntimeError) as exc:
                part.unlink(missing_ok=True)
                ready('', str(exc))
            finally:
                process.deleteLater()
        process.finished.connect(copied)
        process.start()
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(60000)

    def _deliver(self, ident, reply):
        state_reply = reply.get('ok') and isinstance(reply.get('value'), dict) and 'config' in reply['value']
        frame_state = reply['value'] if state_reply else None
        if state_reply:
            # Remembered for when the Frame is away; shown with any changes still to be sent.
            store = offline_frame(self.window)
            store.remember(self.window.frame_host, frame_state)
            if store.has_pending(self.window.frame_host):
                reply = {**reply, 'value': store.shown(self.window.frame_host, frame_state)}
        script = ('(()=>{if(!window.FrameWorkUI)return false;FrameWorkUI.receive(' + str(ident) + ',' +
                  json.dumps(reply, ensure_ascii=True) + ');')
        if state_reply and ident == REFRESH_ID:
            script += 'FrameWorkUI.receiveState(' + json.dumps(reply['value'], ensure_ascii=True) + ');'
        script += 'return true;})()'
        if state_reply:
            # Refresh can answer before WebEngine has loaded the UI. Only count
            # a state as loaded after JavaScript actually accepted the delivery.
            self.view.page().runJavaScript(script, lambda delivered: setattr(self, '_state_loaded', True) if delivered else None)
        else:
            self.view.page().runJavaScript(script)
        if state_reply:
            self.window.frame_config = frame_state['config']
            for other in (self.window.frame_view, self.window.preview_view):
                if other is not None and other is not self.view:
                    other.page().runJavaScript('window.FrameWorkUI?.receiveState?.(' +
                                               json.dumps(reply['value'], ensure_ascii=True) + ')')
            self.window._set_frame_status(True, self.window._battery)
            self.window._theme_from_state(frame_state)
            # Its SteamVR settings too, once, so they can be set from here while it is away.
            if (ident == REFRESH_ID and store.shown_vr(self.window.frame_host) is None and
                    getattr(self.window, '_asked_vr', None) != self.window.frame_host):
                self.window._asked_vr = self.window.frame_host
                self._run({'id': TWEAKS_ID, 'action': 'settings_status', 'arg': {}}, TWEAKS_ID)

    def refresh(self):
        if self._refresh_pending:
            return
        self._refresh_pending = True
        self._run({'id': REFRESH_ID, 'action': 'get_state', 'arg': {}}, REFRESH_ID)

    def stop(self):
        for process in tuple(self.pending):
            process.blockSignals(True)
            process.kill()
            process.waitForFinished(500)
        self.pending.clear()
        self._refresh_pending = False

    @Slot(str, str, int)
    def preview(self, movie_id, file_url, size=0):
        if not isinstance(movie_id, str) or len(movie_id) > 200 or not isinstance(file_url, str):
            self._preview_ready(str(movie_id)[:200], '', 'Invalid preview source.')
            return
        if file_url.startswith('https://'):
            self._preview_ready(movie_id, file_url, '')
            return
        parsed = urlparse(file_url)
        path = unquote(parsed.path)
        allowed = (
            '/home/steamos/.local/share/Steam/config/uioverrides/movies/',
            '/home/steamos/.local/share/Steam/config/communityitemscache/startupmovies/',
            '/home/steamos/.local/share/Steam/steamui/movies/',
        )
        if (parsed.scheme != 'file' or parsed.netloc or not path.endswith('.webm') or
                not any(path.startswith(root) for root in allowed) or '..' in Path(path).parts):
            self._preview_ready(movie_id, '', 'This Frame video cannot be previewed here.')
            return
        cache = Path.home() / '.cache/framework-pc/previews'
        cache.mkdir(mode=0o700, parents=True, exist_ok=True)
        # A known size names the copy, so a changed file is copied again; without one, a copy is
        # trusted for an hour.
        size = size if isinstance(size, int) and 0 < size <= 80 * 1024 * 1024 else 0
        target = cache / (hashlib.sha256(f'{path}|{size}'.encode()).hexdigest()[:24] + '.webm')
        if target.is_file() and target.stat().st_size > 0 and (
                target.stat().st_size == size if size else time.time() - target.stat().st_mtime < 3600):
            self._preview_ready(movie_id, QUrl.fromLocalFile(str(target)).toString(), '')
            return
        part = target.with_suffix('.part')
        process = QProcess(self)
        process.setProgram('scp')
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                              '-o', 'ConnectTimeout=3', self.window.frame_host + ':' + path, str(part)])
        process.finished.connect(lambda code, _status: self._preview_copied(process, code, movie_id, part, target, size))
        process.start()
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(120000)

    def _preview_copied(self, process, code, movie_id, part, target, size=0):
        try:
            if code != 0 or not part.is_file() or not 0 < part.stat().st_size <= 80 * 1024 * 1024 or \
                    (size and part.stat().st_size != size):
                raise RuntimeError('Could not copy the Frame video for preview.')
            part.replace(target)
            self._preview_ready(movie_id, QUrl.fromLocalFile(str(target)).toString(), '')
        except (OSError, RuntimeError) as exc:
            part.unlink(missing_ok=True)
            self._preview_ready(movie_id, '', str(exc))
        finally:
            process.deleteLater()

    def _preview_ready(self, movie_id, url, error):
        self.view.page().runJavaScript('window.FrameWorkDesktopPreviewReady&&FrameWorkDesktopPreviewReady(' +
                                       ','.join(json.dumps(item) for item in (movie_id, url, error)) + ')')

"""Frame Controls without the Frame: its last known state, and settings changes kept on this PC until
it answers again.

While the Frame answers, every state it sends is remembered here (one file, this user only), and its
own SteamVR settings (eye tracking and sharpening). When it does not, Frame Controls shows them, and
changes to the settings below are applied to them and queued. When the Frame answers again they are sent in order, each through the
same RPC as before (the Frame validates them as usual), and its state is fetched afresh.
"""
import copy
import json
import os
from pathlib import Path
from PySide6.QtCore import QObject, QProcess, QTimer
from customization import theme_catalog
from vrsettings import FRAME_SETTINGS
from .common import FRAME_RPC_COMMAND, SSH_SHARED, STATE_DIR

OFFLINE_FILE = STATE_DIR / 'frame_offline.json'
STATE_LIMIT = 8 * 1024 * 1024
QUEUE_LIMIT = 200
# The settings that can be changed without the Frame. action: (module, its setting, the argument).
SIMPLE = {'set_icon_size': ('dock_folders', 'icon_size', 'size'),
          'set_hide_over_pc_tabs': ('dock_folders', 'hide_over_pc_tabs', 'enabled'),
          'set_consolidation': ('dock_folders', 'hide_grouped_icons', 'enabled'),
          'set_sounds': ('dock_folders', 'sound_enabled', 'enabled'),
          'set_module_order': ('dock_folders', 'module_order', 'order'),
          'set_strip_hide_tray': ('control_strip', 'hide_tray', 'enabled'),
          'set_clock_size': ('control_strip', 'clock_size', 'size'),
          'set_battery_size': ('control_strip', 'battery_size', 'size')}
# Several settings in one change, and settings of which there are several (by this argument).
MERGED = {'set_panel_gaps': ('dock_gap', 'bar_gap'), 'set_panel_sides': ('dock_side', 'nav_side')}
NAMED = {'set_module_enabled': 'module_id', 'set_strip_item': 'item', 'set_vr_setting': 'name'}
PANEL_ACTIONS = ('wrist', 'zoomTo', 'stripPlace')
SSH_FAILED = 255


def queueable(action, arg):
    if not isinstance(arg, dict):
        return False
    if action in SIMPLE or action in MERGED:
        return True
    if action in NAMED:
        name = arg.get(NAMED[action])
        # (The PC's own SteamVR settings are set on this PC, not sent to the Frame.)
        return isinstance(name, str) and (action != 'set_vr_setting' or name in FRAME_SETTINGS)
    if action == 'set_visor':
        return isinstance(arg.get('changes'), dict) and bool(arg['changes'])
    return action == 'panel_action' and arg.get('action') in PANEL_ACTIONS


def _key(action, arg):
    """Changes with the same key replace (or merge into: _combined) one another."""
    if action == 'panel_action':
        return 'wrist:' + (arg.get('bracer') or 'primary') if arg.get('action') == 'wrist' else arg['action']
    return f'{action}:{arg[NAMED[action]]}' if action in NAMED else action


def _combined(action, before, arg):
    if action in MERGED or (action == 'panel_action' and arg.get('action') == 'wrist'):
        return {**before, **arg}
    if action == 'set_visor':
        return {'changes': _merged(before['changes'], arg['changes'])}
    return dict(arg)


def _merged(before, change):
    """Visor settings with `change` made (framework/visor.py change_visor), one setting at a time
    however deep; a gaze calibration and a place are whole."""
    out = dict(before) if isinstance(before, dict) else {}
    for key, value in change.items():
        whole = not isinstance(value, dict) or key in ('calibration', 'at', 'open_at')
        out[key] = value if whole else _merged(out.get(key), value)
    return out


def apply(state, action, arg):
    """`state` (a get_state value) as it will be once the Frame takes this change."""
    modules = state.setdefault('config', {}).setdefault('modules', {})
    if action in SIMPLE:
        module, key, name = SIMPLE[action]
        modules.setdefault(module, {})[key] = arg.get(name)
    elif action in MERGED:
        modules.setdefault('dock_folders', {}).update({key: arg[key] for key in MERGED[action] if key in arg})
    elif action == 'set_module_enabled':
        module = modules.setdefault(arg['module_id'], {})
        module['enabled'] = arg.get('enabled')
        if arg['module_id'] == 'cooling' and arg.get('enabled') is False:
            module.update(profile='stock', performance='stock')
    elif action == 'set_strip_item':
        modules.setdefault('control_strip', {}).setdefault('items', {})[arg['item']] = arg.get('enabled')
    elif action == 'set_visor':
        state['visor'] = _merged(state.get('visor'), arg['changes'])
    elif action == 'panel_action':
        panel = state.setdefault('panel_state', {})
        if arg.get('action') == 'zoomTo':
            panel['zoom'] = arg.get('value')
        elif arg.get('action') == 'stripPlace':
            panel.update(stripDock=arg.get('place'), stripSized=False)
        else:
            change = {key: value for key, value in arg.items() if key not in ('action', 'bracer')}
            name, other = (('wristSecondary', 'wrist') if arg.get('bracer') == 'secondary'
                           else ('wrist', 'wristSecondary'))
            panel[name] = {**(panel.get(name) or {}), **change}
            # The two Bracers are always on different arms.
            if change.get('hand') in ('left', 'right') and isinstance(panel.get(other), dict):
                panel[other] = {**panel[other], 'hand': 'right' if change['hand'] == 'left' else 'left'}
    return state


class OfflineFrame:
    """The remembered state and the queue, for one Frame address."""

    def __init__(self, path=OFFLINE_FILE):
        self.path = Path(path)
        try:
            saved = json.loads(self.path.read_text('utf-8'))
            if not isinstance(saved, dict) or not isinstance(saved.get('pending'), list):
                raise ValueError
        except (OSError, ValueError, UnicodeError):
            saved = {}
        self.host = saved.get('host') if isinstance(saved.get('host'), str) else ''
        self.state = saved.get('state') if isinstance(saved.get('state'), dict) else None
        self.frame_vr = saved.get('frame_vr') if isinstance(saved.get('frame_vr'), dict) else None
        self.sending = None  # the change on its way to the Frame: later ones do not merge into it
        self.pending = [item for item in saved.get('pending', []) if isinstance(item, dict) and
                        isinstance(item.get('action'), str) and queueable(item['action'], item.get('arg'))]

    def _save(self):
        data = json.dumps({'schema_version': 1, 'host': self.host, 'state': self.state, 'frame_vr': self.frame_vr,
                           'pending': self.pending}, ensure_ascii=True, separators=(',', ':'))
        if len(data) > STATE_LIMIT + 1024 * 1024:
            return
        self.path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        part = self.path.with_suffix('.part')
        try:
            fd = os.open(part, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
            with os.fdopen(fd, 'w', encoding='utf-8') as handle:
                handle.write(data)
            part.replace(self.path)
        except OSError:
            part.unlink(missing_ok=True)

    def _for(self, host):
        """Forget what belongs to another Frame address."""
        if host != self.host:
            self.host, self.state, self.frame_vr, self.pending, self.sending = host, None, None, [], None

    def has_pending(self, host):
        return host == self.host and bool(self.pending)

    def remember(self, host, state):
        """A state the Frame just sent."""
        if not isinstance(state, dict) or 'config' not in state:
            return
        if len(json.dumps(state, ensure_ascii=True)) > STATE_LIMIT:
            return
        self._for(host)
        self.state = copy.deepcopy(state)
        self._save()

    def remember_config(self, host, config):
        """The settings the Frame just sent on their own (the status check): the remembered state
        takes them, so its pages show the same theme as the window while the Frame is away."""
        if host == self.host and self.state is not None and self.state.get('config') != config:
            self.state['config'] = copy.deepcopy(config)
            # The pages take the colours from the theme list that comes with the state.
            self.state['themes'] = theme_catalog(config.get('modules', {}).get('customization', {}))
            self._save()

    def remember_vr(self, host, values):
        """The Frame's own SteamVR settings, as it just sent them."""
        values = {name: values[name] for name in FRAME_SETTINGS if isinstance(values.get(name), (bool, int, float))}
        if values and (host != self.host or values != self.frame_vr):
            self._for(host)
            self.frame_vr = values
            self._save()

    def shown_vr(self, host):
        """The Frame's SteamVR settings with the queued changes on them, or None when not known."""
        if host != self.host or not self.frame_vr:
            return None
        return {**self.frame_vr, **{item['arg']['name']: item['arg'].get('value') for item in self.pending
                                    if item['action'] == 'set_vr_setting'}}

    def shown(self, host, state=None, offline=False):
        """What Frame Controls shows: `state` (or the remembered one) with the queued changes on it.
        Offline, nothing live: no Bracer tracking, no tests."""
        base = state if state is not None else (self.state if host == self.host else None)
        if not isinstance(base, dict):
            return None
        shown = copy.deepcopy(base)
        if host == self.host:
            for item in self.pending:
                apply(shown, item['action'], item['arg'])
        if offline and isinstance(shown.get('panel_state'), dict):
            shown['panel_state'].update(bracer=None, bracerSecondary=None)
        return shown

    def queue(self, host, action, arg):
        """Keeps a change for later; False when it cannot wait (nothing remembered to show it on)."""
        if not queueable(action, arg):
            return False
        self._for(host)
        if self.state is None:
            return False
        key = _key(action, arg)
        for item in self.pending:
            if item is not self.sending and _key(item['action'], item['arg']) == key:
                item['arg'] = _combined(action, item['arg'], arg)
                break
        else:
            if len(self.pending) >= QUEUE_LIMIT:
                return False
            self.pending.append({'action': action, 'arg': dict(arg)})
        self._save()
        return True

    def first(self, host):
        self.sending = self.pending[0] if self.has_pending(host) else None
        return self.sending

    def done(self, item):
        """`item` reached the Frame (taken or refused): it leaves the queue."""
        self.sending = None
        self.pending = [other for other in self.pending if other is not item]
        self._save()

    def release(self):
        """The change on its way did not get there: it stays first in the queue."""
        self.sending = None


def offline_frame(window):
    store = getattr(window, '_offline_frame', None)
    if store is None:
        store = window._offline_frame = OfflineFrame()
    return store


class OfflineSync(QObject):
    """Sends the queued changes once the Frame answers again, one at a time."""
    PROGRAM = 'ssh'

    def __init__(self, window):
        super().__init__(window)
        self.window = window
        self.process = None
        self.sent = 0
        self.refused = []

    def start(self):
        store = offline_frame(self.window)
        host = self.window.frame_host
        if self.process is not None:
            return
        item = store.first(host)
        if item is None:
            if self.sent:
                self._finished_all()
            return
        process = self.process = QProcess(self)
        process.setProgram(self.PROGRAM)
        process.setArguments([*SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                              '-o', 'ConnectTimeout=3', '-o', 'ConnectionAttempts=1', host, FRAME_RPC_COMMAND])
        request = {'id': 1, 'action': item['action'], 'arg': item['arg']}
        process.started.connect(lambda: (process.write((json.dumps(request) + '\n').encode()),
                                         process.closeWriteChannel()))
        process.finished.connect(lambda code, _status: self._answered(process, item, host, code))
        process.errorOccurred.connect(lambda _error: self._answered(process, item, host, -1)
                                      if process.state() == QProcess.ProcessState.NotRunning else None)
        process.start()
        watchdog = QTimer(process)
        watchdog.setSingleShot(True)
        watchdog.timeout.connect(process.kill)
        watchdog.start(20000)

    def _answered(self, process, item, host, code):
        if process is not self.process:
            return
        self.process = None
        output = bytes(process.readAllStandardOutput()) if code == 0 else b''
        process.deleteLater()
        if code != 0 or host != self.window.frame_host:
            offline_frame(self.window).release()
            return  # Still away: the queue waits for the next time it answers.
        try:
            reply = json.loads(output)
            ok = isinstance(reply, dict) and reply.get('ok') is True
            error = '' if ok else str(reply.get('error') if isinstance(reply, dict) else 'Invalid Frame response')
        except ValueError:
            ok, error = False, 'Invalid Frame response'
        store = offline_frame(self.window)
        store.done(item)
        self.sent += 1
        if not ok:
            self.refused.append(error[:150])
        self.start()

    def _finished_all(self):
        sent, refused = self.sent, self.refused
        self.sent, self.refused = 0, []
        message = getattr(self.window, 'message', None)
        if message is not None:
            if refused:
                message.setText(f'The Frame did not take {len(refused)} of {sent} changes made while it was away: ' +
                                refused[0])
            else:
                message.setText(f'Sent {sent} change{"s" if sent != 1 else ""} made while the Frame was away.')
        for bridge in (getattr(self.window, 'frame_bridge', None), getattr(self.window, 'preview_bridge', None)):
            if bridge is not None:
                bridge.refresh()


def offline_sync(window):
    sync = getattr(window, '_offline_sync', None)
    if sync is None:
        sync = window._offline_sync = OfflineSync(window)
    return sync


def frame_away(window):
    """The PC app's last status check found the Frame not answering."""
    return getattr(window, '_frame_online', None) is False

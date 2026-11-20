"""FrameWork service. Connects ONLY to Steam's loopback CDP debugger.

No root, no device settings changes, no dependency on Framey.
"""
import asyncio
import itertools
import json
import logging
import re
import signal
import subprocess
import time
import uuid
from pathlib import Path

from . import __version__ as VERSION
from .cdp import WebSocket, overlay_pages, pages
from .config import Store, ID, MAX_FOLDERS, MAX_MEMBERS, STRIP_ITEMS, CLOCK_SIZES, validate_module_order
from .fan_probe import sample as fan_sample
from .icons import Icons
from . import windows as window_owners
from .pc_companion import Companion
from .cooling import MAX_PWM, MAX_SAVED_PROFILES, PERFORMANCE_NAMES, PROFILE_NAMES, controller_state, validate_curve
from . import audio
from .conflicts import scan as scan_conflicts
from .incidents import Recorder as IncidentRecorder
from .diagnostics import collect as diagnostic_collect, _route as wifi_route, _wifi as wifi_link, _battery as frame_battery
from .connection import Health
from . import notifications
from .stream_indicator import SOURCE as STREAM_SOURCE, read_indicator, press_stop, read_hosts, start_stream
from .steam_frame import read_active_frame
from .monitor_input import MonitorGripInput
from .modules import ModuleRegistry
from .overlay import OverlayWorker
from . import controls as controls_settings
from .input_worker import InputWorker
from .programs import PREFIX as PROGRAM, Programs
from .devices import Devices
from .radios import Radios
from .steam_audio import SteamAudio
from .steam_room_view import RoomView
from . import vrsettings
from .customization import (theme_catalog, theme_colors, save_theme, delete_theme, reset_theme, passthrough_hue, movie_catalog,
                            import_movie, importable_movies, remove_movie, save_movie_folder, DEFAULT_MOVIE_FOLDER)
from .steam_movies import SteamMovieSettings
from .system_theme import SystemTheme, theme_config
from . import splash
from . import backup
from .config import validate as validate_config
from .overlay import valid_placement
from .screen_docking import validate_snapshot as validate_screen_docking
from .screen_docking import validate_dock, RuntimeAlignment, compose as compose_monitor_pose, panel_target, validate_attachments, detach_removed
from . import desktop_rpc
from .desktop_utilities import (CONTENT_SUBFOLDERS, content_folders, list_files as list_transfer_files,
                                transfer_folder, validate_pc_folder,
                                create_directory, delete_entries)

LAUNCH_SECONDS = 30
STRIP_CACHE = 4  # seconds; the Control Strip polls every 5 s while the panel is open
TRAY_NAMES = ('room_view', 'playspace', 'streaming')  # SteamVR tray buttons the strip carries
SVG_PATH = re.compile(r'^[MmLlHhVvCcSsQqTtAaZz0-9.,\s-]{1,6000}$')


def clean_icon(paths):
    """A tray button's icon as SVG path data only; nothing else from the page is drawn."""
    if not isinstance(paths, list):
        return []
    return [{'d': p['d'], 'evenodd': p.get('evenodd') is True} for p in paths[:8]
            if isinstance(p, dict) and isinstance(p.get('d'), str) and SVG_PATH.match(p['d'])]
LOG = logging.getLogger('framework')
ROOT = Path(__file__).resolve().parents[1]
STEAM_CONFIG = Path.home() / '.local/share/Steam/config'


def owned_movie(item):
    """An owned Points Shop movie in the startup catalog's shape. Until it is downloaded it
    previews from Steam's CDN; choosing it downloads it through Steam first."""
    local = item['local']
    return {'id': 'owned:' + item['item_id'], 'item_id': item['item_id'], 'name': item['title'],
            'filename': '', 'source': 'Owned', 'downloaded': bool(local), 'selectable': True,
            'managed': False, 'bytes': 0, 'image': item['image'],
            'steam_url': local or item['preview'],
            'file_url': (STEAM_CONFIG / local.lstrip('/')).as_uri() if local else item['preview']}
JS = ROOT / 'modules' / 'dock_folders'
TARGETS = {
    'main': 'valve.steam.gamepadui.main',
    'bar': 'valve.steam.gamepadui.bar'
}
PANEL = '@panel'
PROBES = {'main': "(window.FrameWorkUI && document.getElementById('framework-main')) ? 'object' : 'undefined'", 'bar': 'typeof window.FrameWorkBar'}
CLEAN = {
    'main': 'window.FrameWorkUI&&window.FrameWorkUI.dispose&&window.FrameWorkUI.dispose()',
    'bar': 'window.FrameWorkBar&&window.FrameWorkBar.dispose&&window.FrameWorkBar.dispose()'
}


PANEL_PAGES = ('home', 'cooling', 'diagnostics', 'devices', 'controls', 'screens', 'customization', 'tweaks', 'manage')


class FrameWork:
    def __init__(self, store=None):
        self.store = store or Store()
        # The saved consolidation choice is the user's and survives restarts and updates.
        # Icons are only actually hidden while the FrameWork menu is reachable (hiding_allowed).
        self.sessions = {}
        self.lock = asyncio.Lock()
        self.candidates = []
        # Successful native clicks make an item eligible for optional hiding.
        # The user can restore originals immediately through consolidation settings.
        self.activation_attempts = set()
        self.verified_keys = set()
        self.reports = 0
        self._library_sessions = {}
        self.started = time.monotonic()
        self._diagnostic_cpu = None
        self._stream_last = None
        self._hosts = None  # (monotonic time, PCs that can stream VR to this Frame)
        self._notes = None  # (monotonic time, Steam's notifications)
        self._conflicts = None
        self._conflicts_at = 0
        self._conflict_lock = asyncio.Lock()
        self.active_window_keys = []
        self.panel_covered = False  # hidden while one of the streaming PC's tabs is selected
        self.stop = asyncio.Event()
        self.registry = ModuleRegistry(ROOT / 'modules')
        self.source = {ctx: self.registry.context('dock_folders', ctx) for ctx in TARGETS}
        self.overlay = OverlayWorker(self)
        self.monitor_alignment = RuntimeAlignment()
        self.monitor_header_request = None
        self.monitor_dock_status = {'ready':False,'reason':''}
        self.controls = InputWorker(self)  # the aux button, knocks and headset taps (Controls)
        self.programs = Programs()
        self.steam_audio = SteamAudio(lambda expression: self.programs._evaluate(expression))
        self.room_view_ui = RoomView()
        self.devices = Devices(self.programs._evaluate, sources=[
            ('frame', self.frame_tracked),
            ('pc', self.pc_tracked)])
        self.frame_vr = vrsettings.Catalog(vrsettings.FRAME_SETTINGS)
        self.appearance = vrsettings.Catalog(vrsettings.APPEARANCE_SETTINGS)
        self.health = Health(self.store.path.parent / 'connection_log.json')
        # Optional incident capture (Diagnostics): fed by Connection Health's own readings.
        self.pc_status_last = None
        self.incidents = IncidentRecorder(self.store.path.parent / 'incidents', pc_status=lambda: self.pc_status_last)
        self.incidents.set_enabled(self.incident_capture_on())
        self.health.listener = lambda kind, *args: (self.incidents.sample(*args) if kind == 'sample'
                                                    else self.incidents.event(*args))
        self.icons = Icons(directory=self.store.path.parent / "icons")
        self.pc = Companion(self.store.path.parent / 'pc_companion.json')
        self.pc_stuck = False  # last PC Desktop capture verdict, for the Tweaks badge
        # The PC's streaming settings as last read, shown (read-only) while the PC is unreachable.
        self.pc_vr_path = self.store.path.parent / 'pc_vr_saved.json'
        self.pc_vr_saved = self.load_pc_vr_saved()
        self.frame_vr_path = self.store.path.parent / 'frame_vr_saved.json'
        self.frame_vr_saved = self.load_frame_vr_saved()
        self._strip = None     # (monotonic time, Control Strip readings)
        self.tray = {}         # SteamVR tray buttons the Control Strip carries, as the bar reports them
        self.clock_hour24 = None  # Steam's clock: 24-hour (True), 12-hour (False) or not seen yet
        # Counts state pushes, so the PC companion can tell its embedded page is out of date.
        self.state_serial = 0
        self.radios = Radios(self.programs._evaluate)
        self.system_theme = SystemTheme()
        self.update_system_theme()
        # Running gamescope window key -> program key, e.g. a "New Tab - Chromium" window
        # belongs to the Chromium entry of Steam's launch menu whatever its window number.
        self.aliases = {}
        # Windows that appeared right after FrameWork launched a program, attributed to it even
        # when the title does not name the program; and programs launched but not yet shown.
        self.attributed = {}
        # Gamescope window -> program found from its process tree; misses retry later.
        self.window_owners = {}
        self.owner_misses = {}
        self.launching = {}

    def hiding_allowed(self):
        """Originals may be hidden only while a FrameWork menu can reach the grouped apps."""
        return 'bar' in self.sessions and ('main' in self.sessions or self.overlay.open)

    def running(self):
        """Open windows per panel key: a program counts its windows, an overlay counts itself."""
        counts = {}
        for item in self.candidates:
            key = self.aliases.get(item['key'], item['key'])
            counts[key] = counts.get(key, 0) + 1
        return counts

    def windows_for(self, key):
        if key.startswith(PROGRAM):
            return [item['key'] for item in self.candidates if self.aliases.get(item['key']) == key]
        return [key] if key.startswith('overlay:') and any(c['key'] == key for c in self.candidates) else []

    def state(self):
        placement = self.overlay.load_placement() or {}
        return {'version': VERSION, 'config': self.store.snapshot(),
                'panel_attachment': {'attached': bool(placement.get('attached')),
                                     'available': self.overlay.native_available()},
                'panel_state': self.overlay.panel_summary(placement),
                'themes': theme_catalog(self.store.state['modules'].get('customization', {})),
                'active_window_keys': self.active_window_keys,
                'candidates': self.candidates, 'programs': self.programs.public(),
                'aliases': dict(self.aliases), 'running': self.running(),
                'custom_icons': self.custom_icons(),
                'pc_desktop': {'stuck': self.pc_stuck and self.tweaks_enabled()},
                'modules': self.registry.list(self.store.state['modules']),
                'activation_attempts': sorted(self.activation_attempts),
                'verified_keys': sorted(self.verified_keys),
                'recovered': self.store.recovered}

    def update_system_theme(self):
        """Steam's and SteamVR's UI follow the applied theme only while Apply System-Wide is on."""
        conf = self.store.state['modules'].get('customization', {})
        wanted = conf.get('system_wide') is True and self.module_enabled('customization')
        self.system_theme.want(theme_config(theme_colors(conf)) if wanted else None)

    def theme_tint(self):
        """The passthrough hue the applied theme sets while Match Tint to Theme is on, else None."""
        conf = self.store.state['modules'].get('customization', {})
        if conf.get('passthrough_theme') is not True or not self.module_enabled('customization'):
            return None
        return passthrough_hue(theme_colors(conf))

    async def sync_theme_tint(self, values=None, strict=False):
        """Writes the theme's passthrough tint to SteamVR when it differs (and turns SteamVR's
        content-aware tint off, which would replace it). Returns the values SteamVR now has."""
        hue = self.theme_tint()
        if hue is None:
            return values
        try:
            if values is None:
                values = await asyncio.to_thread(self.appearance.read)
            if values.get('passthrough_auto_tint') is not False:
                await asyncio.to_thread(self.appearance.write, 'passthrough_auto_tint', False)
            if abs(float(values.get('passthrough_hue', -1)) - hue) > 0.0015:
                await asyncio.to_thread(self.appearance.write, 'passthrough_hue', hue)
            return {**values, 'passthrough_auto_tint': False, 'passthrough_hue': hue}
        except RuntimeError as exc:
            if strict:
                raise ValueError(str(exc)) from exc
            LOG.info('Theme passthrough tint not applied yet: %s', exc)
            return values

    async def customization_status(self):
        folder = self.store.state['modules']['customization'].get('movie_folder', DEFAULT_MOVIE_FOLDER)
        movies = movie_catalog()
        try:
            importable, folder_error = importable_movies(folder=folder), ''
        except (OSError, ValueError):
            importable, folder_error = [], 'This video folder is unavailable. Choose another folder.'
        try:
            async with SteamMovieSettings() as settings:
                selected = await settings.read()
                try:
                    owned, owned_error = [owned_movie(item) for item in await settings.owned()], ''
                except (ConnectionError, TimeoutError, RuntimeError, ValueError) as exc:
                    LOG.warning('Owned startup movies unavailable: %s', exc)
                    owned, owned_error = [], 'Your Steam startup movies could not be listed right now'
            return {'movies': movies + owned, 'importable': importable, 'movie_folder': folder,
                    'folder_error': folder_error, 'selection': selected,
                    'selection_available': True, 'owned_error': owned_error,
                    'system_theme': self.system_theme.status()}
        except (OSError, ConnectionError, TimeoutError, RuntimeError, ValueError) as exc:
            LOG.warning('Startup movie selection unavailable: %s', exc)
            return {'movies': movies, 'importable': importable, 'movie_folder': folder,
                    'folder_error': folder_error, 'selection_available': False,
                    'selection_error': 'Steam startup settings are unavailable right now',
                    'system_theme': self.system_theme.status()}

    @staticmethod
    async def cooling_status():
        """Read the stock controller and sensors; never write fan settings."""
        data = fan_sample()
        process = None
        try:
            process = await asyncio.create_subprocess_exec(
                'systemctl', 'show', 'deckard-fan-control.service',
                '-p', 'ActiveState', '-p', 'FragmentPath', '-p', 'DropInPaths', '-p', 'ExecStart',
                stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.DEVNULL)
            output, _ = await asyncio.wait_for(process.communicate(), 3)
            properties = dict(line.split('=', 1) for line in
                              output.decode('utf-8', 'replace').splitlines() if '=' in line)
        except (OSError, TimeoutError):
            properties = {}
            if process and process.returncode is None:
                process.kill()
                await process.wait()
        service = properties.get('ActiveState', 'unknown')
        overrides = properties.get('DropInPaths', '')
        override = bool(overrides) or Path(
            '/etc/systemd/system/deckard-fan-control.service.d/frame-fan.conf').exists()
        stock_unit = properties.get('FragmentPath') == \
            '/usr/lib/systemd/system/deckard-fan-control.service'
        stock_exec = '/usr/share/deckard-fan-control/fancontrol.py' in properties.get('ExecStart', '')
        available = [(name, temp) for name, temp in data['temperatures_c'].items()
                     if temp is not None]
        hottest = max(available, key=lambda entry: entry[1]) if available else None
        controller = controller_state()
        if not controller or time.time() - controller.get('updated_at', 0) > 5 or service != 'active':
            controller = None
        framework_controller = 'framework-cooling.conf' in overrides and controller is not None
        return {
            'stock_service': service,
            'stock_control': service == 'active' and not override and stock_unit and stock_exec,
            'framework_controller': framework_controller,
            'controller_mode': controller.get('mode') if framework_controller else None,
            'controller_detail': controller.get('detail') if framework_controller else '',
            # The standalone performance profile the root controller has applied (None: not installed).
            'performance': controller.get('performance') if framework_controller else None,
            'override_present': override,
            'rpm_estimate': data['rpm_estimate'],
            'pwm': data['pwm_raw'],
            'pwm_max': MAX_PWM,
            'fan_alarm': data['fan_alarm'],
            'hottest': {'sensor': hottest[0], 'celsius': hottest[1]} if hottest else None,
            'temperatures_c': data['temperatures_c'],
        }

    async def conflicts_status(self, fresh=False):
        async with self._conflict_lock:
            if fresh or self._conflicts is None or time.monotonic() - self._conflicts_at > 20:
                self._conflicts = await asyncio.to_thread(scan_conflicts)
                self._conflicts_at = time.monotonic()
            return self._conflicts

    async def send_js(self, which, expression, require_truthy=False):
        session = self.sessions.get(which)
        if session:
            try:
                value = await session.evaluate(expression)
                return bool(value) if require_truthy else True
            except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError) as err:
                LOG.warning('%s evaluate failed: %s', which, err)
        return False

    async def publish(self):
        self.state_serial += 1
        snap = self.state()
        await self.send_js('main', 'window.FrameWorkUI&&FrameWorkUI.receiveState(' +
                           json.dumps(snap, ensure_ascii=False) + ')')
        await self.send_js('bar', self.bar_state_js())
        await self.overlay.send_state(snap)

    def bar_state_js(self):
        dock = dict(self.store.state['modules']['dock_folders'])
        dock['hide_grouped_icons'] = bool(dock['hide_grouped_icons'] and self.hiding_allowed())
        return ('window.FrameWorkBar&&FrameWorkBar.setState(' +
                json.dumps(dock, ensure_ascii=False) + ',' +
                json.dumps(sorted(self.verified_keys)) + ',' + json.dumps(self.aliases) + ',' +
                json.dumps(self.alias_icons()) + ',' +
                json.dumps([{'key': p['key'], 'label': p['label']} for p in self.programs.items],
                           ensure_ascii=False) + ',' + json.dumps({'hide_tray': self.hide_tray(), 'items': self.strip_items(),
                           'theme': theme_colors(self.store.state['modules'].get('customization', {}))
                           if self.module_enabled('customization') else {}}) + ')')

    def hide_tray(self):
        """Hide the tray buttons the Control Strip carries: only while the strip is on."""
        strip = self.store.state['modules'].get('control_strip', {})
        return strip.get('enabled', True) and strip.get('hide_tray', True)

    def strip_items(self):
        """Which Command Bar items are switched on (all, unless switched off in Settings)."""
        chosen = self.store.state['modules'].get('control_strip', {}).get('items', {})
        return {name: chosen.get(name, True) for name in STRIP_ITEMS}

    def alias_icons(self):
        """Icons for programs with a running window, to fill Steam's blank placeholder."""
        # Any assigned or running program: the bar may meet a new window before the service.
        wanted = set(self.aliases.values()) | self.assigned_keys()
        return {p['key']: p['icon'] for p in self.programs.items if p['key'] in wanted and p['icon']}

    def module_enabled(self, module_id):
        return self.store.state['modules'].get(module_id, {}).get('enabled', True)

    def controls_conf(self):
        return controls_settings.merged(self.store.state['modules'].get('controls'))

    async def controls_status(self, extra=None):
        return {'settings': self.controls_conf(), 'status': self.controls.public(),
                'replaced': await asyncio.to_thread(controls_settings.replaced_apps), **(extra or {})}

    async def controls_rpc(self, action, arg):
        """Controls (the aux button, knocks and headset taps): settings, onboarding, calibration."""
        def store(conf):
            self.store.mutate(lambda c: c['modules'].__setitem__('controls', conf))
        if action == 'controls_status':
            return await self.controls_status()
        if action == 'controls_takeover':
            # Onboarding: take what Frame Aux Shortcuts and KnockThru are set to do, turn
            # Controls on, and stop those apps (nothing is deleted; Restore puts them back).
            if arg.get('confirm') is not True:
                raise ValueError('Taking over from the other apps needs confirmation')
            conf, found = await asyncio.to_thread(controls_settings.import_existing, self.controls_conf())
            conf['enabled'] = True
            done = await asyncio.to_thread(controls_settings.stop_replaced_apps)
            store(conf)
            LOG.info('Controls took over (imported: %s; %s)', ', '.join(found) or 'nothing', '; '.join(done) or 'no apps stopped')
            self.controls.retry_at = 0
            return await self.controls_status({'imported': found, 'done': done})
        if action == 'set_controls':
            conf = controls_settings.apply_changes(self.controls_conf(), arg.get('changes'))
            store(conf)
            await self.controls.send_config()
            return await self.controls_status()
        if action == 'controls_block_game':
            blocked, key = arg.get('blocked'), self.controls.scene['key']
            if not isinstance(blocked, bool) or not key:
                raise ValueError('No game is running')
            conf = self.controls_conf()
            games = [g for g in conf['knocks']['blocked_apps'] if g != key] + ([key] if blocked else [])
            store(controls_settings.apply_changes(conf, [[['knocks', 'blocked_apps'], games]]))
            return await self.controls_status()
        if not self.controls_conf()['enabled']:
            raise ValueError('Controls is turned off')
        if action == 'controls_run':
            name = arg.get('action')
            known = {item['id'] for item in controls_settings.catalog(self.controls_conf())}
            if name not in known or name in controls_settings.HOLD_ONLY:
                raise ValueError('Choose an action to try')
            try:
                detail = await self.controls.run(name)
                self.controls.note(f'Tried: {controls_settings.ACTIONS.get(name, (name,))[0]}', True, detail or '')
            except (RuntimeError, OSError, TimeoutError) as exc:
                raise ValueError(str(exc)) from exc
            return await self.controls_status({'result': detail or 'done'})
        if action == 'controls_calibrate':
            await self.controls.calibrate(arg.get('kind'))
        elif action == 'controls_trial':
            await self.controls.check_calibration()
        elif action == 'controls_calibration_cancel':
            await self.controls.cancel_calibration()
        elif action == 'controls_calibration_undo':
            await self.controls.undo_calibration()
        elif action == 'controls_calibration_reset':
            kind = arg.get('kind')
            if kind not in controls_settings.KINDS:
                raise ValueError('Choose together, surface or headset')
            store(controls_settings.apply_changes(self.controls_conf(), [[['knocks', 'calibration', kind], None]]))
            await self.controls.send_config()
        elif action == 'controls_record':
            logs = self.store.state['modules'].get('customization', {}).get('logs_folder', '~/Documents/FrameWork/Logs')
            await self.controls.record(transfer_folder(logs, create=True))
        else:
            raise ValueError('Invalid Controls request')
        return await self.controls_status()

    async def strip_status(self, fresh=False):
        """The Control Strip's few live readings, cheap enough to poll while the panel is open:
        only what the enabled modules would show anyway."""
        if not fresh and self._strip and time.monotonic() - self._strip[0] < STRIP_CACHE:
            return self._strip[1]
        battery = await asyncio.to_thread(frame_battery, Path('/sys'))
        out = {'battery': {key: battery[key] for key in ('percent', 'state', 'charging', 'plugged')}}
        if self.module_enabled('devices'):
            try:
                bt = await self.devices.state(tracked=False)
            except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError):
                bt = {'available': False}
            out['bluetooth'] = {'available': bt.get('available') is True, 'enabled': bt.get('enabled') is True,
                                'connected': sum(1 for d in bt.get('paired', []) if d['connected'])}
        try:
            out['radios'] = await self.radios.state()
        except (OSError, ConnectionError, RuntimeError, TimeoutError):
            out['radios'] = {}
        out['tray'] = {name: dict(self.tray[name]) for name in TRAY_NAMES if name in self.tray}
        out['clock'] = {'hour24': self.clock_hour24, 'zone': frame_time_zone()}
        # Connected stream links, so the strip can tell single-link from Multi-Link streaming.
        out['stream_links'] = sum(1 for link in self.health.links.values() if link['connected']) \
            if self.health.streaming else 0
        # The streaming card: each link's latest reading (sampled in the background) and the host.
        recent = self._stream_last if self._stream_last and \
            time.time() - self._stream_last['observed_at'] <= 30 and self.health.streaming else None
        label = out['tray'].get('streaming', {}).get('label', '')
        out['stream'] = {'links': [dict(link) for link in recent['links']] if recent else [],
                         'host': label[len('Streaming from '):] if label.startswith('Streaming from ') else '',
                         'active': self.health.streaming is True, 'hosts': []}
        def wifi_signal():
            interface, _gateway = wifi_route(Path('/proc'))
            link = wifi_link(interface, subprocess.run)
            return link['signal_dbm'] if link['connected'] else None
        items = self.strip_items()
        if items['streaming'] and not out['stream']['active']:
            # Paired PCs to start streaming from, read from Steam at most every few seconds.
            if not self._hosts or time.monotonic() - self._hosts[0] > 5:
                try:
                    self._hosts = (time.monotonic(), await asyncio.wait_for(read_hosts(), 2.5))
                except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError):
                    self._hosts = (time.monotonic(), [])
            out['stream']['hosts'] = [dict(host) for host in self._hosts[1]]
        if items['wifi'] and out['radios'].get('wifi'):
            out['wifi_signal'] = await asyncio.to_thread(wifi_signal)
        if items['audio']:
            current_audio = await self.steam_audio.status()
            if current_audio is not None:
                out['audio'] = {**current_audio['main'], 'backend': 'steam_vr'}
                out['microphone'] = current_audio['microphone']
                if current_audio['mirror']['available']:
                    out['audio_mirror'] = current_audio['mirror']
            else:
                out['audio'] = await asyncio.to_thread(audio.status)
                out['microphone'] = await asyncio.to_thread(audio.status, target=audio.SOURCE)
        if items['notifications']:
            # Steam's notifications, read from Steam at most every few seconds.
            if not self._notes or time.monotonic() - self._notes[0] > 4:
                try:
                    self._notes = (time.monotonic(), await asyncio.wait_for(notifications.read(), 3))
                except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError):
                    self._notes = (time.monotonic(), notifications.parse(None))
            out['notifications'] = self._notes[1]
        out['items'] = items
        if self.module_enabled('tweaks'):
            out['pc_stuck'] = self.pc_stuck
        self._strip = (time.monotonic(), out)
        return out

    def devices_enabled(self):
        return self.store.state['modules'].get('devices', {}).get('enabled', True)

    def load_pc_vr_saved(self):
        try:
            saved = json.loads(self.pc_vr_path.read_text('utf-8'))
        except (OSError, ValueError):
            return None
        if (not isinstance(saved, dict) or not isinstance(saved.get('values'), dict) or
                not isinstance(saved.get('saved_at'), int)):
            return None
        values = {k: v for k, v in saved['values'].items()
                  if k in vrsettings.PC_SETTING_NAMES and isinstance(v, (bool, int, float))}
        return {'values': values, 'saved_at': saved['saved_at']}

    def remember_pc_vr(self, values):
        """Keep the PC's last-read streaming settings so Tweaks can show them when it is offline."""
        values = {k: v for k, v in values.items()
                  if k in vrsettings.PC_SETTING_NAMES and isinstance(v, (bool, int, float))}
        if not values or values == (self.pc_vr_saved or {}).get('values'):
            return
        self.pc_vr_saved = {'values': values, 'saved_at': int(time.time())}
        try:
            temp = self.pc_vr_path.with_suffix('.tmp')
            temp.write_text(json.dumps(self.pc_vr_saved), 'utf-8')
            temp.replace(self.pc_vr_path)
        except OSError as exc:
            LOG.debug('Could not save PC streaming settings: %s', exc)

    def load_frame_vr_saved(self):
        try:
            saved = json.loads(self.frame_vr_path.read_text('utf-8'))
        except (OSError, ValueError):
            return None
        if (not isinstance(saved, dict) or not isinstance(saved.get('values'), dict) or
                not isinstance(saved.get('saved_at'), int)):
            return None
        values = {k: v for k, v in saved['values'].items()
                  if k in vrsettings.FRAME_SETTINGS and isinstance(v, (bool, int, float))}
        return {'values': values, 'saved_at': saved['saved_at']}

    def remember_frame_vr(self, values):
        values = {k: v for k, v in values.items()
                  if k in vrsettings.FRAME_SETTINGS and isinstance(v, (bool, int, float))}
        if not values or values == (self.frame_vr_saved or {}).get('values'):
            return
        self.frame_vr_saved = {'values': values, 'saved_at': int(time.time())}
        try:
            temp = self.frame_vr_path.with_suffix('.tmp')
            temp.write_text(json.dumps(self.frame_vr_saved), 'utf-8')
            temp.replace(self.frame_vr_path)
        except OSError as exc:
            LOG.debug('Could not save Frame SteamVR settings: %s', exc)

    async def streaming_active(self):
        """Whether a PC stream is running now, from Steam's own stream indicator."""
        links = await self.sample_stream_indicator()
        return {'active': any(link.get('connected') is True for link in links),
                'links': sum(1 for link in links if link.get('connected') is True)}

    async def frame_vr_settings(self):
        """The Frame's eye-tracking and foveation settings for the Tweaks page."""
        try:
            values = await asyncio.to_thread(self.frame_vr.read)
            self.remember_frame_vr(values)
            return {'values': values}
        except RuntimeError as exc:
            return {'values': None, 'reason': str(exc)}

    def tweaks_enabled(self):
        return self.store.state['modules'].get('tweaks', {}).get('enabled', True)

    def incident_capture_on(self):
        return self.store.state['modules'].get('diagnostics', {}).get('incident_capture', False) is True

    async def pc_status(self):
        """The PC companion's view of Steam's desktop capture, for the Tweaks page."""
        if not self.pc.paired():
            result = {'paired': False}
        else:
            try:
                result = {'paired': True, 'status': await asyncio.to_thread(self.pc.call, 'GET', '/status')}
            except (ConnectionError, ValueError, LookupError) as exc:
                result = {'paired': True, 'error': str(exc)[:200]}
        if 'status' in result:
            self.pc_status_last = result['status']
            self.health.observe_pc(result['status'])
        stuck = result.get('status', {}).get('capture', {}).get('state') == 'stuck'
        if 'error' not in result and stuck != self.pc_stuck:
            self.pc_stuck = stuck
            await self.publish()
        return result

    async def watch_pc(self):
        while not self.stop.is_set():
            if self.tweaks_enabled() and self.pc.paired():
                await self.pc_status()
            try:
                await asyncio.wait_for(self.stop.wait(), timeout=5)
            except TimeoutError:
                pass

    def assigned_members(self):
        dock = self.store.state['modules']['dock_folders']
        return [*dock['root_members'], *(m for folder in dock['folders'] for m in folder['members'])]

    def custom_icons(self):
        """Saved icon ID -> data URL for every layout entry with a custom icon."""
        icons = {m['icon'] for m in self.assigned_members() if m.get('icon')}
        return {icon: url for icon in sorted(icons) if (url := self.icons.url(icon))}

    def assigned_keys(self):
        dock = self.store.state['modules']['dock_folders']
        return {m['key'] for m in dock['root_members']} | {
            m['key'] for folder in dock['folders'] for m in folder['members']}

    def update_aliases(self):
        aliases = {}
        present = {item['key'] for item in self.candidates}
        self.attributed = {w: p for w, p in self.attributed.items() if w in present}
        self.window_owners = {w: p for w, p in self.window_owners.items() if w in present}
        now = time.monotonic()
        self.launching = {p: v for p, v in self.launching.items() if now - v[0] < LAUNCH_SECONDS}
        for item in self.candidates:
            if item['key'].startswith('overlay:gamescope.'):
                program = (self.programs.match_window(item['label']) or self.window_owners.get(item['key'])
                           or self.attributed.get(item['key']))
                if not program and len(self.launching) == 1:
                    # A window that appeared after a single FrameWork launch is that program.
                    launched, (_, before) = next(iter(self.launching.items()))
                    if item['key'] not in before:
                        program = launched
                        self.attributed[item['key']] = program
                if program:
                    aliases[item['key']] = program
                    self.launching.pop(program, None)
        changed = aliases != self.aliases
        self.aliases = aliases
        return changed

    def migrate_windows(self):
        """Converts saved gamescope window tiles (whose IDs change per launch) to programs."""
        if not self.programs.items:
            return False
        assigned = self.assigned_keys()
        plan = {}
        for location in [self.store.state['modules']['dock_folders']['root_members'],
                         *(f['members'] for f in self.store.state['modules']['dock_folders']['folders'])]:
            for member in location:
                if not member['key'].startswith('overlay:gamescope.'):
                    continue
                target = self.aliases.get(member['key']) or self.programs.match_window(member['label'])
                if target and target not in assigned and target not in plan.values():
                    plan[member['key']] = target
        if not plan:
            return False
        def convert(conf):
            dock = conf['modules']['dock_folders']
            for group in [dock['root_members'], *(f['members'] for f in dock['folders'])]:
                for member in group:
                    if member['key'] in plan:
                        member['key'] = plan[member['key']]
        self.store.mutate(convert)
        LOG.info('Converted %d window tile(s) to launch-menu programs', len(plan))
        return True

    async def refresh_programs(self, force=False):
        if await self.programs.refresh(force):
            self.update_aliases()
            self.migrate_windows()
            await self.publish()
        await self.resolve_window_owners()

    async def resolve_window_owners(self, force=False):
        """Finds the program behind gamescope windows whose titles don't name it."""
        now = time.monotonic()
        pending = [item for item in self.candidates if item['key'].startswith('overlay:gamescope.')
                   and item['key'] not in self.window_owners
                   and (force or now - self.owner_misses.get(item['key'], -60) > 10)]
        if not pending or not self.programs.items:
            return False
        found = await asyncio.to_thread(window_owners.owners,
            [{'key': i['key'].removeprefix('overlay:'), 'label': i['label']} for i in pending], self.programs.items)
        for item in pending:
            owner = found.get(item['key'].removeprefix('overlay:'))
            if owner:
                self.window_owners[item['key']] = owner
                self.owner_misses.pop(item['key'], None)
            else:
                self.owner_misses[item['key']] = now
        if found and self.update_aliases():
            self.migrate_windows()
            await self.publish()
        return bool(found)

    async def watch_programs(self):
        while not self.stop.is_set():
            if 'bar' in self.sessions:
                await self.refresh_programs()
            try:
                await asyncio.wait_for(self.stop.wait(), timeout=15)
            except TimeoutError:
                pass

    async def rpc(self, which, req):
        if not isinstance(req, dict) or len(json.dumps(req)) > 65536:
            raise ValueError('Request too large or invalid')
        action = req.get('action')
        arg = req.get('arg') or {}
        if not isinstance(action, str) or not isinstance(arg, dict):
            raise ValueError('Invalid request')
        if action == 'get_state':
            if which == 'main':
                asyncio.create_task(self.refresh_programs())
            return self.state()
        if action in ('screens_service_status', 'screens_service_enabled') and which == 'main':
            if action == 'screens_service_enabled':
                if set(arg) != {'enabled'} or type(arg['enabled']) is not bool:
                    raise ValueError('Invalid monitor service toggle')
                return await asyncio.to_thread(self.pc.call, 'POST', '/screens/service', arg)
            return await asyncio.to_thread(self.pc.call, 'GET', '/screens/service')
        if action=='desktop_keyboard' and which=='main':
            if not isinstance(arg,dict) or set(arg)!={'on'} or type(arg['on']) is not bool:raise ValueError('Invalid keyboard request')
            if arg['on']:
                live=await asyncio.to_thread(self.pc.call,'GET','/screens')
                if not live.get('input',{}).get('desktop_keyboard'):raise ValueError('Restart SteamVR and approve desktop keyboard access in the sharing dialog')
            await self.overlay.send({'type':'desktop_keyboard','on':arg['on']})
            return None
        if action=='desktop_key' and which=='main':
            return await asyncio.to_thread(self.pc.call,'POST','/screens/keyboard',arg)
        if action == 'desktop_status' and which == 'main':
            # One small read-only reply for the PC header and theme sync. Avoid the
            # broader state refresh and Control Strip's radio/device probes.
            battery = frame_battery(Path('/sys'))
            return {'version': VERSION, 'config': self.store.snapshot(), 'state_serial': self.state_serial,
                    'battery': {key: battery[key] for key in ('percent', 'state', 'charging', 'plugged')}}
        if action == 'screens_docking' and which == 'main':
            # Keep PC-world geometry out of the Frame's native target-key list:
            # its standing universe and OpenVR handles belong to another runtime.
            reply = await asyncio.to_thread(self.pc.call, 'GET', '/screens/docking')
            if not isinstance(reply, dict) or type(reply.get('available')) is not bool:
                raise ValueError('Invalid PC monitor docking response')
            snapshot = validate_screen_docking(reply['snapshot']) if reply.get('snapshot') is not None else None
            if reply['available'] and (snapshot is None or not snapshot['targets']):
                raise ValueError('Available PC monitors require valid geometry')
            return {'available': reply['available'], 'snapshot': snapshot, 'frame_attachment_ready': False,
                    'reason': 'Choose a target in Monitors to establish a PC-to-Frame mapping.'}
        if action in ('screens_status','screens_action') and which=='main':
            if not self.store.state['modules'].get('screens',{'enabled':True})['enabled']:
                raise ValueError('Monitors is turned off')
            if action=='screens_status':
                reply=await asyncio.to_thread(self.pc.call,'GET','/screens/controls')
                grip=getattr(self,'monitor_grip',None)
                return {**reply,'dock':validate_dock(self.store.state['modules'].get('screens',{}).get('dock',{})),
                        'dock_status':self.monitor_dock_status,
                        'headset_input':grip.status(self.overlay.monitor_tracking or {}) if grip else None}
            if (not isinstance(arg,dict) or set(arg)-{'action','screen','value','settings'} or
                    arg.get('action') not in ('show','hide','lock','scale','set','select','virtual_add','link','unlink','pause','resume','resolution','vertical_curve','remove','primary','budget')):
                raise ValueError('Invalid monitor control')
            return await asyncio.to_thread(self.pc.call,'POST','/screens/control',arg)
        if action == 'screens_snap' and which == 'main':
            dock=validate_dock(self.store.state['modules'].get('screens',{}).get('dock',{}))
            if arg.get('component') == 'panel':
                if dock['bar_screen'] is None and dock['screen'] and dock['bar'] in ('left','center','right','across'):
                    dock['bar_screen']=dock['screen']
                elif dock['screen'] is None and dock['bar_screen'] is None and not dock['bar'].startswith('steam-'):
                    dock['bar']='free'
                dock.update(screen=arg.get('screen'),side=arg.get('side',dock['side']))
            elif arg.get('component') == 'bar':
                dock.update(bar_screen=arg.get('screen'),bar=arg.get('bar','free'))
            else:raise ValueError('Invalid monitor attachment component')
            return await self.rpc('main',{'action':'screens_dock','arg':dock})
        if action == 'screens_dock' and which == 'main':
            if not self.store.state['modules'].get('screens',{'enabled':True})['enabled']:
                raise ValueError('Monitors is turned off')
            dock=validate_dock(arg)
            self.store.mutate(lambda conf:conf['modules'].setdefault('screens',{'enabled':True}).update(dock=dock))
            # A drag changes selection without invalidating the session's measured alignment.
            self.monitor_dock_status={'ready':False,'reason':'Aligning monitors…' if dock['screen'] else ''}
            # The watcher sends fresh, calibrated targets without blanking an existing attachment.
            if dock['screen']:await self.overlay.scene(opened=True)
            await self.publish()
            return {'dock':dock,'dock_status':self.monitor_dock_status}
        if action == 'panel_action' and which == 'main':
            # The PC companion's equivalents of the headset panel's own Settings: text size,
            # Command Bar detach/return and width, and Reset Panel. Validated here and again by
            # the helper; applied to the saved placement when the helper is not running.
            if not self.overlay.native_available():
                raise ValueError('The Frame panel settings are unavailable without the native panel')
            await self.overlay.panel_action(arg)
            await self.publish()
            return self.state()
        if action == 'set_panel_attachment' and which == 'main':
            attached = arg.get('attached')
            if not isinstance(attached, bool):
                raise ValueError('Choose whether to dock the Frame panel')
            if not self.overlay.native_available():
                raise ValueError('Native panel docking is unavailable on the Frame')
            placement = self.overlay.load_placement() or {
                'width': 0.48, 'height': 0.576, 'zoom': 0.81,
                'right': 0.0, 'up': -0.10, 'ahead': 0.85, 'ratio': 0.55}
            placement['attached'] = attached
            if not self.overlay.save_placement(placement):
                raise ValueError('Could not save Frame panel placement')
            await self.overlay.send({'type': 'attach', 'attached': attached})
            return self.state()
        if action == 'dashboard_status' and which == 'main':
            requested = arg.get('widgets', [])
            allowed = {'cooling', 'diagnostics', 'devices', 'files', 'customization', 'controls'}
            if not isinstance(requested, list) or len(requested) > len(allowed) or any(
                    not isinstance(name, str) or name not in allowed for name in requested):
                raise ValueError('Invalid dashboard widgets')
            result = {}
            if 'cooling' in requested:
                result['cooling'] = await self.cooling_status()
            if 'diagnostics' in requested:
                sample, self._diagnostic_cpu = await asyncio.to_thread(diagnostic_collect, self._diagnostic_cpu)
                system = sample['system']
                result['diagnostics'] = {'battery': system['battery'], 'cpu_percent': system['cpu_percent'],
                                         'gpu_percent': system['gpu']['percent'], 'memory': system['memory'],
                                         'storage': system['storage'], 'system_storage': system['system_storage']}
                # Temperatures and fan output from the same readings Cooling shows (one read when both ask).
                try:
                    cooling = result.get('cooling') or await self.cooling_status()
                    temps = cooling['temperatures_c']
                    def hottest(prefix):
                        found = [value for name, value in temps.items() if name.startswith(prefix) and value is not None]
                        return max(found) if found else None
                    result['diagnostics'].update(
                        cpu_temp_c=hottest('cpu'), gpu_temp_c=hottest('gpu'),
                        fan_percent=round(cooling['pwm'] * 100 / cooling['pwm_max']) if cooling['pwm'] is not None else None)
                except (OSError, ValueError, KeyError, TimeoutError) as exc:
                    LOG.debug('Dashboard temperatures unavailable: %s', exc)
            if 'devices' in requested:
                result['devices'] = (await self.strip_status()).get('bluetooth', {'available': False})
            if 'controls' in requested:
                live = self.controls.public()
                conf = self.controls_conf()
                last = live['events'][0] if live['events'] else None
                result['controls'] = {
                    'running': live['running'], 'available': live['available'],
                    'aux': conf['aux']['enabled'], 'aux_conflict': live['aux']['conflict'],
                    'head_pointer': live['aux']['head_pointer'],
                    'knocks': conf['knocks']['enabled'], 'taps': conf['taps']['enabled'],
                    'calibrated': sorted(conf['knocks']['calibration']),
                    'last': {'text': last['text'], 'ok': last['ok'], 'at': last['at']} if last else None}
            if 'files' in requested:
                folder = self.store.state['modules']['customization'].get('transfer_folder')
                try:
                    listing = await asyncio.to_thread(list_transfer_files, folder)
                    result['files'] = {'files': len(listing['files']),
                                       'folders': len(listing['directories'])}
                except (OSError, ValueError):
                    result['files'] = {'unavailable': True}
            if 'customization' in requested:
                conf = self.store.state['modules']['customization']
                try:
                    movie_dir = transfer_folder(conf.get('movie_folder'), create=False)
                    movie_count = sum(1 for item in itertools.islice(movie_dir.iterdir(), 300)
                                      if item.is_file() and not item.is_symlink() and item.suffix.lower() == '.webm')
                except (OSError, ValueError):
                    movie_count = 0
                try:
                    splash_count = len(splash.image_list(conf.get('splash_folder', splash.DEFAULT_SPLASH_FOLDER)))
                except (OSError, ValueError):
                    splash_count = 0
                result['customization'] = {'boot_videos': movie_count, 'splash_images': splash_count}
            return result
        if action == 'list_transfer_files' and which == 'main':
            folder = self.store.state['modules']['customization'].get('transfer_folder')
            return list_transfer_files(folder, arg.get('relative', ''))
        if action in ('create_transfer_directory', 'delete_transfer_entries') and which == 'main':
            folder = self.store.state['modules']['customization'].get('transfer_folder')
            root = transfer_folder(folder, create=True)
            relative = arg.get('relative', '')
            if action == 'create_transfer_directory':
                create_directory(root, relative, arg.get('name'))
            else:
                delete_entries(root, relative, arg.get('names'))
            return list_transfer_files(folder, relative)
        if action == 'set_transfer_folder' and which == 'main':
            path = arg.get('path')
            await asyncio.to_thread(transfer_folder, path, True)
            async with self.lock:
                self.store.mutate(lambda c: c['modules']['customization'].update(transfer_folder=path))
            await self.publish()
            return self.state()
        if action == 'set_pc_transfer_folder' and which == 'main':
            path = arg.get('path')
            validate_pc_folder(path)  # the PC creates its own destination
            async with self.lock:
                self.store.mutate(lambda c: c['modules']['customization'].update(pc_transfer_folder=path))
            await self.publish()
            return self.state()
        if action == 'set_content_folders' and which == 'main':
            if not self.module_enabled('customization'):
                raise ValueError('Customization is disabled')
            requested = arg.get('frame_folders')
            if requested is None:
                root = arg.get('frame_root')
                transfer_folder(root)
                requested = content_folders(root)
            if not isinstance(requested, dict) or set(requested) != set(CONTENT_SUBFOLDERS):
                raise ValueError('Provide every Frame content folder')
            pc_transfer = validate_pc_folder(arg.get('pc_transfer_folder'))
            paths = {kind: requested[kind] for kind in CONTENT_SUBFOLDERS}
            logs = paths['logs'] if isinstance(paths['logs'], str) else ''
            if not logs.endswith('/Logs') or paths != content_folders(logs[:-len('/Logs')]):
                raise ValueError('Frame content folders must share one root')
            for folder in paths.values():
                transfer_folder(folder)  # validate every path before creating any directories
            for folder in paths.values():
                await asyncio.to_thread(transfer_folder, folder, True)
            await asyncio.to_thread(save_movie_folder, paths['boot_videos'])
            await asyncio.to_thread(splash.save_folder, paths['splash_images'])
            async with self.lock:
                self.store.mutate(lambda c: c['modules']['customization'].update(
                    transfer_folder=paths['transfer'], movie_folder=paths['boot_videos'],
                    splash_folder=paths['splash_images'], logs_folder=paths['logs'],
                    pc_transfer_folder=pc_transfer))
            await self.publish()
            return self.state()
        if action in ('backup_status', 'backup_export', 'backup_save', 'backup_restore') and which == 'main':
            directory = self.store.path.parent
            logs = self.store.state['modules'].get('customization', {}).get('logs_folder', '~/Documents/FrameWork/Logs')
            root = logs[:-len('/Logs')] if logs.endswith('/Logs') else '~/Documents/FrameWork'
            folder = transfer_folder(root + '/Backups')
            def status():
                files = backup.saved(folder)
                return {'folder': root + '/Backups', 'count': len(files),
                        'latest': files[0].name if files else ''}
            if action == 'backup_status':
                return await asyncio.to_thread(status)
            if action == 'backup_export':
                return await asyncio.to_thread(backup.collect, directory, VERSION)
            if action == 'backup_save':
                bundle = await asyncio.to_thread(backup.collect, directory, VERSION)
                await asyncio.to_thread(transfer_folder, root + '/Backups', True)
                await asyncio.to_thread(backup.save, folder, bundle)
                return await asyncio.to_thread(status)
            if arg.get('confirm') is not True:
                raise ValueError('Restoring a backup replaces current settings and needs confirmation')
            bundle = arg.get('bundle')
            if bundle is None:
                files = await asyncio.to_thread(backup.saved, folder)
                if not files:
                    raise ValueError('No backup has been saved on the Frame yet')
                bundle = await asyncio.to_thread(backup.load, files[0])
            files = backup.checked(bundle)
            # Validate what can be validated before anything is replaced.
            if 'layout.json' in files:
                validate_config(files['layout.json'])
            if 'native_panel.json' in files and not valid_placement(files['native_panel.json']):
                raise ValueError('The backup holds an invalid panel placement')
            # Keep what is being replaced, so a restore can itself be undone.
            await asyncio.to_thread(transfer_folder, root + '/Backups', True)
            await asyncio.to_thread(backup.save, folder, backup.collect(directory, VERSION))
            async with self.lock:
                if 'layout.json' in files:
                    self.store.write(files['layout.json'])
                for name, value in files.items():
                    if name == 'native_panel.json':
                        self.overlay.save_placement(value)
                        await self.overlay.send({'type': 'placement', 'placement': valid_placement(value)})
                    elif name != 'layout.json':
                        await asyncio.to_thread(backup.write_json, directory / name, value)
            self.update_system_theme()
            await self.publish()
            return {**self.state(), 'restored': sorted(files)}
        if action in ('appearance_status', 'set_appearance') and which == 'main':
            if not self.module_enabled('customization'):
                raise ValueError('Customization is disabled')
            try:
                if action == 'set_appearance':
                    changes = arg.get('changes')
                    if not isinstance(changes, dict) or not changes or len(changes) > len(vrsettings.APPEARANCE_SETTINGS):
                        raise ValueError('Choose a setting to change')
                    # Validate everything before SteamVR sees any of it.
                    checked = {name: self.appearance.validate(name, value) for name, value in changes.items()}
                    if 'passthrough_hue' in checked and 'passthrough_auto_tint' not in checked:
                        checked['passthrough_auto_tint'] = False  # or SteamVR replaces the hue at once
                    if {'passthrough_hue', 'passthrough_auto_tint'} & set(checked) and self.theme_tint() is not None:
                        # A tint of its own replaces the theme's.
                        async with self.lock:
                            self.store.mutate(lambda c: c['modules']['customization'].update(passthrough_theme=False))
                        await self.publish()
                    for name in sorted(checked, key=lambda item: item != 'passthrough_auto_tint'):
                        await asyncio.to_thread(self.appearance.write, name, checked[name])
                values = await asyncio.to_thread(self.appearance.read)
                # SteamVR may have been closed when the theme last changed: catch up now.
                return {'values': await self.sync_theme_tint(values)}
            except RuntimeError as exc:
                if action == 'set_appearance':
                    raise ValueError(str(exc)) from exc
                return {'values': None, 'reason': str(exc)}
        if action in ('customization_status', 'set_movie_folder', 'download_startup_movie',
                      'import_startup_movie', 'select_startup_movie',
                      'remove_startup_movie', 'set_theme', 'save_theme', 'delete_theme', 'reset_theme',
                      'set_system_theme', 'set_theme_tint', 'splash_status', 'set_splash_folder',
                      'set_splash_image', 'restore_splash_image') and which == 'main':
            if not self.module_enabled('customization'):
                raise ValueError('Customization is disabled')
            if action in ('splash_status', 'set_splash_folder', 'set_splash_image', 'restore_splash_image'):
                folder = self.store.state['modules']['customization'].get('splash_folder', splash.DEFAULT_SPLASH_FOLDER)
                if action == 'set_splash_folder':
                    folder = await asyncio.to_thread(splash.save_folder, arg.get('path'))
                    async with self.lock:
                        self.store.mutate(lambda c: c['modules']['customization'].update(splash_folder=folder))
                elif action == 'set_splash_image':
                    return await asyncio.to_thread(splash.set_image, arg.get('slot'), arg.get('path'), folder)
                elif action == 'restore_splash_image':
                    return await asyncio.to_thread(splash.restore_image, arg.get('slot'), folder)
                return await asyncio.to_thread(splash.status, folder)
            if action == 'set_theme':
                theme = arg.get('theme')
                conf = self.store.state['modules']['customization']
                if not isinstance(theme, str) or theme not in {item['id'] for item in theme_catalog(conf)}:
                    raise ValueError('Unknown theme')
                async with self.lock:
                    self.store.mutate(lambda c: c['modules']['customization'].update(theme=theme))
                self.update_system_theme()
                await self.sync_theme_tint()
                await self.publish()
                return self.state()
            if action == 'set_theme_tint':
                enabled = arg.get('enabled')
                if not isinstance(enabled, bool):
                    raise ValueError('Invalid Match Tint to Theme setting')
                async with self.lock:
                    self.store.mutate(lambda c: c['modules']['customization'].update(passthrough_theme=enabled))
                try:
                    await self.sync_theme_tint(strict=True)
                except ValueError:
                    async with self.lock:
                        self.store.mutate(lambda c: c['modules']['customization'].update(passthrough_theme=False))
                    await self.publish()
                    raise
                await self.publish()
                return self.state()
            if action == 'reset_theme':
                async with self.lock:
                    self.store.mutate(lambda c: reset_theme(c['modules']['customization'], arg.get('id')))
                self.update_system_theme()
                await self.sync_theme_tint()
                await self.publish()
                return self.state()
            if action == 'set_system_theme':
                enabled = arg.get('enabled')
                if not isinstance(enabled, bool):
                    raise ValueError('Invalid System-Wide setting')
                async with self.lock:
                    self.store.mutate(lambda c: c['modules']['customization'].update(system_wide=enabled))
                self.update_system_theme()
                await self.publish()
                return self.state()
            if action == 'save_theme':
                async with self.lock:
                    self.store.mutate(lambda c: save_theme(c['modules']['customization'],
                                            arg.get('name'), arg.get('colors'), arg.get('id')))
                self.update_system_theme()
                await self.sync_theme_tint()
                await self.publish()
                return self.state()
            if action == 'delete_theme':
                async with self.lock:
                    self.store.mutate(lambda c: delete_theme(c['modules']['customization'], arg.get('id')))
                self.update_system_theme()
                await self.sync_theme_tint()
                await self.publish()
                return self.state()
            if action == 'set_movie_folder':
                folder = save_movie_folder(arg.get('path'))
                async with self.lock:
                    self.store.mutate(lambda c: c['modules']['customization'].update(movie_folder=folder))
                return await self.customization_status()
            if action == 'download_startup_movie':
                movie_id = str(arg.get('id', ''))
                if not movie_id.startswith('owned:'):
                    raise ValueError('Choose an owned Steam video')
                item_id = movie_id[6:]
                async with self.lock:
                    async with SteamMovieSettings() as settings:
                        movie = next((item for item in await settings.owned() if item['item_id'] == item_id), None)
                        if not movie:
                            raise ValueError('You do not own that startup video')
                        if not movie['local']:
                            await settings.download(item_id)
                return await self.customization_status()
            if action == 'import_startup_movie':
                try:
                    imported_movie = await asyncio.to_thread(import_movie, arg.get('path'))
                except (OSError, subprocess.SubprocessError, json.JSONDecodeError) as exc:
                    raise ValueError('Could not read or validate that WebM video') from exc
            if action == 'select_startup_movie' and str(arg.get('id', '')).startswith('owned:'):
                item_id = arg['id'][6:]
                async with self.lock:
                    async with SteamMovieSettings() as settings:
                        movie = next((item for item in await settings.owned() if item['item_id'] == item_id), None)
                        if not movie:
                            raise ValueError('You do not own that startup movie')
                        if not movie['local']:
                            raise ValueError('Download this video before setting it for startup')
                        await settings.select(movie['local'], item_id)
            elif action == 'select_startup_movie':
                movie_id = arg.get('id')
                if movie_id == 'default':
                    url = ''
                else:
                    movie = next((item for item in movie_catalog()
                                  if item['source'] == 'Custom' and item['id'] == movie_id), None)
                    if not movie:
                        raise ValueError('Choose an installed custom movie')
                    url = movie['steam_url']
                async with self.lock:
                    async with SteamMovieSettings() as settings:
                        await settings.select(url)
            if action == 'remove_startup_movie' and str(arg.get('id', '')).startswith('owned:'):
                async with self.lock:
                    async with SteamMovieSettings() as settings:
                        await settings.remove_download(arg['id'][6:])
            elif action == 'remove_startup_movie':
                movie = next((item for item in movie_catalog()
                              if item['managed'] and item['id'] == arg.get('id')), None)
                if not movie:
                    raise ValueError('Only videos FrameWork imported can be removed here')
                async with self.lock:
                    # Never leave Steam pointing at a deleted file: fall back to Steam's default first.
                    async with SteamMovieSettings() as settings:
                        if (await settings.read())['path'] == movie['steam_url']:
                            await settings.select('')
                    remove_movie(movie['filename'])
            result = await self.customization_status()
            if action == 'import_startup_movie':
                result['imported_movie'] = imported_movie
            return result
        if action == 'tray' and which == 'bar':
            tray = {}
            for name in TRAY_NAMES:
                item = arg.get(name) if isinstance(arg, dict) else None
                if isinstance(item, dict):
                    label = item.get('label') if isinstance(item.get('label'), str) else ''
                    tray[name] = {'present': item.get('present') is True, 'active': item.get('active') is True,
                                  'label': label[:80], 'icon': clean_icon(item.get('icon'))}
            # Steam's clock format, so the Command Bar's clock reads the same.
            clock = arg.get('clock') if isinstance(arg, dict) else None
            hour24 = clock.get('hour24') if isinstance(clock, dict) and isinstance(clock.get('hour24'), bool) else None
            if tray != self.tray or hour24 != self.clock_hour24:
                self.tray, self.clock_hour24, self._strip = tray, hour24, None
            return {'ok': True}
        if action == 'strip_action' and which == 'main':
            if not self.module_enabled('control_strip'):
                raise ValueError('Control Strip is disabled')
            name = arg.get('name')
            try:
                if name in ('wifi', 'airplane'):
                    await self.radios.set(name, arg.get('enabled'))
                elif name == 'stop_streaming':
                    if arg.get('confirm') is not True:
                        raise ValueError('Confirm before stopping the stream')
                    async def open_popup():
                        await self.send_js('bar', 'window.FrameWorkBar&&FrameWorkBar.pressTray("streaming")')
                    if not await press_stop(open_popup):
                        raise ValueError("Steam's Stop Streaming button is not available right now")
                elif name == 'start_streaming':
                    if self.health.streaming is True:
                        raise ValueError('Already streaming')
                    await start_stream(arg.get('host'))
                    self._hosts = None
                elif name in ('volume', 'mic_volume', 'mirror_volume', 'mute', 'mic_mute', 'mirror_mute'):
                    channel = 'microphone' if name.startswith('mic_') else 'mirror' if name.startswith('mirror_') else 'main'
                    is_volume = name.endswith('volume')
                    if is_volume:
                        handled = await self.steam_audio.change(channel, volume=arg.get('value'))
                    else:
                        handled = await self.steam_audio.change(channel, muted=arg.get('enabled'))
                    if not handled:
                        if channel == 'mirror':
                            raise ValueError('Audio mirroring is unavailable on this Steam build')
                        target = audio.SOURCE if channel == 'microphone' else audio.SINK
                        if is_volume:
                            await asyncio.to_thread(audio.set_volume, arg.get('value'), **({'target': target} if channel == 'microphone' else {}))
                        else:
                            await asyncio.to_thread(audio.set_muted, arg.get('enabled'), **({'target': target} if channel == 'microphone' else {}))
                    if is_volume and arg.get('live') is True:
                        return {'volume': round(arg['value'])}
                elif name == 'notification':
                    # Open one (its page in Steam), mark one read, dismiss it, mark all read, or mark the list viewed.
                    await notifications.act(arg.get('do'), arg.get('id'))
                    self._notes = None
                elif name in TRAY_NAMES:
                    if not await self.send_js('bar', 'window.FrameWorkBar&&FrameWorkBar.pressTray(%s)' % json.dumps(name),
                                              require_truthy=True):
                        raise ValueError('That SteamVR button is not available right now')
                else:
                    raise ValueError('Invalid Control Strip action')
            except (OSError, ConnectionError, RuntimeError, TimeoutError) as exc:
                raise ValueError('Steam is not reachable') from exc
            return await self.strip_status(fresh=True)
        if action == 'set_strip_hide_tray' and which == 'main':
            hide = arg.get('enabled')
            if not isinstance(hide, bool):
                raise ValueError('Invalid Control Strip setting')
            def set_hide(conf):
                conf['modules'].setdefault('control_strip', {'enabled': True, 'collapsed': False})
                conf['modules']['control_strip']['hide_tray'] = hide
            self.store.mutate(set_hide)
            await self.publish()
            return self.state()
        if action in ('set_clock_size', 'set_battery_size') and which == 'main':
            # The Command Bar's clock and battery tabs: Small, Medium or Large.
            size, key = arg.get('size'), action[4:]
            if not isinstance(size, str) or size not in CLOCK_SIZES:
                raise ValueError('Invalid clock size' if key == 'clock_size' else 'Invalid battery size')
            self.store.mutate(lambda conf: conf['modules'].setdefault(
                'control_strip', {'enabled': True, 'collapsed': False}).__setitem__(key, size))
            await self.publish()
            return self.state()
        if action == 'set_strip_item' and which == 'main':
            item, shown = arg.get('item'), arg.get('enabled')
            if item not in STRIP_ITEMS or not isinstance(item, str) or not isinstance(shown, bool):
                raise ValueError('Invalid Command Bar item')
            def set_item(conf):
                strip = conf['modules'].setdefault('control_strip', {'enabled': True, 'collapsed': False})
                strip.setdefault('items', {})[item] = shown
            self.store.mutate(set_item)
            self._strip = None
            await self.publish()
            return self.state()
        if action == 'streaming_status' and which == 'main':
            # Read-only; the desktop's VR Link page uses it to lock settings outside a stream.
            return await self.streaming_active()
        if action == 'strip_status' and which == 'main':
            if not self.module_enabled('control_strip'):
                raise ValueError('Control Strip is disabled')
            return await self.strip_status(fresh=arg.get('fresh') is True)
        if action in ('devices_status', 'device_action', 'devices_scan', 'set_bluetooth') and which == 'main':
            if not self.devices_enabled():
                raise ValueError('Devices is disabled')
            try:
                if action == 'device_action':
                    await self.devices.act(arg.get('action'), arg.get('id'))
                elif action == 'devices_scan':
                    await self.devices.scan(arg.get('enabled'))
                elif action == 'set_bluetooth':
                    await self.devices.set_enabled(arg.get('enabled'))
                return await self.devices.state()
            except (OSError, ConnectionError, RuntimeError, TimeoutError) as exc:
                raise ValueError('Steam Bluetooth is not reachable') from exc
        if action in ('settings_status', 'tweaks_status', 'set_desktop_fix', 'set_vr_setting',
                      'repair_pc_desktop', 'stop_pc_game') and which == 'main':
            if action not in ('settings_status', 'set_vr_setting') and not self.tweaks_enabled():
                raise ValueError('Tweaks is disabled')
            if action == 'set_desktop_fix':
                enabled = arg.get('enabled')
                if not isinstance(enabled, bool):
                    raise ValueError('Invalid setting')
                await asyncio.to_thread(self.pc.call, 'POST', '/prevention', {'enabled': enabled})
            elif action == 'set_vr_setting':
                name, value = arg.get('name'), arg.get('value')
                if name in vrsettings.STREAMING_SETTINGS and not (await self.streaming_active())['active']:
                    raise ValueError('Start streaming from your PC to change this setting')
                if name in vrsettings.FRAME_SETTINGS:
                    try:
                        await asyncio.to_thread(self.frame_vr.write, name, value)
                    except RuntimeError as exc:
                        raise ValueError(str(exc)) from exc
                elif name in vrsettings.PC_SETTING_NAMES:
                    await asyncio.to_thread(self.pc.call, 'POST', '/vr-setting', {'name': name, 'value': value})
                else:
                    raise ValueError('Unknown setting')
            elif action == 'repair_pc_desktop':
                if arg.get('confirm') is not True:
                    raise ValueError('Restarting Steam on the PC needs confirmation')
                await asyncio.to_thread(self.pc.call, 'POST', '/repair', {'confirm': True})
            elif action == 'stop_pc_game':
                if arg.get('confirm') is not True:
                    raise ValueError('Stopping a PC game needs confirmation')
                await asyncio.to_thread(self.pc.call, 'POST', '/stop-game', {
                    'app_id': arg.get('app_id'), 'scope': arg.get('scope'), 'confirm': True})
            status = dict(await self.pc_status())
            status['frame_vr'] = await self.frame_vr_settings()
            if status['frame_vr']['values'] is None:
                status['frame_vr_saved'] = self.frame_vr_saved
            status['streaming'] = await self.streaming_active()
            values = ((status.get('status') or {}).get('vr') or {}).get('values')
            if isinstance(values, dict):
                self.remember_pc_vr(values)
            else:
                status['pc_vr_saved'] = self.pc_vr_saved
            return status
        if action == 'search_icons' and which == 'main':
            return {'results': await asyncio.to_thread(self.icons.search, arg.get('source'), arg.get('query', ''))}
        if action == 'cooling_status' and which == 'main':
            return await self.cooling_status()
        if action == 'conflicts_status' and which == 'main':
            return await self.conflicts_status(fresh=True)
        if action == 'diagnostics_status' and which == 'main':
            if not self.store.state['modules'].get('diagnostics', {}).get('enabled', True):
                raise ValueError('Diagnostics is disabled')
            snapshot, self._diagnostic_cpu = diagnostic_collect(self._diagnostic_cpu)
            wifi = (snapshot.get('connection') or {}).get('wifi')
            if isinstance(wifi, dict):
                self.health.observe_wifi(wifi)
                wifi.pop('access_point', None)
            links = await self.sample_stream_indicator()
            now = int(time.time())
            recent = self._stream_last if self._stream_last and \
                now - self._stream_last['observed_at'] <= 30 else None
            snapshot['connection']['stream_telemetry'] = {
                'state': 'live' if links else 'last_seen' if recent else 'unavailable',
                'links': links if links else recent['links'] if recent else [],
                'observed_at': recent['observed_at'] if recent else None,
                'source': STREAM_SOURCE}
            try:
                cooling = await self.cooling_status()
                snapshot['system']['fan'] = {
                    'rpm': cooling['rpm_estimate'], 'output_percent':
                    round(cooling['pwm'] * 100 / cooling['pwm_max']) if cooling['pwm'] is not None else None,
                    'alarm': cooling['fan_alarm'], 'source': 'Frame fan hwmon'}
                snapshot['system']['temperature_c'] = cooling['hottest']['celsius'] if cooling['hottest'] else None
                snapshot['system']['temperature_source'] = cooling['hottest']['sensor'] if cooling['hottest'] else 'Frame thermal sensors'
            except (OSError, ValueError, KeyError, TimeoutError) as exc:
                LOG.debug('Diagnostics fan reading unavailable: %s', exc)
                snapshot['system']['fan'] = {'rpm': None, 'output_percent': None,
                                             'alarm': None, 'source': 'Frame fan hwmon'}
                snapshot['system']['temperature_c'] = None
                snapshot['system']['temperature_source'] = 'Frame thermal sensors'
            snapshot['connection']['framework'] = {
                'dashboard': 'main' in self.sessions,
                'taskbar': 'bar' in self.sessions,
                'panel': self.overlay.process is not None and self.overlay.process.returncode is None}
            snapshot['conflicts'] = await self.conflicts_status()
            snapshot['health'] = self.health.public(limit=30)
            snapshot['incidents'] = await asyncio.to_thread(self.incidents.public)
            return snapshot
        if action in ('incidents_status', 'set_incident_capture', 'incident_get', 'incident_delete',
                      'incident_export') and which == 'main':
            if not self.store.state['modules'].get('diagnostics', {}).get('enabled', True):
                raise ValueError('Diagnostics is disabled')
            if action == 'set_incident_capture':
                enabled = arg.get('enabled')
                if not isinstance(enabled, bool):
                    raise ValueError('enabled must be true or false')
                self.store.mutate(lambda conf: conf['modules'].setdefault('diagnostics', {'enabled': True})
                                  .update(incident_capture=enabled))
                self.incidents.set_enabled(enabled)
                LOG.info('Incident capture %s', 'on' if enabled else 'off')
            elif action == 'incident_get':
                return await asyncio.to_thread(self.incidents.get, arg.get('id'))
            elif action == 'incident_delete':
                if arg.get('all') is True:
                    if arg.get('confirm') is not True:
                        raise ValueError('Deleting every incident needs confirmation')
                    await asyncio.to_thread(self.incidents.delete)
                else:
                    await asyncio.to_thread(self.incidents.delete, arg.get('id'))
            elif action == 'incident_export':
                logs = self.store.state['modules'].get('customization', {}).get('logs_folder',
                                                                                 '~/Documents/FrameWork/Logs')
                incident_id = arg.get('id')
                path = await asyncio.to_thread(self.incidents.export, transfer_folder(logs, create=True),
                                               incident_id if incident_id else None)
                return {**self.incidents.public(), 'exported': logs.rstrip('/') + '/' + path.name}
            return await asyncio.to_thread(self.incidents.public)
        if action.startswith('controls_') or action == 'set_controls':
            if which != 'main':
                raise ValueError('Invalid request')
            return await self.controls_rpc(action, arg)
        if action == 'connection_clear' and which == 'main':
            if not self.store.state['modules'].get('diagnostics', {}).get('enabled', True):
                raise ValueError('Diagnostics is disabled')
            self.health.clear()
            self.health.save()
            return self.health.public(limit=30)
        if action == 'toggle_menu' and which == 'bar':
            started = time.monotonic()
            if not self.overlay.open:
                await self.refresh_active_frame()
            native_open = await self.overlay.toggle(dashboard=True)
            LOG.info('Panel toggle answered in %.0f ms (open=%s)', (time.monotonic() - started) * 1000, native_open)
            if native_open is not None:
                # Never leave the dashboard fallback panel open beside the native one.
                await self.send_js('main', 'window.FrameWorkUI&&FrameWorkUI.close&&FrameWorkUI.close()')
                return {'ok': True, 'open': native_open}
            session = self.sessions.get('main')
            if not session:
                return {'ok': False, 'open': False}
            try:
                opened = await session.evaluate('window.FrameWorkUI ? FrameWorkUI.toggleMenu() : null')
            except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError) as err:
                LOG.warning('main toggle failed: %s', err)
                return {'ok': False, 'open': False}
            return {'ok': isinstance(opened, bool), 'open': opened if isinstance(opened, bool) else False}
        if action == 'panel_scene' and which == 'main':
            # tools/perf_suite.py drives the panel through its scenes over the user-only control
            # socket: a known page, open or closed. Nothing is saved.
            opened, page = arg.get('open'), arg.get('page')
            if opened is not None and not isinstance(opened, bool):
                raise ValueError('Invalid panel scene')
            if page is not None and page not in PANEL_PAGES:
                raise ValueError('Unknown panel page')
            if opened and not self.overlay.open:
                await self.refresh_active_frame()
            return await self.overlay.scene(opened, page)
        if action == 'menu_state' and which == 'main':
            opened = arg.get('open')
            if not isinstance(opened, bool):
                raise ValueError('Invalid menu state')
            await self.send_js('bar', 'window.FrameWorkBar&&FrameWorkBar.setMenuOpen(' + json.dumps(opened) + ')')
            return {'ok': True}
        if action == 'exit_framework' and which == 'main':
            # Let the native bridge receive its acknowledgement before shutdown
            # removes the panel and taskbar injection.
            asyncio.get_running_loop().call_later(0.15, self.stop.set)
            return {'ok': True}
        if action == 'report' and which == 'bar':
            found = arg.get('candidates', [])
            if not isinstance(found, list) or len(found) > 96:
                raise ValueError('Invalid candidate report')
            candidates = []
            seen = set()
            for item in found:
                if (not isinstance(item, dict) or not isinstance(item.get('key'), str)
                    or not isinstance(item.get('label'), str)
                    or not (1 <= len(item['key']) <= 512)
                    or not (1 <= len(item['label']) <= 100)
                    or item['key'].startswith(PROGRAM)):
                    continue
                if item['key'] not in seen:
                    icon = item.get('icon', '')
                    if not isinstance(icon, str) or len(icon) > 400 or (icon and
                        (not icon.startswith('/') or icon.startswith('//') or
                         any(ord(c) < 32 or ord(c) == 127 for c in icon))):
                        icon = ''
                    candidates.append({'key': item['key'], 'label': item['label'], 'icon': icon})
                    seen.add(item['key'])
            if candidates != self.candidates:
                previous = {item['key']: item['label'] for item in self.candidates}
                self.candidates = candidates
                stable = {item['key'] for item in candidates
                          if previous.get(item['key']) == item['label']}
                self.activation_attempts.intersection_update(stable)
                self.verified_keys.intersection_update(stable)
                self.update_aliases()
                asyncio.create_task(self.resolve_window_owners())
                if self.migrate_windows():
                    self.verified_keys.intersection_update(self.assigned_keys())
                await self.send_js('main', 'window.FrameWorkUI&&FrameWorkUI.receiveState(' +
                                   json.dumps(self.state(), ensure_ascii=False) + ')')
                await self.send_js('bar', self.bar_state_js())
                await self.overlay.send_state(self.state())
            self.reports += 1
            return {'ok': True}
        if action == 'activate_member' and which == 'main':
            folder_id, key = arg.get('folder_id'), arg.get('key')
            if not any(m['key'] == key for m in self._members(folder_id)):
                raise ValueError('Item is not assigned to that location')
            if key.startswith(PROGRAM):
                # Running: bring its window forward like its bar icon. Closed: launch it the
                # way Steam's + menu does.
                windows = self.windows_for(key)
                if not windows and await self.resolve_window_owners(force=True):
                    windows = self.windows_for(key)  # open, under a title that doesn't name it
                if windows:
                    # Already open: bring its newest window forward; never start another copy.
                    window = windows[-1]
                    try:
                        await self.programs.frame_action(window.removeprefix('overlay:'))
                    except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError) as exc:
                        LOG.debug('Frame focus failed, clicking the bar item: %s', exc)
                        if not await self.send_js('bar', 'Boolean(window.FrameWorkBar&&FrameWorkBar.activate(' +
                                                  json.dumps(window) + '))', True):
                            raise ValueError('The open window could not be brought forward')
                    return self.state()
                if key in self.launching and time.monotonic() - self.launching[key][0] < LAUNCH_SECONDS:
                    return self.state()  # Still starting: a second tap must not open a second copy.
                if not self.programs.get(key):
                    await self.programs.refresh(force=True)
                await self.programs.launch(key)
                self.launching[key] = (time.monotonic(), frozenset(c['key'] for c in self.candidates))
                return self.state()
            if not any(c['key'] == key for c in self.candidates):
                raise ValueError('The dashboard item is no longer present')
            ok = await self.send_js('bar', 'Boolean(window.FrameWorkBar&&FrameWorkBar.activate(' + json.dumps(key) + '))', True)
            if not ok:
                raise ValueError('The native dashboard click could not be invoked')
            self.activation_attempts.add(key)
            self.verified_keys.add(key)
            await self.publish()
            return self.state()
        if action == 'close_member' and which == 'main':
            folder_id, key = arg.get('folder_id'), arg.get('key')
            if not any(m['key'] == key for m in self._members(folder_id)):
                raise ValueError('Item is not assigned to that location')
            windows = self.windows_for(key)
            if not windows:
                raise ValueError('That app is not open')
            for window in windows:  # Steam's own Close for each of the app's windows.
                await self.programs.frame_action(window.removeprefix('overlay:'), close=True)
            self.launching.pop(key, None)
            return self.state()
        if action == 'arm_capture' and which == 'main':
            folder_id = arg.get('folder_id')
            self._members(folder_id)
            ok = await self.send_js('bar', 'Boolean(window.FrameWorkBar&&FrameWorkBar.arm(' + json.dumps(folder_id) + '))', True)
            return {'ok': ok}
        if action == 'ignore_app' and which == 'main':
            key = arg.get('key')
            candidate = next((c for c in [*self.candidates, *self.programs.public()]
                              if c['key'] == key), None)
            if candidate is None:
                raise ValueError('App is not available')
            def ignore(conf):
                ignored = conf['modules']['dock_folders'].setdefault('ignored_apps', [])
                if not any(item['key'] == key for item in ignored):
                    ignored.append({'key': key, 'label': candidate['label']})
            self.store.mutate(ignore)
            await self.publish()
            return self.state()
        if action == 'restore_app' and which == 'main':
            key = arg.get('key')
            if not isinstance(key, str) or not any(item['key'] == key for item in
                    self.store.state['modules']['dock_folders'].get('ignored_apps', [])):
                raise ValueError('App is not ignored')
            self.store.mutate(lambda conf: conf['modules']['dock_folders'].update(
                ignored_apps=[item for item in conf['modules']['dock_folders'].get('ignored_apps', [])
                              if item['key'] != key]))
            await self.publish()
            return self.state()
        if action in ('capture', 'add_member'):
            if action == 'capture' and which != 'bar':
                raise PermissionError('Capture must come from bar')
            if action == 'add_member' and which != 'main':
                raise PermissionError('Add must come from UI')
            folder_id = arg.get('folder_id')
            key = arg.get('key')
            name = arg.get('name') if action == 'add_member' else None
            if name is not None and (not isinstance(name, str) or not (1 <= len(name.strip()) <= 100)):
                raise ValueError('Name must be 1–100 characters')
            self._members(folder_id)
            if isinstance(key, str) and key in self.aliases:
                key = self.aliases[key]  # Save the program, not this launch's window number.
            candidate = next((c for c in [*self.candidates, *self.programs.public()] if c['key'] == key), None)
            dock = self.store.state['modules']['dock_folders']
            assigned = any(m['key'] == key for m in dock['root_members']) or any(
                m['key'] == key for folder in dock['folders'] for m in folder['members'])
            if not candidate and not (action == 'add_member' and assigned):
                raise ValueError('Item is not in current dashboard discovery')
            icon_path = arg.get('icon_path') if action == 'add_member' else None
            if icon_path is not None and not isinstance(icon_path, str):
                raise ValueError('Invalid icon')
            icon = await asyncio.to_thread(self.icons.save, icon_path) if icon_path else None
            if action == 'add_member' and any(item['key'] == key for item in dock.get('ignored_apps', [])):
                raise ValueError('Restore this app in Settings before adding it')
            async with self.lock:
                def mutate(conf):
                    dock = conf['modules']['dock_folders']
                    folders = dock['folders']
                    prior = next((m for m in dock['root_members'] if m['key'] == key), None)
                    if prior is None:
                        prior = next((m for f in folders for m in f['members'] if m['key'] == key), None)
                    dock['root_members'] = [m for m in dock['root_members'] if m['key'] != key]
                    for f in folders:
                        f['members'] = [x for x in f['members'] if x['key'] != key]
                    target = (dock['root_members'] if folder_id == PANEL else
                              next(f for f in folders if f['id'] == folder_id)['members'])
                    if len(target) >= MAX_MEMBERS:
                        raise ValueError('Destination is full')
                    entry = {'key': key, 'label': name.strip() if name is not None else
                             prior['label'] if prior else candidate['label']}
                    if icon or (prior and prior.get('icon')):
                        entry['icon'] = icon or prior['icon']
                    target.append(entry)
                self.store.mutate(mutate)
            await self.publish()
            return self.state()
        if action == 'place_member' and which == 'main':
            folder_id, key, before_key = arg.get('folder_id'), arg.get('key'), arg.get('before_key')
            self._members(folder_id)
            if not isinstance(key, str) or not any(m['key'] == key for m in
                [*self._members(PANEL), *(m for f in self.store.state['modules']['dock_folders']['folders']
                                         for m in f['members'])]):
                raise ValueError('Item is not assigned')
            if before_key is not None and (not isinstance(before_key, str) or before_key == key or
                not any(m['key'] == before_key for m in self._members(folder_id))):
                raise ValueError('Invalid drop target')
            async with self.lock:
                def place(conf):
                    dock = conf['modules']['dock_folders']
                    locations = [dock['root_members'], *(f['members'] for f in dock['folders'])]
                    member = next(m for group in locations for m in group if m['key'] == key)
                    for group in locations:
                        group[:] = [m for m in group if m['key'] != key]
                    target = (dock['root_members'] if folder_id == PANEL else
                              next(f for f in dock['folders'] if f['id'] == folder_id)['members'])
                    if len(target) >= MAX_MEMBERS:
                        raise ValueError('Destination is full')
                    index = next((i for i, m in enumerate(target) if m['key'] == before_key), len(target))
                    target.insert(index, member)
                self.store.mutate(place)
            await self.publish()
            return self.state()
        if which != 'main':
            raise PermissionError('Action requires main interface')
        async with self.lock:
            if action == 'create_folder':
                name = str(arg.get('name', '')).strip()
                if not (1 <= len(name) <= 42):
                    raise ValueError('Folder name must be 1–42 characters')
                identifier = 'folder_' + uuid.uuid4().hex[:12]
                def create(conf):
                    folders = conf['modules']['dock_folders']['folders']
                    if len(folders) >= MAX_FOLDERS:
                        raise ValueError('Folder limit reached')
                    folders.append({'id': identifier, 'name': name, 'members': []})
                self.store.mutate(create)
            elif action == 'rename_folder':
                folder_id = arg.get('folder_id')
                name = str(arg.get('name', '')).strip()
                if not (1 <= len(name) <= 42):
                    raise ValueError('Invalid folder name')
                self._folder(folder_id)
                self.store.mutate(lambda c: next(f for f in c['modules']['dock_folders']['folders']
                                                 if f['id'] == folder_id).update(name=name))
            elif action == 'reorder_folder':
                folder_id = arg.get('folder_id')
                before_id = arg.get('before_folder_id')
                self._folder(folder_id)
                if before_id is not None:
                    self._folder(before_id)
                if before_id == folder_id:
                    raise ValueError('Invalid folder drop target')
                def reorder_folder(conf):
                    items = conf['modules']['dock_folders']['folders']
                    moving = next(f for f in items if f['id'] == folder_id)
                    items.remove(moving)
                    index = next((i for i, f in enumerate(items) if f['id'] == before_id), len(items))
                    items.insert(index, moving)
                self.store.mutate(reorder_folder)
            elif action == 'delete_folder':
                folder_id = arg.get('folder_id')
                self._folder(folder_id)
                self.store.mutate(lambda c: c['modules']['dock_folders'].update(
                    folders=[f for f in c['modules']['dock_folders']['folders'] if f['id'] != folder_id],
                    open_folders=[f for f in c['modules']['dock_folders'].get('open_folders', []) if f != folder_id]))
            elif action == 'remove_member':
                folder_id, key = arg.get('folder_id'), arg.get('key')
                if not isinstance(key, str) or not any(m['key'] == key for m in self._members(folder_id)):
                    raise ValueError('Invalid key')
                def remove(conf):
                    dock = conf['modules']['dock_folders']
                    if folder_id == PANEL:
                        dock['root_members'] = [m for m in dock['root_members'] if m['key'] != key]
                    else:
                        folder = next(f for f in dock['folders'] if f['id'] == folder_id)
                        folder['members'] = [m for m in folder['members'] if m['key'] != key]
                self.store.mutate(remove)
                self.icons.prune({m['icon'] for m in self.assigned_members() if m.get('icon')})
            elif action == 'set_member_icon':
                folder_id, key, path = arg.get('folder_id'), arg.get('key'), arg.get('path')
                if (not isinstance(key, str) or not any(m['key'] == key for m in self._members(folder_id))
                        or not isinstance(path, str)):
                    raise ValueError('Invalid member icon')
                icon = await asyncio.to_thread(self.icons.save, path) if path else None
                def set_icon(conf):
                    dock = conf['modules']['dock_folders']
                    items = (dock['root_members'] if folder_id == PANEL else
                             next(f for f in dock['folders'] if f['id'] == folder_id)['members'])
                    member = next(m for m in items if m['key'] == key)
                    if icon:
                        member['icon'] = icon
                    else:
                        member.pop('icon', None)  # back to the app's own icon
                self.store.mutate(set_icon)
                self.icons.prune({m['icon'] for m in self.assigned_members() if m.get('icon')})
            elif action == 'rename_member':
                folder_id, key = arg.get('folder_id'), arg.get('key')
                members = self._members(folder_id)
                name = arg.get('name')
                if (not isinstance(key, str) or not any(m['key'] == key for m in members)
                    or not isinstance(name, str) or not (1 <= len(name.strip()) <= 100)):
                    raise ValueError('Invalid member name or key')
                def rename(conf):
                    dock = conf['modules']['dock_folders']
                    items = (dock['root_members'] if folder_id == PANEL else
                             next(f for f in dock['folders'] if f['id'] == folder_id)['members'])
                    next(m for m in items if m['key'] == key)['label'] = name.strip()
                self.store.mutate(rename)
            elif action == 'set_hide_over_pc_tabs':
                enabled = arg.get('enabled')
                if not isinstance(enabled, bool):
                    raise ValueError('Invalid toggle')
                self.store.mutate(lambda c: c['modules']['dock_folders'].update(hide_over_pc_tabs=enabled))
            elif action == 'set_consolidation':
                enabled = arg.get('enabled')
                if not isinstance(enabled, bool):
                    raise ValueError('Invalid toggle')
                self.store.mutate(lambda c: c['modules']['dock_folders'].update(hide_grouped_icons=enabled))
            elif action == 'set_strip_collapsed':
                collapsed = arg.get('collapsed')
                if not isinstance(collapsed, bool):
                    raise ValueError('Invalid Control Strip setting')
                def collapse(conf):
                    conf['modules'].setdefault('control_strip', {'enabled': True, 'collapsed': False})
                    conf['modules']['control_strip']['collapsed'] = collapsed
                self.store.mutate(collapse)
            elif action == 'set_folder_open':
                # Which Apps folders are expanded: any number at once, kept across restarts and
                # shared by the headset panel and the PC's Frame Controls.
                folder_id, opened = arg.get('folder_id'), arg.get('open')
                self._folder(folder_id)
                if not isinstance(opened, bool):
                    raise ValueError('Invalid folder state')
                def open_folder(conf):
                    dock = conf['modules']['dock_folders']
                    ids = {f['id'] for f in dock['folders']}
                    current = [item for item in dock.get('open_folders', []) if item in ids and item != folder_id]
                    dock['open_folders'] = current + [folder_id] if opened else current
                self.store.mutate(open_folder)
            elif action == 'set_sounds':
                enabled = arg.get('enabled')
                if not isinstance(enabled, bool):
                    raise ValueError('Invalid sound toggle')
                self.store.mutate(lambda c: c['modules']['dock_folders'].update(sound_enabled=enabled))
            elif action == 'set_icon_size':
                size = arg.get('size')
                if size not in ('small', 'medium', 'large') or not isinstance(size, str):
                    raise ValueError('Invalid icon size')
                self.store.mutate(lambda c: c['modules']['dock_folders'].update(icon_size=size))
            elif action == 'set_module_enabled':
                module_id, enabled = arg.get('module_id'), arg.get('enabled')
                if module_id not in ('dock_folders', 'cooling', 'diagnostics', 'tweaks', 'devices',
                                     'control_strip', 'customization', 'controls','screens') or not isinstance(enabled, bool):
                    raise ValueError('Invalid module toggle')
                def toggle_module(conf):
                    conf['modules'].setdefault('diagnostics', {'enabled': True})
                    conf['modules'].setdefault('tweaks', {'enabled': True})
                    conf['modules'].setdefault('devices', {'enabled': True})
                    conf['modules'].setdefault('screens', {'enabled':True})
                    conf['modules'].setdefault('control_strip', {'enabled': True, 'collapsed': False})
                    conf['modules'].setdefault('customization', {'enabled': True, 'theme': 'classic'})
                    conf['modules']['controls'] = controls_settings.merged(conf['modules'].get('controls'))
                    conf['modules'][module_id]['enabled'] = enabled
                    if module_id == 'cooling' and not enabled:
                        conf['modules']['cooling']['profile'] = 'stock'
                        conf['modules']['cooling']['performance'] = 'stock'
                self.store.mutate(toggle_module)
                self.update_system_theme()
            elif action == 'set_cooling_profile':
                profile = arg.get('profile')
                if profile not in PROFILE_NAMES or not isinstance(profile, str):
                    raise ValueError('Invalid Cooling profile')
                if profile != 'stock' and not (await self.conflicts_status(fresh=True))['fan_safe']:
                    raise ValueError('Custom Cooling is paused until the fan-control conflict is resolved')
                self.store.mutate(lambda c: c['modules']['cooling'].update(
                    profile=profile, **({} if profile == 'custom' else {'active_profile': ''})))
            elif action == 'set_performance_profile':
                name = arg.get('profile')
                if not isinstance(name, str) or name not in PERFORMANCE_NAMES:
                    raise ValueError('Invalid performance profile')
                self.store.mutate(lambda c: c['modules']['cooling'].update(performance=name))
                LOG.info('Performance profile set to %s', name)
            elif action == 'set_cooling_curve':
                points = validate_curve(arg.get('points'))
                if not (await self.conflicts_status(fresh=True))['fan_safe']:
                    raise ValueError('Custom Cooling is paused until the fan-control conflict is resolved')
                self.store.mutate(lambda c: c['modules']['cooling'].update(
                    profile='custom', custom_curve=points, active_profile=''))
            elif action == 'save_cooling_profile':
                # A named custom curve: saving it also makes it the active profile.
                ident, name = arg.get('id'), arg.get('name')
                points = validate_curve(arg.get('points'))
                if not isinstance(name, str) or not 1 <= len(name.strip()) <= 30:
                    raise ValueError('Give the fan profile a name of up to 30 characters')
                if ident is not None and not isinstance(ident, str):
                    raise ValueError('Invalid fan profile')
                if not (await self.conflicts_status(fresh=True))['fan_safe']:
                    raise ValueError('Custom Cooling is paused until the fan-control conflict is resolved')
                def save_profile(conf):
                    cooling = conf['modules']['cooling']
                    saved = cooling.setdefault('saved_profiles', [])
                    entry = next((item for item in saved if item['id'] == ident), None) if ident else None
                    if ident and not entry:
                        raise ValueError('That fan profile no longer exists')
                    if any(item is not entry and item['name'].casefold() == name.strip().casefold() for item in saved):
                        raise ValueError('Another fan profile already has that name')
                    if not entry:
                        if len(saved) >= MAX_SAVED_PROFILES:
                            raise ValueError('Remove a saved fan profile before adding another')
                        entry = {'id': uuid.uuid4().hex[:12]}
                        saved.append(entry)
                    entry.update(name=name.strip(), curve=[point.copy() for point in points])
                    cooling.update(profile='custom', custom_curve=points, active_profile=entry['id'])
                self.store.mutate(save_profile)
            elif action == 'use_cooling_profile':
                ident = arg.get('id')
                entry = next((item for item in self.store.state['modules']['cooling'].get('saved_profiles', [])
                              if item['id'] == ident), None)
                if not entry:
                    raise ValueError('That fan profile no longer exists')
                if not (await self.conflicts_status(fresh=True))['fan_safe']:
                    raise ValueError('Custom Cooling is paused until the fan-control conflict is resolved')
                self.store.mutate(lambda c: c['modules']['cooling'].update(
                    profile='custom', custom_curve=[point.copy() for point in entry['curve']],
                    active_profile=entry['id']))
            elif action == 'delete_cooling_profile':
                ident = arg.get('id')
                def delete_profile(conf):
                    cooling = conf['modules']['cooling']
                    saved = cooling.get('saved_profiles', [])
                    if not any(item['id'] == ident for item in saved):
                        raise ValueError('That fan profile no longer exists')
                    cooling['saved_profiles'] = [item for item in saved if item['id'] != ident]
                    if cooling.get('active_profile') == ident:
                        # The fan never keeps running a curve that no longer has a name.
                        cooling.update(active_profile='', profile='stock')
                self.store.mutate(delete_profile)
            elif action == 'set_module_order':
                order=validate_module_order(arg.get('order'))
                self.store.mutate(lambda c:c['modules']['dock_folders'].update(module_order=list(order)))
            elif action == 'set_panel_sides':
                # Which edge of the active window the panel docks to, and which side of the
                # panel its navigation bar is on.
                sides = {key: arg[key] for key in ('dock_side', 'nav_side') if key in arg}
                if not sides or any(value not in ('left', 'right') or not isinstance(value, str)
                                    for value in sides.values()):
                    raise ValueError('Choose left or right')
                self.store.mutate(lambda c: c['modules']['dock_folders'].update(sides))
            elif action == 'set_panel_gaps':
                # Centimetres between the active window and the docked panel, and between it
                # and a Command Bar docked above it.
                gaps = {key: arg[key] for key in ('dock_gap', 'bar_gap') if key in arg}
                if not gaps or any(type(value) not in (int, float) or not 0 <= value <= 15 for value in gaps.values()):
                    raise ValueError('Choose a gap from 0 to 15 cm')
                self.store.mutate(lambda c: c['modules']['dock_folders'].update(
                    {key: round(float(value), 1) for key, value in gaps.items()}))
            elif action == 'reorder_member':
                folder_id, key, direction = arg.get('folder_id'), arg.get('key'), arg.get('direction')
                items = self._members(folder_id)
                if (not isinstance(key, str) or not any(m['key'] == key for m in items)
                    or type(direction) is not int or direction not in (-1, 1)):
                    raise ValueError('Invalid reorder request')
                index = next(i for i, member in enumerate(items) if member['key'] == key)
                if not (0 <= index + direction < len(items)):
                    raise ValueError('Item is already at the edge')
                def reorder(conf):
                    dock = conf['modules']['dock_folders']
                    target = (dock['root_members'] if folder_id == PANEL else
                              next(f for f in dock['folders'] if f['id'] == folder_id)['members'])
                    target[index], target[index + direction] = target[index + direction], target[index]
                self.store.mutate(reorder)
            else:
                raise ValueError('Unknown action')
        dock = self.store.state['modules']['dock_folders']
        assigned = {member['key'] for member in dock['root_members']}
        assigned.update(member['key'] for folder in dock['folders']
                        for member in folder['members'])
        self.activation_attempts.intersection_update(assigned)
        self.verified_keys.intersection_update(assigned)
        await self.publish()
        return self.state()

    def _folder(self, folder_id):
        if not isinstance(folder_id, str) or not ID.fullmatch(folder_id):
            raise ValueError('Invalid folder ID')
        match = next((f for f in self.store.state['modules']['dock_folders']['folders']
                      if f['id'] == folder_id), None)
        if match is None:
            raise ValueError('Folder not found')
        return match

    def _members(self, folder_id):
        if folder_id == PANEL:
            return self.store.state['modules']['dock_folders']['root_members']
        return self._folder(folder_id)['members']

    async def handle_binding(self, which, payload):
        try:
            req = json.loads(payload)
            if not isinstance(req, dict):
                return
            request_id = req.get('id')
            if not isinstance(request_id, int) or request_id < 1 or request_id > 2147483647:
                return
            result = await self.rpc(which, req)
            response = {'ok': True, 'value': result}
        except Exception as exc:
            LOG.warning('Denied/failed %s request: %s', which, exc)
            response = {'ok': False, 'error': str(exc)[:300]}
            if not isinstance(locals().get('request_id'), int):
                return
        receive = 'FrameWorkUI' if which == 'main' else 'FrameWorkBar'
        expr = 'window.' + receive + '&&window.' + receive + '.receive(' + str(request_id) + ',' + json.dumps(response) + ')'
        await self.send_js(which, expr)

    async def watch(self, which):
        overlay = TARGETS[which]
        last_error = None
        while not self.stop.is_set():
            try:
                listed = await pages()
                matches = overlay_pages(listed, overlay)
                if len(matches) > 1:
                    raise ValueError(f'Multiple exact Steam {which} overlay pages; refusing to attach')
                if matches:
                    session = Session(self, which, matches[0])
                    await session.run()
                    last_error = None
            except (OSError, TimeoutError, ValueError, ConnectionError, asyncio.IncompleteReadError) as exc:
                if str(exc) != last_error:
                    LOG.warning('%s attach: %s', which, exc)
                    last_error = str(exc)
            except Exception:
                LOG.exception('%s unexpected failure', which)
            try:
                await asyncio.wait_for(self.stop.wait(), timeout=5)
            except TimeoutError:
                pass

    async def sample_stream_indicator(self):
        try:
            links = await asyncio.wait_for(read_indicator(), 2.5)
        except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError) as exc:
            LOG.debug('Steam streaming indicator unavailable: %s', exc)
            return []
        self.health.observe_links(links)  # only readings that succeeded; [] means no PC stream
        if links:
            self._stream_last = {'links': links, 'observed_at': int(time.time())}
        if self.module_enabled('screens') and self.pc.paired():
            try:
                await asyncio.to_thread(self.pc.call, 'POST', '/screens/transport', {'links': links})
            except (OSError, ValueError, RuntimeError, ConnectionError):
                pass
        return links

    def frame_tracked(self):
        """SteamVR's devices on this Frame. The headset's own battery comes from its fuel gauge,
        as on Diagnostics: SteamVR reports 100% whenever charging has paused near full."""
        items = vrsettings.clean_tracked(vrsettings.tracked(), 'frame')
        battery = frame_battery(Path('/sys'))
        for item in items:
            if item['class'] == 'headset' and battery['percent'] is not None:
                item.update(battery=battery['percent'], charging=battery['charging'], power=battery['state'],
                            plugged=battery['plugged'])
        return items

    def pc_tracked(self):
        """SteamVR devices the PC sees (trackers plugged into it); none without a paired companion."""
        if not self.pc.paired():
            return []
        reply = self.pc.call('GET', '/vr-devices')
        return vrsettings.clean_tracked(reply.get('devices') if isinstance(reply, dict) else None, 'pc')

    async def watch_connection(self):
        """The Frame's Wi-Fi for Connection Health, every few seconds, saved now and then."""
        saved = time.monotonic()
        while not self.stop.is_set():
            if self.store.state['modules'].get('diagnostics', {}).get('enabled', True):
                def sample():
                    interface, _ = wifi_route(Path('/proc'))
                    return wifi_link(interface, subprocess.run) if interface else {'connected': False}
                try:
                    self.health.observe_wifi(await asyncio.to_thread(sample))
                except Exception as exc:  # a sampling fault must never end the watcher
                    LOG.debug('Wi-Fi sample unavailable: %s', exc)
            try:
                captured = await asyncio.to_thread(self.incidents.tick)
                if captured:
                    LOG.info('Incident captured: %s', captured.name)
            except OSError as exc:
                LOG.warning('Incident capture could not be written: %s', exc)
            if time.monotonic() - saved > 30:
                await asyncio.to_thread(self.health.save)
                saved = time.monotonic()
            try:
                await asyncio.wait_for(self.stop.wait(), timeout=5)
            except TimeoutError:
                pass

    async def watch_stream_indicator(self):
        while not self.stop.is_set():
            if self.store.state['modules'].get('diagnostics', {}).get('enabled', True):
                await self.sample_stream_indicator()
            try:
                await asyncio.wait_for(self.stop.wait(), timeout=3)
            except TimeoutError:
                pass

    async def refresh_active_frame(self):
        try:
            view = await asyncio.wait_for(read_active_frame(), 2.5)
        except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError) as exc:
            LOG.debug('Steam active frame unavailable: %s', exc)
            view = {'keys': [], 'pc_tab': False}
        session=view.get('stream_session')
        if session:
            deadline=self._library_sessions.setdefault(session,time.monotonic()+12)
            if time.monotonic()<deadline and view.get('pc_tab') and view.get('visible') and view.get('headset_tab') is not None:
                selected=await self.send_js('bar','Boolean(window.FrameWorkBar&&FrameWorkBar.preferHeadsetLibrary('+
                                            json.dumps(view['headset_tab'])+'))',True)
                if selected:
                    self._library_sessions[session]=0
                    LOG.info('Selected the headset library for the new PC streaming session')
            if len(self._library_sessions)>32:self._library_sessions={session:self._library_sessions[session]}
        keys = view['keys']
        if keys != self.active_window_keys:
            self.active_window_keys = keys
            await self.overlay.send({'type': 'target', 'keys': keys})
        # The streaming PC's tabs (Desktop, Library, Settings): docking does not attach properly to
        # them, so the Panel and Command Bar step out of their way.
        covered = view['pc_tab'] and self.store.state['modules']['dock_folders'].get('hide_over_pc_tabs', True)
        if covered != self.panel_covered:
            self.panel_covered = covered
            LOG.info('Panel %s the PC tabs', 'hidden over' if covered else 'shown again after')
            await self.overlay.send({'type': 'covered', 'on': covered})

    async def watch_monitors(self):
        grip=MonitorGripInput()
        self.monitor_grip=grip
        grip_task=asyncio.create_task(grip.run())
        # True while the PC has no monitors to offer (no monitor helper running, or no answer at
        # all). Being paired keeps this watcher active, so without it the Frame would make a new
        # TLS connection to the PC ten times a second, all day (3.6 ms of CPU each on the Frame).
        idle=False
        async def relay_frame():
            while True:
                local=self.overlay.monitor_tracking or {}
                if grip.enabled and local.get('physical_pointer') is True and time.monotonic()-self.overlay.monitor_tracking_at<=0.3:
                    await self.overlay.send({'type':'controller_input','frame_session':local['session'],
                        'frame_clock_ms':local.get('clock_ms'),**grip.snapshot(local,pointer=True)})
                await asyncio.sleep(1/60 if grip.enabled and not idle else 0.5)
        frame_input_task=asyncio.create_task(relay_frame())
        was_active=False
        # Keep at most one blocking PC request in flight. A timed-out thread
        # cannot be cancelled; starting replacements would exhaust the executor.
        pending=None
        started=0
        sent_theme=None
        moving=False
        sharing=True
        grip_needed=True
        control_request=None
        def sample_monitors(palette,controls):
            nonlocal sent_theme
            reply=self.pc.call('POST','/screens/docking',controls) if controls is not None else self.pc.call('GET','/screens/docking')
            identity=(reply.get('snapshot',{}).get('runtime_session_id'),tuple(sorted(palette.items()))) if isinstance(reply.get('snapshot'),dict) else None
            if reply.get('features',{}).get('chrome_theme') and identity!=sent_theme:
                try:self.pc.call('POST','/screens/theme',palette if reply.get('features',{}).get('chrome_palette') else {k:v for k,v in palette.items() if k!='blue'});sent_theme=identity
                except (OSError,RuntimeError,ValueError):pass
            return reply
        try:
            while not self.stop.is_set():
                module=self.store.state['modules'].get('screens',{})
                dock=validate_dock(module.get('dock',{}))
                active=module.get('enabled',True) and (bool(dock['screen'] or dock['bar_screen']) or self.pc.paired())
                grip.set_enabled(active)
                if active:
                    message={'type':'monitor_dock','requested':bool(dock['screen']),'target':None,'bar_target':None,
                             'targets':[],'selection':dock,'side':dock['side'],'bar':dock['bar'],
                             'bar_requested':dock['bar'] in ('left','center','right','across') and bool(dock['bar_screen'] or dock['screen'])}
                    reply=None
                    try:
                        await self.overlay.send({'type':'monitor_watch','on':True})
                        if pending is None:
                            started=time.monotonic()
                            outgoing=control_request
                            if outgoing is not None and 'controller_input' in outgoing:
                                latest=self.overlay.monitor_tracking or {}
                                tracked=latest if started-self.overlay.monitor_tracking_at<=0.3 else {}
                                outgoing={**outgoing,'controller_input':{**outgoing['controller_input'],
                                    **grip.snapshot(tracked, pointer="trigger_known" in outgoing["controller_input"]["hands"]["left"], distances=tracked.get('pointer_distances') if "ui_distance" in outgoing["controller_input"]["hands"]["left"] else None)}}
                            customization=self.store.state['modules'].get('customization',{})
                            palette=theme_colors(customization if customization.get('enabled',True) else {})
                            pending=asyncio.create_task(asyncio.to_thread(sample_monitors,{'inactive':palette.get('text','#f4f8ff'),'accent':palette.get('accent','#a675ff'),'blue':palette.get('blue','#30b9ff')},outgoing))
                        try:
                            reply=await asyncio.wait_for(asyncio.shield(pending),0.5)
                        finally:
                            if pending.done():pending=None
                        idle=reply.get('snapshot') is None  # the PC's monitor helper is not running
                        local=self.overlay.monitor_tracking
                        if time.monotonic()-self.overlay.monitor_tracking_at>0.3 or time.monotonic()-started>0.25:
                            raise ValueError('Waiting for fresh monitor tracking.')
                        remote=reply.get('tracking')
                        if not isinstance(remote,dict) or remote.get('age_ms',1000)>250:
                            raise ValueError('Waiting for fresh monitor tracking.')
                        snapshot=validate_screen_docking(reply.get('snapshot'))
                        if reply.get('features',{}).get('monitor_remove') is True:
                            released=detach_removed(dock,reply.get('screen_ids'))
                            if released!=dock:
                                await self.rpc('main',{'action':'screens_dock','arg':released})
                                dock=released
                        header=reply.get('framework_request')
                        if isinstance(header,dict) and type(header.get('id')) is int and header['id']>=0:
                            identity=(snapshot['runtime_session_id'],header['id'])
                            at,clock=header.get('at_ms'),reply.get('input_clock_ms')
                            fresh=type(at) is int and type(clock) is int and 0<=clock-at<=1500
                            if self.monitor_header_request is None or self.monitor_header_request[0]!=identity[0]:
                                self.monitor_header_request=(identity[0],0) if fresh else identity
                            elif 'at_ms' in header and not fresh:
                                self.monitor_header_request=identity
                        if isinstance(header,dict) and type(header.get('id')) is int and header['id']>0:
                            key=(snapshot['runtime_session_id'],header['id'])
                            if key!=self.monitor_header_request and any(t['id']==header.get('screen') for t in snapshot['targets']):
                                self.monitor_header_request=key
                                group={header['screen']}
                                for _ in range(32):
                                    for target in snapshot['targets']:
                                        if target['id'] in group:
                                            group.update(target[key] for key in ('linked_left','linked_right','linked_above','linked_below') if target.get(key))
                                if dock['screen'] in group:
                                    panel_result=await self.overlay.scene(opened=not self.overlay.open)
                                else:
                                    await self.rpc('main',{'action':'screens_snap','arg':{'component':'panel','screen':header['screen'],'side':'right'}})
                                    panel_result=await self.overlay.scene(opened=True)
                                await self.overlay.send({'type':'cue','kind':'tab' if panel_result['open'] else 'close'})
                                dock=validate_dock(self.store.state['modules'].get('screens',{}).get('dock',{}))
                                message.update(requested=bool(dock['screen']),selection=dock,side=dock['side'])
                        grip_needed=any(t['visible'] for t in snapshot['targets'])
                        moving=any(t.get('dragging',False) for t in snapshot['targets'])
                        sharing=reply.get('streaming') is not False
                        if (remote.get('session'),remote.get('revision')) != (snapshot['runtime_session_id'],snapshot['space_revision']):
                            raise ValueError('Waiting for the monitor tracking origin.')
                        transform=self.monitor_alignment.update(local,remote)
                        external=reply.get('features',{}).get('external_controls') is True
                        relay=reply.get('features',{}).get('headset_grip') is True
                        controls={'runtime_session_id':snapshot['runtime_session_id'],'space_revision':snapshot['space_revision'],
                                  'attachments':local.get('attachments',[]) if transform is not None and external else []}
                        if reply.get('features',{}).get('framework_feedback') is True:
                            controls['panel']={'open':self.overlay.open,'screen':dock['screen']}
                        if relay:
                            controls['controller_input']={'frame_session':local['session'],'pc_clock_ms':reply.get('input_clock_ms'),**grip.snapshot(local, pointer=reply.get('features',{}).get('headset_pointer') is True, distances=local.get('pointer_distances',{}) if reply.get('features',{}).get('headset_occlusion') else None)}
                        control_request=validate_attachments(controls) if relay or (external and transform is not None) else None
                        message.update(frame_session=local['session'],frame_revision=local['revision'],requested=bool(dock['screen']),selection=dock,
                            side=dock['side'],bar=dock['bar'],bar_requested=dock['bar'] in ('left','center','right','across') and bool(dock['bar_screen'] or dock['screen']))
                        all_targets=[{**t,'external_controls':external,'pose':compose_monitor_pose(transform,t['pose'])} for t in snapshot['targets']] if transform is not None else []
                        targets=[t for t in all_targets if t['visible']]
                        message['targets']=targets
                        # Stopping capture keeps its already-docked utilities
                        # usable, so Resume remains reachable from the Panel.
                        attachments=[{**t,'visible':True} for t in all_targets] if reply.get('streaming') is False else targets
                        target=panel_target(attachments,dock['screen'],dock['side'])
                        bar_id=(dock['bar_screen'] or dock['screen']) if message['bar_requested'] else None
                        message['target']=target
                        message['bar_target']=next((t for t in attachments if t['id']==bar_id),None)
                        expected=[message['target']] if dock['screen'] else []
                        if message['bar_requested']:expected.append(message['bar_target'])
                        ready=transform is not None and all(t is not None for t in expected)
                        self.monitor_dock_status={'ready':ready,'candidate_count':len(targets),'reason':self.monitor_alignment.reason if transform is None else
                            '' if ready else 'Show the selected monitor to dock to it.'}
                    except (OSError,RuntimeError,ValueError,LookupError,TimeoutError,TypeError) as exc:
                        # No answer (unpaired, unreachable, refused); a slow answer is still awaited.
                        if reply is None and not isinstance(exc,TimeoutError):idle=True
                        grip_needed=False
                        control_request=None
                        self.monitor_alignment=RuntimeAlignment()
                        self.monitor_dock_status={'ready':False,'reason':str(exc) or 'Monitors unavailable.'}
                    if dock==validate_dock(self.store.state['modules'].get('screens',{}).get('dock',{})):
                        await self.overlay.send(message)
                elif was_active:
                    await self.overlay.send({'type':'monitor_dock','requested':False,'bar':'free','targets':[]})
                    await self.overlay.send({'type':'monitor_watch','on':False})
                    self.monitor_alignment=RuntimeAlignment()
                    self.monitor_dock_status={'ready':False,'reason':''}
                if not active and pending is not None:
                    pending.cancel()
                    await asyncio.gather(pending,return_exceptions=True)
                    pending=None
                was_active=active
                try:await asyncio.wait_for(self.stop.wait(),timeout=(1 if idle else 1/30 if moving else 0.1 if sharing else 0.25) if active else 1)
                except TimeoutError:pass
        finally:
            grip.set_enabled(False)
            grip_task.cancel()
            frame_input_task.cancel()
            await asyncio.gather(grip_task,frame_input_task,return_exceptions=True)
            if pending is not None:
                pending.cancel()
                await asyncio.gather(pending,return_exceptions=True)

    async def watch_active_frame(self):
        while not self.stop.is_set():
            # Startup selection also runs when the Framework Panel is closed.
            if self.overlay.open or self.pc.paired():
                await self.refresh_active_frame()
            try:
                await asyncio.wait_for(self.stop.wait(), timeout=0.7 if self.overlay.open else 1.5)
            except TimeoutError:
                pass

    async def run(self):
        if self.store.recovered:
            LOG.warning('Invalid config detected; using backup or defaults. Inspect before modifying settings.')
        loop = asyncio.get_running_loop()
        for sig in (signal.SIGTERM, signal.SIGINT):
            try:
                loop.add_signal_handler(sig, self.stop.set)
            except NotImplementedError:
                pass
        tasks = [asyncio.create_task(self.watch(t)) for t in TARGETS]
        tasks.append(asyncio.create_task(self.watch_programs()))
        tasks.append(asyncio.create_task(self.watch_stream_indicator()))
        tasks.append(asyncio.create_task(self.watch_active_frame()))
        tasks.append(asyncio.create_task(self.watch_monitors()))
        tasks.append(asyncio.create_task(self.overlay.keep_warm(self.stop)))
        tasks.append(asyncio.create_task(self.controls.keep_running(self.stop)))
        tasks.append(asyncio.create_task(self.watch_pc()))
        tasks.append(asyncio.create_task(self.watch_connection()))
        tasks.append(asyncio.create_task(self.system_theme.watch(self.stop)))
        tasks.append(asyncio.create_task(desktop_rpc.serve(self, self.stop)))
        try:
            await self.stop.wait()
        finally:
            await self.controls.stop_helper()
            await self.overlay.stop()
            for which in TARGETS:
                await self.send_js(which, CLEAN[which])
            await asyncio.sleep(.15)
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
            await self.system_theme.restore()  # leave Steam with its own colors
            self.health.save()
            LOG.info('Stopped; browser watchdog also restores orphaned controls')


def frame_time_zone(localtime=Path('/etc/localtime')):
    """The Frame's IANA time zone (for the PC's copy of the Command Bar clock), or ''."""
    try:
        target = str(localtime.resolve())
    except (OSError, RuntimeError):
        return ''
    marker = '/zoneinfo/'
    zone = target.split(marker, 1)[1] if marker in target else ''
    return zone if re.fullmatch(r'[A-Za-z0-9_+\-]+(/[A-Za-z0-9_+\-]+){0,2}', zone) else ''


class Session:
    def __init__(self, app, which, target):
        self.app = app
        self.which = which
        self.target = target
        self.ws = None
        self.message_id = 0
        self.pending = {}
        self.binding_tasks = set()

    async def command(self, method, params=None):
        self.message_id += 1
        ident = self.message_id
        future = asyncio.get_running_loop().create_future()
        self.pending[ident] = future
        try:
            await self.ws.send({'id': ident, 'method': method, 'params': params or {}})
            reply = await asyncio.wait_for(future, 5)
            if reply.get('error'):
                raise RuntimeError(f"CDP {method}: {reply['error'].get('message', 'failed')}")
            result = reply.get('result') or {}
            if result.get('exceptionDetails'):
                details = result['exceptionDetails']
                raise RuntimeError(f"JavaScript evaluation failed: {details.get('text', 'exception')}")
            return result
        finally:
            self.pending.pop(ident, None)

    async def evaluate(self, expression):
        result = await self.command('Runtime.evaluate', {
            'expression': expression, 'returnByValue': True})
        return (result.get('result') or {}).get('value')

    async def read(self):
        try:
            while True:
                reply = await self.ws.recv()
                if reply is None:
                    raise ConnectionError('CDP connection closed')
                if not isinstance(reply, dict):
                    continue
                ident = reply.get('id')
                if ident in self.pending:
                    future = self.pending[ident]
                    if not future.done():
                        future.set_result(reply)
                elif reply.get('method') == 'Runtime.bindingCalled':
                    params = reply.get('params') or {}
                    if params.get('name') == 'frameworkCall':
                        task = asyncio.create_task(self.app.handle_binding(self.which, params.get('payload', '')))
                        self.binding_tasks.add(task)
                        task.add_done_callback(self.binding_tasks.discard)
        finally:
            for future in self.pending.values():
                if not future.done():
                    future.set_exception(ConnectionError('CDP reader stopped'))

    async def inject(self):
        await self.evaluate(CLEAN[self.which])
        await self.evaluate(self.app.source[self.which])
        if self.which == 'bar':
            await self.evaluate(self.app.bar_state_js())
        else:
            await self.evaluate('window.FrameWorkUI&&FrameWorkUI.receiveState(' +
                json.dumps(self.app.state(), ensure_ascii=False) + ')')
            # The menu is reachable again: resume the saved consolidation on the bar.
            await self.app.send_js('bar', self.app.bar_state_js())
        if await self.evaluate(PROBES[self.which]) != 'object':
            raise RuntimeError(f'{self.which} script did not initialize')
        LOG.info('%s runtime injection verified', self.which)

    async def periodic(self):
        while not self.app.stop.is_set():
            await asyncio.sleep(4)
            if self.app.stop.is_set():
                return
            if self.which == 'bar':
                await self.evaluate('window.FrameWorkBar&&FrameWorkBar.heartbeat()')
            else:
                await self.evaluate('window.FrameWorkUI&&FrameWorkUI.heartbeat()')
            if await self.evaluate(PROBES[self.which]) != 'object':
                await self.inject()

    async def run(self):
        self.ws = await WebSocket.connect_discovered(self.target['webSocketDebuggerUrl'])
        self.app.sessions[self.which] = self
        reader = asyncio.create_task(self.read())
        ticker = None
        try:
            await self.command('Runtime.addBinding', {'name': 'frameworkCall'})
            await self.inject()
            ticker = asyncio.create_task(self.periodic())
            done, _ = await asyncio.wait((reader, ticker), return_when=asyncio.FIRST_COMPLETED)
            for task in done:
                await task
        finally:
            if ticker:
                ticker.cancel()
            reader.cancel()
            for task in self.binding_tasks:
                task.cancel()
            await asyncio.gather(reader, *((ticker,) if ticker else ()),
                                 *(self.binding_tasks), return_exceptions=True)
            if self.app.sessions.get(self.which) is self:
                self.app.sessions.pop(self.which, None)
                if self.which == 'main' and not self.app.overlay.open:
                    await self.app.send_js('bar', 'window.FrameWorkBar&&FrameWorkBar.setMenuOpen(false)')
                if self.which == 'main':
                    # The puzzle-piece panel is the replacement path for grouped apps. While
                    # it is unreachable, show the originals again; the saved choice is kept.
                    await self.app.send_js('bar', self.app.bar_state_js())
                if self.which == 'bar':
                    self.app.candidates = []
                    self.app.activation_attempts.clear()
                    self.app.verified_keys.clear()
                    # The main panel must immediately stop presenting stale entries.
                    await self.app.send_js('main', 'window.FrameWorkUI&&FrameWorkUI.receiveState(' +
                        json.dumps(self.app.state(), ensure_ascii=False) + ')')
            if self.ws:
                await self.ws.close()

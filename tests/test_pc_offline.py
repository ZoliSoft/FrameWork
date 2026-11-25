"""Frame Controls while the Frame is away: the remembered state, queued settings changes, and sending
them when it answers again; and the SteamVR settings this PC's companion service answers for."""
import json
import os
import stat
import sys
import tempfile
import time
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'pc'))
os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')
from pc_gui.bridge import FrameBridge  # noqa: E402
from pc_gui.frame_link import FrameLink  # noqa: E402
from pc_gui.offline import OfflineFrame, OfflineSync, queueable  # noqa: E402

HOST = 'steamos@frame'


def frame_state():
    return {'config': {'modules': {'dock_folders': {'icon_size': 'medium', 'dock_gap': 3, 'bar_gap': 3}}},
            'panel_state': {'available': True, 'zoom': .8,
                            'wrist': {'hand': 'left', 'side': -.035, 'handleFace': -1},
                            'wristSecondary': {'hand': 'right', 'on': False},
                            'bracer': {'tracked': True}, 'bracerSecondary': {'tracked': True}}}


class OfflineStoreTests(unittest.TestCase):
    def test_the_status_checks_settings_reach_the_remembered_state(self):
        store = OfflineFrame(self.path)
        config = {'modules': {'dock_folders': {'icon_size': 'large'}, 'customization': {'theme': 'hev'}}}
        store.remember_config(HOST, config)
        self.assertIsNone(store.state, 'no state to show the pages with')
        store.remember(HOST, frame_state())
        store.remember_config('steamos@other', config)
        self.assertEqual(store.state, frame_state())
        store.remember_config(HOST, config)
        again = OfflineFrame(self.path)
        self.assertEqual(again.state['config'], config)
        self.assertIn('hev', [theme['id'] for theme in again.state['themes']])
        self.assertEqual(again.state['panel_state'], frame_state()['panel_state'])
        with patch.object(again, '_save') as save:
            again.remember_config(HOST, config)
        save.assert_not_called()

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / 'frame_offline.json'

    def test_panel_and_bracer_changes_queue_merge_and_show_on_the_remembered_state(self):
        store = OfflineFrame(self.path)
        self.assertFalse(store.queue(HOST, 'set_icon_size', {'size': 'small'}), 'nothing remembered to show it on')
        store.remember(HOST, frame_state())
        self.assertEqual(stat.S_IMODE(self.path.stat().st_mode), 0o600)
        self.assertTrue(store.queue(HOST, 'set_icon_size', {'size': 'small'}))
        self.assertTrue(store.queue(HOST, 'set_icon_size', {'size': 'large'}))
        self.assertTrue(store.queue(HOST, 'set_panel_gaps', {'dock_gap': 4}))
        self.assertTrue(store.queue(HOST, 'set_panel_gaps', {'bar_gap': 1}))
        self.assertTrue(store.queue(HOST, 'panel_action', {'action': 'wrist', 'side': -.05}))
        self.assertTrue(store.queue(HOST, 'panel_action', {'action': 'wrist', 'roll': 40, 'hand': 'right'}))
        self.assertTrue(store.queue(HOST, 'panel_action', {'action': 'wrist', 'bracer': 'secondary', 'on': True}))
        self.assertTrue(store.queue(HOST, 'panel_action', {'action': 'zoomTo', 'value': .96}))
        for action, arg in (('set_folder_name', {'name': 'x'}), ('panel_action', {'action': 'reset'}),
                            ('panel_action', {'action': 'wristTest', 'buzz': True}), ('set_icon_size', None)):
            self.assertFalse(queueable(action, arg), action)
            self.assertFalse(store.queue(HOST, action, arg), action)
        # One change per setting, in the order first made; a Bracer's changes are merged.
        self.assertEqual([(item['action'], item['arg']) for item in store.pending], [
            ('set_icon_size', {'size': 'large'}), ('set_panel_gaps', {'dock_gap': 4, 'bar_gap': 1}),
            ('panel_action', {'action': 'wrist', 'side': -.05, 'roll': 40, 'hand': 'right'}),
            ('panel_action', {'action': 'wrist', 'bracer': 'secondary', 'on': True}),
            ('panel_action', {'action': 'zoomTo', 'value': .96})])
        shown = store.shown(HOST, offline=True)
        self.assertEqual(shown['config']['modules']['dock_folders'],
                         {'icon_size': 'large', 'dock_gap': 4, 'bar_gap': 1})
        panel = shown['panel_state']
        self.assertEqual((panel['wrist']['side'], panel['wrist']['roll'], panel['wrist']['hand']), (-.05, 40, 'right'))
        self.assertEqual((panel['wristSecondary']['hand'], panel['wristSecondary']['on']), ('left', True),
                         'the other Bracer moves to the other arm')
        self.assertEqual(panel['zoom'], .96)
        self.assertIsNone(panel['bracer'], 'nothing live while the Frame is away')
        self.assertEqual(store.state, frame_state(), 'the remembered state is what the Frame sent')
        # Kept across app restarts.
        again = OfflineFrame(self.path)
        self.assertEqual(again.pending, store.pending)
        self.assertEqual(again.shown(HOST), store.shown(HOST))
        # Another Frame address starts afresh.
        self.assertIsNone(again.shown('steamos@other'))
        self.assertFalse(again.queue('steamos@other', 'set_icon_size', {'size': 'small'}))
        self.assertFalse(again.has_pending(HOST))

    def test_the_other_settings_queue_one_per_setting(self):
        store = OfflineFrame(self.path)
        state = frame_state()
        state['config']['modules'].update(cooling={'enabled': True, 'profile': 'quiet', 'performance': 'high'},
                                          control_strip={'enabled': True})
        state['visor'] = {'enabled': False, 'distance': 1.0, 'edges': {'side': 30, 'top': 20},
                          'items': {'clock': {'place': 'top', 'zone': {'left': 6, 'right': 6}}},
                          'look': {'ring': 3, 'calibration': {'points': [1], 'fit': 'spline'}}}
        store.remember(HOST, state)
        for action, arg in (
                ('set_sounds', {'enabled': False}), ('set_module_enabled', {'module_id': 'cooling', 'enabled': False}),
                ('set_module_enabled', {'module_id': 'screens', 'enabled': False}),
                ('set_module_enabled', {'module_id': 'screens', 'enabled': True}),
                ('set_strip_item', {'item': 'clock', 'enabled': False}), ('set_strip_item', {'item': 'wifi', 'enabled': True}),
                ('set_strip_hide_tray', {'enabled': False}), ('set_clock_size', {'size': 'large'}),
                ('set_panel_sides', {'nav_side': 'left'}), ('set_panel_sides', {'dock_side': 'right'}),
                ('panel_action', {'action': 'stripPlace', 'place': 3}),
                ('set_visor', {'changes': {'enabled': True}}),
                ('set_visor', {'changes': {'items': {'clock': {'zone': {'left': 9}}}, 'edges': {'side': 40}}}),
                ('set_visor', {'changes': {'items': {'clock': {'zone': {'right': 2}, 'at': {'x': 1, 'y': 2}}}}}),
                ('set_visor', {'changes': {'look': {'calibration': None}}})):
            self.assertTrue(store.queue(HOST, action, arg), action)
        for action, arg in (('set_vr_setting', {'name': 'multilink', 'value': True}), ('set_visor', {'changes': {}}),
                            ('visor_unlock', {'on': True}), ('visor_calibrate', {'on': True}), ('set_module_enabled', {})):
            self.assertFalse(queueable(action, arg), action)
        self.assertEqual([item['action'] for item in store.pending].count('set_module_enabled'), 2)
        self.assertEqual([item['action'] for item in store.pending].count('set_strip_item'), 2)
        self.assertEqual([item['arg'] for item in store.pending if item['action'] == 'set_visor'], [{'changes': {
            'enabled': True, 'edges': {'side': 40}, 'look': {'calibration': None},
            'items': {'clock': {'zone': {'left': 9, 'right': 2}, 'at': {'x': 1, 'y': 2}}}}}])
        shown = store.shown(HOST, offline=True)
        modules = shown['config']['modules']
        self.assertEqual(modules['cooling'], {'enabled': False, 'profile': 'stock', 'performance': 'stock'})
        self.assertTrue(modules['screens']['enabled'])
        self.assertEqual(modules['control_strip'], {'enabled': True, 'items': {'clock': False, 'wifi': True},
                                                    'hide_tray': False, 'clock_size': 'large'})
        self.assertFalse(modules['dock_folders']['sound_enabled'])
        self.assertEqual((modules['dock_folders']['nav_side'], modules['dock_folders']['dock_side']), ('left', 'right'))
        self.assertEqual(shown['panel_state']['stripDock'], 3)
        self.assertEqual(shown['visor'], {
            'enabled': True, 'distance': 1.0, 'edges': {'side': 40, 'top': 20},
            'items': {'clock': {'place': 'top', 'zone': {'left': 9, 'right': 2}, 'at': {'x': 1, 'y': 2}}},
            'look': {'ring': 3, 'calibration': None}})

    def test_a_change_on_its_way_is_not_merged_into_and_a_failed_send_keeps_it(self):
        store = OfflineFrame(self.path)
        store.remember(HOST, frame_state())
        store.queue(HOST, 'panel_action', {'action': 'wrist', 'side': -.05})
        sending = store.first(HOST)
        store.queue(HOST, 'panel_action', {'action': 'wrist', 'side': -.07})
        self.assertEqual(sending['arg'], {'action': 'wrist', 'side': -.05})
        self.assertEqual(len(store.pending), 2)
        store.release()
        self.assertIs(store.first(HOST), sending, 'not sent: it stays first')
        store.done(sending)
        self.assertEqual([item['arg']['side'] for item in store.pending], [-.07])
        self.assertEqual(store.shown(HOST)['panel_state']['wrist']['side'], -.07)


class OfflineBridgeTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.store = OfflineFrame(Path(folder.name) / 'frame_offline.json')
        self.page = Mock()
        self.view = Mock()
        self.view.page.return_value = self.page
        self.window = SimpleNamespace(frame_host=HOST, _offline_frame=self.store, frame_view=self.view, preview_view=None,
                                      _frame_online=True, _set_frame_status=Mock(), _battery=None,
                                      _theme_from_state=Mock(), message=Mock())
        self.bridge = SimpleNamespace(window=self.window, view=self.view, _state_loaded=False, _refresh_pending=False,
                                      pending=set(), _run=Mock())
        self.companion = {'vr': {'values': {'multilink': True, 'osc': False}, 'held': []}}
        self.window.companion = Mock(side_effect=lambda method, path, payload, done: done(
            *((None, self.companion) if isinstance(self.companion, str) else (self.companion, None))))
        self.window.refresh_status = Mock()
        for name in ('_queue', '_deliver', '_deliver_remembered', '_finished', 'request', '_on_this_pc', '_deliver_tweaks',
                     '_tweaks'):
            setattr(self.bridge, name, getattr(FrameBridge, name).__get__(self.bridge))

    def scripts(self):
        return [call.args[0] for call in self.page.runJavaScript.call_args_list]

    def test_state_is_remembered_and_changes_wait_while_the_frame_is_away(self):
        self.bridge._deliver(5, {'ok': True, 'value': frame_state()})
        self.assertEqual(self.store.state, frame_state())
        self.window._frame_online = False
        self.page.reset_mock()
        self.bridge.request(json.dumps({'id': 6, 'action': 'panel_action', 'arg': {'action': 'wrist', 'side': -.05}}))
        self.bridge._run.assert_not_called()
        script = self.scripts()[0]
        self.assertIn('FrameWorkUI.receive(6,', script)
        self.assertIn('"side": -0.05', script)
        self.assertIn('connection?.(false)', script)
        # Anything else still goes to the Frame (and fails there as before).
        self.bridge.request(json.dumps({'id': 7, 'action': 'set_folder_name', 'arg': {'name': 'x'}}))
        self.bridge._run.assert_called_once()

    def test_frame_controls_open_from_the_remembered_state_when_the_frame_does_not_answer(self):
        self.store.remember(HOST, frame_state())
        self.bridge._finished(2147483647, 255, None, 'get_state', {'action': 'get_state'})
        self.assertFalse(self.window._frame_online)
        script = self.scripts()[0]
        self.assertIn('FrameWorkUI.receiveState(', script)
        self.assertIn('"bracer": null', script)
        self.window._set_frame_status.assert_not_called()
        # A change whose SSH failed (the Frame went away just now) waits rather than failing.
        self.page.reset_mock()
        self.bridge._finished(9, 255, None, 'set_icon_size', {'action': 'set_icon_size', 'arg': {'size': 'small'}})
        self.assertEqual(self.store.pending, [{'action': 'set_icon_size', 'arg': {'size': 'small'}}])
        self.assertIn('FrameWorkUI.receive(9,', self.scripts()[0])

    def ask(self, ident, action, **arg):
        self.page.reset_mock()
        self.bridge.request(json.dumps({'id': ident, 'action': action, 'arg': arg}))

    def answer(self, ident):
        """The reply just delivered for `ident`."""
        script = next(script for script in self.scripts() if f'FrameWorkUI.receive({ident},' in script)
        return json.JSONDecoder().raw_decode(script.split(f'FrameWorkUI.receive({ident},', 1)[1])[0]

    def from_frame(self, ident, action, value=None, code=0, **arg):
        self.page.reset_mock()
        self.bridge._finished(ident, code, {'ok': True, 'value': value} if code == 0 else None, action, {'id': ident, 'action': action, 'arg': arg})

    FRAME_VR = {'eye_tracking': True, 'dominant_eye': 1, 'foveated_sharpening': True}

    def frame_tweaks(self, **more):
        # (The Frame cannot reach this PC while it is not streaming.)
        return {'paired': True, 'error': 'PC companion unreachable: No streaming PC is connected',
                'frame_vr': {'values': dict(self.FRAME_VR)}, 'streaming': {'active': False, 'links': 0}, **more}

    def test_streaming_settings_come_from_this_pc_and_the_frame(self):
        self.ask(3, 'settings_status')
        self.bridge._run.assert_called_once()
        self.from_frame(3, 'settings_status', self.frame_tweaks())
        value = self.answer(3)['value']
        self.assertEqual(value['status'], self.companion)
        self.assertNotIn('error', value)
        self.assertEqual((value['desktop'], value['frame_away'], value['streaming']['active']), (True, False, False))
        self.assertEqual(value['frame_vr'], {'values': self.FRAME_VR})
        # The PC's own settings are set here, not through the Frame.
        self.bridge._run.reset_mock()
        self.ask(4, 'set_vr_setting', name='multilink', value=False)
        self.assertEqual(self.window.companion.call_args.args[:3],
                         ('POST', '/vr-setting', {'name': 'multilink', 'value': False}))
        self.assertEqual(self.answer(4)['value']['frame_vr'], {'values': self.FRAME_VR})
        for action, path, arg in (('set_desktop_fix', '/prevention', {'enabled': True}),
                                  ('repair_pc_desktop', '/repair', {'confirm': True}),
                                  ('stop_pc_game', '/stop-game', {'app_id': 1, 'scope': 's', 'confirm': True})):
            self.ask(5, action, **arg)
            self.assertEqual(self.window.companion.call_args.args[:3], ('POST', path, arg))
        self.window.refresh_status.assert_called_once()
        self.bridge._run.assert_not_called()
        # The Frame's are sent to it, to take at any time.
        self.ask(6, 'set_vr_setting', name='foveated_sharpening', value=False)
        self.assertEqual(self.bridge._run.call_args.args[0]['arg'],
                         {'name': 'foveated_sharpening', 'value': False, 'hold': True})
        # A companion service that does not answer is this PC's own.
        self.companion = 'The PC companion service is not running on this PC'
        self.ask(7, 'set_vr_setting', name='multilink', value=True)
        self.assertEqual(self.answer(7), {'ok': False, 'error': self.companion})
        self.from_frame(8, 'tweaks_status', self.frame_tweaks())
        self.assertEqual(self.answer(8)['value']['error'], self.companion)

    def test_steamvr_settings_can_be_changed_while_the_frame_is_away(self):
        self.store.remember(HOST, frame_state())
        self.from_frame(2, 'settings_status', self.frame_tweaks())
        # (Its SteamVR closed: as it last was.)
        self.from_frame(2, 'settings_status', self.frame_tweaks(
            frame_vr={'values': None, 'reason': 'SteamVR is not running'}, frame_vr_saved={'values': self.FRAME_VR}))
        self.assertEqual(OfflineFrame(self.store.path).frame_vr, self.FRAME_VR)
        # It goes away just now.
        self.from_frame(3, 'settings_status', code=255)
        self.assertFalse(self.window._frame_online)
        value = self.answer(3)['value']
        self.assertEqual((value['frame_away'], value['frame_vr']['values'], value['status']),
                         (True, self.FRAME_VR, self.companion))
        self.bridge._run.reset_mock()
        self.ask(4, 'set_vr_setting', name='multilink', value=False)
        self.assertTrue(self.answer(4)['ok'])
        self.ask(5, 'set_vr_setting', name='dominant_eye', value=0)
        self.assertEqual(self.answer(5)['value']['frame_vr']['values'], {**self.FRAME_VR, 'dominant_eye': 0})
        self.ask(6, 'set_vr_setting', name='eye_tracking', value=False)
        self.ask(7, 'set_vr_setting', name='dominant_eye', value=1)
        self.bridge._run.assert_not_called()
        self.assertEqual([item['arg'] for item in self.store.pending], [
            {'name': 'dominant_eye', 'value': 1, 'hold': True}, {'name': 'eye_tracking', 'value': False, 'hold': True}])
        self.assertEqual(self.store.state, frame_state())

    def test_a_frame_never_connected_to_says_so(self):
        self.window._frame_online = False
        self.ask(3, 'settings_status')
        self.assertIsNone(self.answer(3)['value']['frame_vr']['values'])
        self.assertIn('Connect the Frame', self.answer(3)['value']['frame_vr']['reason'])

    def test_the_frames_steamvr_settings_are_read_once_when_it_first_answers(self):
        for _ in range(2):
            self.bridge._deliver(2147483647, {'ok': True, 'value': frame_state()})
        self.bridge._run.assert_called_once()
        self.assertEqual(self.bridge._run.call_args.args[0]['action'], 'settings_status')

    def test_a_fresh_state_shows_changes_still_to_be_sent(self):
        self.store.remember(HOST, frame_state())
        self.store.queue(HOST, 'set_icon_size', {'size': 'small'})
        self.bridge._deliver(2147483647, {'ok': True, 'value': frame_state()})
        self.assertIn('"icon_size": "small"', self.scripts()[0])
        self.assertEqual(self.store.state['config']['modules']['dock_folders']['icon_size'], 'medium')


class OfflineSyncTests(unittest.TestCase):
    def test_queued_changes_are_sent_in_order_once_the_frame_answers(self):
        from PySide6.QtCore import QEvent
        from PySide6.QtWidgets import QApplication
        app = QApplication.instance() or QApplication([])
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name)
        store = OfflineFrame(root / 'frame_offline.json')
        store.remember(HOST, frame_state())
        store.queue(HOST, 'set_icon_size', {'size': 'small'})
        store.queue(HOST, 'panel_action', {'action': 'wrist', 'side': 9})
        store.queue(HOST, 'set_hide_over_pc_tabs', {'enabled': False})
        # A stand-in for ssh: records each request; the Frame refuses the out-of-range Bracer change.
        log = root / 'sent.jsonl'
        fake = root / 'ssh'
        fake.write_text('#!/usr/bin/env python3\nimport json,sys\nprint(json.dumps({"ready":1}),flush=True)\n'
                        'for line in sys.stdin:\n message=json.loads(line); request=message["request"]\n'
                        f' open({str(log)!r},"a").write(json.dumps(request)+"\\n")\n'
                        ' ok=request["arg"].get("side")!=9\n'
                        ' print(json.dumps({"seq":message["seq"],"reply":{"ok":ok,**({} if ok else '
                        '{"error":"Choose a place on the arm"})}}),flush=True)\n')
        fake.chmod(0o700)
        bridges = [Mock(), Mock()]
        window = SimpleNamespace(frame_host=HOST, _offline_frame=store, message=Mock(),
                                 frame_bridge=bridges[0], preview_bridge=bridges[1])
        sync = OfflineSync(None)
        sync.window = window
        link = window._frame_link = FrameLink()
        link.PROGRAM = str(fake)
        self.addCleanup(lambda: (link.stop(), app.sendPostedEvents(None, QEvent.Type.DeferredDelete.value)))
        sync.start()
        deadline = time.monotonic() + 20
        while store.pending and time.monotonic() < deadline:
            app.processEvents()
            time.sleep(.01)
        app.processEvents()
        sent = [json.loads(line) for line in log.read_text().splitlines()]
        self.assertEqual([(item['action'], item['arg']) for item in sent], [
            ('set_icon_size', {'size': 'small'}), ('panel_action', {'action': 'wrist', 'side': 9}),
            ('set_hide_over_pc_tabs', {'enabled': False})])
        self.assertEqual(store.pending, [])
        self.assertIn('did not take 1 of 3 changes', window.message.setText.call_args.args[0])
        self.assertIn('Choose a place on the arm', window.message.setText.call_args.args[0])
        for bridge in bridges:
            bridge.refresh.assert_called_once()


if __name__ == '__main__':
    unittest.main()

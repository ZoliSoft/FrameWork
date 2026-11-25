"""Frame Controls while the Frame is away: the remembered state, queued Panel and Bracer changes,
and sending them when it answers again."""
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
        for name in ('_queue', '_deliver', '_deliver_remembered', '_finished', 'request'):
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
        process = Mock()
        self.bridge.pending.add(process)
        self.bridge._finished(process, 2147483647, 255, 'get_state', {'action': 'get_state'})
        self.assertFalse(self.window._frame_online)
        script = self.scripts()[0]
        self.assertIn('FrameWorkUI.receiveState(', script)
        self.assertIn('"bracer": null', script)
        self.window._set_frame_status.assert_not_called()
        # A change whose SSH failed (the Frame went away just now) waits rather than failing.
        self.page.reset_mock()
        process = Mock()
        self.bridge.pending.add(process)
        self.bridge._finished(process, 9, 255, 'set_icon_size', {'action': 'set_icon_size', 'arg': {'size': 'small'}})
        self.assertEqual(self.store.pending, [{'action': 'set_icon_size', 'arg': {'size': 'small'}}])
        self.assertIn('FrameWorkUI.receive(9,', self.scripts()[0])

    def test_a_fresh_state_shows_changes_still_to_be_sent(self):
        self.store.remember(HOST, frame_state())
        self.store.queue(HOST, 'set_icon_size', {'size': 'small'})
        self.bridge._deliver(2147483647, {'ok': True, 'value': frame_state()})
        self.assertIn('"icon_size": "small"', self.scripts()[0])
        self.assertEqual(self.store.state['config']['modules']['dock_folders']['icon_size'], 'medium')


class OfflineSyncTests(unittest.TestCase):
    def test_queued_changes_are_sent_in_order_once_the_frame_answers(self):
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
        fake.write_text('#!/usr/bin/env python3\nimport json,sys\nrequest=json.loads(sys.stdin.readline())\n'
                        f'open({str(log)!r},"a").write(json.dumps(request)+"\\n")\n'
                        'ok=request["arg"].get("side")!=9\n'
                        'print(json.dumps({"ok":ok,**({} if ok else {"error":"Choose a place on the arm"})}))\n')
        fake.chmod(0o700)
        bridges = [Mock(), Mock()]
        window = SimpleNamespace(frame_host=HOST, _offline_frame=store, message=Mock(),
                                 frame_bridge=bridges[0], preview_bridge=bridges[1])
        sync = OfflineSync(None)
        sync.window = window
        sync.PROGRAM = str(fake)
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

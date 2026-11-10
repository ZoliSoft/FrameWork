"""SteamVR settings helper: allowlist, validation, defaults, child protocol, and routing."""
import asyncio
import json
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from framework import vrsettings
from framework.config import Store
from framework.server import FrameWork


class CatalogTests(unittest.TestCase):
    def setUp(self):
        self.store, self.calls = {('steamvr', 'dominantEye'): 1}, []
        def call(ops):
            self.calls.append(ops)
            out = []
            for section, key, kind, value in ops:
                if value is not None:
                    self.store[(section, key)] = value
                out.append({'value': self.store.get((section, key))})
            return out
        self.catalog = vrsettings.Catalog(vrsettings.FRAME_SETTINGS, call=call)

    def test_read_fills_defaults_in_one_call(self):
        values = self.catalog.read()
        self.assertEqual(values['dominant_eye'], 1)
        self.assertIs(values['dominant_eye_only'], False, 'unset setting reports its default')
        self.assertEqual(len(self.calls), 1, 'one child process for every setting')

    def test_write_validates_before_touching_steamvr(self):
        for name, value, message in (('steamvr', True, 'Unknown'), ('dominant_eye', 2, 'out of range'),
                                     ('eye_tracking', 1, 'on or off'), ('highlight_foveated', True, 'number')):
            with self.assertRaisesRegex(ValueError, message):
                self.catalog.write(name, value)
        self.assertEqual(self.calls, [])
        self.assertEqual(self.catalog.write('dominant_eye', 0), 0)
        self.assertEqual(self.calls[-1], [['steamvr', 'dominantEye', 'int', 0]])

    def test_pc_names_are_not_frame_settings(self):
        self.assertFalse(set(vrsettings.PC_SETTING_NAMES) & set(vrsettings.FRAME_SETTINGS))


class ChildProtocolTests(unittest.TestCase):
    def test_call_parses_last_line_and_errors(self):
        ops = [['steamvr', 'sharpening', 'bool', None]]
        def run(cmd, **_):
            self.assertEqual(cmd[-2:], ['--vr-settings', json.dumps(ops)])
            return SimpleNamespace(stdout='library noise\n[{"value": true}]\n')
        self.assertEqual(vrsettings.call(ops, run=run), [{'value': True}])
        with self.assertRaisesRegex(RuntimeError, 'not running'):
            vrsettings.call(ops, run=lambda *a, **k: SimpleNamespace(stdout='{"error": "SteamVR is not running"}'))
        with self.assertRaisesRegex(RuntimeError, 'did not answer'):
            vrsettings.call(ops, run=lambda *a, **k: SimpleNamespace(stdout='[]'))


class TrackedTests(unittest.TestCase):
    def test_child_call_and_cleaning(self):
        raw = [{'index': 0, 'class': 'headset', 'connected': True, 'role': 0, 'model': 'Steam Frame', 'serial': 'S',
                'maker': 'Valve', 'type': 'frame_hmd', 'battery': 100, 'charging': True},
               {'index': 1, 'class': 'controller', 'connected': True, 'role': 1, 'model': 'Roy_Left', 'serial': 'L',
                'battery': 140, 'charging': 'yes'},
               {'index': 2, 'class': 'display_redirect'}, 'junk']
        def run(cmd, **_):
            self.assertEqual(cmd[-1], '--vr-devices')
            return SimpleNamespace(stdout=json.dumps(raw))
        cleaned = vrsettings.clean_tracked(vrsettings.tracked(run=run), 'frame')
        self.assertEqual([(d['class'], d['side'], d['battery'], d['charging']) for d in cleaned],
                         [('headset', None, 100, True), ('controller', 'left', None, False)])
        self.assertEqual(vrsettings.clean_tracked({'error': 1}, 'pc'), [])
        with self.assertRaisesRegex(RuntimeError, 'not running'):
            vrsettings.tracked(run=lambda *a, **k: SimpleNamespace(stdout='{"error": "SteamVR is not running"}'))


class RoutingTests(unittest.IsolatedAsyncioTestCase):
    async def test_frame_settings_stay_local_and_pc_settings_go_to_the_companion(self):
        with tempfile.TemporaryDirectory() as tmp:
            app = FrameWork(Store(Path(tmp) / 'layout.json'))
            app.publish = lambda: asyncio.sleep(0)
            local, remote = [], []
            app.frame_vr.call = lambda ops: (local.append(ops), [{'value': op[3]} for op in ops])[1]
            app.pc.paired = lambda: True
            def pc_call(method, path, body=None):
                remote.append((method, path, body))
                return {'vr': {'values': {}}}
            app.pc.call = pc_call
            streaming = {'active': False, 'links': 0}
            async def streaming_active():
                return dict(streaming)
            app.streaming_active = streaming_active
            await app.rpc('main', {'action': 'set_vr_setting', 'arg': {'name': 'eye_tracking', 'value': False}})
            self.assertEqual(local[0], [['steamvr', 'allowEyeTracking', 'bool', False]])
            self.assertNotIn(('POST', '/vr-setting'), [r[:2] for r in remote])
            for name, value in (('foveated_angle', 4), ('multilink', False), ('foveated_sharpening', False)):
                with self.assertRaisesRegex(ValueError, 'Start streaming'):
                    await app.rpc('main', {'action': 'set_vr_setting', 'arg': {'name': name, 'value': value}})
            self.assertFalse([ops for ops in local if any(op[1] == 'sharpening' and op[3] is not None for op in ops)],
                             'streaming settings are not written while not streaming')
            streaming['active'] = True
            await app.rpc('main', {'action': 'set_vr_setting', 'arg': {'name': 'foveated_angle', 'value': 4}})
            self.assertIn(('POST', '/vr-setting', {'name': 'foveated_angle', 'value': 4}), remote)
            with self.assertRaisesRegex(ValueError, 'Unknown setting'):
                await app.rpc('main', {'action': 'set_vr_setting', 'arg': {'name': 'steamvr/x', 'value': 1}})
            self.assertEqual(await app.rpc('main', {'action': 'streaming_status', 'arg': {}}),
                             {'active': True, 'links': 0}, 'the desktop reads the same streaming state')

    async def test_pc_streaming_settings_are_remembered_for_when_the_pc_is_offline(self):
        with tempfile.TemporaryDirectory() as tmp:
            app = FrameWork(Store(Path(tmp) / 'layout.json'))
            app.publish = lambda: asyncio.sleep(0)
            app.frame_vr.call = lambda ops: [{'value': op[3]} for op in ops]
            app.pc.paired = lambda: True
            async def streaming_active():
                return {'active': False, 'links': 0}
            app.streaming_active = streaming_active
            online = {'multilink': True, 'foveated_angle': 4, 'osc': True, 'bogus': 'x'}
            app.pc.call = lambda method, path, body=None: {'capture': {'state': 'idle'}, 'vr': {'values': dict(online)}}
            status = await app.rpc('main', {'action': 'tweaks_status', 'arg': {}})
            self.assertNotIn('pc_vr_saved', status, 'live values need no saved copy')
            def offline(method, path, body=None):
                raise ConnectionError('PC companion unreachable')
            app.pc.call = offline
            reloaded = FrameWork(Store(Path(tmp) / 'layout.json'))  # survives a FrameWork restart
            reloaded.pc.paired, reloaded.pc.call = (lambda: True), offline
            reloaded.frame_vr.call = app.frame_vr.call
            reloaded.streaming_active = streaming_active
            status = await reloaded.rpc('main', {'action': 'tweaks_status', 'arg': {}})
            self.assertEqual(status['pc_vr_saved']['values'], {'multilink': True, 'foveated_angle': 4, 'osc': True})
            self.assertFalse(status['streaming']['active'])

    async def test_frame_settings_remain_available_when_steamvr_stops(self):
        async def inline(function, *args, **kwargs):
            return function(*args, **kwargs)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'layout.json'
            app = FrameWork(Store(path))
            values = {'eye_tracking': False, 'dominant_eye': 0, 'foveated_sharpening': True}
            app.frame_vr.read = lambda: dict(values)
            with patch('framework.server.asyncio.to_thread', inline):
                self.assertEqual((await app.frame_vr_settings())['values'], values)
            reloaded = FrameWork(Store(path))
            def unavailable():
                raise RuntimeError('SteamVR is not running')
            reloaded.frame_vr.read = unavailable
            with patch('framework.server.asyncio.to_thread', inline):
                self.assertIsNone((await reloaded.frame_vr_settings())['values'])
            self.assertEqual(reloaded.frame_vr_saved['values'], values)


if __name__ == '__main__':
    unittest.main()

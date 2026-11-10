"""Control Strip: config, module gating, the cached status RPC and collapse."""
import asyncio
import copy
import tempfile
import unittest
from pathlib import Path

from framework import config
from framework.config import Store
from framework.server import FrameWork


class ConfigTests(unittest.TestCase):
    def test_default_validation_and_older_layouts(self):
        data = config.default()
        self.assertEqual(data['modules']['control_strip'], {'enabled': True, 'collapsed': False, 'hide_tray': True})
        config.validate(data)
        older = copy.deepcopy(data); del older['modules']['control_strip']
        config.validate(older)
        for bad in ({'enabled': 'yes'}, {'enabled': True, 'collapsed': 1}, {'enabled': True, 'extra': 1},
                    {'enabled': True, 'hide_tray': 'no'}, []):
            broken = copy.deepcopy(data); broken['modules']['control_strip'] = bad
            with self.assertRaisesRegex(ValueError, 'Control Strip'):
                config.validate(broken)


class RpcTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.app = FrameWork(Store(Path(self.tmp.name) / 'layout.json'))
        self.app.publish = lambda: asyncio.sleep(0)
        self.reads = []
        async def frame_vr():
            self.reads.append('frame')
            return {'values': {'eye_tracking': True}}
        async def pc_status():
            return {'paired': True, 'status': {'vr': {'values': {'multilink': False}}}}
        async def devices_state(tracked=True):
            self.assertFalse(tracked, 'the strip never reads tracked devices')
            return {'available': True, 'enabled': True, 'paired': [{'connected': True}, {'connected': False}]}
        self.app.frame_vr_settings = frame_vr
        self.app.pc_status = pc_status
        self.app.devices.state = devices_state
        self.radio_calls = []
        async def radio_state():
            self.reads.append('radios')
            return {'wifi': True, 'airplane': False}
        async def radio_set(name, enabled):
            self.radio_calls.append((name, enabled))
        self.app.radios.state = radio_state
        self.app.radios.set = radio_set
        self.js = []
        async def send_js(which, expression, require_truthy=False):
            self.js.append((which, expression))
            return True
        self.app.send_js = send_js

    async def asyncTearDown(self):
        self.tmp.cleanup()

    async def test_status_follows_enabled_modules_and_is_cached(self):
        status = await self.app.rpc('main', {'action': 'strip_status'})
        self.assertEqual(status['bluetooth'], {'available': True, 'enabled': True, 'connected': 1})
        self.assertEqual(status['radios'], {'wifi': True, 'airplane': False})
        self.assertNotIn('eye_tracking', status)
        self.assertNotIn('multilink', status)
        self.assertNotIn('health', status, 'the streaming button replaces the health chip')
        self.assertEqual(status['stream_links'], 0)
        self.assertIn('percent', status['battery'])
        await self.app.rpc('main', {'action': 'strip_status'})
        self.assertEqual(len(self.reads), 1, 'polls within a few seconds reuse the reading')
        await self.app.rpc('main', {'action': 'strip_status', 'arg': {'fresh': True}})
        self.assertEqual(len(self.reads), 2, 'after an action the strip rereads at once')
        for module in ('tweaks', 'devices', 'diagnostics'):
            await self.app.rpc('main', {'action': 'set_module_enabled', 'arg': {'module_id': module, 'enabled': False}})
        status = await self.app.rpc('main', {'action': 'strip_status', 'arg': {'fresh': True}})
        self.assertEqual(set(status), {'battery', 'radios', 'tray', 'stream_links'}, 'controls for turned-off modules are not shown')

    async def test_tray_report_actions_and_hiding(self):
        await self.app.rpc('bar', {'action': 'tray', 'arg': {
            'room_view': {'present': True, 'active': True, 'label': '', 'icon': [{'d': 'M1 1L2 2Z', 'evenodd': True}, {'d': '<script>'}]},
            'streaming': {'present': True, 'label': 'Streaming from PC'},
            'launcher': {'present': True}, 'playspace': 'junk'}})
        self.assertEqual(self.app.tray, {'room_view': {'present': True, 'active': True, 'label': '',
                                                       'icon': [{'d': 'M1 1L2 2Z', 'evenodd': True}]},
                                         'streaming': {'present': True, 'active': False, 'label': 'Streaming from PC', 'icon': []}},
                         'only SVG path data is kept from the page')
        status = await self.app.rpc('main', {'action': 'strip_status'})
        self.assertTrue(status['tray']['room_view']['active'])
        await self.app.rpc('main', {'action': 'strip_action', 'arg': {'name': 'room_view'}})
        self.assertEqual(self.js[-1], ('bar', 'window.FrameWorkBar&&FrameWorkBar.pressTray("room_view")'))
        await self.app.rpc('main', {'action': 'strip_action', 'arg': {'name': 'wifi', 'enabled': False}})
        self.assertEqual(self.radio_calls, [('wifi', False)])
        with self.assertRaisesRegex(ValueError, 'Invalid Control Strip action'):
            await self.app.rpc('main', {'action': 'strip_action', 'arg': {'name': 'launch_program'}})
        with self.assertRaises(Exception):
            await self.app.rpc('bar', {'action': 'strip_action', 'arg': {'name': 'wifi', 'enabled': False}})
        self.assertIn('"hide_tray": true', self.app.bar_state_js())
        await self.app.rpc('main', {'action': 'set_strip_hide_tray', 'arg': {'enabled': False}})
        self.assertIn('"hide_tray": false', self.app.bar_state_js())
        await self.app.rpc('main', {'action': 'set_strip_hide_tray', 'arg': {'enabled': True}})
        await self.app.rpc('main', {'action': 'set_module_enabled', 'arg': {'module_id': 'control_strip', 'enabled': False}})
        self.assertIn('"hide_tray": false', self.app.bar_state_js(), 'tray buttons come back when the strip is off')

    async def test_collapse_and_module_toggle(self):
        state = await self.app.rpc('main', {'action': 'set_strip_collapsed', 'arg': {'collapsed': True}})
        self.assertTrue(state['config']['modules']['control_strip']['collapsed'])
        with self.assertRaisesRegex(ValueError, 'Invalid Control Strip'):
            await self.app.rpc('main', {'action': 'set_strip_collapsed', 'arg': {'collapsed': 'yes'}})
        await self.app.rpc('main', {'action': 'set_module_enabled', 'arg': {'module_id': 'control_strip', 'enabled': False}})
        with self.assertRaisesRegex(ValueError, 'disabled'):
            await self.app.rpc('main', {'action': 'strip_status'})
        with self.assertRaises(Exception):
            await self.app.rpc('bar', {'action': 'strip_status'})



@unittest.skipUnless(__import__('shutil').which('node'), 'node is required to run the Steam-side script')
class RadioScriptTests(unittest.TestCase):
    def test_reads_and_sets_through_steam(self):
        import json, subprocess
        from framework import radios
        fake = r"""
const calls = [];
const network = {m_bWifiEnabled: true, SetWifiEnabled() {}};
const system = {AirplaneModeEnabled: {Value: false}, SetAirplaneMode() {}};
const modules = {
  1: {src: 'SetWifiEnabled(Re){SteamClient.System.Network.SetWifiEnabled(Re)}', exports: {OQ: {Get: () => network}}},
  2: {src: 'get AirplaneModeEnabled(){return 1}', exports: {mG: {Get: () => system}}},
  3: {src: 'nothing', exports: {}}};
const req = id => modules[id].exports;
req.m = Object.fromEntries(Object.entries(modules).map(([id, m]) => [id, {toString: () => m.src}]));
const window = {webpackChunksteamui: {push([, , init]) { init(req); }}};
const SteamClient = {System: {SetAirplaneMode: v => calls.push(['airplane', v]),
  Network: {SetWifiEnabled: v => calls.push(['wifi', v])}}};
Function.prototype.toString = new Proxy(Function.prototype.toString, {apply(target, self, args) {
  return self && typeof self === 'object' ? self.toString() : Reflect.apply(target, self, args); }});
const out = [eval(%s), eval(%s), eval(%s)];
console.log(JSON.stringify({out, calls}));
""" % (json.dumps(radios.STATE), json.dumps(radios.SET % ('false', '"wifi"')), json.dumps(radios.SET % ('true', '"airplane"')))
        result = subprocess.run(['node', '-e', fake], capture_output=True, text=True, timeout=20)
        self.assertEqual(result.returncode, 0, result.stderr)
        data = json.loads(result.stdout)
        self.assertEqual(json.loads(data['out'][0]), {'wifi': True, 'airplane': False})
        self.assertEqual(data['out'][1:], ['ok', 'ok'])
        self.assertEqual(data['calls'], [['wifi', False], ['airplane', True]])

    def test_validation(self):
        from framework.radios import Radios
        sent = []
        async def evaluate(expr):
            sent.append(expr)
            return 'ok'
        r = Radios(evaluate)
        for name, value in (('bluetooth', True), ('wifi', 'off')):
            with self.assertRaises(ValueError):
                asyncio.run(r.set(name, value))
        self.assertEqual(sent, [])


if __name__ == '__main__':
    unittest.main()

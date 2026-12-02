"""Finding Steam's stores in its heap (Steam's Vite build, December 2026), and the guard and retry
around it."""
import asyncio
import json
import shutil
import subprocess
import unittest
from unittest import mock

from framework import radios, steam_modules

# Every live object, as Runtime.queryObjects hands it over: classes, their instances, service
# calls (two copies of one, the first without a transport), and things that must not trip it.
FAKE_HEAP = r"""
const window = {};
const transport = {SendMsg: async (name, body) => ({name, body})};
class Network { static Get() { return Network.s ||= new Network(); } constructor() { this.m_bWifiEnabled = true; }
  SetWifiEnabled(on) {} }
class System { static Get() { return System.s ||= new System(); } constructor() { this.m_bAirplaneMode = false; }
  get AirplaneModeEnabled() { return {Value: this.m_bAirplaneMode}; } SetAirplaneMode(on) {} }
class Discovery { RequestDiscovery() {} RequestLoginAdvertise() {} }
class Toasts { MarkAllItemsRead() {} MarkItemHidden() {} }
class Rollups { constructor() { this.m_rgNotificationRollups = []; } MarkAllItemsRead() {} MarkItemHidden() {} }
const Bridge = class { m_SteamVR_ClientMethods = {DashboardTabClicked() {}}; get SteamVR() { return this.m_SteamVR_ClientMethods; } };
class Movies { DownloadMovie() {} GetStartupMovies() {} RemoveMovieFromDisk() {} GenerateStartupMovieData() {} }
function a(e,t){return t||=null,t==null?Promise.reject(`Transport Error: no transport is available for request`):t.SendMsg(`BluetoothManager.GetState#1`,e)}
function b(e,t){return t||=transport,t==null?Promise.reject(`Transport Error`):t.SendMsg(`BluetoothManager.GetState#1`,e)}
function c(e,t){return t||=transport,t.SendMsg(`BluetoothManager.Pair#1`,e)}
function d(e,t){return t||=transport,t.SendMsg(`SteamInputManager.GetControllerList#1`,e)}
function J9(e,t){let n=new J.BinaryWriter;return SteamClient.Settings.SetSetting(n)}
const hostile = new Proxy(function () {}, {get() { throw Error('no'); }, getPrototypeOf() { throw Error('no'); }});
const heap = [Network, System, Discovery, Toasts, Rollups, Bridge, Movies, a, b, c, d, J9, hostile,
  new Toasts(), new Rollups(), new Discovery(), new Bridge(), new Movies(), {MEDIA_CDN_COMMUNITY_URL: 'https://cdn/'},
  {unrelated: 1}, [1, 2], null, 'text', 7];
const find = new Function('window', 'return ' + FIND)(window);
"""


def run_node(script):
    result = subprocess.run(['node', '-e', script], capture_output=True, text=True, timeout=20)
    if result.returncode:
        raise AssertionError(result.stderr)
    return json.loads(result.stdout)


@unittest.skipUnless(shutil.which('node'), 'node is required to run the Steam-side script')
class FindTests(unittest.TestCase):
    def test_finds_every_store_by_what_it_does(self):
        out = run_node(FAKE_HEAP.replace('FIND)', json.dumps(steam_modules.FIND) + ')') + r"""
(async () => {
  const before = eval(%s);
  const found = JSON.parse(find.call(heap, %s));
  const S = window.__fwSteam;
  const state = JSON.parse(eval(%s));
  const reply = await S.bluetooth.GetState({});
  console.log(JSON.stringify({before, found, state, reply, pair: typeof S.bluetooth.Pair,
    picks: [S.btStore instanceof Discovery, S.notifications instanceof Rollups, S.movies instanceof Movies,
            S.vr === new Bridge().SteamVR || typeof S.vr.DashboardTabClicked, S.setSetting === J9, S.cdn]}));
})();
""" % (json.dumps('(() => {' + steam_modules.guard('network') + ' return "ran"; })()'),
       json.dumps(list(steam_modules.NAMES)), json.dumps(radios.STATE)))
        self.assertEqual(out['before'], steam_modules.NEED, 'a script waits until the stores are looked for')
        self.assertEqual(out['found'], list(steam_modules.NAMES))
        self.assertEqual(json.loads(out['state']) if isinstance(out['state'], str) else out['state'],
                         {'wifi': True, 'airplane': False})
        self.assertEqual(out['reply'], {'name': 'BluetoothManager.GetState#1', 'body': {}},
                         'a copy of the call without a transport is skipped')
        self.assertEqual(out['pair'], 'function')
        self.assertEqual(out['picks'], [True, True, True, 'function', True, 'https://cdn/'],
                         'the notification store that holds the rollups, not the toast store')

    def test_missing_stores_are_not_looked_for_again_for_ten_minutes(self):
        out = run_node(FAKE_HEAP.replace('FIND)', json.dumps(steam_modules.FIND) + ')') + r"""
const guarded = %s;
find.call([Network], %s);
const first = eval(guarded);
window.__fwSteamMissed.movies -= %d;
console.log(JSON.stringify({first, network: !!window.__fwSteam.network, movies: window.__fwSteam.movies,
  later: eval(guarded)}));
""" % (json.dumps('(() => {' + steam_modules.guard('network', 'movies') + ' return "ran"; })()'),
       json.dumps(list(steam_modules.NAMES)), steam_modules.RETRY_MS + 1))
        self.assertEqual(out['first'], 'ran')
        self.assertTrue(out['network'])
        self.assertIsNone(out['movies'])
        self.assertEqual(out['later'], steam_modules.NEED)


class RunTests(unittest.IsolatedAsyncioTestCase):
    async def test_locates_then_runs_again(self):
        replies = [steam_modules.NEED, 'value']
        seen = []

        async def evaluate(expression):
            seen.append(expression)
            return replies.pop(0)
        with mock.patch.object(steam_modules, 'locate', mock.AsyncMock(return_value=[])) as locate:
            self.assertEqual(await steam_modules.run(evaluate, 'script', names=('network',)), 'value')
        locate.assert_awaited_once_with(('network',))
        self.assertEqual(seen, ['script', 'script'])

    async def test_found_stores_cost_nothing_extra(self):
        async def evaluate(expression):
            return 'value'
        with mock.patch.object(steam_modules, 'locate', mock.AsyncMock()) as locate:
            self.assertEqual(await steam_modules.run(evaluate, 'script'), 'value')
        locate.assert_not_awaited()

    def test_guard_rejects_unknown_names(self):
        with self.assertRaises(ValueError):
            steam_modules.guard('webpack')


if __name__ == '__main__':
    unittest.main()

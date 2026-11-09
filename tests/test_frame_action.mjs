import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';

const source = readFileSync(new URL('../framework/programs.py', import.meta.url), 'utf8');
const script = source.match(/FRAME_ACTION = """([\s\S]*?)"""/)[1];
const run = (store, overlay) => {
  const window = {vrFrameStore: store};
  return new Function('window', 'return ' + script.replace('%s', JSON.stringify(overlay)).replace('%s', 'false'))(window);
};

test('focuses a program window found only through its overlay keys', () => {
  let focused = null;
  const frame = id => ({tab: {icon: {enum: 15}}, steamUIVROverlayKeysInPages: {0: id}, FocusMainPanel() { focused = id; }});
  const store = {frames: [frame('gamescope.a'), frame('gamescope.b')]};
  assert.equal(run(store, 'gamescope.b'), 'ok');
  assert.equal(focused, 'gamescope.b');
  assert.equal(run(store, 'gamescope.c'), 'missing');
});

test('prefers the tab icon overlay match', () => {
  let focused = null;
  const store = {frames: [
    {tab: {icon: {enum: 14}}, steamUIVROverlayKeysInPages: {0: 'local.panel'}, FocusMainPanel() { focused = 'keys'; }},
    {tab: {icon: {overlay: 'local.panel'}}, FocusMainPanel() { focused = 'icon'; }}]};
  assert.equal(run(store, 'local.panel'), 'ok');
  assert.equal(focused, 'icon');
});

test('selects the tab through Steam\'s SteamVR bridge like the taskbar does', async () => {
  const clicked = [];
  let focused = false;
  const bridge = {SteamVR: {DashboardTabClicked: arg => { clicked.push(arg); return Promise.resolve(); }}};
  const window = {
    vrFrameStore: {frames: [{tab: {tab_id: 17}, steamUIVROverlayKeysInPages: {0: 'gamescope.b'},
      FocusMainPanel() { focused = true; }}]},
    webpackChunksteamui: {push([, , init]) {
      const req = id => ({2: {x: 1, p: bridge}})[id];
      req.m = {1() { return 'other'; }, 2() { return 'm_SteamVR_ClientMethods'; }};
      init(req);
    }},
  };
  const run = () => new Function('window', 'return ' + script.replace('%s', '"gamescope.b"').replace('%s', 'false'))(window);
  assert.equal(run(), 'ok');
  assert.deepEqual(clicked, [{tab_id: 17}]);
  assert.equal(window.__fwSteamVR, bridge.SteamVR, 'bridge cached for later calls');
  assert.equal(run(), 'ok');
  assert.equal(clicked.length, 2);
  await Promise.resolve();
  assert.equal(focused, false);
});

test('falls back to FocusMainPanel when the tab click is rejected', async () => {
  let focused = false;
  const window = {
    __fwSteamVR: {DashboardTabClicked: () => Promise.reject(new Error('no'))},
    vrFrameStore: {frames: [{tab: {tab_id: 3}, steamUIVROverlayKeysInPages: {0: 'g'}, FocusMainPanel() { focused = true; }}]},
  };
  new Function('window', 'return ' + script.replace('%s', '"g"').replace('%s', 'false'))(window);
  await new Promise(r => setTimeout(r, 0));
  assert.equal(focused, true);
});

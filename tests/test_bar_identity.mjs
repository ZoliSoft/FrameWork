import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';

const source = readFileSync(new URL('../modules/dock_folders/bar.js', import.meta.url), 'utf8');
const start = source.indexOf('  function describe(node, img) {');
const end = source.indexOf('  function candidateNode(', start);
assert.ok(start >= 0 && end > start);
const describe = new Function('window', 'document',
  'const protectedLabels = new Set();\n' + source.slice(start, end) + '\nreturn describe;')(
    {}, { baseURI: 'https://steam.local/' });

function thumbnail(key, cachebust) {
  const src = '/overlays/thumbnail?key=' + encodeURIComponent(key) +
    '&cachebust=' + encodeURIComponent(cachebust);
  return { getAttribute: name => name === 'src' ? src : '' };
}

const button = { getAttribute: () => '', querySelector: () => null };

test('running overlay identity ignores thumbnail refreshes', () => {
  const first = describe(button, thumbnail('com.example.AuxButton', '1700000000000'));
  const refreshed = describe(button, thumbnail('com.example.AuxButton', '1700000000001'));
  assert.deepEqual(first, refreshed);
  assert.equal(first.key, 'overlay:com.example.AuxButton');
  assert.equal(first.icon, '/overlays/thumbnail?key=com.example.AuxButton');
  assert.match(first.label, /Aux Button/);
});

test('separate overlay keys remain distinct; thumbnails without keys are rejected', () => {
  const aux = describe(button, thumbnail('com.example.aux', '1'));
  const perf = describe(button, thumbnail('com.example.perf', '1'));
  assert.notEqual(aux.key, perf.key);
  assert.equal(describe(button, thumbnail('', '1')), null);
});

test('running windows use the Steam tab title, so programs can be matched', () => {
  const fiber = {memoizedProps:{}, return:{memoizedProps:{tab:{display_name:'New Tab - Chromium',
    icon:{overlay:'gamescope.gamescope-0.window.168'}}}}};
  const node = {getAttribute: () => '', querySelector: () => null, __reactFiber$abc: fiber};
  const item = describe(node, thumbnail('gamescope.gamescope-0.window.168', '1'));
  assert.equal(item.key, 'overlay:gamescope.gamescope-0.window.168');
  assert.equal(item.label, 'New Tab - Chromium');
});

test('a program window without a thumbnail is identified by its tab overlay key', () => {
  const fiber = {memoizedProps:{tab:{display_name:'New Tab - Chromium', icon:{overlay:'gamescope.gamescope-0.window.168'}}}};
  const node = {getAttribute: () => '', querySelector: () => null, __reactFiber$abc: fiber};
  const item = describe(node, null);
  assert.deepEqual({...item}, {key:'overlay:gamescope.gamescope-0.window.168', label:'New Tab - Chromium', icon:''});
});

test('paired Computer Streaming tabs get stable Desktop and Steam identities', () => {
  const tabNode = (name, id) => ({getAttribute:() => '', querySelector:() => null,
    __reactFiber$tab:{memoizedProps:{tab:{display_name:name, icon:{}, tab_id:id,
      associated_frame_id:id - 2}}}});
  const desktop = tabNode('Desktop', 101), steam = tabNode('Steam', 100);
  const streamingDescribe = new Function('nodes', 'window', 'document',
    'const appStrip = {querySelectorAll: () => nodes};\n' +
    'const protectedLabels = new Set(["desktop", "steam"]);\n' +
    source.slice(start, end) + '\nreturn describe;')(
      [desktop, steam], {}, {baseURI:'https://steam.local/'});
  assert.deepEqual(streamingDescribe(desktop, null),
    {key:'stream:desktop',label:'Computer Desktop',icon:''});
  assert.deepEqual(streamingDescribe(steam, null),
    {key:'stream:steam',label:'Computer Steam',icon:''});
  const unrelated = tabNode('Steam', 500);
  assert.equal(streamingDescribe(unrelated, null), null);
});

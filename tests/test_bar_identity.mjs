import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';

const source = readFileSync(new URL('../modules/dock_folders/bar.js', import.meta.url), 'utf8');
const start = source.indexOf('  function describe(node, img) {');
const end = source.indexOf('  function candidateNode(', start);
assert.ok(start >= 0 && end > start);
const streamTabs = source.match(/^  const STREAM_TABS = .*$/m)[0];
const describe = new Function('window', 'document',
  'const protectedLabels = new Set();\n' + streamTabs + '\n' + source.slice(start, end) + '\nreturn describe;')(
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

const tabNode = (name, id, frame = id - 2, overlay) => ({getAttribute:() => '', querySelector:() => null,
  __reactFiber$tab:{memoizedProps:{tab:{display_name:name, icon:overlay ? {overlay} : {enum:15},
    tab_id:id, associated_frame_id:frame}}}});
function onBar(nodes) {
  return new Function('nodes', 'window', 'document',
    'const appStrip = {querySelectorAll: () => nodes};\n' +
    'const protectedLabels = new Set(["desktop", "steam", "library", "settings"]);\n' + streamTabs + '\n' +
    source.slice(start, end) + '\nreturn describe;')(nodes, {}, {baseURI:'https://steam.local/'});
}

test('paired Computer Streaming tabs (Steam before November 2026) keep Desktop and Steam identities', () => {
  const desktop = tabNode('Desktop', 101), steam = tabNode('Steam', 100);
  const describeOn = onBar([desktop, steam]);
  assert.deepEqual(describeOn(desktop, null), {key:'stream:desktop',label:'Computer Desktop',icon:''});
  assert.deepEqual(describeOn(steam, null), {key:'stream:steam',label:'Computer Steam',icon:''});
  assert.equal(describeOn(tabNode('Steam', 500), null), null);
});

test('the PC\'s Desktop, Library and Settings tabs (November 2026 Steam) are all recognised', () => {
  // Tab and frame IDs as the Frame reported them on 2026-11-13, beside the Frame's own tabs.
  const local = tabNode('Steam', 766700003, 766700001), knock = tabNode('KnockThru', 766700004, 766700002, 'local.knockthru.panel');
  const desktop = tabNode('Desktop', 3597383652, 3597383650);
  const library = tabNode('Library', 3597383650, 3597383648);
  const settings = tabNode('Settings', 3597383651, 3597383649);
  const describeOn = onBar([local, knock, desktop, library, settings]);
  assert.deepEqual(describeOn(desktop, null), {key:'stream:desktop',label:'Computer Desktop',icon:''},
    'the same key as before, so saved Desktop tiles keep working');
  assert.deepEqual(describeOn(library, null), {key:'stream:library',label:'Computer Library',icon:''});
  assert.deepEqual(describeOn(settings, null), {key:'stream:settings',label:'Computer Settings',icon:''});
  assert.equal(describeOn(local, null), null, 'the Frame\'s own Steam tab is not the PC\'s');
});

test('a lone tab, a gap in the IDs, or an overlay tab is not taken for the PC', () => {
  const lone = tabNode('Desktop', 900);
  assert.equal(onBar([lone])(lone, null), null);
  const a = tabNode('Desktop', 900), b = tabNode('Library', 903);
  assert.equal(onBar([a, b])(a, null), null, 'not adjacent');
  const c = tabNode('Desktop', 900), d = tabNode('Desktop', 901);
  assert.equal(onBar([c, d])(c, null), null, 'two tabs of the same name are not the PC set');
  const e = tabNode('Desktop', 900), f = tabNode('Library', 901, 899, 'com.example.library');
  assert.equal(onBar([e, f])(e, null), null, 'an overlay app named Library is not a PC tab');
});

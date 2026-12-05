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
  assert.deepEqual(describeOn(desktop, null), {key:'stream:desktop',label:'PC Desktop',icon:''});
  assert.deepEqual(describeOn(steam, null), {key:'stream:library',label:'PC Library',icon:''});
  assert.equal(describeOn(tabNode('Steam', 500), null), null);
});

test('the PC\'s Desktop, Library and Settings tabs (November 2026 Steam) are all recognised', () => {
  // Tab and frame IDs as the Frame reported them on 2026-11-13, beside the Frame's own tabs.
  const local = tabNode('Steam', 766700003, 766700001), knock = tabNode('KnockThru', 766700004, 766700002, 'local.knockthru.panel');
  const desktop = tabNode('Desktop', 3597383652, 3597383650);
  const library = tabNode('Library', 3597383650, 3597383648);
  const settings = tabNode('Settings', 3597383651, 3597383649);
  const describeOn = onBar([local, knock, desktop, library, settings]);
  assert.deepEqual(describeOn(desktop, null), {key:'stream:desktop',label:'PC Desktop',icon:''},
    'the same key as before, so saved Desktop tiles keep working');
  assert.deepEqual(describeOn(library, null), {key:'stream:library',label:'PC Library',icon:''});
  assert.deepEqual(describeOn(settings, null), {key:'stream:settings',label:'PC Settings',icon:''});
  assert.equal(describeOn(local, null), null, 'the Frame\'s own Steam tab is not the PC\'s');
});

test('Stable SteamVR\'s Steam and numbered Desktop tabs (one per monitor) are the PC\'s', () => {
  // As the Frame read them on 2026-12-04, streaming from a Windows PC on Stable SteamVR.
  const local = tabNode('Steam', 1587500003, 1587500001), steam = tabNode('Steam', 2934483651, 2934483649);
  const one = tabNode('Desktop 1', 2934483652, 2934483650), two = tabNode('Desktop 2', 2934483653, 2934483651);
  const describeOn = onBar([local, steam, one, two]);
  assert.deepEqual(describeOn(steam, null), {key:'stream:library',label:'PC Library',icon:''});
  assert.deepEqual(describeOn(one, null), {key:'stream:desktop',label:'PC Desktop 1',icon:''},
    'Desktop 1 keeps the Desktop key, so tiles saved on a Beta stream still work');
  assert.deepEqual(describeOn(two, null), {key:'stream:desktop-2',label:'PC Desktop 2',icon:''});
  assert.equal(describeOn(local, null), null, 'the Frame\'s own Steam tab is not the PC\'s');
  const odd = tabNode('Desktop 1x', 700), next = tabNode('Steam', 701);
  assert.equal(onBar([odd, next])(odd, null), null);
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

// A fresh SteamVR stream can have only vector icons, with no program thumbnails.
test('app strip discovery accepts verified Steam tabs without any image', () => {
  const getStart=source.indexOf('  function getAppStrip('),getEnd=source.indexOf('  function describe(',getStart);
  const infoStart=source.indexOf('  function tabInfo('),infoEnd=source.indexOf('  function tabName(',infoStart);
  const get=new Function(source.slice(infoStart,infoEnd)+source.slice(getStart,getEnd)+'return getAppStrip;')();
  const pc=tabNode('Desktop',901),library=tabNode('Steam',900);
  const strip={hasAttribute:()=>false,getBoundingClientRect:()=>({width:255,height:80,right:505}),
    querySelectorAll:q=>q==='img'?[]:[pc,library]};
  const mount={getBoundingClientRect:()=>({left:600})};mount.parentElement={children:[strip,mount]};
  assert.equal(get(mount),strip);
  strip.querySelectorAll=()=>[];assert.equal(get(mount),null);
});

const iconsSource=source.slice(source.indexOf('  const CLOCK_TEXT ='),source.indexOf('  // Whether everything the Quick Access button',source.indexOf('  const CLOCK_TEXT =')));
function readSystemIcons(nodes){
  const document={querySelectorAll:()=>nodes};
  return new Function('document','trayProps',iconsSource+';return systemIcons();')(document,node=>node.props||null);
}
test('current Steam standalone VR volume button is recognised without Quick Access',()=>{
  const audio={props:{tooltip:'Volume'},closest:()=>null,querySelector:()=>({})};
  const out=readSystemIcons([audio]);assert.equal(out.audio.node,audio);assert.equal(out.menu,undefined);
});
test('historical Quick Access speaker drawing remains supported',()=>{
  const holder={parentElement:null},path={getAttribute:()=> 'M14.16 6L5.11 13.4H1V23.27'};
  const svg={parentElement:holder,querySelectorAll:()=>[path]};
  const menu={props:{tooltip:'Quick Access Menu'},closest:()=>null,querySelectorAll:selector=>selector==='svg'?[svg]:[]};
  holder.parentElement=menu;
  const out=readSystemIcons([menu]);assert.equal(out.audio.node,holder);assert.equal(out.menu,menu);
});
test('FrameWork audio controls are never hidden as Steam system icons',()=>{
  const audio={props:{tooltip:'Volume'},closest:()=>({}),querySelector:()=>({})};
  assert.equal(readSystemIcons([audio]).audio,undefined);
});
const quickAccess=(icons)=>{
  const menu={props:{tooltip:'Quick Access Menu'},closest:()=>null};
  const svgs=icons.map(([description,d,label])=>{
    const holder={parentElement:menu};
    if(description)holder.__reactFiber$x={memoizedProps:{description},return:null};
    if(label)holder.getAttribute=name=>name==='aria-label'?label:null;
    return {parentElement:holder,querySelectorAll:()=>[{getAttribute:()=>d}]};
  });
  menu.querySelectorAll=selector=>selector==='svg'?svgs:[];
  return {menu,holders:svgs.map(svg=>svg.parentElement)};
};
test("Steam's late-2026 speaker drawing is recognised",()=>{
  const {menu,holders}=quickAccess([['Power Settings','M-2 20C7 22'],['','M14.15 6.00818L14.16 6H14.15V6.00818Z'],['Internet Settings','M3 33H10.54']]);
  const out=readSystemIcons([menu]);
  assert.equal(out.audio.node,holders[1]);assert.equal(out.audio.inferred,undefined);assert.equal(out.unknown.length,0);
});
test('a redrawn status icon is found by elimination when it is the only one missing',()=>{
  const {menu,holders}=quickAccess([['Power Settings','M-2 20C7 22'],['','M9 9C1 2 3 4'],['Internet Settings','M3 33H10.54']]);
  const out=readSystemIcons([menu]);
  assert.equal(out.audio.node,holders[1]);assert.equal(out.audio.inferred,true);assert.equal(out.unknown.length,0);
});
test('elimination never guesses between several unrecognised icons',()=>{
  const {menu}=quickAccess([['Power Settings','M-2 20C7 22'],['','M9 9C1 2 3 4'],['','M1 1'],['Internet Settings','M3 33H10.54']]);
  const out=readSystemIcons([menu]);
  assert.equal(out.audio,undefined);assert.equal(out.unknown.length,2);
});
test('an icon whose label names it is recognised whatever its description says',()=>{
  const {menu,holders}=quickAccess([['','M0 0','Headset Battery 80%'],['','M1 1','Wi-Fi connected'],['','M2 2','Volume 40%']]);
  const out=readSystemIcons([menu]);
  assert.deepEqual([out.battery.node,out.wifi.node,out.audio.node],holders);
});

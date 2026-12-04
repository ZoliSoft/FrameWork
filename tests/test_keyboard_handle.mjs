import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

const source = readFileSync(new URL('../modules/customization/keyboard_handle.js', import.meta.url), 'utf8');

test('only the keyboard move handle follows width, with its hit target and original Steam placement', () => {
  function handle() {
    const attributes = {scale:'1 1 1', translation:'0 -0.66 0.01'};
    return {tagName:'VSG-TRANSFORM', isConnected:true, attributes, querySelector:() => ({}),
      getAttribute:key => attributes[key], setAttribute:(key, value) => { attributes[key] = value; }};
  }
  function mount(name, handle) {
    return {parentElement:{nextElementSibling:handle}, buildNode:() => [null, {properties:{mountable_id:'system.standalone::' + name}}]};
  }
  const dashboard = handle(), keyboard = handle();
  const mounts = [mount('valve.steam.gamepadui.main', dashboard), mount('valve.steam.gamepadui.keyboard', keyboard)];
  let width = 1, tick, changed;
  const context = vm.createContext({window:{}, document:{body:{}, querySelectorAll:() => mounts},
    VRHTML:{VROverlay:{FindOverlay:() => 17, GetWidthInMeters:() => width}},
    MutationObserver:class { constructor(callback) { changed = callback; } observe() {} disconnect() {} },
    queueMicrotask:fn => fn(), setInterval:fn => { tick = fn; return 1; }, clearInterval:() => { tick = null; }});
  const configure = vm.runInContext(source, context);
  configure({baseWidth:1});
  for (const ratio of [.5, 1, 2]) {
    width = ratio; tick(); tick();
    assert.equal(keyboard.attributes.scale, [ratio, ratio, ratio].join(' '));
    assert.equal(keyboard.attributes.translation, [0, -.66 * ratio, .01 * ratio].join(' '));
    assert.equal(dashboard.attributes.scale, '1 1 1');
  }
  keyboard.attributes.translation = '0 -0.76 0.01';
  tick();
  assert.equal(keyboard.attributes.translation, '0 -1.52 0.02');
  keyboard.isConnected = false;
  const replacement = handle();
  mounts.splice(1, 1, mount('valve.steam.gamepadui.keyboard', replacement));
  changed();
  assert.equal(keyboard.attributes.translation, '0 -0.76 0.01');
  assert.equal(replacement.attributes.scale, '2 2 2');
  configure(null);
  assert.equal(replacement.attributes.scale, '1 1 1');
  assert.equal(replacement.attributes.translation, '0 -0.66 0.01');
  assert.equal(tick, null);
});

test('the top of the visible move bar tracks the bottom of the keys through a live resize', () => {
  const attrs = {scale:'1 1 1', translation:'0 -0.66 0.01'};
  const panel = {getBoundingClientRect:() => ({width:800,bottom:160}),
    buildNode:() => [null,{properties:{width:.64}}]};
  const bar = {getBoundingClientRect:() => ({top:100,height:10})};
  const handle = {tagName:'VSG-TRANSFORM',isConnected:true,querySelector:s => s.includes('GrabHandle') ? bar : panel,
    getAttribute:k => attrs[k],setAttribute:(k,v) => { attrs[k] = v; }};
  const mount = {parentElement:{getAttribute:() => '2 2 2',nextElementSibling:handle},
    buildNode:() => [null,{properties:{mountable_id:'system.standalone::valve.steam.gamepadui.keyboard'}}]};
  const calls = [], ids = {'framework.keyboard.sizing':2, 'steam.text':3, 'valve.steam.gamepadui.keyboard':4};
  let width = 1, update;
  const VRHTML = {VROverlay:{FindOverlay:k => ids[k],GetWidthInMeters:() => width,
    GetOverlayMouseScale:() => ({x:1200,y:400}),SetKeyboardForwarding:(...args) => calls.push(args)}};
  const window = {VRHTML,DashboardStore:{m_sKeyboardOverlayKey:'steam.text'}};
  const context = vm.createContext({window,VRHTML,document:{body:{},querySelectorAll:() => [mount]},
    MutationObserver:class { observe() {} disconnect() {} },setInterval:fn => { update = fn; },clearInterval() {}});
  const configure = vm.runInContext(source, context);
  configure({baseWidth:1});
  for (width of [.5,1,2]) {
    update();
    const barTop = Number(attrs.translation.split(' ')[1]) + width * .048;
    const keyboardBottom = (.125 - .5) * width * (400 / 1200) * 2;
    const originalGap = (.125 - .5) * (400 / 1200) * 2 - (-.66 + .048);
    assert.ok(Math.abs(keyboardBottom - barTop - width * originalGap) < 1e-6);
    if (width === 1) assert.equal(attrs.translation, '0 -0.66 0.01');
  }
  assert.deepEqual(calls, [[2,3]]);
  configure(null);
  assert.deepEqual(calls.at(-1), [2,null]);
  assert.equal(attrs.translation, '0 -0.66 0.01');
});

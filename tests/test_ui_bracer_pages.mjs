// The Bracer's own pages: Display Brightness and Audio, the Command Bar's cards on the arm.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import vm from 'node:vm';
import { Element, find, flush, source } from './helpers/main_ui_dom.mjs';

async function wristPage({strip, vr, wristView = true, bar = {enabled:true}}) {
  const head = new Element('head'), body = new Element('body');
  const document = {head, body, documentElement:new Element('html'), createElement:tag => new Element(tag),
    createElementNS:(_, tag) => new Element(tag), addEventListener() {}, removeEventListener() {}};
  const state = {config:{modules:{dock_folders:{enabled:true, root_members:[], folders:[]}, control_strip:bar,
    controls:{enabled:true}}}, themes:[], candidates:[]};
  const calls = [], fail = new Set();
  const window = {frameworkPanel:{wristView}, frameworkCall(payload) {
    const req = JSON.parse(payload); calls.push([req.action, req.arg]);
    if (fail.has(req.action)) {
      queueMicrotask(() => window.FrameWorkUI?.receive(req.id, {ok:false, error:'SteamVR said no'})); return;
    }
    if (req.action === 'set_vr_setting') vr.frame_vr.values[req.arg.name] = req.arg.value;
    if (req.action === 'strip_action' && req.arg.name === 'mic_volume') strip.microphone.volume = req.arg.value;
    if (req.action === 'strip_action' && req.arg.name === 'mic_mute') strip.microphone.muted = req.arg.enabled;
    const value = ['settings_status', 'set_vr_setting'].includes(req.action) ? vr :
      ['strip_status', 'strip_action'].includes(req.action) ? strip : state;
    queueMicrotask(() => window.FrameWorkUI?.receive(req.id, {ok:true, value:structuredClone(value)}));
  }};
  vm.runInNewContext(source, {window, document, setInterval:() => 1, clearInterval() {},
    setTimeout:() => 1, clearTimeout() {}, Date, Math, Promise, JSON});
  await flush();
  const panel = body.children.find(child => child.id === 'framework-main');
  return {window, calls, fail,
    show:async page => { window.FrameWorkUI.wristShow(page); await flush(); await flush(); },
    settle:async () => { await flush(); await flush(); },
    title:() => find(panel, el => el.className === 'fw-head-title')?.textContent,
    // In the page, not the (hidden) Command Bar.
    control:(label, tag) => find(find(panel, el => el.className === 'fw-content'),
      el => el.attributes?.get?.('aria-label') === label && (!tag || el.tag === tag)),
    text:words => find(find(panel, el => el.className === 'fw-content'), el => el.tag === 'p' && el.textContent.includes(words))};
}
const audio = () => ({audio:{available:true, backend:'steam_vr', volume:70, muted:false},
  microphone:{available:true, volume:88, muted:false}});

test('Display Brightness and Audio are pages of their own on the Bracer', async () => {
  const ui = await wristPage({strip:audio(), vr:{frame_vr:{values:{display_brightness:1.2}}}});
  await ui.show('brightness');
  assert.equal(ui.title(), 'Display Brightness');
  const slider = () => ui.control('Display Brightness', 'input');
  assert.equal(slider().value, 120);
  slider().fire('pointerdown'); slider().value = 80; slider().fire('input'); slider().fire('change'); await ui.settle();
  assert.deepEqual(ui.calls.findLast(call => call[0] === 'set_vr_setting'),
    ['set_vr_setting', {name:'display_brightness', value:0.8}]);
  assert.equal(slider().value, 80);

  await ui.show('audio');
  assert.equal(ui.title(), 'Audio');
  assert.equal(ui.control('Headset Volume', 'input').value, 70);
  const mic = () => ui.control('Microphone', 'input');
  mic().value = 55; mic().fire('change'); await ui.settle();
  assert.deepEqual(ui.calls.findLast(call => call[0] === 'strip_action'), ['strip_action', {name:'mic_volume', value:55}]);
  assert.equal(mic().value, 55);
  ui.control('Mute microphone').fire('click'); await ui.settle();
  assert.deepEqual(ui.calls.findLast(call => call[0] === 'strip_action'), ['strip_action', {name:'mic_mute', enabled:true}]);
  assert.ok(ui.control('Unmute microphone'), 'the page follows the change');
});

test('a brightness SteamVR refuses goes back to the real one', async () => {
  const ui = await wristPage({strip:audio(), vr:{frame_vr:{values:{display_brightness:1}}}});
  await ui.show('brightness');
  ui.fail.add('set_vr_setting');
  const slider = () => ui.control('Display Brightness', 'input');
  slider().fire('pointerdown'); slider().value = 50; slider().fire('input'); slider().fire('change'); await ui.settle();
  assert.equal(slider().value, 100);
  assert.equal(slider().disabled, false);
  assert.ok(ui.text('SteamVR said no'));
});

test('why a page cannot be used is written on it', async () => {
  const away = await wristPage({strip:audio(), vr:{frame_vr:{values:null, reason:'SteamVR is not running on the Frame.'}}});
  await away.show('brightness');
  assert.equal(away.control('Display Brightness', 'input').disabled, true);
  assert.ok(away.text('SteamVR is not running'));
  const off = await wristPage({strip:{}, vr:{frame_vr:{values:{}}}, bar:{enabled:true, items:{audio:false}}});
  await off.show('audio');
  assert.ok(off.text('Turn on the Command Bar'));
});

test('the Panel does not open the Bracer’s own pages', async () => {
  const ui = await wristPage({strip:audio(), vr:{frame_vr:{values:{}}}, wristView:false});
  ui.window.FrameWorkUI.toggleMenu(); await ui.settle();
  ui.window.FrameWorkUI.openPage('brightness'); await ui.settle();
  assert.notEqual(ui.title(), 'Display Brightness');
});

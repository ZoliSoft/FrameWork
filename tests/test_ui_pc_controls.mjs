// Frame Controls in the PC app: settings that arrive late or change. Split from test_main_ui.mjs (roadmap I-4).
import assert from 'node:assert/strict';
import { test } from 'node:test';
import vm from 'node:vm';
import { Element, descendants, find, flush, openTab, source } from './helpers/main_ui_dom.mjs';

test('PC Frame Controls tolerate delayed settings and recover after a failed initial request', async () => {
  const head=new Element('head'),body=new Element('body');
  const listeners={};
  const document={head,body,documentElement:new Element('html'),createElement:tag=>new Element(tag),visibilityState:'visible',
    createElementNS:(_,tag)=>new Element(tag),addEventListener(name,handler){listeners[name]=handler;},removeEventListener(){}};
  const calls=[],intervals=[];let clock=Date.now();
  class Clock extends Date{static now(){return clock;}}
  const window={FrameWorkDesktop:true,FrameWorkDesktopRole:'controls',frameworkCall(raw){calls.push(JSON.parse(raw));}};
  vm.runInNewContext(source,{window,document,setInterval:(fn,ms)=>{intervals.push([fn,ms]);return 1;},clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date:Clock,Math,Promise,JSON});
  window.FrameWorkUI.toggleMenu();window.FrameWorkUI.setView('panel');
  const panel=body.children.find(e=>e.id==='framework-main');
  assert.match(panel.textContent,/Connecting to FrameWork/);
  window.FrameWorkUI.setView('bracer');assert.match(panel.textContent,/Connecting to FrameWork/);
  const initial=calls.find(r=>r.action==='get_state');
  window.FrameWorkUI.receive(initial.id,{ok:false,error:'Frame unavailable'});await flush();
  window.FrameWorkUI.connection(false);
  const wrist={on:true,hand:'left',size:.045,rail:[],railSize:.03,bracerRadius:.065,bracerLength:.36,bracerScale:1,placements:{},locked:true};
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]},control_strip:{enabled:false}}},themes:[],candidates:[],
    panel_state:{available:true,wrist,bracer:{on:true,tracked:true,open:false,module:''}}};
  window.FrameWorkUI.connection(true);window.FrameWorkUI.receiveState(state);await flush();
  assert.ok(find(panel,e=>e.attributes.get('aria-label')==='Bracer layout'),'late state restores Bracer controls');
  window.FrameWorkUI.setView('panel');await flush();
  // The Panel's settings are one pane: appearance, docking and apps, with no section tabs.
  assert.ok(find(panel,e=>e.dataset?.fwGroup==='Panel Appearance'),'Panel settings recover too');
  for(const name of ['Docking','Apps'])assert.ok(find(panel,e=>e.dataset?.fwGroup===name),name+' is in the same pane');
  assert.ok(!find(panel,e=>e.dataset?.fwTab?.startsWith('manage-panel')),'no Panel section tabs');
  assert.doesNotMatch(panel.textContent,/NavBar Side/);
  // Frame Controls → Command Bar: the bar's own settings, with no Settings tabs around them.
  window.FrameWorkUI.setView('bar');await flush();
  assert.ok(!find(panel,e=>e.dataset?.fwTab?.startsWith('manage')));
  assert.ok(find(panel,e=>e.attributes.get('aria-label')==='Enable Command Bar module'));
  window.FrameWorkUI.setView('panel');await flush();
  assert.ok(find(panel,e=>e.dataset?.fwGroup==='Panel Appearance'));
  assert.doesNotMatch(panel.textContent,/Waiting for Frame settings/);
  // Chromium reports the page hidden while the PC window is minimized or the screen sleeps. The
  // window decides when it shows; the page stays drawn (it went blank for good before).
  document.visibilityState='hidden';listeners.visibilitychange();await flush();
  document.visibilityState='visible';listeners.visibilitychange();await flush();
  assert.equal(panel.style.display,'flex','still shown after being reported hidden');
  // Hidden for minutes, Chromium runs the page's timers about once a minute: the lease looks old.
  // The page still stays (it closed itself for good before).
  clock+=70000;for(const [fn,ms] of intervals)if(ms===4000)fn();await flush();
  assert.ok(window.FrameWorkUI,'not closed by its watchdog');
  assert.equal(panel.style.display,'flex');
  assert.ok(find(panel,e=>e.dataset?.fwGroup==='Panel Appearance'));
  window.FrameWorkUI.dispose();
});

test('PC Frame Controls show the headset panel settings and only re-render on changes', async () => {
  const head = new Element('head'); const body = new Element('body');
  const document = {head, body, createElement: tag => new Element(tag), createElementNS: (_, tag) => new Element(tag),
    addEventListener() {}, removeEventListener() {}, documentElement:new Element('html')};
  const state = {config:{modules:{control_strip:{enabled:true},devices:{enabled:true},dock_folders:{enabled:true,
    hide_grouped_icons:false,ignored_apps:[],root_members:[],folders:[],dock_gap:3,bar_gap:3}}},
    themes:[], candidates:[], recovered:false,
    panel_attachment:{available:true, attached:false},
    panel_state:{available:true, attached:false, stripDetached:true, stripDock:3, stripSized:false, zoom:0.81}};
  const calls = []; let deviceReads = 0;
  const devices = {available:true, enabled:true, paired:[], scanning:false};
  const window = {FrameWorkDesktop:true, frameworkCall(payload) {
    const req = JSON.parse(payload);
    calls.push([req.action, req.arg]);
    if (req.action === 'devices_status') deviceReads++;
    if (req.action === 'panel_action' && req.arg.action === 'zoomTo') state.panel_state = {...state.panel_state, zoom:req.arg.value};
    if (req.action === 'panel_action' && req.arg.action === 'strip') state.panel_state = {...state.panel_state, stripDetached:req.arg.on};
    const value = req.action === 'devices_status' ? devices : req.action === 'strip_status' ?
      {clock:{hour24:true, zone:'Asia/Tokyo'}} : state;
    queueMicrotask(() => window.FrameWorkUI?.receive(req.id, {ok:true, value}));
  }};
  let devicesTick = null;
  vm.runInNewContext(source, {window, document, setInterval:(fn, ms) => { if (ms === 2000 && !devicesTick) devicesTick = fn; return 1; },
    clearInterval:() => {}, setTimeout:() => 1, clearTimeout:() => {}, Date, Math, Promise});
  await flush();
  const panel = body.children.find(child => child.id === 'framework-main');
  window.FrameWorkUI.toggleMenu(); await flush(); await flush();
  const byLabel = label => find(panel, el => el.attributes.get('aria-label') === label);
  byLabel('FrameWork settings').fire('click'); await flush(); openTab(panel, 'manage:panel');
  // The headset's own settings, not a PC-only imitation.
  assert.equal(byLabel('Medium text').attributes.get('aria-pressed'), 'true');
  byLabel('Large text').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.findLast(call => call[0] === 'panel_action'), ['panel_action', {action:'zoomTo', value:0.96}]);
  assert.equal(byLabel('Large text').attributes.get('aria-pressed'), 'true', 'the reply shows the new size');
  assert.ok(byLabel('Panel Gap: larger'), 'docking is in the same pane');
  assert.ok(find(panel, el => el.tag === 'button' && el.textContent === 'Reset Panel'));
  // Settings → Command Bar: on or off, its items, and its own docking.
  openTab(panel, 'manage:bar');
  assert.ok(byLabel('Enable Command Bar module') && byLabel('Show Clock on the Command Bar'));
  assert.equal(byLabel('Command Bar across the top of the window').attributes.get('aria-pressed'), 'true');
  assert.ok(byLabel('Command Bar Gap: larger') && !byLabel('Panel Gap: larger'));
  assert.ok(find(panel, el => el.tag === 'button' && el.textContent === 'Return Command Bar'));
  byLabel('Return the Command Bar to the panel').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.findLast(call => call[0] === 'panel_action'), ['panel_action', {action:'strip', on:false}]);
  assert.ok(byLabel('Detach the Command Bar in the headset'), 'the bar button follows the headset');
  openTab(panel, 'manage-system:about');
  const remoteExit = find(panel, el => el.tag === 'button' && el.textContent === 'Exit on Frame');
  assert.ok(remoteExit, 'desktop Settings includes the Frame exit action');
  const beforeExit = calls.filter(call => call[0] === 'exit_framework').length;
  remoteExit.fire('click'); await flush();
  assert.equal(calls.filter(call => call[0] === 'exit_framework').length, beforeExit);
  find(panel, el => el.tag === 'button' && el.textContent === 'Cancel').fire('click'); await flush();
  // The Frame's time, in its own time zone.
  const clock = find(panel, el => el.className === 'fw-clock-time');
  assert.equal(clock.textContent, new Date().toLocaleTimeString([], {hour:'numeric', minute:'2-digit', hour12:false, timeZone:'Asia/Tokyo'}));
  // A poll that brings nothing new leaves the page as it is.
  byLabel('Devices').fire('click'); await flush(); await flush(); await flush();
  const before = panel.children[1];
  devicesTick(); await flush(); await flush(); await flush();
  assert.ok(deviceReads >= 2);
  assert.equal(panel.children[1], before, 'an unchanged devices reading does not rebuild the panel');
  window.FrameWorkUI.connection(false);
  assert.match(panel.textContent, /The Frame is not answering/);
  window.FrameWorkUI.connection(true);
  assert.doesNotMatch(panel.textContent, /The Frame is not answering/);
});

test('PC Frame Controls → Visor: its settings beside a map of the view', async () => {
  const visor = {enabled:true, follow:'hard', distance:1, armed:false, gaze:'waiting',
    edges:{side:45, top:25, bottom:15}, look:{dwell_ms:300, linger_ms:1500},
    items:{bar:{on:false, place:'top', show:'always', opacity:100}, panel:{on:true, place:'right', show:'armed', opacity:100},
      clock:{on:true, place:'top-left', show:'look', opacity:90}, battery:{on:true, place:'top-left', show:'always', opacity:90}},
    chord:{buttons:['left.grip', 'right.grip'], hold_ms:2000}, idle_seconds:20,
    buttons:{left:['grip', 'thumbstick'], right:['grip', 'thumbstick']}};
  const state = {config:{modules:{dock_folders:{enabled:true, root_members:[], folders:[]}, control_strip:{enabled:false}}},
    themes:[], candidates:[], visor, panel_state:{available:true}};
  const open = role => {
    const head = new Element('head'), body = new Element('body');
    const document = {head, body, documentElement:new Element('html'), createElement:tag => new Element(tag),
      createElementNS:(_, tag) => new Element(tag), addEventListener() {}, removeEventListener() {}};
    const window = {FrameWorkDesktop:true, FrameWorkDesktopRole:role, frameworkCall(raw) {
      const req = JSON.parse(raw);
      queueMicrotask(() => window.FrameWorkUI?.receive(req.id, {ok:true, value:state}));
    }};
    vm.runInNewContext(source, {window, document, setInterval:() => 1, clearInterval() {}, setTimeout:() => 1, clearTimeout() {},
      Date, Math, Promise, JSON});
    window.FrameWorkUI.toggleMenu();
    return [window, body.children.find(e => e.id === 'framework-main')];
  };
  // The settings pane: the Visor's own settings, no Settings tabs round them.
  const [controls, pane] = open('controls');
  controls.FrameWorkUI.setView('visor'); await flush();
  assert.ok(!find(pane, e => e.dataset?.fwTab?.startsWith('manage')));
  for (const name of ['Visor', 'Visor Edges', 'Look', 'Button Chord', 'Clock'])
    assert.ok(find(pane, e => e.dataset?.fwGroup === name), name + ' settings');
  // The PC's Settings → FrameWork no longer has a Visor tab: it is here.
  controls.FrameWorkUI.openPage('manage'); await flush();
  assert.deepEqual(descendants(pane).filter(e => e.dataset.fwTab?.startsWith('manage:')).map(e => e.textContent), ['General', 'System']);
  assert.match(pane.textContent, /Bracers and Visor are in Frame Controls/);
  controls.FrameWorkUI.dispose();
  // The VR Preview: the map, with the edges and each module where the Frame puts it.
  const [preview, view] = open('preview');
  preview.FrameWorkUI.setView('visor'); await flush();
  assert.match(view.className, /fw-visor-view/, 'no rail');
  const map = find(view, e => e.attributes?.get('class') === 'fw-visor-map');
  assert.ok(map, 'the map is drawn');
  assert.match(map.attributes.get('aria-label'), /45° to the sides, 25° up, 15° down/);
  const frame = descendants(map).find(e => e.tag === 'rect' && e.attributes.get('stroke-dasharray') === '2 1.2');
  assert.equal(Number(frame.attributes.get('width')), 90);
  assert.equal(Number(frame.attributes.get('y')), -25);
  assert.equal(Number(frame.attributes.get('height')), 40);
  const shapes = Object.fromEntries(descendants(map).filter(e => e.dataset?.fwVisorItem).map(e => [e.dataset.fwVisorItem, e]));
  assert.deepEqual(Object.keys(shapes).sort(), ['battery', 'clock', 'panel'], 'Command Bar off: clock and battery are cards');
  // The Panel's button: its outer edge on the right edge; the cards' row starts at the left edge, tops on the top edge.
  const at = (e, key) => Number(e.attributes.get(key));
  assert.ok(Math.abs(at(shapes.panel, 'x') + at(shapes.panel, 'width') - 45) < 1e-6);
  assert.ok(Math.abs(at(shapes.clock, 'x') + 45) < 1e-6);
  assert.ok(Math.abs(at(shapes.clock, 'y') + 25) < 1e-6);
  assert.ok(at(shapes.battery, 'x') > at(shapes.clock, 'x') + at(shapes.clock, 'width'), 'battery beside it, inward');
  assert.equal(shapes.panel.attributes.get('stroke-dasharray'), '2 1', 'interacting: dashed');
  assert.equal(shapes.clock.attributes.get('stroke-dasharray'), '0.8 0.8', 'look: dotted');
  // The clock is Look: the top-left of the view past 60% of the way to those edges is shaded.
  const zone = descendants(map).find(e => e.tag === 'rect' && e.attributes.get('stroke-dasharray') === '1 1');
  assert.ok(Math.abs(at(zone, 'x') + at(zone, 'width') + 27) < 1e-6);
  assert.ok(Math.abs(at(zone, 'y') + at(zone, 'height') + 15) < 1e-6);
  assert.match(view.textContent, /Clock · Battery/);
  assert.match(view.textContent, /Top left · Look · 90%/);
  assert.match(view.textContent, /Left Grip \+ Right Grip, held 2\.0 s/);
  assert.match(view.textContent, /Waiting/);
  // With the Command Bar on, the clock and battery ride in it.
  preview.FrameWorkUI.receiveState({...state, visor:{...visor, items:{...visor.items, bar:{...visor.items.bar, on:true}}}}); await flush();
  const after = descendants(view).filter(e => e.dataset?.fwVisorItem).map(e => e.dataset.fwVisorItem).sort();
  assert.deepEqual(after, ['bar', 'panel']);
  assert.match(view.textContent, /In the Command Bar/);
  // Back to the panel.
  preview.FrameWorkUI.setView('panel'); await flush();
  assert.doesNotMatch(view.className, /fw-visor-view/);
  preview.FrameWorkUI.dispose();
});

import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import vm from 'node:vm';

const source = readFileSync(new URL('../modules/dock_folders/main_ui.js', import.meta.url), 'utf8');

class Element {
  constructor(tag) {
    this.tag = tag; const classes = new Set();
    this.classList = {add: name => classes.add(name), remove: name => classes.delete(name),
      contains: name => classes.has(name)};
    this.children = []; this.handlers = new Map(); this.attributes = new Map();
    this.dataset = {}; this.style = {}; this.isConnected = true; this.ownText = '';
  }
  set textContent(value) { this.ownText = String(value); this.children = []; }
  get textContent() { return this.ownText + this.children.map(child => child.textContent).join(''); }
  appendChild(child) { child.parent = this; this.children.push(child); return child; }
  replaceChildren(...children) { this.children = []; this.ownText = ''; children.forEach(child => this.appendChild(child)); }
  remove() { this.isConnected = false; }
  replaceWith(other) { const index = this.parent.children.indexOf(this); this.parent.children[index] = other; other.parent = this.parent; }
  setAttribute(name, value) { this.attributes.set(name, String(value)); }
  getAttribute(name) { return this.attributes.get(name) || ''; }
  addEventListener(name, handler) { this.handlers.set(name, handler); }
  fire(name, extra = {}) {
    this.handlers.get(name)?.({target:this,clientX:0,clientY:0,button:0,
      preventDefault() {},stopPropagation() {},...extra});
  }
  closest(selector) {
    let element = this;
    while (element) {
      if (selector === '[data-fw-key]' && element.dataset.fwKey) return element;
      if (selector === '[data-fw-location]' && element.dataset.fwLocation) return element;
      if (selector === '[data-fw-folder]' && element.dataset.fwFolder) return element;
      if (selector === '[data-fw-trash]' && element.dataset.fwTrash) return element;
      if (selector === '.fw-tile-edit' && element.className?.includes('fw-tile-edit')) return element;
      element = element.parent;
    }
    return null;
  }
}
function descendants(root) { return [root, ...root.children.flatMap(descendants)]; }
function find(root, predicate) { return descendants(root).find(predicate); }
const flush = () => new Promise(setImmediate);

test('global add, themed controls, long press edit, drag placement, and consolidation', async () => {
  const head = new Element('head'); const body = new Element('body');
  const handlers = new Map(); let holdTimer = null; let hit = null, coolingTick = null, diagnosticsTick = null;
  const document = {
    head, body, createElement: tag => new Element(tag), createElementNS: (_,tag) => new Element(tag),
    addEventListener(name, handler) { handlers.set(name, handler); },
    removeEventListener(name) { handlers.delete(name); },
    elementFromPoint() { return hit; },
    fire(name, extra = {}) { handlers.get(name)?.({clientX:0,clientY:0,target:hit,...extra}); },
  };
  const state = {
    config:{modules:{diagnostics:{enabled:true},tweaks:{enabled:true},cooling:{enabled:true,profile:'stock',custom_curve:[[40,30],[55,35],[70,58],[80,78],[90,98]]},dock_folders:{enabled:true,hide_grouped_icons:false,ignored_apps:[],
      root_members:[],folders:[{id:'utilities',name:'Utilities',members:[]}]}}},
    candidates:[{key:'overlay:aux',label:'Aux Button',icon:'/overlays/thumbnail?key=aux'},
      {key:'overlay:perf',label:'Perf',icon:'/overlays/thumbnail?key=perf'},
      {key:'overlay:spare',label:'Spare',icon:''},
      {key:'overlay:extra',label:'Extra',icon:''}],
    recovered:false,
  };
  let opened = [], repairs = 0;
  const pc = {capture:{state:'stuck',reason:'Steam could not start a new capture thread',hangs_detected:1,last_hang:1000},
    repair:{state:'idle',message:''},prevention:{installed:true},steam:{running:true}};
  function groups() { return [state.config.modules.dock_folders.root_members,
    ...state.config.modules.dock_folders.folders.map(f => f.members)]; }
  function destination(id) { return id === '@panel' ? groups()[0] :
    state.config.modules.dock_folders.folders.find(f => f.id === id).members; }
  const window = {frameworkCall(payload) {
    const req = JSON.parse(payload); const {action,arg} = req;
    if (action === 'add_member') {
      const candidate = state.candidates.find(c => c.key === arg.key);
      destination(arg.folder_id).push({key:candidate.key,label:arg.name || candidate.label});
    } else if (action === 'place_member') {
      const member = groups().flat().find(m => m.key === arg.key);
      for (const group of groups()) { const index = group.findIndex(m => m.key === arg.key); if (index >= 0) group.splice(index,1); }
      const target = destination(arg.folder_id);
      const index = arg.before_key ? target.findIndex(m => m.key === arg.before_key) : target.length;
      target.splice(index,0,member);
    } else if (action === 'rename_member') {
      destination(arg.folder_id).find(m => m.key === arg.key).label = arg.name;
    } else if (action === 'set_member_icon') {
      const member = destination(arg.folder_id).find(m => m.key === arg.key);
      if (arg.path) { member.icon = 'abcdefabcdefabcdef12.png'; state.custom_icons = {[member.icon]:'data:image/png;base64,AA=='}; }
      else delete member.icon;
    } else if (action === 'remove_member') {
      const group = destination(arg.folder_id); group.splice(group.findIndex(m => m.key === arg.key),1);
    } else if (action === 'activate_member') opened.push(arg.key);
    else if (action === 'ignore_app') state.config.modules.dock_folders.ignored_apps.push(
      {key:arg.key,label:state.candidates.find(c => c.key === arg.key).label});
    else if (action === 'restore_app') state.config.modules.dock_folders.ignored_apps =
      state.config.modules.dock_folders.ignored_apps.filter(item => item.key !== arg.key);
    else if (action === 'set_consolidation') state.config.modules.dock_folders.hide_grouped_icons = arg.enabled;
    else if (action === 'set_module_enabled') state.config.modules[arg.module_id].enabled = arg.enabled;
    else if (action === 'set_cooling_profile') state.config.modules.cooling.profile = arg.profile;
    else if (action === 'set_cooling_curve') state.config.modules.cooling.custom_curve = arg.points;
    const value = action === 'cooling_status' ? {stock_control:true,framework_controller:false,
      fan_alarm:0,rpm_estimate:3200,pwm:30,hottest:{celsius:52.5}} :
      action === 'tweaks_status' ? {paired:true,status:pc} :
      action === 'repair_pc_desktop' ? (repairs++, pc.repair = {state:'restarting',message:'Closing Steam'},
        pc.capture = {state:'idle',hangs_detected:1,last_hang:1000}, {paired:true,status:pc}) :
      action === 'search_icons' ? {results:[{path:'/usr/share/icons/hicolor/48x48/apps/gauge.png',
        name:'gauge',preview:'data:image/png;base64,BB==',too_large:false},
        {path:'/home/steamos/Pictures/huge.png',name:'huge',preview:'',too_large:true}]} :
      action === 'diagnostics_status' ? {sampled_at:1000,system:{battery:{percent:76,state:'Discharging'},
        cpu_percent:28.5,gpu:{percent:29,source:'MSM DRM render-node debugfs load'},
        memory:{used_mib:2000,total_mib:4000},
        system_storage:{free_gib:6,total_gib:10,source:'filesystem (/)'},
        storage:{free_gib:891.3,total_gib:928.5,source:'filesystem (/home/steamos)'},
        temperature_c:52.5,fan:{rpm:3200,output_percent:31,alarm:0}},
        connection:{interface:'wlan0',gateway:'10.100.10.1',link_state:'up',
          wifi:{connected:true,signal_dbm:-41,frequency_mhz:5500,rx_mbps:1200,tx_mbps:900},
          framework:{dashboard:true,taskbar:true},
          stream_telemetry:{state:'live',observed_at:1000,source:'SteamVR streaming status',
            links:[{name:'Wireless Adapter',connected:true,quality:'Excellent',packet_loss_percent:0,ping_ms:10.4},
              {name:'Wi-Fi Connection',connected:true,quality:'Excellent',packet_loss_percent:0,ping_ms:11.2}]}}} : state;
    queueMicrotask(() => window.FrameWorkUI?.receive(req.id, {ok:true,value}));
  }};
  vm.runInNewContext(source, {window,document,setInterval:(callback,delay) => {
    if (delay === 3000) coolingTick = callback;
    if (delay === 5000) diagnosticsTick = callback;
    return 1;
  },clearInterval:() => {},
    setTimeout:(callback,delay) => { if (delay === 500) holdTimer = callback; return 1; },
    clearTimeout:() => { holdTimer = null; },Date,Math});
  await flush();
  const panel = body.children.find(child => child.id === 'framework-main');
  assert.ok(panel);
  window.FrameWorkUI.toggleMenu(); await flush();
  assert.equal(panel.style.display, 'flex');
  const headBar = find(panel, el => el.className === 'fw-head');
  const headerIcons = descendants(headBar).filter(el => el.className?.includes('fw-symbol-button'));
  assert.equal(headerIcons.length, 3);
  assert.ok(headerIcons.every(el => el.children[0].tag === 'svg'));
  assert.ok(!find(headBar, el => el.className === 'fw-head-mark'), 'no puzzle mark in the header');
  assert.ok(!find(headBar, el => el.attributes.get('aria-label') === 'FrameWork settings'));
  const rail = find(panel, el => el.className === 'fw-rail');
  assert.equal(rail.children[0].attributes.get('aria-label'), 'Apps');
  assert.equal(rail.children[1].attributes.get('aria-label'), 'Cooling');
  assert.equal(rail.children[2].attributes.get('aria-label'), 'Diagnostics');
  assert.equal(rail.children[3].attributes.get('aria-label'), 'Tweaks');
  for (const tab of rail.children.slice(0, 4))
    assert.equal(tab.children[0].children[1].attributes.get('d'), 'M20 3H44L61 20V44L44 61H20L3 44V20Z',
      tab.attributes.get('aria-label') + ' has the octagon frame');
  assert.equal(rail.children[4].attributes.get('aria-label'), 'FrameWork settings');
  assert.ok(rail.children[4].className.includes('fw-rail-bottom'));

  // Tweaks: a stuck PC Desktop capture asks before restarting Steam on the PC.
  rail.children[3].fire('click'); await flush(); await flush();
  assert.ok(panel.textContent.includes('PC Desktop capture is stuck'));
  assert.equal(repairs, 0);
  find(panel, el => el.tag === 'button' && el.textContent === 'Restart Steam on PC').fire('click');
  assert.equal(repairs, 0, 'first press only asks');
  find(panel, el => el.tag === 'button' && el.textContent === 'Restart Steam').fire('click');
  await flush(); await flush();
  assert.equal(repairs, 1);
  assert.ok(panel.textContent.includes('Restarting Steam on the PC'));
  find(panel, el => el.attributes.get('aria-label') === 'Apps').fire('click');
  assert.ok(!headBar.textContent.includes('FrameWork'), 'no FrameWork title text');
  assert.ok(!panel.textContent.includes('+ Add to'));
  assert.ok(!panel.textContent.includes('←'));

  find(panel, el => el.attributes.get('aria-label') === 'Add app or folder').fire('click');
  assert.match(panel.textContent, /Add app/);
  assert.match(find(panel, el => el.attributes.get('aria-label') === 'Choose app').textContent, /Select App\.\.\./);
  assert.ok(find(panel, el => el.tag === 'button' && el.textContent === 'Add app').disabled);
  assert.ok(!panel.textContent.includes('Select icon from left bar'));
  find(panel, el => el.attributes.get('aria-label') === 'Choose app').fire('click');
  find(panel, el => el.attributes.get('aria-label') === 'Ignore Spare').fire('click');
  await flush();
  assert.deepEqual(state.config.modules.dock_folders.ignored_apps.map(item => item.key), ['overlay:spare']);
  assert.ok(!find(panel, el => el.dataset.fwChoice === 'overlay:spare'));
  assert.equal(panel.style.display, 'flex', 'ignoring an app keeps the panel open');
  assert.equal(find(panel, el => el.attributes.get('aria-label') === 'Choose app').getAttribute('aria-expanded'), 'true');
  assert.ok(find(panel, el => el.dataset.fwChoice === 'overlay:aux'), 'picker remains open for another choice');
  find(panel, el => el.attributes.get('aria-label') === 'Ignore Extra').fire('click');
  await flush();
  assert.deepEqual(state.config.modules.dock_folders.ignored_apps.map(item => item.key),
    ['overlay:spare','overlay:extra'], 'several apps can be ignored without reopening the picker');
  find(panel, el => el.dataset.fwChoice === 'overlay:aux').fire('click');
  const name = find(panel, el => el.tag === 'input' && el.placeholder === 'Optional display name');
  name.value = 'Aux'; name.fire('input');
  assert.ok(!descendants(panel).some(el => el.tag === 'select'), 'native panel cannot show select popups');
  const pick = (group, id) => {
    if (group === 'Location') find(panel, el => el.attributes.get('aria-label') === 'Choose destination').fire('click');
    find(find(panel, el => el.attributes.get('aria-label') === group),
      el => el.dataset.fwChoice === id).fire('click');
  };
  pick('Location', 'utilities');
  find(panel, el => el.tag === 'button' && el.textContent === 'Add app').fire('click');
  await flush();
  assert.equal(state.config.modules.dock_folders.folders[0].members[0].label, 'Aux');

  find(panel, el => el.attributes.get('aria-label') === 'Add app or folder').fire('click');
  assert.match(find(panel, el => el.attributes.get('aria-label') === 'Choose app').textContent, /Select App\.\.\./);
  find(panel, el => el.attributes.get('aria-label') === 'Choose app').fire('click');
  find(panel, el => el.dataset.fwChoice === 'overlay:perf').fire('click');
  pick('Location', '@panel');
  find(panel, el => el.tag === 'button' && el.textContent === 'Add app').fire('click');
  await flush();
  assert.equal(state.config.modules.dock_folders.root_members[0].label, 'Perf');
  const perfLaunch = find(panel, el => el.className === 'fw-tile-button' && el.textContent.includes('Perf'));
  assert.ok(perfLaunch); assert.ok(!descendants(panel).some(el => el.tag === 'button' && el.textContent === 'Open'));
  perfLaunch.fire('click'); await flush(); assert.deepEqual(opened, ['overlay:perf']);

  find(panel, el => el.attributes.get('aria-label') === 'Unlock layout').fire('click');
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Edit Perf'), 'pencil shows without a long press');
  const perfTile = find(panel, el => el.dataset.fwKey === 'overlay:perf');
  assert.equal(perfTile.draggable, false, 'pointer drag only; HTML5 drag fails offscreen');
  perfTile.fire('pointerdown', {target:perfTile});
  assert.ok(holdTimer); holdTimer();
  assert.deepEqual(opened, ['overlay:perf']);
  const pencil = find(panel, el => el.attributes.get('aria-label') === 'Edit Perf');
  assert.ok(pencil); assert.equal(pencil.children[0].tag, 'svg');
  pencil.fire('click');
  find(panel, el => el.tag === 'button' && el.textContent === 'Choose icon').fire('click');
  await flush(); await flush();
  assert.equal(find(panel, el => el.attributes.get('aria-label') === 'huge is too large to use').disabled, true);
  find(panel, el => el.attributes.get('aria-label') === 'Use gauge').fire('click');
  await flush();
  assert.equal(state.config.modules.dock_folders.root_members[0].icon, 'abcdefabcdefabcdef12.png');
  assert.ok(descendants(panel).some(el => el.tag === 'img' && el.src === 'data:image/png;base64,AA=='),
    'saved custom icon replaces the app icon');
  const editName = find(panel, el => el.tag === 'input' && el.placeholder === 'Display name');
  editName.value = 'Performance'; editName.fire('input');
  find(panel, el => el.tag === 'button' && el.textContent === 'Save name').fire('click');
  await flush();
  assert.equal(state.config.modules.dock_folders.root_members[0].label, 'Performance');

  const tile = find(panel, el => el.dataset.fwKey === 'overlay:perf');
  const folder = find(panel, el => el.className === 'fw-folder');
  hit = folder;
  tile.fire('pointerdown', {target:tile,clientX:0,clientY:0});
  document.fire('pointermove', {clientX:20,clientY:0});
  assert.ok(find(panel, el => el.className === 'fw-drag-hint').textContent.includes('Utilities'));
  assert.ok(folder.parent.classList.contains('fw-drop-into'), 'folder destination is highlighted');
  document.fire('pointerup', {clientX:20,clientY:0});
  await flush();
  assert.equal(state.config.modules.dock_folders.root_members.length, 0);
  assert.deepEqual(state.config.modules.dock_folders.folders[0].members.map(m => m.label), ['Aux','Performance']);
  const folderCount = find(panel, el => el.className === 'fw-folder-count');
  assert.equal(folderCount.textContent, '2');
  assert.ok(folderCount.parent.className.includes('fw-folder'), 'count is inside the folder bar');

  const movedTile = find(panel, el => el.dataset.fwKey === 'overlay:perf');
  hit = find(panel, el => el.dataset.fwKey === 'overlay:aux');
  movedTile.fire('pointerdown', {target:movedTile,clientX:0,clientY:0});
  document.fire('pointermove', {clientX:20,clientY:0});
  document.fire('pointerup', {clientX:20,clientY:0});
  await flush();
  assert.deepEqual(state.config.modules.dock_folders.folders[0].members.map(m => m.label), ['Performance','Aux']);

  const afterTile = find(panel, el => el.dataset.fwKey === 'overlay:perf');
  hit = find(panel, el => el.dataset.fwKey === 'overlay:aux');
  hit.getBoundingClientRect = () => ({left:0,width:20});
  afterTile.fire('pointerdown', {target:afterTile,clientX:0,clientY:0});
  document.fire('pointermove', {clientX:20,clientY:0});
  assert.ok(hit.classList.contains('fw-drop-after'), 'insertion marker follows pointer side');
  assert.match(find(panel, el => el.className === 'fw-drag-hint').textContent, /after Aux/);
  document.fire('pointerup', {clientX:20,clientY:0});
  await flush();
  assert.deepEqual(state.config.modules.dock_folders.folders[0].members.map(m => m.label), ['Aux','Performance']);

  find(panel, el => el.attributes.get('aria-label') === 'FrameWork settings').fire('click');
  assert.ok(panel.textContent.includes('Ignored Apps'));
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Restore Spare'), 'ignored list starts collapsed');
  find(panel, el => el.attributes.get('aria-label') === 'Ignored Apps').fire('click');
  assert.equal(find(panel, el => el.attributes.get('aria-label') === 'Ignored Apps').getAttribute('aria-expanded'), 'true');
  const restore = find(panel, el => el.attributes.get('aria-label') === 'Restore Spare');
  assert.ok(restore.className.includes('fw-restore'), 'Restore has its own full-width style');
  restore.fire('click');
  await flush();
  find(panel, el => el.attributes.get('aria-label') === 'Restore Extra').fire('click');
  await flush();
  assert.equal(state.config.modules.dock_folders.ignored_apps.length, 0);
  assert.ok(!panel.textContent.includes('Save name'));
  const checkbox = find(panel, el => el.attributes.get('aria-label') === 'Hide assigned original icons');
  checkbox.checked = true; checkbox.fire('change'); await flush();
  assert.equal(state.config.modules.dock_folders.hide_grouped_icons, true);
  find(panel, el => el.attributes.get('aria-label') === 'Cooling').fire('click');
  await flush();
  find(panel, el => el.attributes.get('aria-label') === 'Choose Cooling profile').fire('click');
  find(panel, el => el.tag === 'button' && el.textContent === 'Full').fire('click');
  await flush();
  assert.equal(state.config.modules.cooling.profile, 'full');
  find(panel, el => el.attributes.get('aria-label') === 'Choose Cooling profile').fire('click');
  find(panel, el => el.tag === 'button' && el.textContent === 'Custom').fire('click');
  await flush();
  assert.equal(state.config.modules.cooling.profile, 'custom');
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Custom fan speed curve'));
  assert.match(panel.textContent, /Custom fan output \(% of max\)/);
  assert.match(panel.textContent, /31%/);
  const coolingContent = find(panel, el => el.className === 'fw-content');
  const curveButton = find(panel, el => el.attributes.get('aria-label') === 'Increase fan output at 40 degrees');
  coolingContent.scrollTop = 180;
  coolingTick(); await flush();
  assert.equal(find(panel, el => el.className === 'fw-content'), coolingContent, 'sensor poll keeps the page');
  assert.equal(coolingContent.scrollTop, 180, 'sensor poll keeps the scroll position');
  assert.equal(find(panel, el => el.attributes.get('aria-label') === 'Increase fan output at 40 degrees'), curveButton,
    'sensor poll keeps the curve controls');
  assert.ok(!descendants(panel).some(el => el.tag === 'select'), 'native Cooling picker stays inside the panel');
  find(panel, el => el.attributes.get('aria-label') === 'Increase fan output at 40 degrees').fire('click');
  find(panel, el => el.tag === 'button' && el.textContent === 'Save curve').fire('click');
  await flush();
  assert.equal(state.config.modules.cooling.custom_curve[0][1], 31);
  find(panel, el => el.attributes.get('aria-label') === 'Diagnostics').fire('click');
  await flush();
  assert.ok(find(panel, el => el.dataset.fwComponent === 'framework.status'));
  assert.ok(find(panel, el => el.dataset.fwComponent === 'framework.connection'));
  assert.match(panel.textContent, /76%/);
  assert.ok(find(panel, el => el.dataset.fwComponent === 'framework.connection.stream'));
  assert.match(panel.textContent, /System disk free/);
  assert.match(panel.textContent, /User disk free/);
  assert.match(panel.textContent, /891.3 \/ 928.5 GiB/);
  assert.match(panel.textContent, /GPU load/);
  assert.match(panel.textContent, /Wireless AdapterConnected/);
  assert.match(panel.textContent, /Wi-Fi ConnectionConnected/);
  assert.match(panel.textContent, /Wireless Adapter packet loss/);
  assert.match(panel.textContent, /Wi-Fi Connection ping/);
  const diagnosticsContent = find(panel, el => el.className === 'fw-content');
  diagnosticsContent.scrollTop = 220;
  diagnosticsTick(); await flush();
  assert.equal(find(panel, el => el.className === 'fw-content'), diagnosticsContent);
  assert.equal(diagnosticsContent.scrollTop, 220);
  find(panel, el => el.attributes.get('aria-label') === 'FrameWork settings').fire('click');
  const appsToggle = find(panel, el => el.attributes.get('aria-label') === 'Enable Apps module');
  assert.ok(appsToggle);
  appsToggle.checked = false; appsToggle.fire('change'); await flush();
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Apps'));
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'FrameWork settings'));
  const reenable = find(panel, el => el.attributes.get('aria-label') === 'Enable Apps module');
  reenable.checked = true; reenable.fire('change'); await flush();
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Apps'));
  for (const label of ['Apps','Cooling','Diagnostics','Tweaks']) {
    const toggle = find(panel, el => el.attributes.get('aria-label') === `Enable ${label} module`);
    toggle.checked = false; toggle.fire('change'); await flush();
  }
  assert.equal(find(panel, el => el.className === 'fw-rail').children.length, 1,
    'Settings remains in the rail when every optional page is disabled');
  find(panel, el => el.attributes.get('aria-label') === 'Close FrameWork').fire('click');
  assert.equal(panel.style.display, 'none');
  window.FrameWorkUI.toggleMenu(); await flush();
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Enable Apps module'),
    'the panel reopens in Settings so disabled modules can be restored');
  window.FrameWorkUI.dispose();
});

test('closed launch-menu programs stay launchable and appear in Add; aliased windows do not', async () => {
  const head = new Element('head'); const body = new Element('body');
  const document = {head, body, createElement: tag => new Element(tag), createElementNS: (_,tag) => new Element(tag),
    addEventListener() {}, removeEventListener() {}, elementFromPoint() { return null; }};
  const prog = 'program:/home/steamos/.local/share/applications/org.chromium.Chromium.desktop';
  const state = {config:{modules:{dock_folders:{enabled:true,hide_grouped_icons:true,
      root_members:[{key:prog,label:'Chromium'}],folders:[]}}},
    candidates:[{key:'overlay:gamescope.gamescope-0.window.7',label:'New Tab - Chromium',icon:''}],
    programs:[{key:prog,label:'Chromium',icon:'data:image/png;base64,AAAA'},
      {key:'program:/x/desktop.desktop',label:'SteamOS Desktop',icon:''}],
    aliases:{'overlay:gamescope.gamescope-0.window.7':prog}, running:{[prog]:2}, recovered:false};
  const opened = [], closed = [];
  const window = {frameworkCall(payload) {
    const req = JSON.parse(payload);
    if (req.action === 'activate_member') opened.push(req.arg.key);
    if (req.action === 'close_member') closed.push(req.arg.key);
    queueMicrotask(() => window.FrameWorkUI?.receive(req.id, {ok:true,value:state}));
  }};
  vm.runInNewContext(source, {window,document,setInterval:() => 1,clearInterval:() => {},
    setTimeout:() => 1,clearTimeout:() => {},Date,Math});
  await flush();
  const panel = body.children.find(child => child.id === 'framework-main');
  window.FrameWorkUI.toggleMenu(); await flush();
  assert.ok(find(panel, el => el.className === 'fw-running'), 'running program is marked');
  assert.equal(find(panel, el => el.className === 'fw-count').textContent, '2');
  find(panel, el => el.attributes.get('aria-label') === 'Close Chromium').fire('click'); await flush();
  assert.deepEqual(closed, [prog]);
  // Close the app: its window disappears, but the tile keeps its icon and still launches.
  state.candidates = []; state.aliases = {}; state.running = {};
  window.FrameWorkUI.receiveState(state); await flush();
  const launch = find(panel, el => el.className === 'fw-tile-button' && el.textContent.includes('Chromium'));
  assert.ok(!launch.disabled);
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Close Chromium'), 'closed apps have no close button');
  assert.ok(find(launch, el => el.tag === 'img' && String(el.src).startsWith('data:image/png')));
  launch.fire('click'); await flush();
  assert.deepEqual(opened, [prog]);
  find(panel, el => el.attributes.get('aria-label') === 'Add app or folder').fire('click');
  find(panel, el => el.attributes.get('aria-label') === 'Choose app').fire('click');
  const list = find(panel, el => el.attributes.get('aria-label') === 'Available apps');
  assert.deepEqual(descendants(list).filter(el => el.dataset.fwChoice).map(el => el.dataset.fwChoice),
    ['program:/x/desktop.desktop']);
  assert.equal(list.children[0].textContent, 'Select App...');
});

test('settings controls, state indicators, and exit confirmation', async () => {
  const head = new Element('head'); const body = new Element('body');
  const document = {head, body, createElement: tag => new Element(tag), createElementNS: (_,tag) => new Element(tag),
    addEventListener() {}, removeEventListener() {}};
  const state = {config:{modules:{cooling:{enabled:true},dock_folders:{enabled:true,hide_grouped_icons:false,sound_enabled:true,
    root_members:[],folders:[{id:'utilities',name:'Utilities',members:[]}]}}}, recovered:false};
  const zooms = []; let resets = 0, exits = 0, tones = 0;
  class AudioContext {
    currentTime = 0; destination = {};
    resume() { return Promise.resolve(); }
    createOscillator() { return {frequency:{value:0},connect() {},start() { tones++; },stop() {}}; }
    createGain() { return {gain:{setValueAtTime() {},exponentialRampToValueAtTime() {}},connect() {}}; }
  }
  const native = {attached:true, attach() {}, zoom: factor => zooms.push(factor), reset: () => resets++};
  const window = {frameworkPanel:native, AudioContext, frameworkCall(payload) {
    const req = JSON.parse(payload);
    if (req.action === 'exit_framework') exits++;
    if (req.action === 'set_sounds') state.config.modules.dock_folders.sound_enabled = req.arg.enabled;
    if (req.action === 'set_module_enabled') state.config.modules.cooling.enabled = req.arg.enabled;
    const reading = {stock_service:'active',stock_control:true,override_present:false,
      rpm_estimate:3325,pwm:30,fan_alarm:0,
      hottest:{sensor:'cpu7_middle_thermal',celsius:55.7},temperatures_c:{cpu7_middle_thermal:55.7}};
    queueMicrotask(() => window.FrameWorkUI?.receive(req.id,
      {ok:true,value:req.action === 'cooling_status' ? reading : state}));
  }};
  vm.runInNewContext(source, {window,document,setInterval:() => 1,clearInterval:() => {},
    setTimeout:() => 1,clearTimeout:() => {},Date,Math});
  await flush();
  const panel = body.children.find(child => child.id === 'framework-main');
  window.FrameWorkUI.toggleMenu(); await flush();
  const byLabel = label => find(panel, el => el.attributes.get('aria-label') === label);
  assert.equal(byLabel('Unlock layout').attributes.get('aria-pressed'), 'true');
  assert.equal(byLabel('Detach from the active window').attributes.get('aria-pressed'), 'true');
  byLabel('Cooling').fire('click'); await flush();
  assert.match(panel.textContent, /Fan Control/);
  assert.match(panel.textContent, /Stock cooling is active/);
  assert.match(panel.textContent, /3,325 RPM/);
  assert.equal(byLabel('Cooling').attributes.get('aria-current'), 'page');
  byLabel('FrameWork settings').fire('click');
  const moduleToggle = byLabel('Enable Cooling module');
  moduleToggle.checked = false; moduleToggle.fire('change'); await flush();
  assert.ok(!byLabel('Cooling'), 'disabled module leaves the rail');
  const moduleEnable = byLabel('Enable Cooling module');
  moduleEnable.checked = true; moduleEnable.fire('change'); await flush();
  assert.ok(byLabel('Cooling'), 'module can be enabled from Settings');
  assert.ok(tones > 0, 'tab produces a sound');
  const sounds = byLabel('Interface sounds');
  assert.ok(sounds.checked);
  sounds.checked = false; sounds.fire('change'); await flush();
  const quiet = tones;
  byLabel('Apps').fire('click');
  byLabel('FrameWork settings').fire('click');
  assert.equal(tones, quiet, 'tabs stay silent when sounds are off');
  const enableSounds = byLabel('Interface sounds');
  enableSounds.checked = true; enableSounds.fire('change'); await flush();
  assert.ok(tones > quiet, 'enabling sounds gives confirmation');
  assert.ok(!find(panel, el => el.tag === 'button' && el.textContent === 'Rename'));
  assert.ok(!find(panel, el => el.tag === 'button' && el.textContent === 'Delete'));
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Choose folder'));
  assert.ok(!byLabel('Create folder'));
  assert.ok(!panel.textContent.includes('Hold the bar at the top centre'));
  assert.ok(panel.textContent.includes('Text Size'));
  assert.ok(!panel.textContent.includes('T  Text size'));
  assert.ok(!panel.textContent.includes('Panel Larger'));
  assert.ok(!panel.textContent.includes('Panel Smaller'));
  byLabel('Decrease text size').fire('click'); byLabel('Increase text size').fire('click');
  assert.deepEqual(zooms, [0.9,1.1]);
  find(panel, el => el.tag === 'button' && el.textContent === 'Reset Panel').fire('click');
  assert.equal(resets, 1);
  find(panel, el => el.tag === 'button' && el.textContent === 'Exit FrameWork').fire('click');
  assert.ok(byLabel('Exit FrameWork?'));
  find(panel, el => el.tag === 'button' && el.textContent === 'Cancel').fire('click');
  assert.equal(exits, 0);
  find(panel, el => el.tag === 'button' && el.textContent === 'Exit FrameWork').fire('click');
  find(panel, el => el.tag === 'button' && el.textContent === 'Exit').fire('click');
  await flush();
  assert.equal(exits, 1);
  window.FrameWorkUI.dispose();
});

test('plus creates folders, unlocked folders rename and reorder, and trash removes tiles', async () => {
  const head = new Element('head'); const body = new Element('body');
  let hit = null, panel;
  const handlers = new Map();
  const document = {head, body, createElement: tag => new Element(tag), createElementNS: (_,tag) => new Element(tag),
    addEventListener(name, handler) { handlers.set(name, handler); }, removeEventListener(name) { handlers.delete(name); },
    elementFromPoint() { return hit?.dataset.fwTrash && !panel.classList.contains('fw-drag-active') ? null : hit; },
    fire(name, extra = {}) { handlers.get(name)?.({clientX:0,clientY:0,target:hit,...extra}); }};
  const state = {config:{modules:{dock_folders:{enabled:true,hide_grouped_icons:true,
    root_members:[{key:'overlay:perf',label:'Perf'}],folders:[{id:'utilities',name:'Utilities',members:[]}]}}},
    candidates:[{key:'overlay:perf',label:'Perf',icon:''}],recovered:false};
  const actions = [];
  const window = {frameworkCall(payload) {
    const req = JSON.parse(payload); actions.push(req.action);
    const folders = state.config.modules.dock_folders.folders;
    if (req.action === 'create_folder') folders.push({id:'new_folder',name:req.arg.name,members:[]});
    if (req.action === 'rename_folder') folders.find(f => f.id === req.arg.folder_id).name = req.arg.name;
    if (req.action === 'delete_folder') folders.splice(folders.findIndex(f => f.id === req.arg.folder_id), 1);
    if (req.action === 'reorder_folder') {
      const index = folders.findIndex(f => f.id === req.arg.folder_id);
      const [moving] = folders.splice(index, 1);
      const before = folders.findIndex(f => f.id === req.arg.before_folder_id);
      folders.splice(before < 0 ? folders.length : before, 0, moving);
    }
    if (req.action === 'remove_member') {
      const target = req.arg.folder_id === '@panel' ? state.config.modules.dock_folders.root_members :
        folders.find(f => f.id === req.arg.folder_id).members;
      target.splice(target.findIndex(m => m.key === req.arg.key), 1);
    }
    queueMicrotask(() => window.FrameWorkUI?.receive(req.id, {ok:true,value:state}));
  }};
  vm.runInNewContext(source, {window,document,setInterval:() => 1,clearInterval:() => {},
    setTimeout:() => 1,clearTimeout:() => {},Date,Math});
  await flush();
  panel = body.children.find(child => child.id === 'framework-main');
  window.FrameWorkUI.toggleMenu(); await flush();
  const byLabel = label => find(panel, el => el.attributes.get('aria-label') === label);
  byLabel('Add app or folder').fire('click');
  const addType = byLabel('Add type');
  find(addType, el => el.dataset.fwChoice === 'folder').fire('click');
  const name = find(panel, el => el.tag === 'input' && el.placeholder === 'Folder name');
  name.value = 'Games'; name.fire('input');
  find(panel, el => el.tag === 'button' && el.textContent === 'Create folder').fire('click');
  await flush();
  assert.deepEqual(state.config.modules.dock_folders.folders.map(f => f.name), ['Utilities','Games']);
  byLabel('FrameWork settings').fire('click');
  assert.ok(!find(panel, el => el.tag === 'input' && el.placeholder === 'New folder name'));
  byLabel('Apps').fire('click');
  byLabel('Unlock layout').fire('click');
  byLabel('Folder settings for Games').fire('click');
  assert.ok(find(panel, el => el.tag === 'button' && el.textContent === 'Remove Folder'));
  find(panel, el => el.tag === 'button' && el.textContent === 'Remove Folder').fire('click');
  assert.ok(byLabel('Remove folder Games?'));
  find(panel, el => el.tag === 'button' && el.textContent === 'Cancel').fire('click');
  assert.ok(!actions.includes('delete_folder'));
  const rename = find(panel, el => el.tag === 'input' && el.placeholder === 'Folder name');
  rename.value = 'Favorites';
  find(panel, el => el.tag === 'button' && el.textContent === 'Save name').fire('click');
  await flush();
  assert.equal(state.config.modules.dock_folders.folders[1].name, 'Favorites');
  const handle = find(panel, el => el.className === 'fw-folder' && el.textContent.includes('Favorites'));
  assert.ok(!find(panel, el => el.className === 'fw-folder-handle'));
  hit = find(panel, el => el.dataset.fwFolder === 'utilities');
  handle.fire('pointerdown', {clientX:0,clientY:0});
  document.fire('pointermove', {clientX:20,clientY:0});
  assert.ok(hit.classList.contains('fw-drop-before'));
  assert.match(find(panel, el => el.className === 'fw-drag-hint').textContent, /before Utilities/);
  document.fire('pointerup', {clientX:20,clientY:0});
  await flush();
  assert.deepEqual(state.config.modules.dock_folders.folders.map(f => f.name), ['Favorites','Utilities']);
  const tile = find(panel, el => el.dataset.fwKey === 'overlay:perf');
  hit = find(panel, el => el.dataset.fwTrash);
  tile.fire('pointerdown', {target:tile,clientX:0,clientY:0});
  document.fire('pointermove', {clientX:20,clientY:0});
  assert.ok(hit.classList.contains('fw-drop-target'), 'trash lights up during drag');
  document.fire('pointerup', {clientX:20,clientY:0});
  await flush();
  assert.equal(state.config.modules.dock_folders.root_members.length, 0);
  assert.ok(actions.includes('remove_member'));
  const folderHandle = find(panel, el => el.className === 'fw-folder' && el.textContent.includes('Favorites'));
  hit = find(panel, el => el.dataset.fwTrash);
  folderHandle.fire('pointerdown', {clientX:0,clientY:0});
  document.fire('pointermove', {clientX:20,clientY:0});
  assert.ok(hit.classList.contains('fw-drop-target'), 'trash lights up for folder drag');
  document.fire('pointerup', {clientX:20,clientY:0});
  assert.ok(byLabel('Remove folder Favorites?'));
  find(panel, el => el.tag === 'button' && el.textContent === 'Remove Folder').fire('click');
  await flush();
  assert.ok(actions.includes('delete_folder'));
  assert.deepEqual(state.config.modules.dock_folders.folders.map(f => f.name), ['Utilities']);
  window.FrameWorkUI.dispose();
});

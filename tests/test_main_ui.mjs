import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import vm from 'node:vm';

const source = readFileSync(new URL('../modules/dock_folders/main_ui.js', import.meta.url), 'utf8');

class Element {
  constructor(tag) {
    this.tag = tag; this.className = '';
    // One class list, as in a browser: className and classList are the same attribute.
    const names = () => this.className.split(/\s+/).filter(Boolean);
    this.classList = {add: name => { if (!names().includes(name)) this.className = [...names(), name].join(' '); },
      remove: name => { this.className = names().filter(other => other !== name).join(' '); },
      contains: name => names().includes(name),
      toggle: (name, on = !names().includes(name)) => { this.classList[on ? 'add' : 'remove'](name); return on; }};
    this.children = []; this.handlers = new Map(); this.attributes = new Map();
    this.dataset = {}; this.style = {setProperty(name, value) { this[name] = value; },
      removeProperty(name) { delete this[name]; }}; this.isConnected = true; this.ownText = '';
  }
  set textContent(value) { this.ownText = String(value); this.children = []; }
  get textContent() { return this.ownText + this.children.map(child => child.textContent).join(''); }
  appendChild(child) { child.detach?.(); child.parent = this; this.children.push(child); return child; }
  insertBefore(child, before) {
    if (!before) return this.appendChild(child);
    child.detach?.(); child.parent = this; this.children.splice(this.children.indexOf(before), 0, child); return child;
  }
  detach() { const at = this.parent?.children.indexOf(this) ?? -1; if (at >= 0) this.parent.children.splice(at, 1); this.parent = null; }
  replaceChildren(...children) { this.children = []; this.ownText = ''; children.forEach(child => this.appendChild(child)); }
  remove() { this.detach(); this.isConnected = false; }
  replaceWith(other) { const index = this.parent.children.indexOf(this); this.parent.children[index] = other; other.parent = this.parent; }
  get parentNode() { return this.parent || null; }
  click() { if (!this.disabled) this.fire('click'); }
  dispatchEvent(event) { this.handlers.get(event.type)?.(event); return true; }
  querySelectorAll(selector) { return descendants(this).slice(1).filter(child => child.matches(selector)); }
  get tagName() { return this.tag.toUpperCase(); }
  matches(selector) { return selector.split(',').includes(this.tag); }
  querySelector(selector) { return descendants(this).slice(1).find(child => child.matches(selector)) || null; }
  // Enough markup to tell two builds apart: what the UI sets on its elements.
  get outerHTML() {
    const style = Object.entries(this.style).filter(([, value]) => typeof value !== 'function');
    const own = JSON.stringify([this.className, this.title, this.disabled, this.type, [...this.attributes], this.dataset, style]);
    return `<${this.tag} ${own}>${this.ownText}${this.children.map(child => child.outerHTML).join('')}</${this.tag}>`;
  }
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
      if (selector === '[data-fw-panel-module]' && element.dataset.fwPanelModule) return element;
      if (selector === '.fw-tile-edit' && element.className?.includes('fw-tile-edit')) return element;
      element = element.parent;
    }
    return null;
  }
}
function descendants(root) { return [root, ...root.children.flatMap(descendants)]; }
function find(root, predicate) { return descendants(root).find(predicate); }
const flush = () => new Promise(setImmediate);
// Customization, Tweaks and Settings show one tab at a time: open the one named ('manage:bracers').
// Settings → General and System show all their sections on one page: 'manage-general:streaming'
// opens General.
function openTab(root, tab) {
  const [page] = tab.split(':');
  const single = {'manage-general':'general','manage-system':'system'}[page];
  if (single) return openTab(root, 'manage:' + single);
  if(!find(root,el=>el.dataset?.fwTab===tab)) {
    const parent={'manage-panel':'panel'}[page];
    if(parent)openTab(root,'manage:'+parent);
  }
  const button = find(root, el => el.dataset?.fwTab === tab);
  assert.ok(button, 'there is a ' + tab + ' tab');
  if (button.attributes.get('aria-selected') !== 'true') button.fire('click');
}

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
    config:{modules:{diagnostics:{enabled:true},tweaks:{enabled:true},devices:{enabled:true},customization:{enabled:true,theme:'classic'},cooling:{enabled:true,profile:'stock',custom_curve:[[40,30],[55,35],[70,58],[80,78],[90,98]]},dock_folders:{enabled:true,hide_grouped_icons:false,ignored_apps:[],
      root_members:[],folders:[{id:'utilities',name:'Utilities',members:[]}]}}},
    themes:[{id:'classic',name:'Classic',colors:{passthrough:'#0500ff'},builtin:true,defaults:{passthrough:'#0500ff'}},
      {id:'ember',name:'Ember',colors:{accent:'#ffae70',blue:'#f47b73',surface:'#251a1b',passthrough:'#ff6f00'},builtin:true,
       defaults:{accent:'#ffae70',blue:'#f47b73',surface:'#251a1b',passthrough:'#ff6f00'}}],
    candidates:[{key:'overlay:aux',label:'Aux Button',icon:'/overlays/thumbnail?key=aux'},
      {key:'overlay:perf',label:'Perf',icon:'/overlays/thumbnail?key=perf'},
      {key:'overlay:spare',label:'Spare',icon:''},
      {key:'overlay:extra',label:'Extra',icon:''}],
    recovered:false,
  };
  let opened = [], repairs = 0, clears = 0;
  const stoppedGames = [];
  const pc = {capture:{state:'stuck',reason:'Steam could not start a new capture thread',hangs_detected:1,last_hang:1000},
    repair:{state:'idle',message:''},prevention:{installed:true},steam:{running:true},
    games:[{app_id:620,scope:'app-steam-app620-4.scope',name:'Portal 2'}],
    vr:{values:{multilink:true,foveated_angle:0,encode_sharpening:true,encode_sharpening_strength:0.45,
      share_eye_tracking:false,osc:false,osc_face:false,floor_reflections:true}}};
  const stream = {active:true, links:2};
  const frameVr = {values:{foveated_sharpening:true,highlight_foveated:0,eye_tracking:true,dominant_eye:1,dominant_eye_only:false}};
  const btCalls = [], stripCalls = [];
  const strip = {battery:{percent:98,state:'Plugged in · not charging (full)',charging:false,plugged:true},
    health:{state:'degraded',issues:['Wi-Fi Connection packet loss']},
    bluetooth:{available:true,enabled:true,connected:1}, radios:{wifi:true,airplane:false},
    stream_links:1, tray:{room_view:{present:true,active:false,label:'',icon:[{d:'M1 1L35 35Z',evenodd:true}]},playspace:{present:true,active:false,label:''},
      streaming:{present:true,active:false,label:'Streaming from Veratus-PC',icon:[{d:'M2 2L30 30Z',evenodd:false}]}}, pc_stuck:false};
  const bt = {available:true,enabled:true,scanning:false,
    paired:[{id:7,name:'MX Keys',mac:'AA:BB:CC:DD:EE:FF',kind:'keyboard',paired:true,connected:true,pairing:false,busy:false,battery:15,signal:-50}],
    nearby:[{id:9,name:'Pro Controller',mac:'11:22:33:44:55:66',kind:'gamepad',paired:false,connected:false,pairing:false,busy:false,battery:null,signal:-60},
      {id:11,name:'Tactosy2_L',mac:'11:22:33:44:55:77',kind:'haptic_arms',side:'left',paired:false,connected:false,pairing:false,busy:false,battery:null,signal:-70}],
    vr:[{id:'vr-frame-H',name:'Steam Frame',kind:'vr_headset',side:null,source:'frame',connected:true,battery:97,charging:false,plugged:true,power:'Plugged in · not charging (full)'},
      {id:'vr-frame-R',name:'Steam Frame Controller',kind:'vr_controller',side:'right',source:'frame',connected:true,battery:63,charging:false},
      {id:'vr-pc-T',name:'VIVE Tracker',kind:'vr_tracker',side:null,source:'pc',connected:true,battery:18,charging:false}]};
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
    else if (action === 'set_icon_size') state.config.modules.dock_folders.icon_size = arg.size;
    else if (action === 'set_module_enabled') (state.config.modules[arg.module_id] ||= {enabled:true}).enabled = arg.enabled;
    else if (action === 'set_theme') state.config.modules.customization.theme = arg.theme;
    else if (action === 'set_system_theme') state.config.modules.customization.system_wide = arg.enabled;
    else if (action === 'save_theme' && !arg.id?.startsWith('user_') && arg.id) {
      const theme = state.themes.find(item => item.id === arg.id);
      Object.assign(theme, {colors:{...theme.defaults, passthrough:arg.colors.passthrough, accent:arg.colors.accent}, edited:true});
    } else if (action === 'reset_theme') {
      const theme = state.themes.find(item => item.id === arg.id);
      Object.assign(theme, {colors:{...theme.defaults}, edited:false});
    } else if (action === 'set_theme_tint') state.config.modules.customization.passthrough_theme = arg.enabled;
    else if (action === 'save_theme') {
      const id = arg.id || 'user_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa';
      state.config.modules.customization.profiles ||= [];
      const profile = {id,name:arg.name,colors:arg.colors};
      state.config.modules.customization.profiles = state.config.modules.customization.profiles.filter(p => p.id !== id).concat(profile);
      state.themes = state.themes.filter(p => p.id !== id).concat({...profile,builtin:false});
    } else if (action === 'delete_theme') {
      state.config.modules.customization.profiles = state.config.modules.customization.profiles.filter(p => p.id !== arg.id);
      state.themes = state.themes.filter(p => p.id !== arg.id);
      if (state.config.modules.customization.theme === arg.id) state.config.modules.customization.theme = 'classic';
    }
    else if (action === 'set_strip_collapsed') (state.config.modules.control_strip ||= {enabled:true}).collapsed = arg.collapsed;
    if (['strip_status','set_strip_collapsed'].includes(action)) stripCalls.push([action, arg]);
    if (action === 'set_bluetooth') strip.bluetooth.enabled = arg.enabled;
    if (action === 'strip_action') { stripCalls.push([action, arg]);
      if (arg.name === 'wifi') strip.radios.wifi = arg.enabled;
      if (arg.name === 'airplane') strip.radios.airplane = arg.enabled;
      if (arg.name === 'room_view') strip.tray.room_view.active = !strip.tray.room_view.active; }
    else if (action === 'set_cooling_profile') state.config.modules.cooling.profile = arg.profile;
    else if (action === 'set_cooling_curve') state.config.modules.cooling.custom_curve = arg.points;
    else if (action === 'save_cooling_profile') {
      const cooling = state.config.modules.cooling; cooling.saved_profiles ||= [];
      let entry = cooling.saved_profiles.find(profile => profile.id === arg.id);
      if (!entry) { entry = {id:'profile' + (cooling.saved_profiles.length + 1)}; cooling.saved_profiles.push(entry); }
      Object.assign(entry, {name:arg.name, curve:arg.points});
      Object.assign(cooling, {profile:'custom', custom_curve:arg.points, active_profile:entry.id});
    }
    else if (action === 'use_cooling_profile') {
      const cooling = state.config.modules.cooling, entry = cooling.saved_profiles.find(profile => profile.id === arg.id);
      Object.assign(cooling, {profile:'custom', custom_curve:entry.curve, active_profile:entry.id});
    }
    else if (action === 'delete_cooling_profile') {
      const cooling = state.config.modules.cooling;
      cooling.saved_profiles = cooling.saved_profiles.filter(profile => profile.id !== arg.id);
      Object.assign(cooling, {profile:'stock', active_profile:''});
    }
    else if (action === 'set_strip_item') ((state.config.modules.control_strip ||= {enabled:true}).items ||= {})[arg.item] = arg.enabled;
    else if (action === 'set_panel_sides') Object.assign(state.config.modules.dock_folders, arg);
    if (['devices_status','device_action','devices_scan','set_bluetooth','set_vr_setting'].includes(action)) btCalls.push([action, arg]);
    if (action === 'device_action' && arg.action === 'disconnect') bt.paired[0].connected = false;
    if (action === 'device_action' && arg.action === 'forget') bt.paired = bt.paired.filter(d => d.id !== arg.id);
    if (action === 'devices_scan') bt.scanning = arg.enabled;
    if (action === 'set_vr_setting') (arg.name in frameVr.values ? frameVr.values : pc.vr.values)[arg.name] = arg.value;
    if (action === 'stop_pc_game') {
      stoppedGames.push(arg);
      pc.games = pc.games.filter(game => game.scope !== arg.scope);
    }
    const btView = () => ({...bt, nearby: bt.scanning ? bt.nearby : []});
    const value = ['strip_status','strip_action'].includes(action) ? JSON.parse(JSON.stringify(strip)) :
      ['devices_status','device_action','devices_scan','set_bluetooth'].includes(action) ? btView() :
      ['set_vr_setting','stop_pc_game'].includes(action) ? {paired:true,status:pc,frame_vr:frameVr,streaming:{...stream}} :
      action === 'cooling_status' ? {stock_control:true,framework_controller:false,
      fan_alarm:0,rpm_estimate:3200,pwm:30,hottest:{celsius:52.5}} :
      ['tweaks_status','settings_status'].includes(action) ? {paired:true,status:pc,frame_vr:frameVr,streaming:{...stream}} :
      action === 'appearance_status' ? {values:{passthrough_auto_tint:true,passthrough_hue:0.67,chaperone_style:0,
        chaperone_red:0,chaperone_green:255,chaperone_blue:255,chaperone_opacity:153,chaperone_floor:false,
        chaperone_distance:0.7,chaperone_height:2.4}} :
      ['splash_status','set_splash_folder','set_splash_image','restore_splash_image'].includes(action) ? (() => {
        state.splashCalls = [...(state.splashCalls || []), [action, arg]];
        if (action === 'set_splash_folder') state.splashFolder = arg.path;
        if (action === 'set_splash_image') { state.splashSlot = arg.slot; state.splashSource = arg.path.split('/').pop(); }
        if (action === 'restore_splash_image') state.splashSlot = '';
        return {folder:state.splashFolder || '~/Pictures',
          images:[{path:'/home/steamos/Pictures/moon.png',name:'Moon',bytes:1500000,
            file_url:'file:///home/steamos/Pictures/moon.png'}],
          slots:{background:{installed:state.splashSlot === 'background',managed:state.splashSlot === 'background',
              source:state.splashSlot === 'background' ? state.splashSource : ''},
            logo:{installed:state.splashSlot === 'logo',managed:state.splashSlot === 'logo',
              source:state.splashSlot === 'logo' ? state.splashSource : ''}}};
      })() :
      ['customization_status','set_movie_folder','download_startup_movie','import_startup_movie','select_startup_movie','remove_startup_movie'].includes(action) ? (() => {
        state.movieCalls = [...(state.movieCalls || []), [action, arg]];
        state.customMovies ||= [{id:'custom:intro.webm',filename:'intro.webm',name:'Steamframe Startup',
          source:'Custom',bytes:1000000,selectable:true,managed:false,
          steam_url:'/uioverrides/movies/intro.webm',file_url:'file:///tmp/intro.webm'}];
        state.ownedMovie ||= {id:'owned:26962494458',item_id:'26962494458',name:'Paddles',source:'Owned',
          downloaded:false,selectable:true,managed:false,bytes:0,
          steam_url:'https://shared.steamstatic.com/community_assets/images/items/1675200/a.webm',
          file_url:'https://shared.steamstatic.com/community_assets/images/items/1675200/a.webm'};
        const local = '/communityitemscache/startupmovies/26962494458_abc.webm';
        if (action === 'download_startup_movie' && arg.id === state.ownedMovie.id)
          Object.assign(state.ownedMovie, {downloaded:true, steam_url:local, file_url:'file:///tmp/paddles.webm'});
        if (action === 'set_movie_folder') state.movieFolder = arg.path;
        if (action === 'select_startup_movie' && arg.id === state.ownedMovie.id) {
          state.movieSelection = {path:local,id:'26962494458',shuffle:false};
        } else if (action === 'select_startup_movie') state.movieSelection =
          {path:state.customMovies.find(m => m.id === arg.id)?.steam_url || '',id:'0',shuffle:false};
        if (action === 'remove_startup_movie' && arg.id === state.ownedMovie.id) {
          Object.assign(state.ownedMovie, {downloaded:false, steam_url:'https://x/a.webm', file_url:'https://x/a.webm'});
          if (state.movieSelection?.id === '26962494458') state.movieSelection = {path:'',id:'0',shuffle:false};
        }
        if (action === 'import_startup_movie') state.customMovies.push({id:'custom:framework_clip_0123456789abcdef.webm',
          filename:'framework_clip_0123456789abcdef.webm',name:'Clip',source:'Custom',bytes:2000000,selectable:true,
          managed:true,steam_url:'/uioverrides/movies/framework_clip_0123456789abcdef.webm',file_url:'file:///tmp/clip.webm'});
        if (action === 'remove_startup_movie') state.customMovies = state.customMovies.filter(m => m.id !== arg.id);
        return {movies:[{id:'steam:startup_machine.webm',filename:'startup_machine.webm',name:'Startup machine',
          source:'Steam',bytes:3000000,selectable:false,managed:false,steam_url:'/movies/startup_machine.webm',
          file_url:'file:///tmp/startup_machine.webm'}, ...state.customMovies, {...state.ownedMovie}],
          importable:[{path:'/home/steamos/Videos/clip.webm',name:'Clip',folder:'Videos',bytes:2000000}],
          movie_folder:state.movieFolder || '~/Videos',
          imported_movie:action === 'import_startup_movie' ? 'framework_clip_0123456789abcdef.webm' : undefined,
          selection:state.movieSelection ||= {path:'',id:'0',shuffle:false},selection_available:true,
          system_theme:{active:!!state.config.modules.customization.system_wide,surfaces:9}};
      })() :
      action === 'repair_pc_desktop' ? (repairs++, pc.repair = {state:'restarting',message:'Closing Steam'},
        pc.capture = {state:'idle',hangs_detected:1,last_hang:1000}, {paired:true,status:pc}) :
      action === 'search_icons' ? {results:[{path:'/usr/share/icons/hicolor/48x48/apps/gauge.png',
        name:'gauge',preview:'data:image/png;base64,BB==',too_large:false},
        {path:'/home/steamos/Pictures/huge.png',name:'huge',preview:'',too_large:true}]} :
      action === 'connection_clear' ? (clears++, {summary:{state:'good',links:['Wi-Fi Connection'],issues:[],recent_warnings:0,recent_minutes:10},
        events:[],retention_hours:24}) :
      action === 'diagnostics_status' ? {sampled_at:1000,conflicts:{fan_safe:false,issues:[
        {name:'Other fan override',detail:'Fan service has another drop-in'}]},health:{retention_hours:24,
        summary:{state:'degraded',links:['Wireless Adapter','Wi-Fi Connection'],issues:['Wi-Fi Connection packet loss'],recent_warnings:2,recent_minutes:10},
        events:[{at:990,source:'stream',level:'warn',text:'Wi-Fi Connection packet loss 2%',count:3,
          nearby:[{source:'wifi',text:'Wi-Fi roamed to another access point (5 GHz)',offset:-4}]},
          {at:986,source:'wifi',level:'warn',text:'Wi-Fi roamed to another access point (5 GHz)',count:1,nearby:[]}]},system:{battery:{percent:76,state:'Discharging'},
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
  assert.equal(find(panel, el => el.className === 'fw-head')?.textContent.includes('Apps'), true);
  assert.ok(!find(panel, el => el.className === 'fw-section' && ['Panel apps','Folders'].includes(el.textContent)));

  // Control Strip: its own card above the panel body, with live readings and quick toggles.
  await flush();
  const stripCard = () => find(panel, el => el.dataset?.fwComponent === 'framework.control_strip');
  assert.ok(stripCard(), 'the Control Strip is on by default');
  assert.equal(panel.children[0], stripCard(), 'it sits above the panel');
  assert.equal(panel.children[1].className, 'fw-body');
  assert.equal(panel.className, 'fw-with-strip');
  assert.ok(!/Stream issues|Streaming well/.test(stripCard().textContent), 'no separate health chip');
  assert.match(stripCard().textContent, /98%/);
  const meter = find(stripCard(), el => el.className?.includes?.('fw-battery-meter'));
  assert.equal(meter.children.length, 4, 'Frame battery has four diagonal 25% sections');
  assert.deepEqual(meter.children.map(el => el.style['--fw-battery-fill']),
    ['100%', '100%', '100%', '92%'], 'the last section shows the exact partial charge');
  const stripButtons = () => descendants(stripCard()).filter(el => el.className?.includes?.('fw-strip-btn'));
  assert.deepEqual(stripButtons().map(el => el.children[0].tag), Array(6).fill('svg'), 'six icon-only buttons');
  assert.ok(stripButtons().every(el => el.children[0].children[1].attributes.get('d') === 'M20 3H44L61 20V44L44 61H20L3 44V20Z'),
    'each sits in the octagon frame');
  assert.ok(stripButtons().every(el => !el.ownText), 'no text labels');
  const lastStripAction = () => stripCalls.filter(([a]) => a === 'strip_action').at(-1);
  const stripBtn = label => stripButtons().find(el => el.attributes.get('aria-label')?.startsWith(label));
  assert.ok(!stripBtn('Eye tracking') && !stripBtn('Multi-Link'));
  assert.equal(stripBtn('Bluetooth on').attributes.get('aria-pressed'), 'true');
  assert.ok(stripBtn('Bluetooth on').className.includes('fw-on'));
  // Turning Wi-Fi off cuts the PC stream, so the first tap only arms it.
  stripBtn('Wi-Fi on').fire('click'); await flush();
  assert.ok(!stripCalls.some(([a]) => a === 'strip_action'), 'first tap does not turn Wi-Fi off');
  assert.ok(stripBtn('Tap again to turn off Wi-Fi').className.includes('fw-armed'));
  stripBtn('Tap again to turn off Wi-Fi').fire('click'); await flush(); await flush();
  assert.deepEqual(lastStripAction(), ['strip_action', {name:'wifi', enabled:false}]);
  assert.equal(stripBtn('Wi-Fi off').attributes.get('aria-pressed'), 'false');
  stripBtn('Wi-Fi off').fire('click'); await flush(); await flush();
  assert.deepEqual(lastStripAction(), ['strip_action', {name:'wifi', enabled:true}], 'turning it back on is immediate');
  stripBtn('Airplane mode off').fire('click'); await flush();
  assert.ok(stripBtn('Tap again to turn on airplane mode'), 'airplane mode asks first');
  stripBtn('Room View off').fire('click'); await flush(); await flush();
  assert.deepEqual(lastStripAction(), ['strip_action', {name:'room_view'}]);
  assert.ok(stripBtn('Room View on').className.includes('fw-on'));
  stripBtn('Playspace menu').fire('click'); await flush(); await flush();
  assert.deepEqual(lastStripAction(), ['strip_action', {name:'playspace'}]);
  // The streaming button opens FrameWork's own card in the bar, not Steam's pop-up.
  stripBtn('Streaming from Veratus-PC').fire('click'); await flush(); await flush();
  assert.deepEqual(lastStripAction(), ['strip_action', {name:'playspace'}], 'no Steam pop-up is opened');
  assert.ok(find(panel, el => el.className === 'fw-stream-panel'));
  assert.ok(find(panel, el => el.tag === 'button' && el.textContent === 'Stop Streaming'));
  stripBtn('Streaming from Veratus-PC').fire('click'); await flush();
  assert.ok(!find(panel, el => el.className === 'fw-stream-panel'), 'the same button closes it');
  stripBtn('Bluetooth on').fire('click'); await flush(); await flush();
  assert.deepEqual(btCalls.at(-1), ['set_bluetooth', {enabled:false}]);
  assert.ok(stripBtn('Bluetooth off'));
  assert.ok(!find(stripCard(), el => el.attributes.get('aria-label') === 'Collapse Command Bar'));
  assert.equal(stripCard().children.at(-1).attributes.get('aria-label').startsWith('Frame battery'), true,
    'battery reading is at the right end of the Command Bar');
  const tabs = stripCard().children.filter(el => el.className?.includes?.('fw-strip-tab'));
  assert.ok(tabs.length === 2 && stripCard().className.includes('fw-has-tab'),
    'battery and clock in tabs standing on the bar, so they stay put as the bar changes size');
  const clockTab = tabs.find(el => el.className.includes('fw-clock-tab'));
  assert.match(clockTab.attributes.get('aria-label'), /^Time \d{1,2}:\d{2}/, 'the clock tab shows the time');
  assert.equal(clockTab.dataset.fwClockSize, 'small', 'the clock starts small');
  assert.match(stripCard().textContent, /98%/);
  const roomIcon = descendants(stripBtn('Room View')).find(el => el.attributes?.get?.('d') === 'M1 1L35 35Z');
  assert.ok(roomIcon, 'Room View keeps SteamVR\'s own icon');
  assert.equal(stripBtn('Streaming from').children[0].children.at(-1).children[0].attributes.get('fill'), 'var(--fw-accent-blue)',
    'single link is blue');
  // Already on Apps: no tap needed (a second tap on the open module would collapse it).
  assert.equal(find(panel, el => el.className === 'fw-head-title')?.textContent, 'Apps');
  strip.bluetooth.enabled = true; strip.tray.room_view.active = false;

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
  assert.equal(rail.children[3].attributes.get('aria-label'), 'Devices');
  assert.equal(rail.children[4].attributes.get('aria-label'), 'Monitors');
  assert.equal(rail.children[5].attributes.get('aria-label'), 'Customization');
  assert.ok(descendants(rail.children[5]).filter(el => el.tag === 'circle').length >= 5,
    'Customization uses a painter palette with paint wells');
  assert.equal(rail.children[6].attributes.get('aria-label'), 'Tweaks');
  for (const tab of rail.children.slice(0, 7))
    assert.equal(tab.children[0].children[1].attributes.get('d'), 'M20 3H44L61 20V44L44 61H20L3 44V20Z',
      tab.attributes.get('aria-label') + ' has the octagon frame');
  assert.equal(rail.children[7].attributes.get('aria-label'), 'FrameWork settings');
  assert.equal(rail.children[7].children[0].children[1].attributes.get('d'), 'M20 3H44L61 20V44L44 61H20L3 44V20Z',
    'Settings has the same octagon frame');
  assert.ok(rail.children[7].className.includes('fw-rail-bottom'));

  rail.children[5].fire('click'); await flush(); await flush();
  // Customization shows one tab at a time (Theme, Room, Startup); the tab survives a re-render.
  assert.deepEqual(descendants(panel).filter(el => el.dataset?.fwTab?.startsWith('customization:')).map(el => el.textContent),
    ['Theme', 'Room', 'Startup']);
  assert.equal(find(panel, el => el.tag === 'button' && el.textContent === 'Edit Theme').parent,
    find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save theme choice').parent);
  openTab(panel, 'customization:startup');
  assert.ok(panel.textContent.includes('Startup Video') && panel.textContent.includes('Splash Screen'));
  assert.ok(!find(panel, el => el.tag === 'button' && el.textContent === 'Edit Theme'), 'other tabs are not shown');
  window.FrameWorkUI.receiveState(state); await flush();
  assert.equal(find(panel, el => el.tag === 'button' && el.textContent === 'Custom Boot Videos').parent,
    find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Preview video').parent);
  // Splash screen: a picker each for logo and background, then eye, floppy disk and trash.
  assert.ok(!find(panel, el => el.tag === 'button' && el.textContent === 'Customize Splash Images'));
  assert.ok(find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save splash screen').disabled, 'nothing to save until a picker changes');
  assert.ok(find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Remove custom splash images').disabled, 'nothing custom to remove');
  find(panel, el => el.attributes.get('aria-label') === 'Background image picker').fire('click');
  find(panel, el => el.tag === 'button' && el.textContent === 'Moon').fire('click');
  assert.match(find(panel, el => el.attributes.get('aria-label') === 'Background image picker').textContent, /^Moon/);
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Preview splash screen').fire('click');
  const stage = find(panel, el => el.attributes.get('aria-label') === 'Splash screen preview');
  assert.ok(stage, 'the preview opens in the section');
  assert.ok(!find(panel, el => el.className === 'fw-confirm-backdrop'), 'not as a dialog over the panel');
  const pickerIndex = content => descendants(content).findIndex(el => el.attributes.get('aria-label') === 'Background image picker');
  assert.ok(descendants(panel).indexOf(stage) > pickerIndex(panel), 'below the pickers and buttons');
  assert.ok(panel.textContent.includes('Logo: the stock image'));
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Hide splash screen preview').fire('click');
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Splash screen preview'), 'the eye hides it again');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save splash screen').fire('click');
  await flush(); await flush(); await flush();
  assert.deepEqual(state.splashCalls.at(-1), ['set_splash_image',
    {slot:'background',path:'/home/steamos/Pictures/moon.png'}]);
  assert.match(find(panel, el => el.attributes.get('aria-label') === 'Background image picker').textContent, /^Moon/);
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Remove custom splash images').fire('click');
  assert.notDeepEqual(state.splashCalls.at(-1), ['restore_splash_image', {slot:'background'}], 'the first tap only arms Remove');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Tap again to confirm: Remove custom splash images').fire('click');
  await flush(); await flush(); await flush();
  assert.deepEqual(state.splashCalls.at(-1), ['restore_splash_image', {slot:'background'}]);
  assert.match(find(panel, el => el.attributes.get('aria-label') === 'Background image picker').textContent, /^Stock/);
  assert.equal(find(panel, el => el.className === 'fw-set-value').textContent, 'Steam default', 'playing at startup');
  assert.ok(!panel.textContent.includes('Steamframe Startup'), 'movie list starts collapsed');
  find(panel, el => el.attributes.get('aria-label') === 'Startup video picker').fire('click');
  assert.ok(panel.textContent.includes('Steamframe Startup'));
  assert.ok(panel.textContent.includes('Steam default · current'));
  assert.ok(panel.textContent.includes('Steam clips · preview only'), 'built-in clips are grouped');
  find(panel, el => el.textContent === 'Startup machine').fire('click');
  assert.ok(find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Use this video at startup').disabled, 'built-in clips are preview only');
  find(panel, el => el.attributes.get('aria-label') === 'Startup video picker').fire('click');
  find(panel, el => el.textContent === 'Steamframe Startup').fire('click');
  assert.ok(!find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Remove video'), 'hand-placed clips are not removable');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Preview video').fire('click');
  const previewVideo = find(panel, el => el.tag === 'video');
  assert.equal(previewVideo.src, '/uioverrides/movies/intro.webm');
  previewVideo.videoWidth = 1186; previewVideo.videoHeight = 544; previewVideo.fire('loadedmetadata');
  assert.ok(panel.textContent.includes('Steam may crop this'), 'wide videos show a fit warning');
  window.FrameWorkUI.receiveState(state); await flush();
  assert.equal(find(panel, el => el.tag === 'video'), previewVideo, 'a background re-render keeps the playing video');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Close preview').fire('click');
  assert.ok(!find(panel, el => el.tag === 'video'));
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Use this video at startup').fire('click'); await flush(); await flush();
  assert.equal(state.movieSelection.path, '/uioverrides/movies/intro.webm');
  assert.equal(find(panel, el => el.className === 'fw-set-value').textContent, 'Steamframe Startup', 'playing at startup');
  // Custom videos are configured in a modal; importing previews without setting.
  assert.ok(!find(panel, el => el.dataset?.fwKeyboardField === 'import-startup-movie'));
  find(panel, el => el.tag === 'button' && el.textContent === 'Custom Boot Videos').fire('click');
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Custom Boot Videos'));
  assert.ok(panel.textContent.includes('up to 2 minutes'));
  const movieFolderField = find(panel, el => el.dataset?.fwKeyboardField === 'custom-boot-video-folder');
  movieFolderField.value = '~/Videos/Boot Clips'; movieFolderField.fire('input');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save folder').fire('click'); await flush(); await flush();
  assert.deepEqual(state.movieCalls.at(-1), ['set_movie_folder', {path:'~/Videos/Boot Clips'}]);
  find(panel, el => el.tag === 'button' && el.textContent === 'Clip · 1.9 MB').fire('click');
  find(panel, el => el.tag === 'button' && el.textContent === 'Add and Preview').fire('click'); await flush(); await flush();
  assert.ok(find(panel, el => el.tag === 'video'), 'adding a custom clip opens its preview');
  assert.equal(state.movieSelection.path, '/uioverrides/movies/intro.webm', 'preview does not set the new clip');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Close preview').fire('click');
  assert.deepEqual(state.movieCalls.at(-1), ['import_startup_movie', {path:'/home/steamos/Videos/clip.webm'}]);
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Close Custom Boot Videos').fire('click');
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Custom Boot Videos'));
  assert.match(find(panel, el => el.attributes.get('aria-label') === 'Startup video picker').textContent, /^Clip/);
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Remove video').fire('click');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Tap again to confirm: Remove video').fire('click'); await flush(); await flush();
  assert.deepEqual(state.movieCalls.at(-1), ['remove_startup_movie', {id:'custom:framework_clip_0123456789abcdef.webm'}]);
  assert.match(find(panel, el => el.attributes.get('aria-label') === 'Startup video picker').textContent, /^Steam default/);
  // Owned Points Shop movies: listed, previewable from Steam, downloaded on use, removable.
  find(panel, el => el.attributes.get('aria-label') === 'Startup video picker').fire('click');
  assert.ok(panel.textContent.includes('Owned on Steam'));
  find(panel, el => el.tag === 'button' && el.textContent === 'Paddles · download').fire('click');
  assert.ok(find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Download and preview'));
  assert.ok(!find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Remove download'), 'nothing to remove yet');
  assert.ok(find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Use this video at startup').disabled);
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Download and preview').fire('click'); await flush(); await flush();
  assert.deepEqual(state.movieCalls.at(-1), ['download_startup_movie', {id:'owned:26962494458'}]);
  assert.equal(find(panel, el => el.tag === 'video').src, '/communityitemscache/startupmovies/26962494458_abc.webm');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Close preview').fire('click');
  assert.equal(find(panel, el => el.className === 'fw-set-value').textContent, 'Steamframe Startup', 'preview kept the prior selection');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Use this video at startup').fire('click');
  await flush(); await flush();
  assert.deepEqual(state.movieCalls.at(-1), ['select_startup_movie', {id:'owned:26962494458'}]);
  assert.equal(find(panel, el => el.className === 'fw-set-value').textContent, 'Paddles', 'playing at startup');
  assert.ok(find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Use this video at startup').disabled, 'already in use');
  find(panel, el => el.attributes.get('aria-label') === 'Startup video picker').fire('click');
  assert.ok(find(panel, el => el.tag === 'button' && el.textContent === 'Paddles · current'));
  find(panel, el => el.attributes.get('aria-label') === 'Startup video picker').fire('click');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Remove download').fire('click');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Tap again to confirm: Remove download').fire('click'); await flush(); await flush();
  assert.deepEqual(state.movieCalls.at(-1), ['remove_startup_movie', {id:'owned:26962494458'}]);
  assert.equal(find(panel, el => el.className === 'fw-set-value').textContent, 'Steam default', 'playing at startup');
  assert.ok(find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Download and preview'), 'still owned, can download again');
  openTab(panel, 'customization:theme');
  find(panel, el => el.attributes.get('aria-label') === 'Preview Ember theme').fire('click');
  assert.equal(panel.style['--fw-theme-accent'], '#ffae70');
  assert.ok(!panel.textContent.includes('Restore Classic'));
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save theme choice').fire('click'); await flush(); await flush();
  assert.equal(state.config.modules.customization.theme, 'ember');
  const wide = find(panel, el => el.attributes.get('aria-label') === 'Apply System-Wide');
  assert.equal(wide.checked, false, 'System-Wide is opt-in');
  assert.ok(!panel.textContent.includes('Also recolor Steam and SteamVR menus'));
  wide.checked = true; wide.fire('change'); await flush(); await flush();
  assert.equal(state.config.modules.customization.system_wide, true);
  assert.equal(find(panel, el => el.attributes.get('aria-label') === 'Apply System-Wide').checked, true);
  assert.ok(!panel.textContent.includes('Steam and SteamVR use this theme on 9 surfaces'));
  const wideOff = find(panel, el => el.attributes.get('aria-label') === 'Apply System-Wide');
  wideOff.checked = false; wideOff.fire('change'); await flush(); await flush();
  assert.equal(state.config.modules.customization.system_wide, false);
  find(panel, el => el.tag === 'button' && el.textContent === 'Edit Theme').fire('click'); await flush();
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Edit Themes'));
  // A built-in theme opens drafted (Ember is in use): its name is fixed and it cannot be deleted.
  assert.equal(find(panel, el => el.dataset?.fwKeyboardField === 'theme-name').value, 'Ember');
  assert.ok(find(panel, el => el.dataset?.fwKeyboardField === 'theme-name').disabled);
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Delete theme'));
  assert.ok(!find(panel, el => el.tag === 'button' && el.textContent === 'Reset to Default'), 'nothing to reset yet');
  find(panel, el => el.attributes.get('aria-label') === 'Pick Passthrough color').fire('click');
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Brightness'), 'the passthrough tint is a hue alone');
  find(panel, el => el.attributes.get('aria-label') === 'Choose color #00ff00').fire('click');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save theme').fire('click'); await flush(); await flush();
  assert.equal(state.themes.find(item => item.id === 'ember').colors.passthrough, '#00ff00');
  // An edited built-in theme carries a mark, and Reset to Default (tapped twice) restores it.
  const emberCard = find(panel, el => el.attributes.get('aria-label') === 'Preview Ember theme');
  assert.ok(find(emberCard, el => el.attributes.get('aria-label') === 'Edited'), 'edited mark');
  assert.ok(!find(find(panel, el => el.attributes.get('aria-label') === 'Preview Classic theme'),
    el => el.attributes.get('aria-label') === 'Edited'));
  find(panel, el => el.tag === 'button' && el.textContent === 'Reset to Default').fire('click'); await flush();
  find(panel, el => el.tag === 'button' && el.textContent === 'Confirm Reset').fire('click'); await flush(); await flush();
  assert.equal(state.themes.find(item => item.id === 'ember').edited, false);
  assert.ok(!find(find(panel, el => el.attributes.get('aria-label') === 'Preview Ember theme'),
    el => el.attributes.get('aria-label') === 'Edited'));
  // Room: Match Tint to Theme shows the theme's tint and leads to the theme's editor.
  openTab(panel, 'customization:room'); await flush(); await flush();
  assert.ok(panel.textContent.includes('Match Tint to Theme') && !panel.textContent.includes('Match Tint to Content'));
  const match = find(panel, el => el.attributes.get('aria-label') === 'Match passthrough tint to theme');
  assert.equal(match.checked, false);
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Change Passthrough Color'), 'its own colour while off');
  match.checked = true; match.fire('change'); await flush(); await flush();
  assert.equal(state.config.modules.customization.passthrough_theme, true);
  assert.ok(panel.textContent.includes('Ember sets the tint'));
  find(panel, el => el.attributes.get('aria-label') === "Edit the Ember theme's passthrough color").fire('click'); await flush();
  assert.equal(find(panel, el => el.dataset?.fwKeyboardField === 'theme-name').value, 'Ember');
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Hue'), 'opens on the passthrough picker');
  find(panel, el => el.attributes.get('aria-label') === 'Close Edit Themes').fire('click'); await flush();
  openTab(panel, 'customization:theme');
  find(panel, el => el.tag === 'button' && el.textContent === 'Edit Theme').fire('click'); await flush();
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'New theme').fire('click'); await flush();
  const themeName = find(panel, el => el.dataset?.fwKeyboardField === 'theme-name');
  themeName.value = 'Sunset'; themeName.fire('input');
  assert.ok(!find(panel, el => el.dataset?.fwKeyboardField === 'theme-accent'), 'no hex text field');
  find(panel, el => el.attributes.get('aria-label') === 'Pick Accent color').fire('click');
  const brightness = find(panel, el => el.attributes.get('aria-label') === 'Brightness');
  brightness.fire('pointerdown');
  brightness.value = 80; brightness.fire('input');
  assert.match(panel.style['--fw-theme-accent'], /^#[0-9a-f]{6}$/);
  // A changed state (an identical one is not rendered at all).
  window.FrameWorkUI.receiveState({...state, pushed:1}); await flush();
  assert.equal(find(panel, el => el.attributes.get('aria-label') === 'Brightness'), brightness,
    'a state push during a slider drag waits for the drag to end');
  brightness.fire('change');
  assert.notEqual(find(panel, el => el.attributes.get('aria-label') === 'Brightness'), brightness,
    'the held render runs once the drag ends');
  find(panel, el => el.attributes.get('aria-label') === 'Choose color #8e0b0b').fire('click');
  assert.equal(panel.style['--fw-theme-accent'], '#8e0b0b');
  assert.equal(find(panel, el => el.attributes.get('aria-label') === 'Choose color #8e0b0b').attributes.get('aria-pressed'),
    'true', 'the picker stays open on the chosen preset for fine-tuning');
  const nameField = find(panel, el => el.dataset?.fwKeyboardField === 'theme-name');
  nameField.value = '  '; nameField.fire('input');
  assert.ok(find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save theme').disabled, 'a blank name cannot be saved');
  nameField.value = 'Sunset'; nameField.fire('input');
  assert.ok(!find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save theme').disabled);
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save theme').fire('click'); await flush(); await flush();
  assert.equal(state.config.modules.customization.profiles[0].name, 'Sunset');
  assert.equal(state.config.modules.customization.profiles[0].colors.accent, '#8e0b0b');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save theme choice').fire('click'); await flush(); await flush();
  assert.equal(state.config.modules.customization.theme, 'user_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa');
  find(panel, el => el.tag === 'button' && el.textContent === 'Edit Theme').fire('click'); await flush();
  descendants(panel).filter(el => el.tag === 'button' && el.textContent === 'Sunset').at(-1).fire('click'); await flush();
  const rename = find(panel, el => el.dataset?.fwKeyboardField === 'theme-name');
  rename.value = 'Evening'; rename.fire('input');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save theme').fire('click'); await flush(); await flush();
  assert.equal(state.config.modules.customization.profiles[0].name, 'Evening');
  find(panel, el => el.tag === 'button' && el.textContent === 'Edit Theme').fire('click'); await flush();
  descendants(panel).filter(el => el.tag === 'button' && el.textContent === 'Evening').at(-1).fire('click'); await flush();
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Delete theme').fire('click'); await flush();
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Tap again to confirm: Delete theme').fire('click'); await flush(); await flush();
  assert.equal(state.config.modules.customization.theme, 'classic');
  assert.equal(state.config.modules.customization.profiles.length, 0);
  find(panel, el => el.attributes.get('aria-label') === 'Apps').fire('click'); await flush();

  // Devices: paired devices with battery, a confirmed Forget, and a scan that stops on leaving.
  find(panel, el => el.attributes.get('aria-label') === 'Devices').fire('click'); await flush(); await flush();
  assert.ok(panel.textContent.includes('MX Keys'));
  assert.ok(panel.textContent.includes('Keyboard · Connected'));
  assert.ok(panel.textContent.includes('VR & Controllers'));
  assert.ok(panel.textContent.includes('Steam Frame ControllerVR controller · Right · Connected · 63%'));
  assert.ok(panel.textContent.includes('VR headset · Connected · 97%'));
  assert.ok(!panel.textContent.includes('Plugged in · not charging'), 'power state is an icon beside the battery meter');
  const headsetRow = find(panel, el => el.dataset?.fwDevice === 'vr-frame-H');
  assert.ok(find(headsetRow, el => el.className === 'fw-battery-meter'), 'devices use the battery meter');
  assert.ok(find(headsetRow, el => el.attributes.get('aria-label') === 'Plugged in, not charging'), 'plug with a check mark');
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Plugged in, charging'));
  assert.ok(panel.textContent.includes('Tracker · On PC · Connected · 18%'));
  assert.ok(panel.textContent.indexOf('VR & Controllers') < panel.textContent.indexOf('Bluetooth Devices'));
  const battery = find(panel, el => el.className?.includes?.('fw-battery-percent') && el.textContent === '15%');
  assert.ok(battery.className.includes('fw-low'), 'low battery is highlighted');
  find(panel, el => el.tag === 'button' && el.textContent === 'Disconnect').fire('click');
  await flush(); await flush();
  assert.deepEqual(btCalls.at(-1), ['device_action', {action:'disconnect', id:7}]);
  assert.ok(panel.textContent.includes('Not connected'));
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Forget MX Keys').fire('click');
  assert.ok(!btCalls.some(([a, arg]) => a === 'device_action' && arg.action === 'forget'), 'first press only asks');
  assert.ok(!panel.textContent.includes('Pro Controller'), 'nearby devices only while searching');
  const power = find(panel, el => el.attributes.get('aria-label') === 'Bluetooth');
  assert.equal(power.attributes.get('role'), 'switch');
  assert.ok(power.className.includes('fw-switch'), 'Bluetooth power is a slider switch');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Search for devices').fire('click');
  await flush(); await flush();
  assert.ok(panel.textContent.includes('Pro Controller'));
  assert.ok(panel.textContent.includes('bHaptics sleeves · Left'));
  assert.ok(find(panel, el => el.className === 'fw-device fw-haptic'), 'bHaptics devices get their own styling');
  const searching = find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Stop searching');
  assert.equal(searching.attributes.get('aria-pressed'), 'true');
  assert.ok(searching.className.includes('fw-searching'));
  find(panel, el => el.tag === 'button' && el.textContent === 'Pair').fire('click');
  await flush(); await flush();
  assert.deepEqual(btCalls.at(-1), ['device_action', {action:'pair', id:9}]);
  find(panel, el => el.attributes.get('aria-label') === 'Cooling').fire('click'); await flush();
  assert.deepEqual(btCalls.at(-1), ['devices_scan', {enabled:false}], 'leaving Devices stops the search');
  find(panel, el => el.attributes.get('aria-label') === 'Devices').fire('click'); await flush(); await flush();
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Forget MX Keys').fire('click');
  find(panel, el => el.tag === 'button' && el.textContent === 'Forget' && el.className.includes('fw-danger')).fire('click');
  await flush(); await flush();
  assert.ok(panel.textContent.includes('No paired devices yet.'));

  // Tweaks: a stuck PC Desktop capture asks before restarting Steam on the PC.
  find(panel, el => el.attributes.get('aria-label') === 'Tweaks').fire('click'); await flush(); await flush();
  assert.ok(!panel.textContent.includes('Running PC games'));
  window.FrameWorkUI.openPage('manage');openTab(panel,'manage-general:streaming');await flush();await flush();
  const multi = find(panel, el => el.attributes.get('aria-label') === 'Multi-Link streaming');
  assert.equal(multi.checked, true);
  multi.checked = false; multi.fire('change'); await flush(); await flush();
  assert.deepEqual(btCalls.at(-1), ['set_vr_setting', {name:'multilink', value:false}]);
  assert.equal(find(panel, el => el.attributes.get('aria-label') === 'Multi-Link streaming').checked, false);
  assert.ok(panel.textContent.includes('Default'), 'foveated area starts at the default');
  find(panel, el => el.attributes.get('aria-label') === 'Foveated area: More area').fire('click');
  await flush(); await flush();
  assert.deepEqual(btCalls.at(-1), ['set_vr_setting', {name:'foveated_angle', value:2}]);
  assert.ok(panel.textContent.includes('+2°'));
  assert.ok(panel.textContent.includes('Sharpening strength'), 'strength shows while sharpening is on');
  // "Disable floor reflections" reads the opposite of SteamVR's enableLTCReflections.
  window.FrameWorkUI.openPage('tweaks');await flush();await flush();
  const floor = () => find(panel, el => el.attributes.get('aria-label') === 'Disable floor reflections');
  assert.equal(floor().checked, false, 'reflections on (SteamVR default): Disable is off');
  floor().checked = true; floor().fire('change'); await flush(); await flush();
  assert.deepEqual(btCalls.at(-1), ['set_vr_setting', {name:'floor_reflections', value:false}]);
  assert.equal(floor().checked, true);
  window.FrameWorkUI.openPage('manage');openTab(panel,'manage-general:eyes');await flush();await flush();
  find(panel, el => el.tag === 'button' && el.textContent === 'Left').fire('click');
  await flush(); await flush();
  assert.deepEqual(btCalls.at(-1), ['set_vr_setting', {name:'dominant_eye', value:0}]);
  assert.equal(find(panel, el => el.tag === 'button' && el.textContent === 'Left').attributes.get('aria-pressed'), 'true', 'current choice is selected');
  const allSwitches = root => { const out = []; (function walk(el) {
    if (el.tag === 'input' && el.type === 'checkbox') out.push(el); (el.children || []).forEach(walk); })(root); return out; };
  assert.ok(allSwitches(panel).length >= 2);
  for (const box of allSwitches(panel)) assert.equal(box.attributes.get('role'), 'switch',
    `${box.attributes.get('aria-label')} is a slider switch`);
  const eyes = find(panel, el => el.attributes.get('aria-label') === 'Eye tracking');
  eyes.checked = false; eyes.fire('change'); await flush(); await flush();
  assert.ok(!panel.textContent.includes('Dominant eye'), 'eye options hide while eye tracking is off');
  // Without a PC stream, streaming settings keep their values but cannot be changed.
  stream.active = false; stream.links = 0;
  find(panel, el => el.attributes.get('aria-label') === 'Apps').fire('click'); await flush();
  find(panel, el => el.attributes.get('aria-label') === 'Tweaks').fire('click'); await flush(); await flush();
  window.FrameWorkUI.openPage('manage');await flush();await flush();openTab(panel,'manage-general:streaming');
  assert.ok(panel.textContent.includes('Not streaming'));
  assert.ok(panel.textContent.includes('Start streaming from the PC to change this.'), 'locked rows say why');
  const lockedMulti = find(panel, el => el.attributes.get('aria-label') === 'Multi-Link streaming');
  assert.equal(lockedMulti.checked, false, 'shows the configured value');
  assert.ok(lockedMulti.disabled && lockedMulti.parent.parent.className.includes('fw-locked'));
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Foveated sharpening').disabled);
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Foveated area: More area').disabled);
  assert.ok(find(panel, el => el.tag === 'button' && el.textContent === 'Solid').disabled);
  openTab(panel,'manage-general:eyes');
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Eye tracking').disabled,
    "the Frame's own eye tracking stays editable");
  stream.active = true; stream.links = 2;
  find(panel, el => el.attributes.get('aria-label') === 'Apps').fire('click'); await flush();
  assert.ok(!panel.textContent.includes('PC Desktop capture is stuck'), 'the fix lives on the Tweaks page only');
  find(panel, el => el.attributes.get('aria-label') === 'Tweaks').fire('click'); await flush(); await flush();
  assert.ok(panel.textContent.includes('PC Desktop capture is stuck'), 'said at the top of every Tweaks tab');
  openTab(panel,'tweaks:desktop');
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
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save name').fire('click');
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

  find(panel, el => el.attributes.get('aria-label') === 'FrameWork settings').fire('click'); openTab(panel, 'manage:general');
  openTab(panel,'manage-panel:appearance');
  const smallIcons = find(panel, el => el.attributes.get('aria-label') === 'Small icons');
  assert.equal(smallIcons.textContent, 'S');
  smallIcons.fire('click'); await flush();
  assert.equal(state.config.modules.dock_folders.icon_size, 'small');
  assert.equal(panel.style['--fw-tile-min'], '70px');
  assert.equal(panel.style['--fw-tile-icon'], '28px');
  assert.equal(panel.style['--fw-rail-icon'], '27px');
  openTab(panel,'manage-panel:apps');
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
  // Fan profiles are named: "+ New Profile" opens the curve editor, the floppy disk saves it.
  find(panel, el => el.attributes.get('aria-label') === 'Choose Cooling profile').fire('click');
  assert.ok(!find(panel, el => el.tag === 'button' && el.textContent === 'Custom'), 'no unnamed Custom entry');
  find(panel, el => el.tag === 'button' && el.textContent === '+ New Profile').fire('click');
  await flush();
  assert.equal(state.config.modules.cooling.profile, 'full', 'nothing changes until the new profile is saved');
  const curvePlot = find(panel, el => el.attributes.get('aria-label') === 'Custom fan speed curve');
  assert.ok(curvePlot);
  assert.deepEqual(descendants(curvePlot).filter(el => el.attributes.get('data-fw-guide')).map(el => el.attributes.get('data-fw-guide')),
    ['40', '55', '70', '80', '90'], 'a dotted guide at every temperature the curve is set at');
  assert.ok(descendants(curvePlot).filter(el => el.attributes.get('data-fw-guide')).every(el => el.attributes.get('stroke-dasharray')));
  assert.match(panel.textContent, /Fan output \(% of max\)/);
  assert.match(panel.textContent, /31%/);
  assert.ok(!panel.textContent.includes('PWM'), 'no raw temperature and PWM line under the picker');
  const saveProfile = () => find(panel, el => el.attributes.get('aria-label') === 'Save fan profile');
  assert.ok(saveProfile().disabled, 'a profile needs a name');
  const profileName = find(panel, el => el.dataset?.fwKeyboardField === 'cooling-profile-name');
  profileName.value = 'Night'; profileName.fire('input');
  assert.ok(!saveProfile().disabled);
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
  saveProfile().fire('click');
  await flush();
  assert.equal(state.config.modules.cooling.custom_curve[0][1], 31);
  assert.deepEqual(state.config.modules.cooling.saved_profiles.map(profile => profile.name), ['Night']);
  assert.equal(state.config.modules.cooling.active_profile, 'profile1');
  assert.match(find(panel, el => el.attributes.get('aria-label') === 'Choose Cooling profile').textContent, /^Profile: Night/);
  find(panel, el => el.attributes.get('aria-label') === 'Choose Cooling profile').fire('click');
  find(panel, el => el.tag === 'button' && el.textContent === 'Quiet').fire('click'); await flush();
  find(panel, el => el.attributes.get('aria-label') === 'Choose Cooling profile').fire('click');
  find(panel, el => el.tag === 'button' && el.textContent === 'Night').fire('click'); await flush();
  assert.equal(state.config.modules.cooling.active_profile, 'profile1', 'a saved profile is chosen by name');
  find(panel, el => el.attributes.get('aria-label') === 'Remove fan profile Night').fire('click');
  assert.equal(state.config.modules.cooling.saved_profiles.length, 1, 'the first tap only arms the trash button');
  find(panel, el => el.attributes.get('aria-label') === 'Tap again to confirm: Remove fan profile Night').fire('click');
  await flush();
  assert.equal(state.config.modules.cooling.saved_profiles.length, 0);
  assert.equal(state.config.modules.cooling.profile, 'stock');
  find(panel, el => el.attributes.get('aria-label') === 'Diagnostics').fire('click');
  await flush();
  const diagnosticsHead = find(panel, el => el.classList.contains('fw-diagnostics-head'));
  assert.equal(diagnosticsHead.children[1].textContent,
    `Updated: ${new Date(1000 * 1000).toLocaleTimeString()}`);
  assert.ok(find(panel, el => el.className === 'fw-home-divider'), 'module title has a divider');
  assert.ok(!panel.textContent.includes('Sources:'));
  assert.ok(find(panel, el => el.dataset.fwComponent === 'framework.status'));
  assert.match(panel.textContent, /76%/);
  assert.ok(find(panel, el => el.dataset.fwComponent === 'framework.connection.stream'));
  assert.match(panel.textContent, /System disk free/);
  assert.match(panel.textContent, /User disk free/);
  assert.match(panel.textContent, /891.3 \/ 928.5 GiB/);
  assert.match(panel.textContent, /GPU load/);
  assert.match(panel.textContent, /Wireless AdapterConnected · Excellent/);
  assert.match(panel.textContent, /Wi-Fi Connection loss · ping0% · 11.2 ms/);
  assert.match(panel.textContent, /Signal-41 dBm · 5 GHz \(5500 MHz\)/);
  const cards = [];
  (function walk(el) { if (el.className === 'fw-card') cards.push(el); (el.children || []).forEach(walk); })(panel);
  assert.deepEqual(cards.map(el => el.dataset.fwComponent), ['framework.status', 'framework.conflicts',
    'framework.connection.stream', 'framework.connection.wifi', 'framework.connection.bridges', 'framework.connection.health'],
    'every Diagnostics section is its own collapsible card');
  find(panel, el => el.attributes.get('aria-label') === 'Collapse Compatibility').fire('click');
  assert.ok(!panel.textContent.includes('Other fan override'), 'a collapsed card hides its rows');
  diagnosticsTick(); await flush();
  assert.ok(!panel.textContent.includes('Other fan override'), 'a refresh keeps the card collapsed');
  find(panel, el => el.attributes.get('aria-label') === 'Expand Compatibility').fire('click');
  assert.match(panel.textContent, /Compatibility/);
  assert.match(panel.textContent, /Other fan overrideFan service has another drop-in/);
  assert.equal((panel.textContent.match(/Wireless Adapter/g) || []).length, 2, 'each link appears once plus its loss · ping row');
  assert.ok(panel.textContent.indexOf('PC Streaming') < panel.textContent.indexOf('Frame Wi-Fi'));
  assert.ok(panel.textContent.indexOf('Frame Wi-Fi') < panel.textContent.indexOf('Recent Events'));
  assert.ok(find(panel, el => el.dataset.fwComponent === 'framework.connection.health'));
  assert.match(panel.textContent, /Streaming with issues/);
  assert.match(panel.textContent, /Wi-Fi Connection packet loss 2% \(×3\)/);
  assert.match(panel.textContent, /Nearby: Wi-Fi · Wi-Fi roamed to another access point \(5 GHz\) \(-4s\)/);
  find(panel, el => el.tag === 'button' && el.textContent === 'Clear history').fire('click');
  await flush();
  assert.equal(clears, 1);
  assert.match(panel.textContent, /No connection events recorded yet/);
  const diagnosticsContent = find(panel, el => el.className === 'fw-content');
  diagnosticsContent.scrollTop = 220;
  diagnosticsTick(); await flush();
  assert.equal(find(panel, el => el.className === 'fw-content'), diagnosticsContent);
  assert.equal(diagnosticsContent.scrollTop, 220);
  find(panel, el => el.attributes.get('aria-label') === 'FrameWork settings').fire('click'); openTab(panel, 'manage:bar');
  const stripToggle = find(panel, el => el.attributes.get('aria-label') === 'Enable Command Bar module');
  stripToggle.checked = false; stripToggle.fire('change'); await flush();
  assert.ok(!find(panel, el => el.dataset?.fwComponent === 'framework.control_strip'), 'turning it off removes the strip');
  assert.equal(panel.children[0].className, 'fw-body', 'the panel takes back the space');
  const stripBack = find(panel, el => el.attributes.get('aria-label') === 'Enable Command Bar module');
  stripBack.checked = true; stripBack.fire('change'); await flush();
  for (const box of allSwitches(panel)) assert.equal(box.attributes.get('role'), 'switch',
    `${box.attributes.get('aria-label')} is a slider switch`);
  openTab(panel, 'manage:general');
  openTab(panel,'manage-system:modules');
  const appsToggle = find(panel, el => el.attributes.get('aria-label') === 'Enable Apps module');
  assert.ok(appsToggle);
  appsToggle.checked = false; appsToggle.fire('change'); await flush();
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Apps'));
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'FrameWork settings'));
  const reenable = find(panel, el => el.attributes.get('aria-label') === 'Enable Apps module');
  reenable.checked = true; reenable.fire('change'); await flush();
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Apps'));
  for (const label of ['Apps','Cooling','Diagnostics','Devices','Monitors','Customization','Tweaks']) {
    openTab(panel,'manage-system:modules');
    const toggle = find(panel, el => el.attributes.get('aria-label') === `Enable ${label} module`);
    toggle.checked = false; toggle.fire('change'); await flush();
  }
  assert.equal(find(panel, el => el.className === 'fw-rail').children.length, 1,
    'Settings remains in the rail when every optional page is disabled');
  find(panel, el => el.attributes.get('aria-label') === 'Close Settings module').fire('click');
  assert.equal(panel.style.display, 'flex');
  assert.ok(find(panel, el => el.className === 'fw-rail'));
  assert.ok(stripCard());
  window.FrameWorkUI.toggleMenu();
  assert.equal(panel.style.display, 'none');
  window.FrameWorkUI.toggleMenu(); await flush();
  assert.ok(find(panel, el => el.classList?.contains('fw-module-closed')), 'it reopens collapsed, as it was left');
  find(panel, el => el.attributes.get('aria-label') === 'FrameWork settings').fire('click'); await flush();
  openTab(panel,'manage-system:modules');
  assert.ok(find(panel, el => el.attributes.get('aria-label') === 'Enable Apps module'),
    'Settings (the only module left) opens so disabled modules can be restored');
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
  const native = {attached:true, attach() {}, zoom: factor => zooms.push(factor), zoomTo: value => zooms.push(value),
    zoomLevel:0.81, reset: () => resets++};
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
  // Docking is on the navigation rail, just above Settings, not on the Command Bar.
  const rail = find(panel, el => el.tag === 'nav');
  const railLabels = rail.children.map(el => el.attributes.get('aria-label'));
  assert.deepEqual(railLabels.slice(-2), ['Detach from the active window', 'FrameWork settings']);
  assert.ok(rail.children.at(-2).className.includes('fw-rail-bottom') && !rail.children.at(-1).className.includes('fw-rail-bottom'));
  byLabel('Cooling').fire('click'); await flush();
  assert.match(panel.textContent, /Cooling/);
  assert.match(panel.textContent, /Stock cooling is active/);
  assert.match(panel.textContent, /3,325 RPM/);
  assert.equal(byLabel('Cooling').attributes.get('aria-current'), 'page');
  byLabel('FrameWork settings').fire('click'); openTab(panel, 'manage:general');
  openTab(panel,'manage-system:modules');
  const moduleToggle = byLabel('Enable Cooling module');
  moduleToggle.checked = false; moduleToggle.fire('change'); await flush();
  assert.ok(!byLabel('Cooling'), 'disabled module leaves the rail');
  const moduleEnable = byLabel('Enable Cooling module');
  moduleEnable.checked = true; moduleEnable.fire('change'); await flush();
  assert.ok(byLabel('Cooling'), 'module can be enabled from Settings');
  assert.ok(tones > 0, 'tab produces a sound');
  openTab(panel,'manage-general:interface');
  const sounds = byLabel('Interface sounds');
  assert.ok(sounds.checked);
  sounds.checked = false; sounds.fire('change'); await flush();
  const quiet = tones;
  byLabel('Apps').fire('click');
  byLabel('FrameWork settings').fire('click'); openTab(panel, 'manage:general');
  assert.equal(tones, quiet, 'tabs stay silent when sounds are off');
  const enableSounds = byLabel('Interface sounds');
  enableSounds.checked = true; enableSounds.fire('change'); await flush();
  assert.ok(tones > quiet, 'enabling sounds gives confirmation');
  assert.ok(!find(panel, el => el.tag === 'button' && el.textContent === 'Rename'));
  assert.ok(!find(panel, el => el.tag === 'button' && el.textContent === 'Delete'));
  assert.ok(!find(panel, el => el.attributes.get('aria-label') === 'Choose folder'));
  assert.ok(!byLabel('Create folder'));
  assert.ok(!panel.textContent.includes('Hold the bar at the top centre'));
  openTab(panel,'manage-panel:appearance');
  assert.ok(panel.textContent.includes('Text Size'));
  assert.ok(!panel.textContent.includes('T  Text size'));
  assert.ok(!panel.textContent.includes('Panel Larger'));
  assert.ok(!panel.textContent.includes('Panel Smaller'));
  // Text Size: S/M/L in the Interface section; the panel's current magnification is pressed.
  assert.equal(byLabel('Medium text').attributes.get('aria-pressed'), 'true');
  assert.equal(byLabel('Medium text').dataset.fwTextSize, 'medium');
  byLabel('Small text').fire('click'); byLabel('Large text').fire('click');
  assert.deepEqual(zooms, [0.70,0.96]);
  assert.ok(!byLabel('Decrease text size') && !byLabel('Increase text size'), 'no step buttons');
  // Settings is in tabs: icon and text sizes under General's Interface, the bar's under Panel.
  const interfaceGroup = find(panel, el => el.dataset?.fwGroup === 'Panel Appearance');
  for (const label of ['Icon Size', 'Text Size'])
    assert.ok(find(interfaceGroup, el => el.attributes.get('aria-label') === label), label + ' is in Interface');
  openTab(panel, 'manage:bar');
  const barGroup = find(panel, el => el.dataset?.fwGroup === 'Command Bar');
  for (const label of ['Clock Size', 'Battery Size'])
    assert.ok(find(barGroup, el => el.attributes.get('aria-label') === label), label + ' is with the Command Bar');
  openTab(panel,'manage-panel:docking');
  find(panel, el => el.tag === 'button' && el.textContent === 'Reset Panel').fire('click');
  assert.equal(resets, 1);
  openTab(panel, 'manage-system:about');
  find(panel, el => el.tag === 'button' && el.textContent === 'Exit FrameWork').fire('click');
  assert.ok(byLabel('Exit FrameWork?'));
  // Over the panel body (what the headset shows), not the whole page.
  assert.equal(byLabel('Exit FrameWork?').parentNode.parentNode.className, 'fw-body');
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
    if (req.action === 'set_folder_open') {
      const dockConf = state.config.modules.dock_folders;
      const others = (dockConf.open_folders || []).filter(id => id !== req.arg.folder_id);
      dockConf.open_folders = req.arg.open ? [...others, req.arg.folder_id] : others;
    }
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
  // Folders open independently, and which are open is saved in the Frame's settings.
  const folderBar = label => find(panel, el => el.className === 'fw-folder' && el.textContent.includes(label));
  const openStates = () => descendants(panel).filter(el => el.className === 'fw-folder').map(el => el.attributes.get('aria-expanded'));
  assert.deepEqual(state.config.modules.dock_folders.open_folders, ['new_folder'], 'a new folder opens');
  folderBar('Utilities').fire('click'); await flush();
  assert.deepEqual(openStates(), ['true', 'true'], 'two folders open at once');
  assert.deepEqual(state.config.modules.dock_folders.open_folders, ['new_folder', 'utilities']);
  folderBar('Utilities').fire('click'); await flush();
  assert.deepEqual(openStates(), ['false', 'true']);
  assert.equal(actions.filter(action => action === 'set_folder_open').length, 3);
  byLabel('FrameWork settings').fire('click');
  assert.ok(!find(panel, el => el.tag === 'input' && el.placeholder === 'New folder name'));
  byLabel('Apps').fire('click');
  byLabel('Unlock layout').fire('click');
  byLabel('Folder settings for Games').fire('click');
  assert.ok(byLabel('Remove folder Games'), 'removing is a trash button');
  byLabel('Remove folder Games').fire('click');
  assert.ok(byLabel('Remove folder Games?'));
  find(panel, el => el.tag === 'button' && el.textContent === 'Cancel').fire('click');
  assert.ok(!actions.includes('delete_folder'));
  const rename = find(panel, el => el.tag === 'input' && el.placeholder === 'Folder name');
  rename.value = 'Favorites'; rename.fire('input');
  window.FrameWorkUI.receiveState(state);
  assert.equal(find(panel, el => el.tag === 'input' && el.placeholder === 'Folder name').value,
    'Favorites', 'a state refresh preserves the folder rename draft');
  find(panel, el => el.tag === 'button' && el.attributes.get('aria-label') === 'Save name').fire('click');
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

test('closed module, detachable Command Bar, streaming marks, and Root directory', async () => {
  const head = new Element('head'); const body = new Element('body');
  const document = {head, body, createElement: tag => new Element(tag), createElementNS: (_,tag) => new Element(tag),
    addEventListener() {}, removeEventListener() {}};
  const state = {config:{modules:{control_strip:{enabled:true,hide_tray:true},
    customization:{enabled:true,theme:'classic',profiles:[],logs_folder:'~/Media/FW/Logs',pc_transfer_folder:'/home/pc/FW/Transfer'},
    dock_folders:{enabled:true,hide_grouped_icons:false,sound_enabled:false,root_members:[],folders:[]}}}, recovered:false};
  const strip = {battery:{percent:80,state:'Discharging',charging:false}, radios:{}, stream_links:1,
    tray:{streaming:{present:true,label:'PC streaming'}}};
  const layouts = [], strips = [], saved = [];
  if (!Element.prototype.getBoundingClientRect)
    Element.prototype.getBoundingClientRect = () => ({top:90, bottom:82, left:0, right:400});
  const native = {attached:false, stripDetached:false, attach() {}, zoom() {}, reset() {},
    strip: on => strips.push(on), layout: (...values) => layouts.push(values)};
  const window = {frameworkPanel:native, devicePixelRatio:1, addEventListener() {}, removeEventListener() {},
    frameworkCall(payload) {
      const req = JSON.parse(payload);
      if (req.action === 'set_content_folders') saved.push(req.arg);
      queueMicrotask(() => window.FrameWorkUI?.receive(req.id,
        {ok:true,value:req.action === 'strip_status' ? strip : req.action === 'customization_status' ? {} : state}));
    }};
  const stored = new Map();
  const localStorage = {getItem: key => stored.has(key) ? stored.get(key) : null, setItem: (key, value) => stored.set(key, String(value))};
  vm.runInNewContext(source, {window,document,setInterval:() => 1,clearInterval:() => {},
    setTimeout:() => 1,clearTimeout:() => {},Date,Math,localStorage});
  await flush();
  const panel = body.children.find(child => child.id === 'framework-main');
  window.FrameWorkUI.toggleMenu(); await flush(); await flush();
  const byLabel = label => find(panel, el => el.attributes.get('aria-label') === label);
  const stream = find(panel, el => /fw-stream-single/.test(el.className || ''));
  assert.ok(stream, 'one stream link is marked on the PC Streaming button');
  assert.ok(stream.className.includes('fw-on'), 'streaming: the same bar as every other enabled item');
  const pips = () => descendants(find(panel, el => /fw-stream-(single|multi)/.test(el.className || '')))
    .filter(el => el.className === 'fw-stream-pip').length;
  assert.equal(pips(), 1, 'one glowing pip for one link');
  strip.stream_links = 2;
  byLabel('FrameWork settings').fire('click'); await flush(); openTab(panel, 'manage:bar');
  assert.equal(pips(), 2, 'two glowing pips on Multi-Link');
  assert.match(panel.textContent, /Hide Migrated System Tools/);
  assert.ok(!panel.textContent.includes('Room View, Playspace and Streaming in the SteamVR tray'));
  openTab(panel, 'manage-system:storage');
  assert.match(panel.textContent, /Storage/);
  assert.match(panel.textContent, /Backup/);
  assert.ok(!panel.textContent.includes('Desktop Companion Transfers'));
  const root = byLabel('Root directory');
  assert.equal(root.value, '~/Media/FW');
  root.value = '~/Media/New/';
  byLabel('Save root directory').fire('click'); await flush();
  assert.deepEqual(saved, [{frame_root:'~/Media/New', pc_transfer_folder:'/home/pc/FW/Transfer'}]);
  assert.deepEqual(layouts.at(-1), [false, 0, 0, null]);
  byLabel('Close Settings module').fire('click'); await flush();
  assert.equal(JSON.stringify(layouts.at(-1)), JSON.stringify([true, 0, 0, {left:0, top:90, width:400}]),
    'the native panel learns the page is mostly empty, and where the rail is for the move grip');
  assert.ok(find(panel, el => el.classList.contains('fw-module-closed')));
  assert.ok(byLabel('FrameWork settings'), 'the rail stays');
  assert.ok(find(panel, el => /fw-strip\b/.test(el.className || '')), 'the Command Bar stays');
  // Hidden with the puzzle piece and shown again, the panel comes back collapsed, as it was left.
  const collapsed = () => !!find(panel, el => el.classList?.contains('fw-module-closed'));
  window.FrameWorkUI.toggleMenu(); await flush();
  window.FrameWorkUI.toggleMenu(); await flush(); await flush();
  assert.ok(collapsed(), 'reopens collapsed to the rail');
  assert.equal(stored.get('framework-module-closed'), '1', 'remembered across restarts too');
  // A module's tab opens it; a second tap on the open module's tab collapses the panel again.
  byLabel('Apps').fire('click'); await flush();
  assert.ok(!collapsed());
  assert.equal(find(panel, el => el.className === 'fw-head-title')?.textContent, 'Apps');
  // Switching modules redraws only what changed: the bar, its buttons and the untouched rail
  // tabs stay the same elements, and a kept tab still opens its module.
  const barNow = () => find(panel, el => /(^|\s)fw-strip(\s|$)/.test(el.className || ''));
  const bar = barNow(), barButtons = barNow().children.slice(), settingsTab = byLabel('FrameWork settings');
  byLabel('Diagnostics').fire('click'); await flush();
  assert.equal(find(panel, el => el.className === 'fw-head-title')?.textContent, 'Diagnostics');
  assert.equal(barNow(), bar, 'the Command Bar is kept');
  assert.deepEqual(barNow().children, barButtons, 'and so are its buttons');
  assert.equal(byLabel('FrameWork settings'), settingsTab, 'an unchanged rail tab is kept');
  assert.ok(byLabel('Diagnostics').className.includes('fw-active'), 'the changed tabs are redrawn');
  assert.ok(!byLabel('Apps').className.includes('fw-active'));
  settingsTab.fire('click'); await flush();
  assert.equal(find(panel, el => el.className === 'fw-head-title')?.textContent, 'Settings');
  byLabel('Apps').fire('click'); await flush();
  window.FrameWorkUI.toggleMenu(); await flush();
  window.FrameWorkUI.toggleMenu(); await flush(); await flush();
  assert.ok(!collapsed(), 'reopens open, on Apps');
  assert.equal(find(panel, el => el.className === 'fw-head-title')?.textContent, 'Apps');
  byLabel('Apps').fire('click'); await flush();
  assert.ok(collapsed(), 'a second tap on the open module collapses it');
  assert.equal(stored.get('framework-module-closed'), '1');
  byLabel('Detach the Command Bar: move it by its grip, or drop it above the docked window to dock it there').fire('click');
  assert.deepEqual(strips, [true]);
  native.stripDetached = true;
  byLabel('FrameWork settings').fire('click'); await flush();
  assert.match(panel.className, /fw-strip-detached/);
  assert.deepEqual(layouts.at(-1), [false, 82, 90, null], 'bar and panel rows are reported once detached');
  assert.ok(byLabel('Return the Command Bar to the panel'));
  // Across the window the bar has a page of its own: this page hides its bar, reports no split,
  // hands out a copy, and acts on taps passed back only for the button they were meant for.
  native.barView = true;
  byLabel('FrameWork settings').fire('click'); await flush();
  assert.match(panel.className, /fw-bar-elsewhere/);
  assert.deepEqual(layouts.at(-1).slice(1, 3), [0, 0], 'no bar rows on this page');
  const copy = JSON.parse(window.FrameWorkUI.barPayload(true));
  assert.match(copy.html, /Return the Command Bar to the panel/);
  assert.ok(!/fw-bar-elsewhere/.test(copy.cls), 'the copy is shown, not hidden');
  assert.equal(typeof copy.css, 'string');
  assert.equal(JSON.parse(window.FrameWorkUI.barPayload()).css, undefined, 'styles are sent again only when they change');
  const shownBar = find(panel, el => /(^|\s)fw-strip(\s|$)/.test(el.className || ''));
  const popout = byLabel('Return the Command Bar to the panel');
  const path = [shownBar.children.indexOf(popout)];
  assert.equal(window.FrameWorkUI.barEvent({type:'click', path, label:'Something else'}), false);
  assert.deepEqual(strips, [true], 'a tap meant for another button does nothing');
  assert.equal(window.FrameWorkUI.barEvent({type:'click', path, label:'Return the Command Bar to the panel'}), true);
  assert.deepEqual(strips, [true, false]);
  assert.equal(window.FrameWorkUI.barEvent({type:'click', path:[99], label:''}), false);
  window.FrameWorkUI.dispose();
});

test('Command Bar items, Wi-Fi strength, volume, power marks, and panel sides', async () => {
  const head = new Element('head'); const body = new Element('body');
  const document = {head, body, createElement: tag => new Element(tag), createElementNS: (_,tag) => new Element(tag),
    addEventListener() {}, removeEventListener() {}};
  const state = {config:{modules:{control_strip:{enabled:true,hide_tray:true},
    customization:{enabled:true,theme:'classic',profiles:[]},
    dock_folders:{enabled:true,hide_grouped_icons:false,sound_enabled:false,root_members:[],folders:[]}}}, recovered:false};
  const strip = {battery:{percent:64,state:'Charging',charging:true,plugged:true}, radios:{wifi:true,airplane:false},
    wifi_signal:-70, audio:{available:true,volume:40,muted:false}, stream_links:0, tray:{}};
  const calls = [];
  const layouts = [];
  const native = {attached:false, stripDetached:false, attach() {}, zoom() {}, reset() {}, strip() {},
    layout: (...values) => layouts.push(values)};
  const window = {frameworkPanel:native, devicePixelRatio:1, handlers:{}, addEventListener(name, fn) { this.handlers[name] = fn; }, removeEventListener() {},
    frameworkCall(payload) {
      const req = JSON.parse(payload);
      calls.push([req.action, req.arg]);
      if (req.action === 'set_strip_item') (state.config.modules.control_strip.items ||= {})[req.arg.item] = req.arg.enabled;
      if (req.action === 'set_panel_sides') Object.assign(state.config.modules.dock_folders, req.arg);
      if(req.action==='set_module_order')state.config.modules.dock_folders.module_order=req.arg.order;
      if (req.action === 'set_clock_size') state.config.modules.control_strip.clock_size = req.arg.size;
      if (req.action === 'set_battery_size') state.config.modules.control_strip.battery_size = req.arg.size;
      if (req.action === 'strip_action' && req.arg.name === 'volume') strip.audio.volume = req.arg.value;
      if (req.action === 'strip_action' && req.arg.name === 'mute') strip.audio.muted = req.arg.enabled;
      queueMicrotask(() => window.FrameWorkUI?.receive(req.id,
        {ok:true,value:['strip_status', 'strip_action'].includes(req.action) ? strip : state}));
    }};
  vm.runInNewContext(source, {window,document,setInterval:() => 1,clearInterval:() => {},
    setTimeout:() => 1,clearTimeout:() => {},Date,Math});
  await flush();
  const panel = body.children.find(child => child.id === 'framework-main');
  window.FrameWorkUI.toggleMenu(); await flush(); await flush();
  const byLabel = label => find(panel, el => el.attributes.get('aria-label') === label);
  const bar = () => find(panel, el => el.dataset?.fwComponent === 'framework.control_strip');

  // Wi-Fi: -70 dBm lights the dot and the first arc only.
  const wifi = byLabel('Wi-Fi on · fair signal (-70 dBm)');
  assert.equal(wifi.dataset.fwSignal, '1');
  const arcs = descendants(wifi).filter(el => el.tag === 'path' && el.attributes.has('stroke-opacity'));
  assert.deepEqual(arcs.map(el => el.attributes.get('stroke-opacity')), ['1', '1', '0.3', '0.3']);
  // Battery: plug with a bolt while charging.
  assert.ok(find(bar(), el => el.attributes.get('aria-label') === 'Plugged in, charging'));
  strip.battery = {percent:100, state:'Plugged in · not charging (full)', charging:false, plugged:true};
  // Volume: the speaker opens a slider row inside the bar; releasing the slider sets the volume.
  assert.ok(!find(bar(), el => el.className === 'fw-strip-row'));
  // The speaker shows the level: a dot up to 25%, then one more (larger) wave per quarter.
  const waves = () => descendants(byLabel(`Volume ${strip.audio.volume}%${strip.audio.muted ? ', muted' : ''}`))
    .filter(el => el.attributes?.has?.('data-fw-wave')).length;
  assert.equal(byLabel('Volume 40%').dataset.fwVolumeLevel, '2');
  assert.equal(waves(), 2, 'dot and one wave at 26-50%');
  const levels = [];
  // Opening and closing the slider redraws the bar from the (shared) status object.
  const redraw = () => { const b = find(bar(), el => /^Volume \d+%/.test(el.attributes?.get?.('aria-label') || '')); b.fire('click'); b.fire('click'); };
  for (const volume of [0, 1, 25, 26, 50, 51, 75, 76, 100]) {
    strip.audio.volume = volume; redraw();
    levels.push(waves());
  }
  assert.deepEqual(levels, [0, 1, 1, 2, 2, 3, 3, 4, 4], 'dot then waves; marks counted as dot + waves');
  strip.audio.volume = 40; redraw();
  byLabel('Volume 40%').fire('click');
  const slider = find(bar(), el => el.tag === 'input' && el.attributes.get('aria-label') === 'Volume');
  assert.equal(slider.value, 40);
  slider.fire('pointerdown'); slider.value = 65; slider.fire('input');
  assert.equal(find(bar(), el => el.className === 'fw-volume-value').textContent, '65%');
  // The volume follows the slider while it moves, and so do the speaker icons.
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'volume', value:65, live:true}]);
  assert.equal(find(bar(), el => /^Volume 40%/.test(el.attributes?.get?.('aria-label') || '')).dataset.fwVolumeLevel, '3');
  slider.value = 70; slider.fire('input'); slider.value = 72; slider.fire('input');
  await flush(); await flush();
  assert.deepEqual(calls.filter(c => c[1]?.live).map(c => c[1].value), [65, 72], 'one request at a time, the latest value next');
  slider.value = 65; slider.fire('change'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'volume', value:65}]);
  assert.ok(find(bar(), el => el.attributes.get('aria-label') === 'Plugged in, not charging'), 'plug with a check mark');
  byLabel('Mute').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'mute', enabled:true}]);
  assert.ok(byLabel('Volume 65%, muted'));
  assert.equal(byLabel('Volume 65%, muted').dataset.fwVolumeLevel, 'muted', 'muted: the speaker with a slash');
  assert.equal(waves(), 0);
  byLabel('Unmute').fire('click'); await flush(); await flush();
  // One card at a time: the volume card is opened again where the test uses its mute button.
  const openVolume = () => { if (!byLabel('Mute') && !byLabel('Unmute'))
    find(bar(), el => /^Volume \d+%/.test(el.attributes?.get?.('aria-label') || '')).fire('click'); };

  // Streaming card: a card per link above the general state; Stop Streaming needs a second tap.
  strip.tray = {streaming:{present:true, label:'Streaming from Veratus-PC'}}; strip.stream_links = 2;
  strip.stream = {host:'Veratus-PC', links:[
    {name:'Wireless Adapter', connected:true, quality:'Excellent', packet_loss_percent:0, ping_ms:2},
    {name:'Wi-Fi Connection', connected:true, quality:'Good', packet_loss_percent:0.5, ping_ms:2.2}]};
  byLabel('Mute').fire('click'); await flush(); await flush();   // any action rereads the bar
  byLabel('Streaming from Veratus-PC · Multi-Link').fire('click');
  const streamCard = find(bar(), el => el.className === 'fw-stream-panel');
  assert.deepEqual(streamCard.children.map(el => el.className), ['fw-stream-link', 'fw-stream-link', 'fw-stream-general']);
  assert.match(streamCard.children[2].textContent, /^Veratus-PC · Multi-Link Streaming/);
  const hostPaths = descendants(streamCard.children[2]).filter(el => el.tag === 'path');
  assert.ok(hostPaths.length && hostPaths.every(el => /^url\(#fw-glyph-/.test(el.attributes.get('fill'))),
    'the computer icon uses the theme gradient');
  const lit = name => descendants(find(bar(), el => el.dataset?.fwLink === name))
    .filter(el => el.attributes.has('data-fw-arc') && el.attributes.get('fill-opacity') === '1').length;
  assert.deepEqual([lit('Wireless Adapter'), lit('Wi-Fi Connection')], [3, 2], "Steam's signal arcs show each link's quality");
  assert.ok(!bar().textContent.includes('Ping'), 'link details start collapsed');
  byLabel('Wi-Fi Connection: active').fire('click');
  assert.match(find(bar(), el => el.dataset?.fwLink === 'Wi-Fi Connection').textContent, /QualityGoodPacket loss0.5%Ping2.2 ms/);
  const stopButton = () => find(bar(), el => el.tag === 'button' && /Stop Streaming|Tap again to stop/.test(el.textContent));
  stopButton().fire('click');
  assert.notEqual(calls.at(-1)[1]?.name, 'stop_streaming', 'the first tap only arms it');
  assert.equal(stopButton().textContent, 'Tap again to stop');
  stopButton().fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'stop_streaming', confirm:true}]);
  // Not streaming: the card lists PCs to start a VR stream from instead of Stop Streaming.
  strip.stream_links = 0;
  strip.stream = {host:'', active:false, links:[], hosts:[{name:'Veratus-PC', id:'57', online:true}, {name:'Laptop', id:'12', online:false}]};
  openVolume(); byLabel('Unmute').fire('click'); await flush(); await flush();
  if (!find(bar(), el => el.className === 'fw-stream-panel')) byLabel('Streaming from Veratus-PC').fire('click');
  assert.ok(!stopButton(), 'nothing to stop without a stream');
  const startButton = id => find(find(bar(), el => el.dataset?.fwHost === id), el => el.tag === 'button');
  assert.equal(startButton('12').disabled, true, 'an offline PC cannot be started');
  startButton('57').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'start_streaming', host:'57'}]);
  strip.tray = {}; strip.stream = {links:[], hosts:[]};
  openVolume(); byLabel('Mute').fire('click'); await flush(); await flush();

  // Microphone: its own row under the volume, with mute and a slider that follows live.
  strip.microphone = {available:true, volume:80, muted:false};
  const volumeButton = () => find(bar(), el => /^Volume \d+%/.test(el.attributes?.get?.('aria-label') || ''));
  volumeButton().fire('click');
  if (!find(bar(), el => el.attributes?.get?.('aria-label') === 'Microphone')) volumeButton().fire('click');
  const micSlider = find(bar(), el => el.tag === 'input' && el.attributes.get('aria-label') === 'Microphone');
  assert.equal(micSlider.value, 80);
  micSlider.fire('pointerdown'); micSlider.value = 30; micSlider.fire('input');
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'mic_volume', value:30, live:true}]);
  micSlider.fire('change'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'mic_volume', value:30}]);
  byLabel('Mute microphone').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'mic_mute', enabled:true}]);

  // Notifications: a bell just left of the battery with an unread badge; its card in the bar.
  strip.notifications = {available:true, unread:2, unviewed:1,
    items:[{id:'11', kind:'sale', title:'Wishlist sale', detail:'1 game from your wishlist is on sale', timestamp:Math.floor(Date.now() / 1000) - 7200, read:false, count:1},
           {id:'12', kind:'friend', title:'Friend request', detail:'Someone sent you a friend request', timestamp:1, read:true, count:1}]};
  byLabel('Mute microphone')?.fire('click'); await flush(); await flush();
  const toolbar = bar().children;
  const bellAt = toolbar.findIndex(el => el.attributes?.get?.('aria-label') === 'Notifications: 2 unread');
  assert.ok(bellAt > 0, 'the bell is on the bar');
  assert.ok(toolbar[bellAt + 1].attributes.get('aria-label').startsWith('Frame battery'), 'right beside the battery, on its left');
  assert.equal(find(toolbar[bellAt], el => el.className === 'fw-note-badge').textContent, '2');
  toolbar[bellAt].fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'notification', do:'viewed'}], 'opening it is seeing it, as in Steam');
  const notesCard = () => find(bar(), el => el.className === 'fw-note-panel');
  assert.ok(notesCard());
  assert.ok(!find(bar(), el => el.attributes?.get?.('aria-label') === 'Microphone'), 'one card at a time: the volume card closed');
  assert.match(find(notesCard(), el => el.dataset?.fwNote === '11').textContent, /Wishlist sale2 h1 game from your wishlist is on sale/);
  assert.ok(find(notesCard(), el => el.dataset?.fwNote === '11').className.includes('fw-unread'));
  const inNote = (id, label) => find(find(notesCard(), el => el.dataset?.fwNote === id), el => el.attributes?.get?.('aria-label') === label);
  for (const id of ['11', '12']) {
    const buttons = find(notesCard(), el => el.dataset?.fwNote === id).children.filter(el => el.tag === 'button');
    assert.deepEqual(buttons.map(el => el.attributes.get('aria-label')), ['View', 'Dismiss'], 'every notification: view and dismiss');
    assert.ok(buttons.every(el => el.className.includes('fw-strip-btn')), "sized and highlighted like the bar's buttons");
  }
  inNote('11', 'View').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'notification', do:'view', id:'11'}]);
  inNote('12', 'Dismiss').fire('click');
  assert.notEqual(calls.at(-1)[1]?.do, 'dismiss', 'dismissing asks for a second tap');
  inNote('12', 'Tap again to dismiss').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'notification', do:'dismiss', id:'12'}]);
  find(notesCard(), el => el.tag === 'button' && el.textContent === 'Mark All Read').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['strip_action', {name:'notification', do:'read_all'}]);
  strip.notifications = {available:true, unread:0, unviewed:0, items:[]};
  byLabel('Notifications: 2 unread')?.fire('click'); await flush();
  if (!notesCard()) byLabel('Notifications').fire('click');
  assert.match(notesCard().textContent, /No new notifications/);
  byLabel('Notifications').fire('click'); await flush();
  assert.ok(!notesCard(), 'the bell closes it again');
  byLabel('Notifications').fire('click'); await flush();
  volumeButton().fire('click'); await flush();
  assert.ok(!notesCard() && find(bar(), el => el.attributes?.get?.('aria-label') === 'Microphone'),
    'opening another card closes the open one');
  volumeButton().fire('click'); await flush();

  // Settings: a switch per Command Bar item beside the modules, and the two side choices.
  byLabel('FrameWork settings').fire('click'); await flush(); openTab(panel, 'manage:bar');
  const items = descendants(panel).filter(el => el.dataset?.fwStripItem).map(el => el.dataset.fwStripItem);
  assert.deepEqual(items, ['clock', 'wifi', 'bluetooth', 'airplane', 'audio', 'room_view', 'playspace', 'streaming',
    'notifications', 'battery']);
  // Clock Size: three steps; the chosen one is pressed.
  const clockChoice = size => find(panel, el => el.tag === 'button' && el.dataset?.fwClockSize === size);
  assert.equal(clockChoice('small').attributes.get('aria-pressed'), 'true');
  clockChoice('large').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['set_clock_size', {size:'large'}]);
  assert.equal(find(bar(), el => el.className?.includes?.('fw-clock-tab')).dataset.fwClockSize, 'large', 'the clock grows');
  assert.equal(clockChoice('large').attributes.get('aria-pressed'), 'true');
  assert.equal(clockChoice('large').textContent, 'L', 'sizes are S/M/L buttons');
  // Battery Size: the same three steps; the tab scales and the bar leaves room above it.
  const batteryChoice = size => find(panel, el => el.tag === 'button' && el.dataset?.fwBatterySize === size);
  assert.equal(batteryChoice('small').attributes.get('aria-pressed'), 'true');
  batteryChoice('medium').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['set_battery_size', {size:'medium'}]);
  assert.equal(find(bar(), el => el.tag === 'span' && el.dataset?.fwBatterySize).dataset.fwBatterySize, 'medium');
  assert.equal(bar().fwVars['--fw-battery-scale'], String(34 / 28));
  assert.equal(batteryChoice('medium').attributes.get('aria-pressed'), 'true');
  // The bar's items are listed in two columns of switches under the Command Bar.
  const itemGroup = find(panel, el => el.dataset?.fwGroup === 'Command Bar Items');
  assert.ok(find(itemGroup, el => el.className === 'fw-set-grid' && find(el, item => item.dataset?.fwStripItem === 'audio')));
  const audioSwitch = byLabel('Show Audio on the Command Bar');
  audioSwitch.checked = false; audioSwitch.fire('change'); await flush(); await flush();
  assert.deepEqual(state.config.modules.control_strip.items, {audio:false});
  assert.ok(!byLabel('Volume 65%, muted') && !byLabel('Volume 65%'), 'a switched-off item leaves the bar');
  assert.ok(!find(bar(), el => el.className === 'fw-strip-row'));
  const batterySwitch = byLabel('Show Battery on the Command Bar');
  batterySwitch.checked = false; batterySwitch.fire('change'); await flush(); await flush();
  assert.ok(!find(bar(), el => el.className?.includes?.('fw-battery-meter')));

  assert.ok(!panel.className.includes('fw-nav-left'));
  openTab(panel, 'manage-panel:appearance');
  find(panel, el => el.dataset?.fwSide === 'nav_side:left').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['set_panel_sides', {nav_side:'left'}]);
  assert.ok(panel.className.includes('fw-nav-left'), 'the navigation bar moves to the left');
  assert.ok(!find(panel, el => el.dataset?.fwSide === 'dock_side:left'), 'docking sides are chosen by dropping, not in Settings');
  // Gaps beside and above the window, and where the Command Bar sits.
  native.stripPlace = place => { calls.push(['stripPlace', place]); native.stripDetached = true; native.stripDock = place; };
  native.stripDock = -1;
  window.FrameWorkUI.receiveState(state); await flush();
  openTab(panel, 'manage-panel:docking');
  byLabel('Panel Gap: larger').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['set_panel_gaps', {dock_gap:3.5}]);
  assert.ok(!byLabel('Command Bar Gap: smaller'), 'the Command Bar docks from its own settings');
  assert.match(panel.textContent, /dropping the panel beside the window/);
  // Settings → Command Bar: its own gap and width.
  openTab(panel, 'manage:bar');
  byLabel('Command Bar Gap: smaller').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.at(-1), ['set_panel_gaps', {bar_gap:2.5}]);
  assert.ok(!find(panel, el => el.dataset?.fwBarPlace), 'no Command Bar position buttons');
  // Command Bar width: as wide as the panel, or across the whole top of the window.
  assert.equal(byLabel('Command Bar as wide as the panel').attributes.get('aria-pressed'), 'true');
  byLabel('Command Bar across the top of the window').fire('click'); await flush();
  assert.deepEqual(calls.at(-1), ['stripPlace', 3]);
  // Settings → Bracers: this Bracer at the top, then Buttons, Fit and Behavior tabs.
  native.wristSettings = {on:true, hand:'left', size:0.045, railSize:0.045, railStep:0.04, angle:45, bracerRadius:0.065,
    bracerLength:0.36, bracerScale:1, bracerFlare:0, buttonRotation:0, handleAlong:0.5, buttonSizingKnown:true,
    rail:['home', 'cooling', 'diagnostics', 'manage'], placements:{}, locked:true};
  native.wrist = change => calls.push(['wrist', change]);
  window.FrameWorkUI.receiveState(state); await flush(); openTab(panel, 'manage:bracers');
  const wristGroup = label => find(panel, el => el.attributes.get('role') === 'group' && el.attributes.get('aria-label') === label);
  const pressed = group => find(group, el => el.tag === 'button' && el.attributes.get('aria-pressed') === 'true').textContent;
  const lastWrist = () => calls.findLast(call => call[0] === 'wrist')[1];
  assert.equal(pressed(wristGroup('Arm')), 'Left');
  assert.equal(byLabel('Show This Bracer').attributes.get('role'), 'switch');
  find(wristGroup('Arm'), el => el.tag === 'button' && el.textContent === 'Right').fire('click');
  assert.equal(JSON.stringify(calls.at(-1)), JSON.stringify(['wrist', {hand:'right'}]));
  assert.ok(!find(panel, el => el.dataset?.fwTab === 'bracer-fit-primary:handle'), 'no third level of tabs');
  // Buttons: the layout names each rail for where it faces, the wrist end where it is when you look at the arm.
  const layout = byLabel('Bracer layout');
  for (const name of ['Top', 'Top-outer', 'Outer', 'Bottom', 'Inner', 'Top-inner']) assert.match(layout.textContent, new RegExp(name));
  assert.match(layout.textContent, /palm side/);
  assert.match(layout.textContent, /◂ Elbow.*Wrist ▸/, 'on the left arm the wrist end is on the right');
  assert.ok(!/Rail \d/.test(panel.textContent), 'no rail numbers');
  // Sizes in the usual S/M/L frames; the slots make room for them.
  assert.equal(byLabel('Medium Framework button').attributes.get('aria-pressed'), 'true');
  assert.equal(byLabel('Medium Framework button').className, 'fw-icon-size');
  byLabel('Large Framework button').fire('click');
  assert.equal(lastWrist().size, 0.06); assert.ok(lastWrist().placements.framework);
  byLabel('Small module buttons').fire('click');
  assert.equal(lastWrist().railSize, 0.035);
  // Adding from the tray puts a button in the first free slot, nearest the FrameWork button.
  byLabel('Add Devices').fire('click');
  assert.equal(JSON.stringify(lastWrist().rail), JSON.stringify(['home', 'cooling', 'diagnostics', 'manage', 'devices']));
  assert.equal(Object.keys(lastWrist().placements).length, 6, 'every button keeps its place');
  assert.ok(byLabel('Add Edit / Lock Bracer'), 'quick actions are added the same way');
  // Behavior: how it responds.
  openTab(panel, 'bracer-primary:behavior');
  byLabel('Viewing Angle: more').fire('click');
  assert.equal(JSON.stringify(calls.at(-1)), JSON.stringify(['wrist', {angle:50}]));
  byLabel('Touch Distance: more').fire('click');
  assert.equal(JSON.stringify(calls.at(-1)), JSON.stringify(['wrist', {touch:0.02}]));
  assert.match(panel.textContent, /How far a button can turn away from you/);
  byLabel('Width: more').fire('click');
  assert.equal(JSON.stringify(calls.at(-1)), JSON.stringify(['wrist', {panelWidth:0.23}]));
  assert.equal(pressed(wristGroup('Panel Input')), 'Both', 'touch and laser by default');
  find(wristGroup('Panel Input'), el => el.tag === 'button' && el.textContent === 'Laser').fire('click');
  assert.equal(JSON.stringify(calls.at(-1)), JSON.stringify(['wrist', {panelInput:'laser'}]));
  assert.ok(!byLabel('Window Width: more'), 'Settings opens on the arm panel, not in a window');
  assert.deepEqual(descendants(wristGroup('Animation')).filter(el => el.tag === 'button').map(el => el.textContent),
    ['Off', 'Slow', 'Normal', 'Fast']);
  find(wristGroup('Animation'), el => el.tag === 'button' && el.textContent === 'Off').fire('click');
  assert.equal(JSON.stringify(calls.at(-1)), JSON.stringify(['wrist', {anim:0}]));
  assert.equal(pressed(wristGroup('Retract After')), 'Never');
  find(wristGroup('Retract After'), el => el.tag === 'button' && el.textContent === '30 s').fire('click');
  assert.equal(JSON.stringify(calls.at(-1)), JSON.stringify(['wrist', {retractAfter:30}]));
  const away = byLabel('Retract When Out of View');
  assert.equal(away.checked, false); away.checked = true; away.fire('change');
  assert.equal(JSON.stringify(calls.at(-1)), JSON.stringify(['wrist', {retractAway:true}]));
  assert.equal(pressed(wristGroup('Button Input')), 'Touch');
  find(wristGroup('Button Input'), el => el.tag === 'button' && el.textContent === 'Both').fire('click');
  assert.equal(JSON.stringify(calls.at(-1)), JSON.stringify(['wrist', {buttonInput:'both'}]));
  // Edit Bracer: arranging by hand in the headset, locked by default.
  assert.equal(byLabel('Edit Bracer').checked, false);
  byLabel('Edit Bracer').checked = true; byLabel('Edit Bracer').fire('change');
  assert.equal(JSON.stringify(calls.at(-1)), JSON.stringify(['wrist', {locked:false}]));
  native.wristSettings = {...native.wristSettings, locked:false};
  window.handlers['fw-panel-state'](); await flush();
  assert.equal(byLabel('Edit Bracer').checked, true);
  assert.match(panel.textContent, /four-arrow handle/);
  // Fit: the body, its place, the handle and the saved position on one page.
  openTab(panel, 'bracer-primary:fit');
  for (const label of ['Overall Scale', 'Along the Arm', 'Handle Rail', 'Handle Along Arm']) assert.ok(byLabel(label), label);
  // Default Location: set from where things are now; returned to after a stray move.
  const button = text => find(panel, el => el.tag === 'button' && el.textContent === text);
  native.wristSettings = {...native.wristSettings, roll:70, panelY:0.03};
  window.handlers['fw-panel-state'](); await flush();
  assert.ok(button('Return to Default Location').disabled, 'nothing to return to yet');
  button('Set Default Location').fire('click');
  let change = calls.at(-1)[1];
  assert.equal(change.homes.inner.roll, 70);
  native.wristSettings = {...native.wristSettings, homes:change.homes};
  window.handlers['fw-panel-state'](); await flush();
  assert.ok(button('Set Default Location').disabled && button('Return to Default Location').disabled);
  assert.match(panel.textContent, /Everything is at its Default Location/);
  native.wristSettings = {...native.wristSettings, roll:10, panelY:0.2};
  window.handlers['fw-panel-state'](); await flush();
  button('Return to Default Location').fire('click');
  change = calls.at(-1)[1];
  assert.equal(change.roll, 70); assert.equal(change.panelY, 0.03);
  // Reset Bracer asks first, then restores the starting place and sizes.
  const sent = calls.length;
  button('Reset Bracer').fire('click'); await flush();
  assert.equal(calls.length, sent, 'nothing changes before confirming');
  find(wristGroup('Reset Bracer?'), el => el.tag === 'button' && el.textContent === 'Cancel').fire('click'); await flush();
  assert.ok(!wristGroup('Reset Bracer?'));
  button('Reset Bracer').fire('click'); await flush();
  find(wristGroup('Reset Bracer?'), el => el.tag === 'button' && el.textContent === 'Reset').fire('click'); await flush();
  change = calls.at(-1)[1];
  assert.equal(change.roll, 65, 'the inner wrist resets to its own start');
  assert.equal(change.size, 0.045); assert.equal(change.panelY, 0.01); assert.equal(JSON.stringify(change.placements), '{}');
  for (const kept of ['hand', 'place', 'rail', 'panelInput', 'anim', 'on', 'homes']) assert.ok(!(kept in change), kept + ' stays');
  native.wristSettings = {...native.wristSettings, on:false};
  window.handlers['fw-panel-state'](); await flush();
  assert.ok(!wristGroup('Arm'), 'switched off, only the switch shows');
  assert.ok(byLabel('Show This Bracer'));
  window.FrameWorkUI.receiveState(state); await flush();
  openTab(panel, 'manage:bar');
  assert.equal(byLabel('Command Bar across the top of the window').attributes.get('aria-pressed'), 'true');
  byLabel('Command Bar as wide as the panel').fire('click'); await flush();
  assert.deepEqual(calls.at(-1), ['stripPlace', 1]);
  // After the native panel resizes the page it waits for a fresh layout report, so one is always sent.
  const before = layouts.length;
  window.FrameWorkUI.relayout();
  assert.equal(layouts.length, before + 1, 'relayout reports even when nothing changed');
  state.config.modules.screens={enabled:true};state.config.modules.controls={enabled:true};
  window.FrameWorkUI.receiveState(state);await flush();
  assert.ok(!find(panel,el=>el.dataset.fwTab==='manage:buttons'),'ordering lives directly on the Panel');
  byLabel('Unlock layout').fire('click');
  byLabel('Monitors').fire('keydown',{key:'ArrowUp',altKey:true});await flush();await flush();
  const reordered=['home','cooling','diagnostics','devices','screens','controls','customization','tweaks'];
  assert.deepEqual(calls.findLast(c=>c[0]==='set_module_order'),['set_module_order',{order:reordered}]);
  const rail=find(panel,el=>el.className==='fw-rail');
  const labels=rail.children.map(el=>el.attributes.get('aria-label'));
  assert.ok(labels.indexOf('Monitors')<labels.indexOf('Controls'));
  byLabel('Monitors').fire('keydown',{key:'ArrowDown',altKey:true});await flush();await flush();
  assert.equal(calls.findLast(c=>c[0]==='set_module_order')[1].order[5],'screens');
  byLabel('Lock layout').fire('click');
  const savedCount=calls.filter(c=>c[0]==='set_module_order').length;
  byLabel('Monitors').fire('keydown',{key:'ArrowUp',altKey:true});await flush();
  assert.equal(calls.filter(c=>c[0]==='set_module_order').length,savedCount,'locking prevents reordering');
  byLabel('Unlock layout').fire('click');
  const dragged=byLabel('Monitors'),target=byLabel('Apps');
  target.getBoundingClientRect=()=>({top:0,height:50});document.elementFromPoint=()=>target;
  dragged.fire('pointerdown',{pointerId:91,clientX:10,clientY:300});
  dragged.fire('pointermove',{pointerId:91,clientX:10,clientY:10});
  assert.ok(target.classList.contains('fw-module-before'),'a landing line previews the new position');
  dragged.fire('pointerup',{pointerId:91,clientX:10,clientY:10});await flush();await flush();
  assert.equal(calls.findLast(c=>c[0]==='set_module_order')[1].order[0],'screens');
  assert.equal(find(panel,el=>el.className==='fw-rail').children.at(-1).getAttribute('aria-label'),'FrameWork settings');
  dragged.fire('click');assert.equal(find(panel,el=>el.className==='fw-head-title').textContent,'Settings','dropping does not open the moved module');
  window.FrameWorkUI.dispose();
});

test('streaming link pips take their colors from the theme', () => {
  const rules = source.split('\n').filter(line => /fw-stream-(pip|single|multi)\b/.test(line) && /\{/.test(line));
  assert.ok(rules.length >= 3);
  const css = rules.join('\n') + source.split('\n').filter((line, index, all) => /fw-stream-pip\{/.test(all[index - 1] || '')).join('\n');
  assert.ok(!/#[0-9a-f]{3,8}\b|rgb\(/i.test(css), 'no fixed colors in the pip styles');
  assert.match(css, /--fw-pip:var\(--fw-accent-blue\)/, 'one link: the theme blue');
  assert.match(css, /--fw-pip:var\(--fw-accent\)/, 'Multi-Link: the theme accent');
});

test('PC Frame Controls tolerate delayed settings and recover after a failed initial request', async () => {
  const head=new Element('head'),body=new Element('body');
  const document={head,body,documentElement:new Element('html'),createElement:tag=>new Element(tag),
    createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  const calls=[];
  const window={FrameWorkDesktop:true,FrameWorkDesktopRole:'controls',frameworkCall(raw){calls.push(JSON.parse(raw));}};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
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
  assert.ok(find(panel,e=>e.dataset?.fwTab==='manage-panel:appearance'),'Panel settings recover too');
  assert.ok(!find(panel,e=>e.dataset?.fwTab==='manage-panel:bar'),'the Command Bar is not a Panel section');
  // Frame Controls → Command Bar: the bar's own settings, with no Settings tabs around them.
  window.FrameWorkUI.setView('bar');await flush();
  assert.ok(!find(panel,e=>e.dataset?.fwTab?.startsWith('manage')));
  assert.ok(find(panel,e=>e.attributes.get('aria-label')==='Enable Command Bar module'));
  window.FrameWorkUI.setView('panel');await flush();
  assert.ok(find(panel,e=>e.dataset?.fwTab==='manage-panel:appearance'));
  assert.doesNotMatch(panel.textContent,/Waiting for Frame settings/);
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
  byLabel('FrameWork settings').fire('click'); await flush(); openTab(panel, 'manage-panel:appearance');
  // The headset's own settings, not a PC-only imitation.
  assert.equal(byLabel('Medium text').attributes.get('aria-pressed'), 'true');
  byLabel('Large text').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.findLast(call => call[0] === 'panel_action'), ['panel_action', {action:'zoomTo', value:0.96}]);
  assert.equal(byLabel('Large text').attributes.get('aria-pressed'), 'true', 'the reply shows the new size');
  openTab(panel, 'manage-panel:docking');
  assert.ok(byLabel('Panel Gap: larger'));
  assert.ok(find(panel, el => el.tag === 'button' && el.textContent === 'Reset Panel'));
  // Settings → Command Bar: on or off, its items, and its own docking.
  openTab(panel, 'manage:bar');
  assert.ok(byLabel('Enable Command Bar module') && byLabel('Show Clock on the Command Bar'));
  assert.equal(byLabel('Command Bar across the top of the window').attributes.get('aria-pressed'), 'true');
  assert.ok(byLabel('Command Bar Gap: larger') && !byLabel('Panel Gap: larger'));
  assert.ok(find(panel, el => el.tag === 'button' && el.textContent === 'Return Command Bar'));
  openTab(panel, 'manage-panel:docking');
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

test('PC Bracer view: a live preview laid out as on the arm, mirrored in the headset', async () => {
  const head = new Element('head'); const body = new Element('body');
  const document = {head, body, createElement: tag => new Element(tag), createElementNS: (_, tag) => new Element(tag),
    addEventListener() {}, removeEventListener() {}, documentElement:new Element('html'), currentScript:{src:'file:///fw/main_ui.js'}};
  const wrist = {on:true, hand:'left', place:'inner', size:0.045, rail:['home', 'cooling', 'diagnostics', 'customization', 'manage'],
    railSize:0.03, railStep:0.04, panelWidth:0.22, panelHeight:0.16, panelZoom:1, locked:true,
    bracerRadius:0.065, bracerLength:0.36, bracerScale:1, placements:{}};
  const state = {config:{modules:{control_strip:{enabled:true},dock_folders:{enabled:true,
    hide_grouped_icons:false,ignored_apps:[],root_members:[],folders:[],dock_gap:3,bar_gap:3}}},
    themes:[], candidates:[], recovered:false, panel_attachment:{available:true, attached:false},
    panel_state:{available:true, attached:false, stripDetached:false, stripDock:-1, stripSized:false, zoom:0.81, wrist,
      bracer:{on:true, tracked:true, shown:false, open:false, module:'', panel:false}}};
  const calls = [];
  const window = {FrameWorkDesktop:true, frameworkCall(payload) {
    const req = JSON.parse(payload);
    calls.push([req.action, req.arg]);
    const bracer = state.panel_state.bracer;
    if (req.action === 'panel_action' && req.arg.action === 'wristTest') {
      if ('open' in req.arg) Object.assign(bracer, {open:req.arg.open, module:req.arg.open ? bracer.module : ''});
      if ('page' in req.arg) Object.assign(bracer, {open:bracer.open || !!req.arg.page, module:req.arg.page});
      state.panel_state = {...state.panel_state, bracer:{...bracer}};
    }
    if (req.action === 'panel_action' && req.arg.action === 'wrist') {
      const {action, ...change} = req.arg;
      state.panel_state = {...state.panel_state, wrist:{...state.panel_state.wrist, ...change}};
    }
    queueMicrotask(() => window.FrameWorkUI?.receive(req.id, {ok:true, value:req.action === 'strip_status' ? {} : state}));
  }};
  // Short timers (the preview's slides) run when asked; long ones (request timeouts) never do.
  // The page's clock moves on with them, so waits measured with Date.now() end.
  const timers = new Map(); let timerId = 0, clock = Date.now();
  class FakeDate extends Date { static now() { return clock; } }
  const runTimers = async () => {
    for (let round = 0; round < 20 && timers.size; round++) {
      const due = [...timers.values()]; timers.clear();
      clock += Math.max(...due.map(timer => timer.ms));
      due.forEach(timer => timer.fn()); await flush();
    }
  };
  vm.runInNewContext(source, {window, document, setInterval:() => 1, clearInterval:() => {},
    setTimeout:(fn, ms = 0) => { const id = ++timerId; if (ms <= 1000) timers.set(id, {fn, ms}); return id; },
    clearTimeout:id => timers.delete(id), Date:FakeDate, Math, Promise, JSON});
  await flush();
  const panel = body.children.find(child => child.id === 'framework-main');
  window.FrameWorkUI.toggleMenu(); await flush(); await flush();
  const byLabel = label => find(panel, el => el.attributes.get('aria-label') === label);
  const lastTest = () => calls.findLast(call => call[0] === 'panel_action')?.[1];
  // The arm, in the preview (the Panel's own rail is still in the page, hidden).
  const stage = () => find(panel, el => el.className.split(' ').includes('fw-bracer-stage'));
  const arm = label => find(stage(), el => el.attributes.get('aria-label') === label);
  // The Panel's Settings has its Bracer tab on the PC too, as in the headset.
  byLabel('FrameWork settings').fire('click'); await flush();
  assert.ok(find(panel, el => el.dataset?.fwTab === 'manage:bracers'));
  window.FrameWorkUI.setView('bracer'); await flush(); await flush();
  assert.match(panel.className, /fw-bracer-view/);
  assert.match(panel.textContent, /On your left wrist/);
  // Retracted, as in the headset, but the whole layout still shows: the arm's buttons faintly, not pressable.
  assert.match(arm('Cooling').className, /fw-retracted/);
  const beforeRetracted = calls.length;
  arm('Cooling').fire('click'); await flush();
  assert.equal(calls.length, beforeRetracted, 'a retracted button does nothing');
  // Each rail is named on the model.
  const railNames = descendants(stage()).filter(el => el.tag === 'text').map(el => el.textContent);
  for (const name of ['Top', 'Outer', 'Bottom', 'Inner']) assert.ok(railNames.includes(name), name);
  assert.match(panel.textContent, /Facing: Top-inner rail/, 'it opens facing the FrameWork button');
  const frameworkButton = () => find(panel, el => /^FrameWork button/.test(el.attributes.get('aria-label') || ''));
  frameworkButton().fire('click'); await flush(); await flush(); await flush();
  assert.deepEqual(lastTest(), {action:'wristTest', open:true});
  assert.doesNotMatch(arm('Cooling').className, /fw-retracted/);
  // The preview's panel is a live copy of the Bracer's page, which talks through this page.
  const frame = find(panel, el => el.tag === 'iframe');
  assert.match(frame.srcdoc, /fw-wrist-view/);
  const shown = [], received = [], childHead = new Element('head');
  const child = {FrameWorkUI:{wristShow:target => shown.push(target), receiveState() {}, heartbeat() {},
    receive:(id, reply) => received.push([id, reply])}};
  frame.contentWindow = child; frame.contentDocument = {head:childHead, createElement:tag => new Element(tag)};
  frame.fire('load');
  assert.equal(childHead.children[0].src, 'file:///fw/main_ui.js');
  assert.equal(child.frameworkPanel.wristView, true);
  assert.equal(child.frameworkPanel.wristSettings.hand, 'left');
  const menuCalls = calls.filter(call => call[0] === 'menu_state').length;
  child.frameworkCall(JSON.stringify({id:7, action:'menu_state', arg:{open:true}}));
  child.frameworkCall(JSON.stringify({id:8, action:'get_state', arg:{}}));
  await flush(); await flush();
  assert.deepEqual(received.map(([id]) => id), [7, 8]);
  assert.equal(calls.filter(call => call[0] === 'menu_state').length, menuCalls, "the Bracer's page does not open the Panel's menu");
  // An arm button opens its module in the preview and in the headset: the panel slides up out of
  // the arm once its page is drawn, at the Bracer's own Animation speed.
  const screen = () => find(panel, el => el.className.split(' ').includes('fw-bracer-screen'));
  assert.ok(!screen().classList.contains('fw-up'), 'closed: down in its slot');
  assert.equal(stage().style['--fw-bracer-anim'], '220ms');
  arm('Cooling').fire('click'); await flush(); await flush(); await flush();
  assert.ok(!screen().classList.contains('fw-up'), 'not up before its page is shown');
  await runTimers();
  assert.ok(screen().classList.contains('fw-up'));
  assert.deepEqual(lastTest(), {action:'wristTest', page:'cooling'});
  assert.equal(shown.at(-1), 'cooling');
  assert.equal(arm('Cooling').attributes.get('aria-pressed'), 'true');
  assert.match(panel.textContent, /Cooling is open; turn your wrist toward you/);
  assert.equal(find(panel, el => el.tag === 'iframe'), frame, 'the live panel is kept across renders');
  // Closed from the preview's own page (its module's close button).
  child.frameworkPanel.wristClose(); await flush(); await flush(); await flush();
  assert.deepEqual(lastTest(), {action:'wristTest', page:''});
  assert.ok(!screen().classList.contains('fw-up'));
  assert.equal(shown.at(-1), 'cooling', 'the page stays while the panel goes down');
  await runTimers();
  assert.equal(shown.at(-1), '');
  // Opened in the headset: the preview follows.
  state.panel_state = {...state.panel_state, bracer:{...state.panel_state.bracer, open:true, module:'diagnostics', panel:true}};
  window.FrameWorkUI.receiveState(state, true); await flush(); await runTimers();
  assert.equal(shown.at(-1), 'diagnostics');
  assert.ok(screen().classList.contains('fw-up'));
  assert.match(panel.textContent, /Diagnostics is open on its panel/);
  // Not mirrored: the preview alone (Behavior → On the PC).
  openTab(panel, 'bracer-primary:behavior'); await flush();
  const mirror = byLabel('Mirror in the Headset'); mirror.checked = false; mirror.fire('change'); await flush();
  const before = calls.length;
  arm('Apps').fire('click'); await flush(); await flush();
  assert.equal(calls.slice(before).filter(call => call[0] === 'panel_action').length, 0);
  // A change of module: down with the old page, up with the new one.
  assert.ok(!screen().classList.contains('fw-up'));
  assert.equal(shown.at(-1), 'diagnostics');
  await runTimers();
  assert.equal(shown.at(-1), 'home');
  assert.ok(screen().classList.contains('fw-up'));
  // Turning to the next rail by name.
  find(panel, el => el.attributes.get('aria-label') === 'Turn to the next rail').fire('click'); await flush();
  assert.match(panel.textContent, /Facing: Top rail/);
  assert.equal(find(panel, el => el.tag === 'iframe'), frame);
  assert.ok(find(panel, el => el.dataset?.fwGroup === 'Module Panel'), 'its settings are the headset’s own');
  // SteamVR closed on the Frame: the preview still works, the buzz waits.
  state.panel_state = {...state.panel_state, bracer:null};
  window.FrameWorkUI.receiveState(state, true); await flush();
  assert.match(panel.textContent, /SteamVR is not running on the Frame/);
  assert.equal(find(panel, el => el.tag === 'button' && el.textContent === 'Buzz').disabled, true);
  // Back to the panel.
  window.FrameWorkUI.setView('panel'); await flush(); await flush();
  assert.doesNotMatch(panel.className, /fw-bracer-view/);
  assert.ok(!find(panel, el => el.tag === 'iframe'));
});

test('the theme is applied before the panel is first opened (the Bracer button takes its colours from it)', async () => {
  const head = new Element('head'); const body = new Element('body');
  const document = {head, body, createElement: tag => new Element(tag), createElementNS: (_, tag) => new Element(tag),
    addEventListener() {}, removeEventListener() {}, documentElement:new Element('html')};
  const window = {frameworkCall() {}};
  vm.runInNewContext(source, {window, document, setInterval:() => 1, clearInterval:() => {}, setTimeout:() => 1,
    clearTimeout:() => {}, Date, Math, Promise});
  await flush();
  const panel = body.children.find(child => child.id === 'framework-main');
  window.FrameWorkUI.receiveState({config:{modules:{customization:{enabled:true,theme:'ember'},
    dock_folders:{enabled:true,hide_grouped_icons:false,ignored_apps:[],root_members:[],folders:[]}}},
    themes:[{id:'ember',name:'Ember',colors:{accent:'#ffae70',blue:'#f47b73',surface:'#251a1b'}}],
    candidates:[], recovered:false});
  assert.notEqual(panel.style.display, 'flex', 'still closed');
  assert.equal(panel.style['--fw-theme-accent'], '#ffae70');
});

test('Controls: takeover, action pickers, calibration and the module switch', async () => {
  const head = new Element('head'); const body = new Element('body');
  const document = {head, body, createElement: tag => new Element(tag), createElementNS: (_, tag) => new Element(tag),
    addEventListener() {}, removeEventListener() {}, documentElement:new Element('html')};
  const state = {config:{modules:{controls:{enabled:true}, dock_folders:{enabled:false, hide_grouped_icons:false,
    ignored_apps:[], root_members:[], folders:[]}, cooling:{enabled:false}, diagnostics:{enabled:false},
    devices:{enabled:false}}}, themes:[], candidates:[], recovered:false};
  const settings = {enabled:true,
    aux:{enabled:true, long_press_ms:600, gap_ms:350, head_pointer_original:false, actions:{press_1:'mic_mute_toggle',
      press_2:'none', press_3:'screenshot', press_4:'perf_graph_toggle', press_5:'none', long_press:'recenter'}},
    knocks:{enabled:true, kinds:{together:true, surface:true, headset:true}, actions:{double:'passthrough_toggle',
      triple:'passthrough_style'}, blocked_apps:[], calibration:{headset:{peak:21.438, approach:0.158}}},
    taps:{enabled:false, actions:{double:'none', triple:'none'}}, feedback:{haptics:true, sounds:true},
    brightness_levels:[100, 60, 40], screenshots:{folder:'~/Pictures/FrameWork', to_steam:true},
    osc:{host:'auto', port:9000, address:'/input/Voice'}, commands:[]};
  const catalog = [['none', 'Nothing', 'General'], ['passthrough_toggle', 'Passthrough on/off', 'Passthrough'],
    ['passthrough_style', 'Passthrough style', 'Passthrough'], ['passthrough_peek', 'Passthrough while held', 'Passthrough'],
    ['mic_mute_toggle', 'Mute or unmute the microphone', 'Audio'], ['screenshot', 'Screenshot', 'SteamVR'],
    ['recenter', 'Recenter the view', 'SteamVR'], ['perf_graph_toggle', "SteamVR's performance graph", 'SteamVR'],
    ['original_aux', "SteamVR's own aux action", 'FrameWork']].map(([id, label, group]) =>
    ({id, label, group, hold:id === 'passthrough_peek', aux:id === 'original_aux'}));
  const live = {available:true, running:true, steamvr:true, aux:{available:true, problem:'', conflict:false, head_pointer:false},
    scene:{key:'steam.app.620', name:'Portal 2'}, scene_blocked:false, events:[], calibration:null, recording:null, catalog};
  let replaced = {aux_shortcuts:{running:true, enabled:true, installed:true, config:true},
    knockthru:{running:true, installed:true, registered:true, config:true}};
  const calls = [];
  const status = extra => ({settings:JSON.parse(JSON.stringify(settings)), status:JSON.parse(JSON.stringify(live)),
    replaced, ...extra});
  const window = {frameworkCall(payload) {
    const req = JSON.parse(payload);
    calls.push([req.action, req.arg]);
    let value = state;
    if (req.action === 'controls_status') value = status();
    if (req.action === 'set_controls') {
      for (const [path, v] of req.arg.changes) path.slice(0, -1).reduce((o, k) => o[k], settings)[path.at(-1)] = v;
      value = status();
    }
    if (req.action === 'controls_takeover') {
      replaced = {aux_shortcuts:{running:false, enabled:false, installed:true}, knockthru:{running:false, installed:true, registered:false}};
      value = status({imported:['Frame Aux Shortcuts', 'KnockThru'], done:['Frame Aux Shortcuts stopped and disabled']});
    }
    if (req.action === 'controls_calibrate') {
      live.calibration = {kind:req.arg.kind, state:'recording', count:3, wanted:10, ready_in:0, time_left:80, check:null,
        last:{heard:'too light', kind:req.arg.kind, peak:21.4, need:30}, history:[]};
      value = status();
    }
    if (req.action === 'controls_calibration_undo') { live.calibration = null; value = status(); }
    if (req.action === 'controls_block_game') { live.scene_blocked = req.arg.blocked; value = status(); }
    queueMicrotask(() => window.FrameWorkUI?.receive(req.id, {ok:true, value}));
  }};
  vm.runInNewContext(source, {window, document, setInterval:() => 1, clearInterval:() => {}, setTimeout:() => 1,
    clearTimeout:() => {}, Date, Math, Promise, localStorage:{getItem:() => null, setItem() {}}});
  await flush();
  const panel = body.children.find(child => child.id === 'framework-main');
  window.FrameWorkUI.toggleMenu(); await flush(); await flush(); await flush();
  const byLabel = label => find(panel, el => el.attributes.get('aria-label') === label);
  const button = text => find(panel, el => el.tag === 'button' && el.textContent === text);
  assert.ok(byLabel('Controls'), 'Controls is on the rail');
  assert.match(panel.textContent, /Controls is on/);
  // The other apps are still running: taking over needs a second tap.
  assert.match(panel.textContent, /Frame Aux Shortcuts and KnockThru are still running/);
  button('Take over').fire('click'); await flush();
  assert.ok(!calls.some(call => call[0] === 'controls_takeover'), 'the first tap only arms it');
  button('Tap again to take over').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.findLast(call => call[0] === 'controls_takeover'), ['controls_takeover', {confirm:true}]);
  assert.match(panel.textContent, /Settings taken from Frame Aux Shortcuts and KnockThru/);
  assert.doesNotMatch(panel.textContent, /still running/);
  // The user's own mapping, and a new choice for two presses.
  openTab(panel, 'controls:aux');
  assert.match(byLabel('Press three times: choose what it does').textContent, /Screenshot/);
  byLabel('Press twice: choose what it does').fire('click'); await flush();
  assert.ok(!button('Passthrough while held'), 'holding actions are for the long press only');
  assert.ok(button("SteamVR's own aux action"));
  button('Passthrough on/off').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.findLast(call => call[0] === 'set_controls'),
    ['set_controls', {changes:[[['aux', 'actions', 'press_2'], 'passthrough_toggle']]}]);
  byLabel('Hold: choose what it does').fire('click'); await flush();
  assert.ok(button('Passthrough while held'));
  byLabel('Hold time: more').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.findLast(call => call[0] === 'set_controls')[1].changes, [[['aux', 'long_press_ms'], 700]]);
  // Knocks: the imported calibration, the game in front, and a calibration in progress.
  openTab(panel, 'controls:knocks');
  assert.match(panel.textContent, /Calibrated to you \(strength 21\)/);
  assert.ok(!byLabel("SteamVR's own aux action"), 'no aux-only action is offered for knocks');
  byLabel('Knock twice: choose what it does').fire('click'); await flush();
  assert.ok(!button("SteamVR's own aux action"));
  byLabel('Knock twice: choose what it does').fire('click'); await flush();
  const ignore = find(panel, el => el.tag === 'label' && /Ignore knocks in Portal 2/.test(el.textContent)).querySelector('input');
  ignore.checked = true; ignore.fire('change'); await flush(); await flush();
  assert.deepEqual(calls.findLast(call => call[0] === 'controls_block_game'), ['controls_block_game', {blocked:true}]);
  const calibrate = find(panel, el => el.tag === 'button' && el.textContent === 'Calibrate');
  calibrate.fire('click'); await flush(); await flush();
  assert.deepEqual(calls.findLast(call => call[0] === 'controls_calibrate'), ['controls_calibrate', {kind:'together'}]);
  assert.match(panel.textContent, /Calibrating: Controllers together/);
  assert.match(panel.textContent, /Knock now: 3 of 10/);
  assert.match(panel.textContent, /too light \(strength 21, 30 needed\)\. Knock a little harder/);
  assert.ok(byLabel('3 of 10 knocks counted'));
  assert.ok(byLabel('Last knock strength 21, 30 needed'));
  // The check after ten knocks, then saved with Undo.
  live.calibration = {...live.calibration, state:'checking', count:10, time_left:25,
    check:{state:'wrong_count', heard_count:3, heard_kind:'together'}};
  window.FrameWorkUI.toggleMenu(); window.FrameWorkUI.toggleMenu(); await flush(); await flush(); await flush();
  assert.match(panel.textContent, /Heard 3 knocks: knock exactly twice/);
  live.calibration = {...live.calibration, state:'saved', check:{state:'passed', heard_count:2, heard_kind:'together'}};
  window.FrameWorkUI.toggleMenu(); window.FrameWorkUI.toggleMenu(); await flush(); await flush(); await flush();
  assert.match(panel.textContent, /Saved\. Knocks controllers together now use your calibration/);
  button('Undo').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.findLast(call => call[0] === 'controls_calibration_undo'), ['controls_calibration_undo', {}]);
  // Nothing on More brings the replaced apps back.
  openTab(panel, 'controls:more');
  assert.ok(!button('Bring back'));
  // The module switch in Settings.
  byLabel('FrameWork settings').fire('click'); await flush(); openTab(panel, 'manage:general');
  openTab(panel,'manage-system:modules');
  assert.ok(byLabel('Enable Controls module'));
});

test('Standalone Monitors module in Panel and Bracer: controls, virtual displays and docking', async () => {
  for (const wristView of [false,true]) {
    const head=new Element('head'),body=new Element('body');
    const document={head,body,documentElement:new Element('html'),createElement:t=>new Element(t),createElementNS:(_,t)=>new Element(t),
      addEventListener(){},removeEventListener(){}};
    const state={config:{modules:{screens:{enabled:true},control_strip:{enabled:false},dock_folders:{enabled:true,root_members:[],folders:[]}}},themes:[],candidates:[]};
    const receipt={settings:{enabled:true,arrange:true,visible:true,screens:[{id:'monitor-0',visible:true,locked:false,width:2,curvature:0}]},
      dock:{screen:null,side:'right',bar:'across'},dock_status:{ready:false,reason:''},
      status:{connected:true,streaming:true,input:{desktop_control:true},features:{curvature:true,multiple_virtual:true,orientation:true,stream_pause:true,monitor_remove:true,monitor_linking:true,resolution:true,vertical_linking:true,workspace_visibility:true},screens:[{id:'monitor-0',kind:'physical',visible:true,locked:false,phase:'capturing',link_candidate:'monitor-1',vertical_linked:true,vertical_bend:15,resolution_current:'1080',resolution_modes:[{id:'1080',label:'1920 × 1080'},{id:'1440',label:'2560 × 1440'}]}]}};
    const calls=[];
    const window={frameworkPanel:wristView?{wristView:true}:undefined,frameworkCall(payload){
      const req=JSON.parse(payload);calls.push([req.action,req.arg]);
      if(req.action==='screens_dock')receipt.dock=req.arg;
      if(req.action==='screens_action' && req.arg.action==='remove'){receipt.settings.screens=[];receipt.status.screens=[];}
      if(req.action==='screens_action' && ['pause','resume'].includes(req.arg.action))receipt.status.streaming=req.arg.action==='resume';
      if(req.action==='screens_action' && ['link','unlink'].includes(req.arg.action))receipt.status.screens[0].linked_right=req.arg.action==='link'?'monitor-1':'';
      if(req.action==='screens_action' && req.arg.action==='lock')for(const saved of receipt.settings.screens)
        if(!req.arg.screen || req.arg.screen===saved.id)saved.locked=req.arg.value;
      queueMicrotask(()=>window.FrameWorkUI?.receive(req.id,{ok:true,value:req.action==='get_state'?state:receipt}));
    }};
    vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise});
    await flush();
    if(wristView)window.FrameWorkUI.wristShow('screens');else{window.FrameWorkUI.toggleMenu();window.FrameWorkUI.openPage('screens');}
    await flush();await flush();
    const panel=body.children.find(el=>el.id==='framework-main');
    assert.equal(find(panel,el=>el.className==='fw-head-title')?.textContent,'Monitors');
    const button=label=>find(panel,el=>el.tag==='button' && el.textContent===label);
    button('Lock All').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'lock',value:true}]);
    const control=label=>find(panel,el=>el.attributes.get('aria-label')===label);
    assert.equal(control('Lock placement').checked,true,'saved lock wins over the older live status sample');
    control('Lock placement').checked=false;control('Lock placement').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'lock',screen:'monitor-0',value:false}]);
    control('Keep Visible in Games').checked=false;control('Keep Visible in Games').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'set',screen:'monitor-0',settings:{pinned:false}}]);
    button('Enable Monitors with Passthrough').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='set_appearance'),['set_appearance',{changes:{passthrough_style:4}}]);
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'set',screen:'monitor-0',settings:{pinned:true}}]);
    control('Screen resolution').fire('click');await flush();
    button('2560 × 1440').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'resolution',screen:'monitor-0',value:'1440'}]);
    control('Linked row inward bend').value=30;control('Linked row inward bend').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'vertical_curve',screen:'monitor-0',value:30}]);
    assert.equal(control('Monitor width'),undefined,'precise controls are tucked away');
    button('Fine Adjustments').fire('click');await flush();
    control('Monitor width').value=1.6;control('Monitor width').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'set',screen:'monitor-0',settings:{width:1.6}}]);
    control('Monitor curvature').value=5;control('Monitor curvature').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'set',screen:'monitor-0',settings:{curvature:0.05}}]);
    control('Monitor tilt').value=80;control('Monitor tilt').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'set',screen:'monitor-0',settings:{pitch:80}}]);
    button('Add Virtual Monitor').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'virtual_add'}]);
    button('Stop Desktop Sharing').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'pause'}]);
    assert.ok(button('Resume Desktop Sharing'));
    button('Resume Desktop Sharing').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'resume'}]);
    button('Link Nearby Edges').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'link',screen:'monitor-0'}]);
    button('Unlink Monitor').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'unlink',screen:'monitor-0'}]);
    assert.ok(find(panel,el=>el.textContent==='Trigger to click · joystick to scroll.'));
    control('Attach Panel: Right').fire('click');await flush();await flush();
    assert.equal(calls.findLast(c=>c[0]==='screens_dock')[1].screen,'monitor-0');
    assert.ok(button('Undock from Monitor'));
    control('Attach Command Bar: Left').fire('click');await flush();await flush();
    assert.equal(calls.findLast(c=>c[0]==='screens_dock')[1].bar_screen,'monitor-0');
    assert.equal(calls.findLast(c=>c[0]==='screens_dock')[1].bar,'left');
    control('Attach Panel above: Center').fire('click');await flush();await flush();
    assert.equal(calls.findLast(c=>c[0]==='screens_dock')[1].side,'top-center');
    button('Undock from Monitor').fire('click');await flush();await flush();
    assert.equal(calls.findLast(c=>c[0]==='screens_dock')[1].screen,null);
    assert.equal(calls.findLast(c=>c[0]==='screens_dock')[1].bar,'free');
    const removedBefore=calls.filter(c=>c[0]==='screens_action' && c[1].action==='remove').length;
    button('Remove Monitor').fire('click');await flush();
    assert.ok(button('Confirm Remove Monitor').className.includes('fw-danger'));
    assert.equal(calls.filter(c=>c[0]==='screens_action' && c[1].action==='remove').length,removedBefore);
    button('Confirm Remove Monitor').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'remove',screen:'monitor-0',value:true}]);
    assert.equal(button('Remove Monitor'),undefined);
    window.FrameWorkUI.wristShow('accessibility');await flush();
    assert.equal(find(panel,el=>el.className==='fw-head-title')?.textContent,'Accessibility');
    button('Show Desktop Keyboard').fire('click');await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='desktop_keyboard'),['desktop_keyboard',{on:true}]);
    button('Enter').fire('click');await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='desktop_key'),['desktop_key',{key:'Enter'}]);
    window.FrameWorkUI.dispose();
  }
});

for (const role of ['controls', 'preview']) test(`PC ${role} separates Bracer settings and VR representation`, async () => {
  const head = new Element('head'), body = new Element('body');
  const document = {head, body, createElement: tag => new Element(tag), createElementNS: (_, tag) => new Element(tag),
    addEventListener() {}, removeEventListener() {}, documentElement:new Element('html')};
  const state = {config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]}, control_strip:{enabled:true},
    screens:{enabled:false}}}, themes:[], candidates:[], panel_attachment:{available:true,attached:false},
    panel_state:{available:true,attached:false,zoom:0.81,stripDetached:false,
      wrist:{on:true,hand:'left',rail:['home','cooling','manage'],bracerRadius:.065},
      bracer:{on:true,tracked:true,shown:true,open:true,module:'',panel:false}}};
  const calls = [];
  const window = {FrameWorkDesktop:true,FrameWorkDesktopRole:role,frameworkCall(raw) {
    const req=JSON.parse(raw);calls.push(req);
    let value=state;
    if(req.action==='screens_service_status')value={enabled:true,running:true,note:'Enabled'};
    if(req.action==='screens_service_enabled')value={enabled:req.arg.enabled,running:true,note:'Quit SteamVR normally'};
    queueMicrotask(()=>window.FrameWorkUI.receive(req.id,{ok:true,value}));
  }};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();window.FrameWorkUI.toggleMenu();await flush();
  const panel=body.children.find(child=>child.id==='framework-main');
  window.FrameWorkUI.setView('bracer');await flush();await flush();
  const stage=find(panel,el=>el.className.split(' ').includes('fw-bracer-stage'));
  const settings=find(panel,el=>el.attributes.get('aria-label')==='Show This Bracer');
  assert.equal(!!stage,role==='preview');
  assert.equal(!!settings,role==='controls');
  window.FrameWorkUI.setView('panel');await flush();
  if(role==='controls') {
    assert.ok(find(panel,el=>el.dataset?.fwTab==='manage-panel:appearance'));
    assert.ok(!find(panel,el=>el.dataset.fwTab==='manage:general'),'Panel controls focus on panel settings');
    window.FrameWorkUI.openPage('manage');await flush();await flush();
    // The PC's Settings tab leaves out what Frame Controls and PC Companion already show.
    for(const tab of ['general','system'])assert.ok(find(panel,el=>el.dataset.fwTab==='manage:'+tab));
    for(const tab of ['panel','bracers'])assert.ok(!find(panel,el=>el.dataset.fwTab==='manage:'+tab),`${tab} is in Frame Controls`);
    openTab(panel,'manage:system');await flush();
    assert.ok(find(panel,el=>el.attributes.get('aria-label')==='Enable Monitors module'));
    assert.ok(!find(panel,el=>el.attributes.get('aria-label')==='PC Capture Service'),'the PC capture switch is in PC Companion');
    assert.ok(!calls.some(req=>req.action==='screens_service_status'),'no capture-service request for a switch not shown');
    assert.match(panel.textContent,/Settings → PC Companion/);
  } else {
    assert.ok(find(panel,el=>el.attributes.get('aria-label')==='Apps'),'the preview returns to the full Panel');
    // As in the headset: all four tabs, and the PC capture switch usable while Frame integration is off.
    window.FrameWorkUI.openPage('manage');await flush();await flush();
    for(const tab of ['general','panel','bracers','system'])assert.ok(find(panel,el=>el.dataset.fwTab==='manage:'+tab));
    openTab(panel,'manage:system');await flush();await flush();
    const master=find(panel,el=>el.attributes.get('aria-label')==='PC Capture Service');
    assert.ok(master,'PC capture remains controllable while Frame integration is off');
    master.checked=false;master.fire('change');await flush();await flush();
    assert.equal(calls.findLast(req=>req.action==='screens_service_enabled').arg.enabled,false);
    assert.match(panel.textContent,/Quit SteamVR normally/);
  }
  window.FrameWorkUI.dispose();
});

test('PC Bracer preview orbits and rolls freely without changing the headset layout', async () => {
  const head=new Element('head'),body=new Element('body');
  const document={head,body,documentElement:new Element('html'),createElement:tag=>{const e=new Element(tag);e.clientWidth=600;return e;},
    createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  const wrist={on:true,hand:'left',rail:['home','manage'],size:.045,railSize:.03,
    bracerRadius:.065,bracerLength:.36,bracerScale:1,placements:{},locked:false,frameworkButton:true};
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]},control_strip:{enabled:false}}},themes:[],candidates:[],
    panel_state:{available:true,wrist,wristSecondary:{...wrist,hand:'right'},
      bracer:{on:true,tracked:true,open:true,module:''},bracerSecondary:{on:true,tracked:true,open:true,module:''}}};
  const calls=[],window={FrameWorkDesktop:true,FrameWorkDesktopRole:'preview',frameworkCall(raw){
    const req=JSON.parse(raw);calls.push(req);queueMicrotask(()=>window.FrameWorkUI.receive(req.id,{ok:true,value:state}));
  }};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();window.FrameWorkUI.toggleMenu();window.FrameWorkUI.setView('bracer');await flush();await flush();
  const panel=body.children.find(e=>e.id==='framework-main'),stage=()=>find(panel,e=>e.attributes.get('aria-label')==='Rotate Bracer preview');
  const geometry=()=>descendants(stage()).filter(e=>e.tag==='polygon').map(e=>e.getAttribute('points')).join('|');
  const original=geometry(),saved=JSON.stringify(state.panel_state.wrist),before=calls.filter(r=>r.action==='panel_action').length;
  assert.ok(original);stage().fire('pointerdown',{pointerId:22,clientX:100,clientY:100});
  stage().fire('pointermove',{pointerId:22,clientX:240,clientY:170});
  const rotated=geometry();assert.notEqual(rotated,original);
  const polygons=descendants(stage()).filter(e=>e.tag==='polygon'),artwork=descendants(stage()).filter(e=>e.tag==='button').map(e=>e.children[0]);
  for(let step=0;step<100;step++)stage().fire('pointermove',{pointerId:22,clientX:240+step,clientY:170+step});
  assert.deepEqual(new Set(descendants(stage()).filter(e=>e.tag==='polygon')),new Set(polygons),'rotation reuses all geometry');
  assert.deepEqual(descendants(stage()).filter(e=>e.tag==='button').map(e=>e.children[0]),artwork,'rotation never rebuilds glyphs or their gradients');
  for(const button of descendants(stage()).filter(e=>e.dataset.fwFacing==='false')){
    assert.equal(button.style.pointerEvents,'none');assert.equal(button.disabled,true);
  }
  stage().fire('pointerup',{pointerId:22});
  stage().fire('pointerdown',{pointerId:23,clientX:100,clientY:100});
  stage().fire('pointermove',{pointerId:23,clientX:160,clientY:100,shiftKey:true});
  assert.notEqual(geometry(),rotated);stage().fire('pointercancel',{pointerId:23});
  const rolled=geometry();stage().fire('keydown',{key:'ArrowLeft'});assert.notEqual(geometry(),rolled);
  find(panel,e=>e.tag==='button'&&e.textContent==='Reset View').fire('click');assert.equal(geometry(),original);
  assert.equal(JSON.stringify(state.panel_state.wrist),saved);
  assert.equal(calls.filter(r=>r.action==='panel_action').length,before,'camera gestures issue no headset commands');
  window.FrameWorkUI.dispose();
});

test('headset Bracer opens fit and editing controls without a nested live preview', async () => {
  const head=new Element('head'),body=new Element('body');
  const document={head,body,documentElement:new Element('html'),createElement:tag=>new Element(tag),
    createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  const calls=[],wrist={on:true,hand:'left',rail:['home'],bracerRadius:.065,bracerLength:.36,bracerScale:1,locked:true};
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]},control_strip:{enabled:false}}},themes:[],candidates:[]};
  const window={frameworkPanel:{wristSettings:wrist,wrist:change=>calls.push(change)},frameworkCall(raw){
    const r=JSON.parse(raw);queueMicrotask(()=>window.FrameWorkUI.receive(r.id,{ok:true,value:state}));
  }};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();window.FrameWorkUI.toggleMenu();window.FrameWorkUI.openPage('manage');await flush();await flush();
  const panel=body.children.find(e=>e.id==='framework-main'),byLabel=name=>find(panel,e=>e.attributes.get('aria-label')===name);
  openTab(panel,'manage:bracers');await flush();
  assert.ok(byLabel('Bracer layout'),'the layout comes first');
  openTab(panel,'bracer-primary:fit');await flush();
  assert.ok(byLabel('Overall Scale'));assert.ok(byLabel('Along the Arm'));
  assert.ok(!find(panel,e=>e.className.split(' ').includes('fw-bracer-stage')));
  assert.ok(!find(panel,e=>e.tag==='iframe'),'the headset does not render an extra preview page');
  const editing=byLabel('Edit Bracer');assert.equal(editing.checked,false);editing.checked=true;editing.fire('change');
  assert.equal(calls.at(-1).locked,false);
  window.FrameWorkUI.dispose();
});

test('Bracer layout: named rails, choose then place, drag to swap, add and remove, and an independent second arm', async () => {
  const head=new Element('head'),body=new Element('body');
  const document={head,body,documentElement:new Element('html'),createElement:tag=>{const e=new Element(tag);e.clientWidth=600;return e;},
    createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  const primary={on:true,hand:'left',rail:['home','manage'],size:.045,railSize:.03,railStep:.04,
    bracerRadius:.065,bracerLength:.36,bracerScale:1,placements:{},locked:false,frameworkButton:true};
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]},control_strip:{enabled:false}}},themes:[],candidates:[],
    panel_state:{available:true,wrist:primary,wristSecondary:{...primary,on:false,hand:'right',frameworkButton:false,placements:{}},
      bracer:{on:true,tracked:true,open:true,module:''},bracerSecondary:{on:false,tracked:true,open:true,module:''}}};
  const calls=[];
  const window={FrameWorkDesktop:true,FrameWorkDesktopRole:'controls',frameworkCall(raw){
    const r=JSON.parse(raw);calls.push(r);
    if(r.action==='panel_action'&&r.arg.action==='wrist'){
      const {action,bracer,...change}=r.arg,key=bracer==='secondary'?'wristSecondary':'wrist';state.panel_state[key]={...state.panel_state[key],...change};
    }
    queueMicrotask(()=>window.FrameWorkUI.receive(r.id,{ok:true,value:state}));
  }};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();window.FrameWorkUI.toggleMenu();window.FrameWorkUI.setView('bracer');await flush();await flush();
  const panel=body.children.find(e=>e.id==='framework-main'),byLabel=name=>find(panel,e=>e.attributes.get('aria-label')===name);
  const cell=prefix=>find(panel,e=>e.className.split(' ').includes('fw-cuff-cell')&&e.getAttribute('aria-label').startsWith(prefix));
  const wristCalls=()=>calls.filter(r=>r.action==='panel_action'&&r.arg.action==='wrist').length;
  // Rails are named for where they face; Apps starts beside the FrameWork button.
  assert.equal(cell('Apps: ').getAttribute('aria-label'),'Apps: Top-inner rail, slot 2 from the wrist');
  assert.equal(cell('FrameWork button: ').getAttribute('aria-label'),'FrameWork button: Top-inner rail, slot 1 from the wrist');
  // Choose Apps, then an empty slot: it moves there and every other button keeps its place.
  cell('Apps: ').fire('click');await flush();
  assert.equal(cell('Apps: ').getAttribute('aria-pressed'),'true');
  assert.match(panel.textContent,/Apps is selected/);
  cell('Empty: Bottom rail, slot 5 from the wrist').fire('click');await flush();await flush();
  let placements=state.panel_state.wrist.placements;
  assert.equal(placements.home.face,3);assert.ok(Math.abs(placements.home.along-4.5*.36/7)<1e-5);assert.equal(placements.home.across,0);
  assert.equal(placements.framework.face,0);assert.equal(placements.manage.face,0);
  assert.equal(cell('Apps: ').getAttribute('aria-label'),'Apps: Bottom rail, slot 5 from the wrist');
  // Dragging Apps onto Settings swaps the two.
  const board=byLabel('Bracer layout'),cells=descendants(board).filter(e=>e.className.split(' ').includes('fw-cuff-cell'));
  cells.forEach((c,i)=>c.getBoundingClientRect=()=>({left:(i%7)*40,top:Math.floor(i/7)*40,width:40,height:40}));
  const centre=c=>{const r=c.getBoundingClientRect();return {clientX:r.left+20,clientY:r.top+20};};
  const apps=cell('Apps: '),settings=cell('Settings: ');
  board.fire('pointerdown',{pointerId:7,target:apps,...centre(apps)});
  board.fire('pointermove',{pointerId:7,...centre(settings)});
  assert.match(settings.className,/fw-swap/,'a button under the pointer is marked for a swap');
  board.fire('pointerup',{pointerId:7,...centre(settings)});await flush();await flush();
  placements=state.panel_state.wrist.placements;
  assert.equal(placements.home.face,0);assert.equal(placements.manage.face,3);
  // Where a button has no room (large buttons beside the FrameWork button), nothing is written.
  byLabel('Large module buttons').fire('click');await flush();await flush();
  assert.equal(state.panel_state.wrist.railSize,.06);
  cell('Settings: ').fire('click');await flush();
  const count=wristCalls();
  cell('Empty: Inner rail, slot 1 from the wrist').fire('click');await flush();
  assert.equal(wristCalls(),count,'no room: nothing is written');
  assert.match(panel.textContent,/no room there/);
  // Artwork rotation, for all buttons and the selected one, leaves places alone.
  byLabel('All Button Rotation').value='90';byLabel('All Button Rotation').fire('change');await flush();await flush();
  byLabel('Selected Button Rotation').value='45';byLabel('Selected Button Rotation').fire('change');await flush();await flush();
  assert.equal(state.panel_state.wrist.buttonRotation,90);assert.equal(state.panel_state.wrist.buttonRotations.manage,45);
  assert.equal(state.panel_state.wrist.placements.manage.face,3,'artwork rotation leaves placement alone');
  byLabel('Large Framework button').fire('click');await flush();await flush();
  assert.equal(state.panel_state.wrist.size,.06,'Large launcher sizing applies with a safe slot layout');
  // Add Buttons: one press puts a quick action in a free slot and selects it; Remove takes it off again.
  assert.ok(!byLabel('Add Apps'),'only what is not on the Bracer is offered');
  byLabel('Add Edit / Lock Bracer').fire('click');await flush();await flush();
  assert.ok(state.panel_state.wrist.rail.includes('bracer_lock'));assert.ok(state.panel_state.wrist.placements.bracer_lock);
  assert.equal(cell('Edit / Lock Bracer: ').getAttribute('aria-pressed'),'true');
  find(panel,e=>e.tag==='button'&&e.textContent==='Remove').fire('click');await flush();await flush();
  assert.ok(!state.panel_state.wrist.rail.includes('bracer_lock'));assert.ok(byLabel('Add Edit / Lock Bracer'));
  // Fit: body, position, handle and saved position on one page.
  openTab(panel,'bracer-primary:fit');byLabel('Overall Scale').value='1.5';byLabel('Overall Scale').fire('change');await flush();await flush();
  assert.equal(state.panel_state.wrist.bracerScale,1.5);
  byLabel('Elbow Flare').value='.055';byLabel('Elbow Flare').fire('change');await flush();await flush();
  assert.equal(state.panel_state.wrist.bracerFlare,.055);assert.equal(state.panel_state.wrist.bracerRadius,.065);
  byLabel('Handle Along Arm').value='.75';byLabel('Handle Along Arm').fire('change');await flush();await flush();
  assert.equal(state.panel_state.wrist.handleAlong,.75);
  byLabel('Handle Rail').value='5';byLabel('Handle Rail').fire('change');await flush();await flush();
  assert.equal(state.panel_state.wrist.handleFace,5);
  // The second Bracer keeps its own everything.
  find(panel,e=>e.tag==='button'&&e.textContent==='Secondary').fire('click');await flush();
  const enable=byLabel('Show This Bracer');assert.equal(enable.checked,false);enable.checked=true;enable.fire('change');await flush();await flush();
  const launcher=byLabel('FrameWork Button');assert.equal(launcher.checked,false);launcher.checked=true;launcher.fire('change');await flush();await flush();
  assert.equal(calls.findLast(r=>r.arg?.action==='wrist').arg.bracer,'secondary');
  assert.equal(state.panel_state.wristSecondary.frameworkButton,true);assert.equal(state.panel_state.wristSecondary.bracerScale,1);
  openTab(panel,'bracer-secondary:buttons');await flush();
  assert.match(byLabel('Bracer layout').textContent,/◂ Wrist.*Elbow ▸/,'on the right arm the wrist end is on the left');
  cell('Apps: ').fire('click');await flush();
  cell('Empty: Bottom rail, slot 3 from the wrist').fire('click');await flush();await flush();
  assert.equal(state.panel_state.wristSecondary.placements.home.face,5,'the right arm names its own rails');
  assert.equal(state.panel_state.wrist.placements.home.face,0,'right-arm editing does not overwrite the left');
  const beforeKeyboard=calls.filter(r=>r.action==='panel_action').length;
  await window.FrameWorkUI.desktopKeyboard();await flush();
  assert.equal(calls.at(-1).action,'desktop_keyboard');assert.equal(calls.at(-1).arg.on,true);
  assert.equal(calls.filter(r=>r.action==='panel_action').length,beforeKeyboard,'direct keyboard adds no menu or Bracer module');
  window.FrameWorkUI.dispose();
});

test('PC Bracer preview keeps facing the Bracer when its fit, arm or FrameWork rail changes', async () => {
  // The camera is aimed at the FrameWork button's rail. When the Bracer's data changes under it (a
  // refit in the headset, the other arm, the button on another rail), it turns with the Bracer:
  // aimed once and kept, it looked from the old side and the buttons sat behind the shell.
  const fit={bracerRadius:.07,bracerLength:.3,bracerScale:.75,bracerFlare:.04,size:.045,railSize:.045,on:true,locked:false,frameworkButton:true};
  const first={...fit,hand:'left',roll:65,tilt:0,railTurn:0,along:.19,lift:.055,side:-.035,spin:60,railStep:.035,buttonRotation:0,
    rail:['home','manage'],placements:{framework:{face:0,along:.025,across:0},home:{face:0,along:.075,across:0},manage:{face:1,along:.125,across:0}}};
  const refit={...first,roll:116.6159,tilt:-21.8706,railTurn:29.1947,spin:9.5216,
    placements:{framework:{face:5,along:.025,across:0},home:{face:5,along:.075,across:0},manage:{face:4,along:.125,across:0}}};
  const head=new Element('head'),body=new Element('body');
  const document={head,body,documentElement:new Element('html'),createElement:tag=>{const e=new Element(tag);e.clientWidth=600;return e;},
    createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]},control_strip:{enabled:false}}},themes:[],candidates:[],
    panel_state:{available:true,wrist:first,wristSecondary:{...first,hand:'right'},
      bracer:{on:true,tracked:true,open:true,module:''},bracerSecondary:{on:true,tracked:true,open:true,module:''}}};
  const window={FrameWorkDesktop:true,FrameWorkDesktopRole:'preview',frameworkCall(raw){
    const r=JSON.parse(raw);queueMicrotask(()=>window.FrameWorkUI.receive(r.id,{ok:true,value:state}));
  }};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();window.FrameWorkUI.toggleMenu();window.FrameWorkUI.setView('bracer');await flush();await flush();
  const panel=body.children.find(e=>e.id==='framework-main');
  const stage=()=>find(panel,e=>e.attributes.get('aria-label')==='Rotate Bracer preview');
  const geometry=()=>descendants(stage()).filter(e=>e.tag==='polygon').map(e=>e.getAttribute('points')).join('|');
  const facing=()=>descendants(stage()).filter(e=>e.tag==='button'&&/^FrameWork button/.test(e.attributes.get('aria-label')||''))
    .map(e=>e.dataset.fwFacing).join();
  assert.equal(facing(),'true');
  for(const wrist of [refit,{...refit,hand:'right'}]){
    state.panel_state.wrist=wrist;window.FrameWorkUI.receiveState({...state,pushed:1});await flush();await flush();
    assert.equal(facing(),'true','the FrameWork button still faces the camera');
    const updated=geometry();
    // The same as a fresh look at this Bracer (Reset View aims the camera anew).
    find(panel,e=>e.tag==='button'&&e.textContent==='Reset View').fire('click');
    assert.equal(geometry(),updated);
  }
  window.FrameWorkUI.dispose();
});

test('Bracer layout: icons point as they do on each arm, whatever rotation that arm needs', async () => {
  // A left and a right Bracer as fitted on a Frame (2026-11-20): the left needs All Button Rotation
  // -180° for its icons to stand upright on the arm, the right none. Both read upright in the layout.
  const fit={bracerRadius:.07,bracerLength:.3,bracerScale:.75,bracerFlare:.04,size:.045,railSize:.045,on:true,locked:false,frameworkButton:true};
  const primary={...fit,hand:'left',roll:116.6159,tilt:-21.8706,railTurn:29.1947,along:.1583,lift:.0461,side:.0441,spin:9.5216,railStep:.035,
    buttonRotation:-180,buttonRotations:{},rail:['home','cooling','manage'],
    placements:{framework:{face:5,along:.025,across:0},home:{face:5,along:.075,across:0},cooling:{face:5,along:.175,across:0},manage:{face:4,along:.275,across:0}}};
  const secondary={...fit,hand:'right',roll:62.9937,tilt:-80.9519,railTurn:0,along:.1387,lift:.0738,side:.0313,spin:78.2163,railStep:.04,
    buttonRotation:0,buttonRotations:{},rail:['manage','bracer_lock'],
    placements:{framework:{face:1,along:.025,across:0},manage:{face:2,along:.075,across:0},bracer_lock:{face:2,along:.275,across:0}}};
  const head=new Element('head'),body=new Element('body');
  const document={head,body,documentElement:new Element('html'),createElement:tag=>{const e=new Element(tag);e.clientWidth=600;return e;},
    createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]},control_strip:{enabled:false}}},themes:[],candidates:[],
    panel_state:{available:true,wrist:primary,wristSecondary:secondary,
      bracer:{on:true,tracked:true,open:true,module:''},bracerSecondary:{on:true,tracked:true,open:true,module:''}}};
  const window={FrameWorkDesktop:true,FrameWorkDesktopRole:'controls',frameworkCall(raw){
    const r=JSON.parse(raw);
    if(r.action==='panel_action'&&r.arg.action==='wrist'){
      const {action,bracer,...change}=r.arg,key=bracer==='secondary'?'wristSecondary':'wrist';state.panel_state[key]={...state.panel_state[key],...change};
    }
    queueMicrotask(()=>window.FrameWorkUI.receive(r.id,{ok:true,value:state}));
  }};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();window.FrameWorkUI.toggleMenu();window.FrameWorkUI.setView('bracer');await flush();await flush();
  const panel=body.children.find(e=>e.id==='framework-main');
  const turns=()=>descendants(find(panel,e=>e.attributes.get('aria-label')==='Bracer layout'))
    .filter(e=>e.className.split(' ').includes('fw-filled')).map(cell=>cell.children[0].style.transform||'');
  assert.equal(JSON.stringify([...new Set(turns())]),'[""]');
  assert.equal(turns().length,4);
  // Turning every button a quarter turn turns the layout's icons with them.
  state.panel_state.wrist={...primary,buttonRotation:-90};window.FrameWorkUI.receiveState({...state,pushed:1});await flush();await flush();
  assert.equal(JSON.stringify([...new Set(turns())]),'["rotate(-90deg)"]');
  // The second Bracer: upright with no rotation at all.
  window.FrameWorkUI.selectBracer('secondary');await flush();await flush();
  assert.equal(turns().length,3);
  assert.equal(JSON.stringify([...new Set(turns())]),'[""]');
});

test('Settings uses four tabs, Controls has motion-friendly brightness, and integrations live in Tweaks',async()=>{
  const head=new Element('head'),body=new Element('body');
  const document={head,body,documentElement:new Element('html'),createElement:tag=>new Element(tag),createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  const conf={aux:{enabled:false},knocks:{enabled:false},taps:{enabled:false},feedback:{haptics:true,sounds:true},
    brightness_levels:[100,60,40],screenshots:{folder:'~/Pictures/FrameWork',to_steam:true},osc:{host:'auto',port:9000},commands:[]};
  const control={settings:conf,status:{available:true,running:true,aux:{},events:[]},replaced:{}};
  const vr={paired:true,streaming:{active:true},status:{steam:{running:true},capture:{state:'idle'},vr:{values:{multilink:true,osc:true,osc_face:true,share_eye_tracking:true,floor_reflections:false}}},frame_vr:{values:{eye_tracking:true,dominant_eye:1,dominant_eye_only:false}}};
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]},control_strip:{enabled:false},controls:{enabled:true},tweaks:{enabled:true}}},themes:[],candidates:[]};
  const calls=[],window={frameworkCall(raw){
    const req=JSON.parse(raw);calls.push(req);
    if(req.action==='set_controls')for(const [path,value]of req.arg.changes){let dest=conf;for(const key of path.slice(0,-1))dest=dest[key];dest[path.at(-1)]=value;}
    const value=['controls_status','set_controls'].includes(req.action)?control:['tweaks_status','settings_status','set_vr_setting'].includes(req.action)?vr:state;
    queueMicrotask(()=>window.FrameWorkUI.receive(req.id,{ok:true,value}));
  }};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();window.FrameWorkUI.toggleMenu();window.FrameWorkUI.openPage('manage');await flush();await flush();
  const panel=body.children.find(e=>e.id==='framework-main'),byLabel=label=>find(panel,e=>e.getAttribute('aria-label')===label);
  assert.deepEqual(descendants(panel).filter(e=>e.dataset.fwTab?.startsWith('manage:')).map(e=>e.textContent),['General','Panel','Command Bar','Bracers','System']);
  openTab(panel,'manage-general:streaming');await flush();await flush();assert.ok(byLabel('Multi-Link streaming'));assert.ok(calls.some(c=>c.action==='settings_status'));
  openTab(panel,'manage-general:eyes');assert.ok(byLabel('Eye tracking'));assert.ok(!byLabel('Send tracking over OSC'));
  window.FrameWorkUI.openPage('controls');await flush();await flush();openTab(panel,'controls:more');
  assert.ok(!byLabel('Brightness steps in percent'),'no comma-separated text input');
  assert.ok(!byLabel('Screenshot folder')&&!byLabel('VRChat PC address'));
  byLabel('Brightness step 2: more').fire('click');await flush();await flush();
  assert.deepEqual(conf.brightness_levels,[100,65,40]);
  find(byLabel('Number of brightness steps'),e=>e.tag==='button'&&e.textContent==='4').fire('click');await flush();await flush();
  assert.deepEqual(conf.brightness_levels,[100,65,40,40]);assert.ok(byLabel('Brightness step 4: more'));
  window.FrameWorkUI.openPage('tweaks');await flush();await flush();
  assert.ok(!find(panel,e=>e.dataset.fwTab==='tweaks:streaming')&&!find(panel,e=>e.dataset.fwTab==='tweaks:eyes'));
  openTab(panel,'tweaks:screenshots');await flush();await flush();
  assert.equal(byLabel('Screenshot folder').value,'~/Pictures/FrameWork');
  byLabel('Screenshot folder').value='~/Pictures/VR';byLabel('Save screenshot folder').fire('click');await flush();await flush();
  assert.equal(conf.screenshots.folder,'~/Pictures/VR');
  openTab(panel,'tweaks:integrations');await flush();await flush();
  assert.ok(byLabel('VRChat PC address'));assert.ok(byLabel('Send tracking over OSC'));assert.ok(byLabel('Include face tracking over OSC'));
  byLabel('VRChat OSC port').value='9001';byLabel('Save VRChat address').fire('click');await flush();await flush();
  assert.equal(conf.osc.port,9001);assert.equal(conf.screenshots.folder,'~/Pictures/VR');
  window.FrameWorkUI.dispose();
});

test('current Steam audio presents independent headset, mirror and microphone controls',async()=>{
  const head=new Element('head'),body=new Element('body');
  const document={head,body,createElement:tag=>new Element(tag),createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]},control_strip:{enabled:true}}},themes:[],candidates:[]};
  const strip={audio:{available:true,backend:'steam_vr',volume:71,muted:false},audio_mirror:{available:true,volume:45,muted:false},microphone:{available:true,volume:100,muted:true}};
  const calls=[],window={frameworkCall(raw){const req=JSON.parse(raw);calls.push(req);queueMicrotask(()=>window.FrameWorkUI.receive(req.id,{ok:true,value:['strip_status','strip_action'].includes(req.action)?strip:state}));}};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();window.FrameWorkUI.toggleMenu();await flush();await flush();
  const panel=body.children.find(e=>e.id==='framework-main'),byLabel=label=>find(panel,e=>e.getAttribute('aria-label')===label);
  byLabel('Volume 71%').fire('click');
  for(const label of ['Headset Volume','Audio Mirror','Microphone'])assert.ok(find(panel,e=>e.tag==='input'&&e.getAttribute('aria-label')===label));
  const mirror=find(panel,e=>e.tag==='input'&&e.getAttribute('aria-label')==='Audio Mirror');mirror.value='55';mirror.fire('change');await flush();await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='strip_action').arg,{name:'mirror_volume',value:55});
  byLabel('Mute audio mirror').fire('click');await flush();await flush();assert.deepEqual(calls.findLast(c=>c.action==='strip_action').arg,{name:'mirror_mute',enabled:true});
  window.FrameWorkUI.dispose();
});

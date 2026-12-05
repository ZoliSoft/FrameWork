// Modules: Controls, Monitors, Settings tabs and Steam audio. Split from test_main_ui.mjs (roadmap I-4).
import assert from 'node:assert/strict';
import { test } from 'node:test';
import vm from 'node:vm';
import { Element, descendants, find, flush, openTab, source } from './helpers/main_ui_dom.mjs';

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
  byLabel('Controls').fire('click'); await flush(); await flush();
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
  assert.equal(find(panel, el => el.dataset.fwTab === 'controls:knocks').textContent, 'Knocks');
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
  window.FrameWorkUI.toggleMenu(); window.FrameWorkUI.toggleMenu(); byLabel('Controls').fire('click'); await flush(); await flush(); await flush();
  assert.match(panel.textContent, /Heard 3 knocks: knock exactly twice/);
  live.calibration = {...live.calibration, state:'saved', check:{state:'passed', heard_count:2, heard_kind:'together'}};
  window.FrameWorkUI.toggleMenu(); window.FrameWorkUI.toggleMenu(); byLabel('Controls').fire('click'); await flush(); await flush(); await flush();
  assert.match(panel.textContent, /Saved\. Knocks controllers together now use your calibration/);
  button('Undo').fire('click'); await flush(); await flush();
  assert.deepEqual(calls.findLast(call => call[0] === 'controls_calibration_undo'), ['controls_calibration_undo', {}]);
  // Nothing on More brings the replaced apps back.
  openTab(panel, 'controls:more');
  assert.ok(!button('Bring back'));
  // The module switch in Settings → Panel.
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
      status:{connected:true,streaming:true,input:{desktop_control:true},features:{center_view:true,curvature:true,multiple_virtual:true,orientation:true,stream_pause:true,monitor_remove:true,monitor_linking:true,resolution:true,vertical_linking:true,workspace_visibility:true,per_monitor_fps:true},screens:[{id:'monitor-0',kind:'physical',visible:true,locked:false,phase:'capturing',fps_cap:60,source_fps:60,observed_upload_fps:59.6,link_candidate:'monitor-1',vertical_linked:true,vertical_bend:15,resolution_current:'1080',resolution_modes:[{id:'1080',label:'1920 × 1080'},{id:'1440',label:'2560 × 1440'}]}]}};
    const calls=[];
    // SteamVR's passthrough settings as the service reads them.
    const room={passthrough_style:2,passthrough_room_edge:true};
    const window={frameworkPanel:wristView?{wristView:true}:undefined,frameworkCall(payload){
      const req=JSON.parse(payload);calls.push([req.action,req.arg]);
      if(['appearance_status','set_appearance'].includes(req.action)){
        if(req.action==='set_appearance')Object.assign(room,req.arg.changes);
        queueMicrotask(()=>window.FrameWorkUI?.receive(req.id,{ok:true,value:{values:{...room}}}));return;
      }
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
    button('Bring In Front of Me').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'center_view'}]);
    button('Lock All').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'lock',value:true}]);
    const control=label=>find(panel,el=>el.attributes.get('aria-label')===label);
    assert.equal(control('Lock placement').checked,true,'saved lock wins over the older live status sample');
    control('Lock placement').checked=false;control('Lock placement').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'lock',screen:'monitor-0',value:false}]);
    control('Keep Visible in Games').checked=false;control('Keep Visible in Games').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'set',screen:'monitor-0',settings:{pinned:false}}]);
    // Frame Rate stacks: its nine choices across the card, the live rates in one line.
    const rate=control('Monitor frame rate');
    assert.ok(rate.className.includes('fw-seg-full'));
    assert.equal(rate.children[0].textContent,'Auto');
    let row=rate;while(row && !String(row.className).split(' ').includes('fw-set'))row=row.parentNode;
    assert.ok(row.className.includes('fw-stack'),'stacked');
    assert.ok(find(row,el=>el.className==='fw-set-hint').textContent.startsWith('Cap 60 FPS · source 60 · sending 59.6.'));
    // A switch showing SteamVR's settings: off until passthrough is opaque and the room's edge
    // shows no camera (it hid monitors placed past the play area's edge).
    assert.equal(control('Monitors in Passthrough').checked,false);
    control('Monitors in Passthrough').checked=true;control('Monitors in Passthrough').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='set_appearance'),['set_appearance',{changes:{passthrough_style:4,passthrough_room_edge:false}}]);
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'set',screen:'monitor-0',settings:{pinned:true}}]);
    await flush();await flush();
    assert.equal(control('Monitors in Passthrough').checked,true,'the switch shows what SteamVR now has');
    control('Monitors in Passthrough').checked=false;control('Monitors in Passthrough').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='set_appearance'),['set_appearance',{changes:{passthrough_room_edge:true}}]);
    await flush();
    assert.equal(control('Monitors in Passthrough').checked,false);
    control('Screen resolution').fire('click');await flush();
    button('2560 × 1440').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'resolution',screen:'monitor-0',value:'1440'}]);
    control('Linked row inward bend').value=30;control('Linked row inward bend').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'vertical_curve',screen:'monitor-0',value:30}]);
    assert.equal(find(panel,el=>el.tag==='button'&&el.textContent==='Fine Adjustments'),undefined,'size and shape show with the rest');
    control('Monitor width').value=1.6;control('Monitor width').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'set',screen:'monitor-0',settings:{width:1.6}}]);
    control('Monitor curvature').value=5;control('Monitor curvature').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'set',screen:'monitor-0',settings:{curvature:0.05}}]);
    control('Monitor tilt').value=80;control('Monitor tilt').fire('change');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'set',screen:'monitor-0',settings:{pitch:80}}]);
    control('Add Virtual Monitor').fire('click');await flush();await flush();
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
    // Docking to a monitor is done in the headset, by dragging the Panel or Bar onto it: no Docking group here.
    assert.ok(!find(panel,el=>el.dataset?.fwGroup==='Docking'));
    const removedBefore=calls.filter(c=>c[0]==='screens_action' && c[1].action==='remove').length;
    // The list's trash can, with a second tap to confirm.
    assert.match(find(panel,el=>String(el.className).includes('fw-monitor-row')).textContent,/^Monitor 11920 × 1080 · Auto, 30 FPS in VR/);
    control('Remove Monitor 1').fire('click');await flush();
    assert.ok(control('Tap again to confirm: Remove Monitor 1').className.includes('fw-armed'));
    assert.equal(calls.filter(c=>c[0]==='screens_action' && c[1].action==='remove').length,removedBefore);
    control('Tap again to confirm: Remove Monitor 1').fire('click');await flush();await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='screens_action'),['screens_action',{action:'remove',screen:'monitor-0',value:true}]);
    assert.equal(control('Remove Monitor 1'),undefined);
    window.FrameWorkUI.wristShow('accessibility');await flush();
    assert.equal(find(panel,el=>el.className==='fw-head-title')?.textContent,'Accessibility');
    button('Show Desktop Keyboard').fire('click');await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='desktop_keyboard'),['desktop_keyboard',{on:true}]);
    button('Enter').fire('click');await flush();
    assert.deepEqual(calls.findLast(c=>c[0]==='desktop_key'),['desktop_key',{key:'Enter'}]);
    window.FrameWorkUI.dispose();
  }
});

test('Monitors with SteamVR closed: every saved monitor, changed for its next start', async () => {
  const head=new Element('head'),body=new Element('body');
  const document={head,body,documentElement:new Element('html'),createElement:t=>new Element(t),createElementNS:(_,t)=>new Element(t),
    addEventListener(){},removeEventListener(){}};
  const state={config:{modules:{screens:{enabled:true},control_strip:{enabled:false},dock_folders:{enabled:true,root_members:[],folders:[]}}},themes:[],candidates:[]};
  // What the PC's service reports with the helper not running: the saved monitors and their links
  // (one of the PC's displays and a virtual one, with one more virtual monitor still to be made),
  // and from screensctl.closed_workspace the PC's displays: DP-1 (saved) and HDMI-A-1 (removed).
  const mode=(id,label,w,h)=>({id,label,size:[w,h]});
  const receipt={settings:{enabled:true,visible:true,fps:30,virtual_count:2,secondary_fps:30,screens:[
      {id:'monitor-0',source_id:'DP-1',visible:true,locked:true,width:2,curvature:0,pitch:0,fps:120},
      {id:'monitor-1',source_id:'managed-virtual:1',visible:false,locked:true,width:1.5,curvature:0,pitch:0}]},
    status:{connected:false},links:[['monitor-0','monitor-1']],
    closed:{displays:[
        {name:'DP-1',source:'DP-1',pixels:[3440,1440],position:[0,0],primary:true,mode:'2',modes:[mode('1','3440x1440@60',3440,1440),mode('2','3440x1440@144',3440,1440)]},
        {name:'HDMI-A-1',source:'HDMI-A-1',pixels:[1920,1080],position:[3440,0],primary:false,mode:'5',modes:[mode('5','1920x1080@60',1920,1080)]},
        {name:'DP-2',source:'DP-2',pixels:[2560,1440],position:[-2560,0],primary:false,mode:'7',modes:[mode('7','2560x1440@165',2560,1440)]}],
      removed:['HDMI-A-1'],selection_pending:false,virtual_waiting:1,virtual_sizes:{'monitor-1':[2560,1440]},
      virtual_modes:[mode('1920x1080','1920 × 1080',1920,1080),mode('2560x1440','2560 × 1440',2560,1440)]}};
  const calls=[];
  const window={frameworkCall(payload){
    const req=JSON.parse(payload);calls.push([req.action,req.arg]);
    queueMicrotask(()=>window.FrameWorkUI?.receive(req.id,{ok:true,value:req.action==='get_state'?state:receipt}));
  }};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise});
  await flush();window.FrameWorkUI.toggleMenu();window.FrameWorkUI.openPage('screens');await flush();await flush();
  const panel=body.children.find(el=>el.id==='framework-main');
  const button=label=>find(panel,el=>el.tag==='button' && el.textContent===label);
  const control=label=>find(panel,el=>el.attributes.get('aria-label')===label);
  const last=()=>calls.findLast(c=>c[0]==='screens_action');
  assert.match(panel.textContent,/SteamVR is closed/);
  assert.match(panel.textContent,/Changes here apply when SteamVR next starts/);
  receipt.status={connected:false,steamvr_running:true,platform:'windows'};
  window.FrameWorkUI.openPage('screens');await flush();await flush();
  assert.match(panel.textContent,/SteamVR is running on the PC · waiting for Monitors/);
  assert.doesNotMatch(panel.textContent,/SteamVR is closed/);
  receipt.status={connected:false,steamvr_running:false};
  window.FrameWorkUI.openPage('screens');await flush();await flush();
  // One list: each monitor with its size, refresh and frame rate, a star and a trash can; the
  // first chosen, its settings under the list.
  const rows=()=>descendants(panel).filter(el=>String(el.className).split(' ').includes('fw-monitor-row'));
  const text=row=>rows().find(el=>el.textContent.startsWith(row))?.textContent;
  assert.equal(control('Choose a monitor'),undefined,'the list replaces the monitor dropdown');
  assert.equal(text('Monitor 1'),'Monitor 13440 × 1440 · 144 Hz · 120 FPS in VR · DP-1');
  assert.equal(text('Virtual Monitor 1'),'Virtual Monitor 12560 × 1440 · Auto, 30 FPS in VR · hidden');
  assert.match(text('Virtual Monitor 2'),/made when SteamVR starts/,'a virtual monitor still to be made is listed');
  assert.match(text('HDMI-A-1'),/1920 × 1080 · 60 Hz · Removed/);
  assert.match(text('DP-2'),/Not shown in VR/);
  assert.ok(find(panel,el=>el.dataset?.fwGroup==='Monitor 1'));
  assert.equal(control('Monitor 1 is the primary monitor').attributes.get('aria-pressed'),'true','the first is primary until another is chosen');
  // Its frame rate, visibility, size, shape and resolution: saved for the next session.
  control('Monitor frame rate').children.find(el=>el.textContent==='45').fire('click');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'set',screen:'monitor-0',settings:{fps:45}}]);
  control('Monitor width').value=2.5;control('Monitor width').fire('change');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'set',screen:'monitor-0',settings:{width:2.5}}]);
  control('Monitor curvature').value=10;control('Monitor curvature').fire('change');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'set',screen:'monitor-0',settings:{curvature:0.1}}]);
  const visible=find(panel,el=>el.tag==='input'&&el.attributes.get('aria-label')==='Visible');
  visible.checked=false;visible.fire('change');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'hide',screen:'monitor-0'}]);
  control('Screen resolution').fire('click');await flush();
  button('3440 × 1440 · 60 Hz').fire('click');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'resolution',screen:'monitor-0',value:'1'}],'the PC display’s own modes');
  // Unlinking forgets the saved link; linking waits for SteamVR, as does moving in VR.
  button('Unlink Monitor').fire('click');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'unlink',screen:'monitor-0'}]);
  assert.equal(control('Lock placement'),undefined);
  assert.equal(button('Lock All'),undefined,'placement locks are for VR');
  assert.ok(!find(panel,el=>el.dataset?.fwGroup==='Docking'),'docking is done in the headset');
  // Choosing another line opens its settings: a virtual monitor's sizes are FrameWork's.
  control('Virtual Monitor 1, 2560 × 1440 · Auto, 30 FPS in VR · hidden').fire('click');await flush();
  assert.ok(find(panel,el=>el.dataset?.fwGroup==='Virtual Monitor 1'));
  control('Screen resolution').fire('click');await flush();
  button('1920 × 1080').fire('click');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'resolution',screen:'monitor-1',value:'1920x1080'}]);
  // The star makes a monitor primary, or one of the PC's displays not shown yet (saved for it).
  control('Make Virtual Monitor 1 the primary monitor').fire('click');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'primary',screen:'monitor-1'}]);
  control('Make DP-2 the primary monitor').fire('click');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'primary',value:'DP-2'}]);
  button('Restore').fire('click');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'restore',value:'HDMI-A-1'}]);
  // Adding a virtual monitor, and removing one (made or still to be made): saved for the next session.
  control('Add Virtual Monitor').fire('click');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'virtual_add'}]);
  const before=calls.length;
  control('Remove the new virtual monitor').fire('click');await flush();
  assert.equal(calls.length,before,'a trash can asks for a second tap');
  control('Tap again to confirm: Remove the new virtual monitor').fire('click');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'virtual_cancel'}]);
  control('Remove Monitor 1').fire('click');await flush();
  control('Tap again to confirm: Remove Monitor 1').fire('click');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'remove',screen:'monitor-0',value:true}]);
  // With nothing saved, Choose Monitors still works, and says when the choice comes.
  receipt.settings.screens=[];receipt.settings.virtual_count=0;
  Object.assign(receipt.closed,{virtual_waiting:0,virtual_sizes:{},selection_pending:true,removed:[]});
  button('Choose Monitors…').fire('click');await flush();await flush();
  assert.deepEqual(last(),['screens_action',{action:'select'}]);
  assert.doesNotMatch(panel.textContent,/choose which displays to show in the PC’s sharing dialog when SteamVR next starts/);
  assert.match(text('DP-1'),/Choose it in the sharing dialog when SteamVR starts/);
  receipt.closed.displays=[];
  button('Choose Monitors…').fire('click');await flush();await flush();
  const empty=find(panel,el=>el.className==='fw-set'&&el.textContent.startsWith('No Monitors Yet.'));
  assert.ok(empty);
  assert.equal(find(empty,el=>el.attributes.get('aria-label')==='Add Virtual Monitor'),control('Add Virtual Monitor'));
  assert.equal(find(empty,el=>el===button('Choose Monitors…')),button('Choose Monitors…'));
  assert.equal(find(panel,el=>/new virtual monitor/.test(el.textContent||'')&&el.tag==='p'),undefined);
  window.FrameWorkUI.dispose();
});

test('Settings uses four tabs, Controls has motion-friendly brightness, and Tweaks\' settings live in Settings and Controls',async()=>{
  const head=new Element('head'),body=new Element('body');
  const document={head,body,documentElement:new Element('html'),createElement:tag=>new Element(tag),createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  const conf={aux:{enabled:false},knocks:{enabled:false},taps:{enabled:false},feedback:{haptics:true,sounds:true},
    brightness_levels:[100,60,40],screenshots:{folder:'',to_steam:true,to_pc:true},osc:{host:'auto',port:9000},commands:[]};
  const control={settings:conf,status:{available:true,running:true,aux:{},events:[]},replaced:{}};
  const vr={paired:true,streaming:{active:true},status:{steam:{running:true},capture:{state:'idle'},vr:{values:{multilink:true,osc:true,osc_face:true,share_eye_tracking:true,floor_reflections:false}}},frame_vr:{values:{eye_tracking:true,dominant_eye:1,dominant_eye_only:false}}};
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]},control_strip:{enabled:false},controls:{enabled:true},tweaks:{enabled:true}}},themes:[],candidates:[]};
  const calls=[],window={frameworkCall(raw){
    const req=JSON.parse(raw);calls.push(req);
    if(req.action==='set_controls')for(const [path,value]of req.arg.changes){let dest=conf;for(const key of path.slice(0,-1))dest=dest[key];dest[path.at(-1)]=value;}
    const value=req.action==='visor_bind_chord'?['left.trigger','right.a']:['controls_status','set_controls'].includes(req.action)?control:['tweaks_status','settings_status','set_vr_setting'].includes(req.action)?vr:state;
    queueMicrotask(()=>window.FrameWorkUI.receive(req.id,{ok:true,value}));
  }};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();window.FrameWorkUI.toggleMenu();window.FrameWorkUI.openPage('manage');await flush();await flush();
  const panel=body.children.find(e=>e.id==='framework-main'),byLabel=label=>find(panel,e=>e.getAttribute('aria-label')===label);
  assert.deepEqual(descendants(panel).filter(e=>e.dataset.fwTab?.startsWith('manage:')).map(e=>e.textContent),['General','Systems','Updates','About']);
  openTab(panel,'manage-general:streaming');await flush();await flush();assert.ok(byLabel('Multi-Link streaming'));assert.ok(calls.some(c=>c.action==='settings_status'));
  openTab(panel,'manage-general:eyes');assert.ok(byLabel('Eye tracking'));
  // Once Tweaks: OSC tracking, SteamVR compatibility and Desktop Capture are in General.
  assert.ok(byLabel('Send tracking over OSC'));assert.ok(byLabel('Disable floor reflections'));
  window.FrameWorkUI.openPage('controls');await flush();await flush();openTab(panel,'controls:more');
  assert.ok(!byLabel('Brightness steps in percent'),'no comma-separated text input');
  assert.ok(!byLabel('Screenshot folder'));assert.ok(byLabel('VRChat PC address'),'VRChat\'s address is with its mute action, in Controls');
  byLabel('Brightness step 2: more').fire('click');await flush();await flush();
  assert.deepEqual(conf.brightness_levels,[100,65,40]);
  find(byLabel('Number of brightness steps'),e=>e.tag==='button'&&e.textContent==='4').fire('click');await flush();await flush();
  assert.deepEqual(conf.brightness_levels,[100,65,40,40]);assert.ok(byLabel('Brightness step 4: more'));
  const restore = find(panel, el => el.tag === 'button' && el.textContent === 'Restore Defaults');
  assert.equal(restore.parent.children[0].className, 'fw-spacer');
  restore.fire('click'); await flush();
  assert.deepEqual(conf.brightness_levels,[100,60,40]);
  // An old Tweaks link (a Bracer button) opens Settings.
  window.FrameWorkUI.openPage('tweaks');await flush();await flush();
  assert.ok(find(panel,e=>e.dataset.fwTab==='manage:general'));
  window.FrameWorkUI.openPage('capture');await flush();await flush();
  // Capture has a tab for each of its parts, Recording first.
  assert.deepEqual(descendants(panel).filter(e=>e.dataset.fwTab?.startsWith('capture:')).map(e=>e.textContent),['Recording','Screenshots']);
  assert.ok(byLabel('Block Passthrough while Recording')?.checked,'the room stays out of recordings by default');
  // Hide while Recording is gone: FrameWork stays usable while recording.
  assert.ok(!find(panel,e=>e.dataset?.fwGroup==='Hide while Recording'));
  for(const name of ['Panel & Command Bar','Bracers','Visor'])assert.ok(!byLabel(name),name+' has no hide switch');
  assert.ok(byLabel('Recording folder'));assert.ok(!byLabel('Screenshot folder'));
  openTab(panel,'capture:screenshots');await flush();await flush();
  // Screenshots go to Screenshots in the root folder unless one is chosen.
  assert.equal(byLabel('Screenshot folder').value,'');
  assert.equal(byLabel('Screenshot folder').placeholder,'~/Documents/FrameWork/Screenshots');
  byLabel('Copy to PC').checked=false;byLabel('Copy to PC').fire('change');await flush();await flush();
  assert.equal(conf.screenshots.to_pc,false);
  byLabel('Screenshot folder').value='~/Pictures/VR';byLabel('Save screenshot folder').fire('click');await flush();await flush();
  assert.equal(conf.screenshots.folder,'~/Pictures/VR');
  // Desktop Capture (Steam's capture of the PC Desktop) is in Settings → General: one group, Capture Protection first.
  window.FrameWorkUI.openPage('manage');await flush();await flush();
  const capture=find(panel,e=>e.dataset?.fwGroup==='Desktop Capture');
  const protection=capture&&find(capture,e=>e.attributes?.get?.('aria-label')==='Keep SteamVR Status from taking focus');
  assert.ok(protection,'Capture Protection is in Desktop Capture');
  const rows=capture.children.flatMap(function walk(e){return [e,...(e.children||[]).flatMap(walk)];}).filter(e=>e.className?.split?.(' ').includes('fw-set'));
  assert.ok(find(rows[0],e=>e===protection),'and first in it');
  assert.ok(find(rows[1],e=>e.className==='fw-pill fw-good'&&e.textContent==='Ready'));
  assert.match(source, /\.fw-pill\.fw-good::before\{background:var\(--fw-accent\)\}/);
  assert.ok(byLabel('Send tracking over OSC'));assert.ok(byLabel('Include face tracking over OSC'));
  // Where VRChat's mute action sends: with the action, in Controls → Preferences.
  window.FrameWorkUI.openPage('controls');await flush();await flush();openTab(panel,'controls:more');
  const osc=find(panel,e=>e.dataset?.fwGroup==='VRChat OSC');
  assert.ok(osc&&find(osc,e=>e.attributes?.get?.('aria-label')==='VRChat PC address'));
  byLabel('VRChat OSC port').value='9001';byLabel('Save VRChat address').fire('click');await flush();await flush();
  assert.equal(conf.osc.port,9001);assert.equal(conf.screenshots.folder,'~/Pictures/VR');
  // Settings → Visor: the button chord (both grips and L3 + R3 by default, up to four buttons), its
  // hold time (Instant at 0), each module's place in view, the edges and showing on a look.
  state.visor={enabled:true,distance:1,idle_seconds:20,armed:false,gaze:'off',
    edges:{side:30,top:20,bottom:20},look:{dwell_ms:300,linger_ms:1500},
    items:{bar:{on:true,place:'top',show:'always',opacity:100},panel:{on:true,place:'right',show:'always',opacity:100},clock:{on:true,place:'top-right',show:'always',opacity:90},
      battery:{on:true,place:'top-right',show:'always',opacity:90}},
    chord:{buttons:['left.grip','right.grip','left.thumbstick','right.thumbstick'],hold_ms:2000},
    buttons:{left:['grip','trigger','thumbstick'],right:['grip','trigger','thumbstick','a']}};
  window.FrameWorkUI.receiveState(state);window.FrameWorkUI.openPage('manage');await flush();await flush();
  openTab(panel,'manage:visor');await flush();await flush();
  // Modules, Fit and Behavior, as the Bracers' tabs are: the chord is under Behavior.
  openTab(panel,'visor:behavior');await flush();
  assert.ok(!byLabel('Left L3'), 'physical binding replaces the button list');
  assert.equal(byLabel('Chord hold time').value,2);
  find(panel,e=>e.tag==='button' && e.textContent==='Bind').fire('click');await flush();await flush();
  assert.ok(calls.some(c=>c.action==='visor_bind_chord'));
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{chord:{buttons:['left.trigger','right.a']}}});
  const hold=byLabel('Chord hold time');hold.value='0';hold.fire('input');
  assert.ok(find(hold.parentElement||panel,e=>e.textContent==='Instant'),'no hold time');
  hold.fire('change');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{chord:{hold_ms:0}}});
  // Modules start folded, one row each (its summary first); the chevron left of its name opens
  // its options, and folds them away again.
  openTab(panel,'visor:modules');await flush();
  assert.ok(find(panel,e=>e.textContent==='Top right · Always · 90%'),'the clock row says where it is');
  assert.equal(byLabel('Clock options').getAttribute('aria-expanded'),'false');
  assert.ok(!byLabel('Visor place for clock'),'folded: one row');
  const clockRow=find(panel,e=>e.dataset?.fwVisorModule==='clock');
  assert.equal(clockRow.children[0],byLabel('Clock options'),'the chevron is left of the name');
  assert.ok(find(byLabel('Clock options'),e=>e.classList?.contains('fw-chevron')));
  byLabel('Clock options').fire('click');await flush();
  assert.equal(byLabel('Clock options').getAttribute('aria-expanded'),'true');
  assert.ok(byLabel('Visor place for clock'),'open: its options');
  byLabel('Clock options').fire('click');await flush();
  assert.ok(!byLabel('Visor place for clock'),'folded again');
  for(const name of ['Clock','Command Bar','Panel'])byLabel(name+' options').fire('click');await flush();
  assert.equal(byLabel('Clock options').getAttribute('aria-expanded'),'true');
  find(byLabel('Visor place for clock'),e=>e.getAttribute('aria-label')==='Bottom left').fire('click');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{items:{clock:{place:'bottom-left'}}}});
  byLabel('Command Bar at the bottom of the view').fire('click');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{items:{bar:{place:'bottom'}}}});
  assert.equal(byLabel('Panel at the right of the view').getAttribute('aria-pressed'),'true');
  byLabel('Panel at the left of the view').fire('click');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{items:{panel:{place:'left'}}}});
  assert.ok(!byLabel('Visor place for panel')&&!byLabel('Visor place for bar'),'slots, not the place grid');
  assert.ok(!byLabel('Visor follow'),'always fixed in view');
  assert.doesNotMatch(panel.textContent,/controllers are with the game|side places sit/);
  // The edges, in degrees, out to where the wearer sees (under Fit).
  openTab(panel,'visor:fit');await flush();
  assert.equal(byLabel('Visor side edges').value,30);
  const side=byLabel('Visor side edges');side.value='48';side.fire('input');
  assert.ok(find(side.parentElement||panel,e=>e.textContent==='48°'));
  side.fire('change');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{edges:{side:48}}});
  const bottom=byLabel('Visor bottom edge');bottom.value='35';bottom.fire('change');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{edges:{bottom:35}}});
  // Visible on a look (eye tracking), and the look's timing and state.
  openTab(panel,'visor:behavior');await flush();
  assert.ok(find(panel,e=>e.textContent.startsWith('Set a module’s Visible to Look')),'no Look modules yet');
  openTab(panel,'visor:modules');await flush();
  find(byLabel('Clock visible'),e=>e.getAttribute('aria-label')==='Shown when you look toward it').fire('click');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{items:{clock:{show:'look'}}}});
  openTab(panel,'visor:behavior');await flush();
  const dwell=byLabel('Look time');dwell.value='0';dwell.fire('input');
  assert.ok(find(dwell.parentElement||panel,e=>e.textContent==='Instant'));
  dwell.fire('change');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{look:{dwell_ms:0}}});
  const linger=byLabel('Stay time after looking away');linger.value='2.5';linger.fire('change');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{look:{linger_ms:2500}}});
  // The gaze ring: its size (a point at 0) and when it shows.
  const ring=byLabel('Gaze ring size');assert.equal(Number(ring.value),3);
  ring.value='0';ring.fire('input');assert.ok(find(ring.parentElement||panel,e=>e.textContent==='Point'));
  ring.value='7';ring.fire('change');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{look:{ring:7}}});
  find(byLabel('Show the gaze ring'),e=>e.textContent==='Always').fire('click');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{look:{ring_show:'always'}}});
  // Which way the Visor's Panel opens from its button.
  openTab(panel,'visor:modules');await flush();
  find(byLabel('Panel opens up or down'),e=>e.textContent==='Up').fire('click');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{items:{panel:{expand:{y:'up'}}}}});
  find(byLabel('Panel opens across'),e=>e.textContent==='Right').fire('click');await flush();
  assert.deepEqual(calls.findLast(c=>c.action==='set_visor').arg,{changes:{items:{panel:{expand:{x:'right'}}}}});
  window.FrameWorkUI.receiveState({...state,visor:{...state.visor,items:{...state.visor.items,clock:{...state.visor.items.clock,show:'look'}},
    gaze:'tracking'}});await flush();await flush();
  openTab(panel,'visor:behavior');await flush();
  assert.ok(find(panel,e=>e.textContent==='Eye tracking is working.'));
  // Switched off, the Visor's page is its switch alone: no tabs, no settings.
  window.FrameWorkUI.receiveState({...state,visor:{...state.visor,enabled:false}});await flush();await flush();
  assert.ok(byLabel('Visor'),'its switch stays');
  assert.ok(!find(panel,e=>e.dataset?.fwTab?.startsWith('visor:')),'no Modules/Fit/Behavior tabs');
  assert.ok(!byLabel('Chord hold time')&&!byLabel('Clock options')&&!byLabel('Visor side edges'),'no settings');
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

test('the Visor\'s own Panel page opens to its rail, on the side of the Visor\'s button',async()=>{
  const head=new Element('head'),body=new Element('body');
  const document={head,body,createElement:tag=>new Element(tag),createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  // Settings put the dashboard panel's rail on the right; the Visor's Panel follows its button.
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[],nav_side:'right'},control_strip:{enabled:false}}},themes:[],candidates:[]};
  const layouts=[];
  const calls=[],window={frameworkPanel:{visorPanelView:true,dirty(){},layout(...args){layouts.push(args);}},
    frameworkCall(raw){const req=JSON.parse(raw);calls.push(req);queueMicrotask(()=>window.FrameWorkUI.receive(req.id,{ok:true,value:state}));}};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();
  const panel=body.children.find(e=>e.id==='framework-main');
  assert.notEqual(panel.style.display,'flex','closed until the Visor opens it');
  assert.equal(window.FrameWorkUI.visorPanel('left'),true);await flush();await flush();
  assert.equal(panel.style.display,'flex');
  assert.ok(panel.className.includes('fw-nav-left'),'its rail on the left, toward a button at the left');
  assert.ok(find(panel,e=>e.className==='fw-body fw-module-closed'),'rail first');
  window.FrameWorkUI.visorPanel('right');await flush();
  assert.ok(!panel.className.includes('fw-nav-left'));
  window.FrameWorkUI.visorPanel(null);await flush();
  assert.equal(panel.style.display,'none');
  assert.equal(window.FrameWorkUI.visorBar('top'),false,'not the bar\'s page');
  await flush();await flush();window.FrameWorkUI.dispose();
});

test('the Visor\'s Command Bar page shows the bar alone, its cards above it at the bottom slot',async()=>{
  const head=new Element('head'),body=new Element('body');
  const document={head,body,createElement:tag=>new Element(tag),createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]},control_strip:{enabled:true}}},themes:[],candidates:[]};
  const strip={battery:{percent:64,state:'Discharging',charging:false},audio:{available:true,backend:'steam_vr',volume:71,muted:false}};
  let dirty=0;
  const calls=[],window={frameworkPanel:{visorBarView:true,strip(){},dirty(){dirty++;}},
    frameworkCall(raw){const req=JSON.parse(raw);calls.push(req);queueMicrotask(()=>window.FrameWorkUI.receive(req.id,{ok:true,value:req.action==='strip_status'?strip:state}));}};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();
  assert.equal(window.FrameWorkUI.visorBar('bottom'),true);await flush();await flush();
  const panel=body.children.find(e=>e.id==='framework-main');
  assert.deepEqual(panel.children.map(e=>e.className.split(' ')[0]),['fw-strip'],'the bar alone, no rail or module');
  assert.ok(body.classList.contains('fw-visor-bottom'));
  assert.ok(find(panel,e=>e.getAttribute('aria-label')?.startsWith('Frame battery 64%')),'the bar carries the battery');
  assert.ok(!find(panel,e=>/(Detach|Return) the Command Bar/.test(e.getAttribute('aria-label')||'')),'no detach button');
  assert.ok(dirty>0,'the helper is told it changed (and so its height)');
  assert.ok(!calls.some(c=>c.action==='menu_state'),'the Panel\'s menu is its own business');
  window.FrameWorkUI.visorBar('top');assert.ok(!body.classList.contains('fw-visor-bottom'));
  await flush();await flush();window.FrameWorkUI.dispose();
});

test('a switch holds its new place until the page has the new setting: no on, off, on again',async()=>{
  const head=new Element('head'),body=new Element('body');
  const document={head,body,documentElement:new Element('html'),createElement:tag=>new Element(tag),createElementNS:(_,tag)=>new Element(tag),addEventListener(){},removeEventListener(){}};
  const state={config:{modules:{dock_folders:{enabled:true,root_members:[],folders:[]},capture:{enabled:true,record:true,screenshots:false}}},
    themes:[],candidates:[],capture:{recording:false}};
  let refuse=false;
  const window={frameworkCall(raw){
    const req=JSON.parse(raw);
    // As v1.1.3-beta.3 answered: the recording's status, without the settings.
    const reply=refuse&&req.action==='set_capture_parts'?{ok:false,error:'Refused'}:
      {ok:true,value:req.action==='set_capture_parts'?{recording:false}:state};
    queueMicrotask(()=>window.FrameWorkUI.receive(req.id,reply));
  }};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise,JSON});
  await flush();window.FrameWorkUI.toggleMenu();window.FrameWorkUI.openPage('capture');await flush();await flush();
  const panel=body.children.find(e=>e.id==='framework-main');
  const toggle=()=>find(panel,e=>e.getAttribute('aria-label')==='Enable Screenshot Capture');
  toggle().checked=true;toggle().fire('change');await flush();await flush();
  assert.equal(toggle().checked,true,'answered without the new setting: still on');
  // The new state arrives: the switch follows it (and lets go of its held place).
  window.FrameWorkUI.receiveState({...state,config:{modules:{...state.config.modules,capture:{enabled:true,record:true,screenshots:true}}}});
  await flush();
  assert.equal(toggle().checked,true);
  window.FrameWorkUI.receiveState(state);await flush();
  assert.equal(toggle().checked,false,'held only until the page had the setting');
  // Refused: the switch goes straight back.
  refuse=true;toggle().checked=true;toggle().fire('change');await flush();await flush();
  assert.equal(toggle().checked,false,'a refused change does not hold');
});

test('Monitors: opacity, and docking a monitor on the Visor or a Bracer placed by steps', async () => {
  const head=new Element('head'),body=new Element('body');
  const document={head,body,documentElement:new Element('html'),createElement:t=>new Element(t),createElementNS:(_,t)=>new Element(t),
    addEventListener(){},removeEventListener(){}};
  const state={config:{modules:{screens:{enabled:true},control_strip:{enabled:false},dock_folders:{enabled:true,root_members:[],folders:[]}}},themes:[],candidates:[]};
  const saved={id:'monitor-0',visible:true,locked:true,width:2,curvature:0,opacity:0.8};
  const receipt={settings:{enabled:true,arrange:true,visible:true,screens:[saved]},dock:{screen:null,side:'right',bar:'across'},dock_status:{ready:false,reason:''},
    status:{connected:true,streaming:true,input:{desktop_control:true},features:{orientation:true,curvature:true,mounting:true},
      screens:[{id:'monitor-0',kind:'physical',visible:true,locked:true,phase:'capturing'}]}};
  const calls=[];
  const window={frameworkCall(payload){
    const req=JSON.parse(payload);calls.push([req.action,req.arg]);
    if(req.action==='screens_action'&&req.arg.action==='set')Object.assign(saved,req.arg.settings);
    queueMicrotask(()=>window.FrameWorkUI?.receive(req.id,{ok:true,value:req.action==='get_state'?state:receipt}));
  }};
  vm.runInNewContext(source,{window,document,setInterval:()=>1,clearInterval(){},setTimeout:()=>1,clearTimeout(){},Date,Math,Promise});
  await flush();window.FrameWorkUI.toggleMenu();window.FrameWorkUI.openPage('screens');await flush();await flush();
  const panel=body.children.find(el=>el.id==='framework-main');
  const control=label=>find(panel,el=>el.attributes.get('aria-label')===label);
  const lastSet=()=>calls.findLast(c=>c[0]==='screens_action')[1];
  assert.equal(control('Monitor opacity').value,80);
  control('Monitor opacity').value='45';control('Monitor opacity').fire('change');await flush();await flush();
  assert.deepEqual(lastSet(),{action:'set',screen:'monitor-0',settings:{opacity:0.45}});
  // In the room: tilted by the room's slider; no carried place.
  assert.ok(control('Monitor tilt'));assert.equal(control('Distance: more'),undefined);
  const carry=control('Dock this monitor');
  assert.deepEqual(carry.children.map(b=>b.textContent),['None','Visor','Left Bracer','Right Bracer']);
  carry.children[1].fire('click');await flush();await flush();
  assert.deepEqual(lastSet(),{action:'set',screen:'monitor-0',settings:{mount:'visor'}});
  // Placed on the Visor (the helper saves where it first put it): stepped from there, the whole place sent.
  saved.mount_at={x:0,y:-0.05,z:-1,yaw:0,pitch:0,roll:0};
  window.FrameWorkUI.openPage('screens');await flush();await flush();
  assert.equal(control('Monitor tilt'),undefined,'a carried monitor is tilted on its carrier instead');
  control('Distance: more').fire('click');await flush();await flush();
  assert.deepEqual(lastSet().settings.mount_at,{x:0,y:-0.05,z:-1.02,yaw:0,pitch:0,roll:0},'further away is more negative Z');
  saved.mount_at={x:0,y:-0.05,z:-1,yaw:0,pitch:0,roll:0};
  control('Tilt: less').fire('click');await flush();await flush();
  assert.equal(lastSet().settings.mount_at.pitch,-5);
  assert.ok(control('Lock placement'),'carried monitors lock like any other');
  window.FrameWorkUI.dispose();
});

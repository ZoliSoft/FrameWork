  // What the PC Desktop capture is doing, in a few words.
  function pcDesktopState(status) {
    if (status.paired === false) return {kind:'off', text:'PC companion not installed'};
    if (status.error && !status.status) return {kind:'bad', text:'PC companion unreachable'};
    const pc = status.status, capture = pc.capture || {}, repair = pc.repair || {};
    if (repair.state === 'restarting') return {kind:'warn', text:'Restarting Steam on the PC… ' + (repair.message || '')};
    if (capture.state === 'stuck') return {kind:'bad', text:'PC Desktop capture is stuck'};
    if (repair.state === 'failed') return {kind:'bad', text:'Restart failed'};
    if (!pc.steam?.running) return {kind:'off', text:'Steam is not running on the PC'};
    return {kind:'good', text:capture.state === 'streaming' ? 'PC Desktop capture is running' :
      capture.state === 'starting' ? 'PC Desktop capture is starting' : 'PC Desktop capture is ready'};
  }
  function renderPcDesktop(status) {
    if (status.paired === false) {
      group('PC Companion', () => block(node('p', 'Steam on a Linux PC can leave the PC Desktop black after quickly ' +
        'restarting its desktop capture. The FrameWork PC companion watches for this and can fix it, and ' +
        'enables the PC streaming settings.'),
        node('p', 'On the streaming PC, run this from the FrameWork folder:', 'fw-muted'),
        node('p', 'bash pc/install-pc.sh steamos@frame', 'fw-code')));
      return;
    }
    if (!status.status) {
      group('PC Companion', () => {
        setting('Connection', node('span', 'Unreachable', 'fw-set-value'), String(status.error||'The PC companion has not reported its status yet.').replace(/^PC companion unreachable:\s*/, ''));
        if (!status.desktop) block(node('p', 'Make sure the PC is streaming to the Frame and its firewall allows TCP 47621.', 'fw-muted'));
      });
      return;
    }
    const pc = status.status, capture = pc.capture || {}, repair = pc.repair || {};
    if (pc.platform === 'windows') return;   // the capture that gets stuck is Linux's
    const stuck = capture.state === 'stuck';
    const restarting = repair.state === 'restarting';
    group('Desktop Capture', () => {
      const state = pcDesktopState(status);
      setting('Capture', node('span', state.text.replace(/^PC Desktop capture is /, '').replace(/^./, c => c.toUpperCase()),
        'fw-pill fw-' + state.kind), state.text);
      if (repair.state === 'failed') block(node('p', 'Restart failed: ' + (repair.message || ''), 'fw-error'));
      if (stuck && !restarting) {
        block(node('p', (capture.reason || 'Steam stopped capturing the desktop') +
          '. Steam has to restart to recover: this closes Steam and SteamVR on the PC, starts them again, ' +
          'and briefly drops the VR Link connection.', 'fw-muted'));
        if (repairConfirm) actions(action('Cancel', () => { repairConfirm = false; render(); }),
          action('Restart Steam', () => { repairConfirm = false; tweakAction('repair_pc_desktop', {confirm:true}); }, 'fw-danger'));
        else actions(action('Restart Steam on PC', () => { repairConfirm = true; render(); }, 'fw-primary'));
      }
      const hangs = capture.hangs_detected || 0;
      setting('Stuck Captures', node('span', String(hangs), 'fw-set-value'), hangs ? 'In Steam\'s current log, last on ' +
        new Date(capture.last_hang * 1000).toLocaleString() : "None in Steam's current log.");
    });
    group('', () => {
      switchSetting('Capture Protection', !!pc.prevention?.installed, enabled => tweakAction('set_desktop_fix', {enabled}),
        {aria:'Keep SteamVR Status from taking focus', hint:'Keeps SteamVR Status from taking focus, which hangs the capture.'});
    });
  }
  // ---- Controls: the aux button, knocks and headset taps (framework/controls.py) ----
  const CONTROL_SLOTS = {
    aux:[['press_1', 'Press once'], ['press_2', 'Press twice'], ['press_3', 'Press three times'],
      ['press_4', 'Press four times'], ['press_5', 'Press five times'], ['long_press', 'Hold']],
    knocks:[['double', 'Knock twice'], ['triple', 'Knock three times']],
    taps:[['double', 'Tap twice'], ['triple', 'Tap three times']]};
  const KNOCK_KINDS = [['together', 'Controllers together', 'Knock the two controllers against each other'],
    ['surface', 'On a surface', 'Knock a controller on a desk, a wall or your leg'],
    ['headset', 'On the headset', 'Knock a controller lightly on the headset']];
  async function refreshScreens() {
    if(screensLoading || screensBusy || !visible || page!=='screens' || !screensEnabled())return;
    screensLoading=true;const reply=await call('screens_status');screensLoading=false;
    if(!visible || page!=='screens')return;
    screensStatus=reply.ok?reply.value:{error:reply.error||'Monitors unavailable'};
    const live=screensStatus.status||{};
    if(replyChanged('screens',[screensStatus.error,screensStatus.settings,live.connected,live.phase,live.error,live.features,live.virtual_sessions,
      screensStatus.dock,screensStatus.dock_status,live.input?.desktop_control,
      (live.screens||[]).map(s=>[s.id,s.kind,s.visible,s.locked,s.width_m,s.curvature,s.pitch,s.roll,s.phase,s.error,s.resolution_current,s.resolution_modes,s.vertical_linked,s.vertical_bend])]))renderSoon();
  }
  async function screenAction(action,extra={}) {
    if(screensBusy)return;screensBusy=true;
    const reply=await call('screens_action',{action,...extra});screensBusy=false;
    if(!reply.ok){setError(reply.error||'Monitor control failed');return;}
    screensStatus={...screensStatus,...reply.value};error='';render();
  }
  async function monitorDock(change) {
    if(screensBusy)return;screensBusy=true;
    const dock={screen:null,side:'right',bar:'across',...screensStatus?.dock,...change};
    const reply=await call('screens_dock',dock);screensBusy=false;
    if(!reply.ok){setError(reply.error||'Monitor docking failed');return;}
    screensStatus={...screensStatus,...reply.value};error='';render();
  }
  async function desktopKeyboard(){const r=await call('desktop_keyboard',{on:true});if(!r.ok)setError(r.error);return r.ok;}
  function renderAccessibility() {
    block(node('p','Desktop tools stay on this wrist rail. Turn your wrist back to return to your modules.','fw-muted'));
    actions(action('Show Desktop Keyboard',desktopKeyboard),
      action('Hide Keyboard',()=>call('desktop_keyboard',{on:false})));
    group('Desktop keys',()=>{
      actions(...[['Backspace','Backspace'],['Enter','Enter'],['Tab','Tab'],['Escape','Escape'],['←','Left'],['↑','Up'],['↓','Down'],['→','Right']].map(([label,key])=>action(label,()=>call('desktop_key',{key}))));
    });
  }
  // The PC app's Monitors setup: this PC's capture service, SteamVR startup and default frame rate.
  // FrameBridge answers these on the PC (companion.py monitor_setup), so they work with the Frame away.
  let pcMonitors=null,pcMonitorsBusy=false,pcMonitorsAt=0;
  async function refreshPcMonitors(){
    if(pcMonitorsBusy)return;pcMonitorsBusy=true;pcMonitorsAt=Date.now();
    const reply=await call('pc_monitors_status');pcMonitorsBusy=false;
    pcMonitors=reply.ok?reply.value:{error:reply.error||'The PC companion is unavailable'};
    if(visible&&page==='screens')render();
  }
  async function changePcMonitors(change){
    if(pcMonitorsBusy)return;pcMonitorsBusy=true;render();
    const reply=await call('pc_monitors_set',change);pcMonitorsBusy=false;pcMonitorsAt=Date.now();
    if(reply.ok){pcMonitors=reply.value;error='';render();}
    else setError(reply.error||'The monitor setting could not be changed');
  }
  function renderMonitorSetup(){
    if(!pcMonitorsBusy&&Date.now()-pcMonitorsAt>5000)refreshPcMonitors();
    group('Setup',()=>{
      switchSetting('Frame Integration', screensEnabled(), enabled =>
        request('set_module_enabled', {module_id:'screens', enabled}),
        {aria:'Enable Monitors module', hint:'Monitor docking, controller input and tracking on the Frame.'});
      const service=pcMonitors?.service,start=pcMonitors?.autostart;
      if(typeof service?.enabled==='boolean')switchSetting('PC Capture Service',service.enabled,on=>changePcMonitors({service:on}),
        {disabled:pcMonitorsBusy,hint:service.error||service.note||''});
      else setting('PC Capture Service',action(pcMonitorsBusy?'Checking…':'Check PC',refreshPcMonitors,'',pcMonitorsBusy),
        service?.error||pcMonitors?.error||'Reading this PC’s capture service…');
      if(start)switchSetting('Start Monitors with SteamVR',!!start.enabled,on=>changePcMonitors({autostart:on}),
        {disabled:pcMonitorsBusy||!start.available,hint:start.note||''});
      if(typeof pcMonitors?.default_fps==='number')setting('Default Frame Rate',segmented('Default monitor frame rate',
        [15,30,45,60,72,90,120,144].map(fps=>[fps,String(fps),fps+' FPS']),pcMonitors.default_fps,
        default_fps=>changePcMonitors({default_fps}),pcMonitorsBusy,true),
        'For monitors set to Auto. The headset and Steam streaming can lower it.',{stack:true});
      block(node('p','Turn Frame Integration and PC Capture Service both off to turn Monitors off completely; quit SteamVR to free their resources.','fw-muted'));
    });
  }
  function renderScreens() {
    if (desktopControls) {
      renderMonitorSetup();
      if (!screensEnabled() || frameOffline) return;
    }
    if(!screensStatus){block(node('p','Reading PC monitors…','fw-muted'));return;}
    if(screensStatus.error){block(node('p',screensStatus.error,'fw-error'));return;}
    const conf=screensStatus.settings||{},live=screensStatus.status||{},features=live.features||{};
    const streaming=conf.enabled&&live.streaming!==false;
    const windows=live.platform==='windows';   // the helper's own system: Windows capture asks no approval
    const current=new Map((live.screens||[]).map(s=>[s.id,s]));
    const monitors=(conf.screens||[]).filter(s=>current.has(s.id));
    if(!monitors.some(s=>s.id===screensSelected))screensSelected=monitors[0]?.id||null;
    const name=id=>{
      const item=current.get(id),same=monitors.filter(s=>current.get(s.id)?.kind===item?.kind);
      return item?(item.kind==='virtual'?'Virtual Monitor ':'Monitor ')+(same.findIndex(s=>s.id===id)+1):'Unavailable monitor';
    };
    const sharingStopped=String(live.error||'').includes('permission revoked');
    statusBanner(live.connected&&streaming&&!live.error?'good':'off',live.error?'Sharing stopped':!streaming?'Desktop sharing stopped':live.connected?
      monitors.length+' '+(monitors.length===1?'monitor':'monitors'):'Waiting for SteamVR',
      sharingStopped?(windows?'Restart SteamVR on your PC to share your monitors again.':'Restart SteamVR on your PC, then approve screen sharing and mouse control.'):
        live.error||(!streaming?'Capture and monitor uploads are paused. Resume to return to your workspace.':!live.connected?'Start SteamVR on your PC to show your monitors.':''));
    if(monitors.length>1)dropdownSetting('Monitor','Choose a monitor',name(screensSelected),screensPickerOpen,
      ()=>{screensPickerOpen=!screensPickerOpen;render();},options=>{
        for(const saved of monitors){
          const button=action(name(saved.id),()=>{screensSelected=saved.id;screensPickerOpen=false;render();},
            screensSelected===saved.id?'fw-on':'');
          button.setAttribute('role','option');button.setAttribute('aria-selected',String(screensSelected===saved.id));
          options.appendChild(button);
        }
      });
    const saved=monitors.find(s=>s.id===screensSelected),item=current.get(screensSelected)||{};
    const docked=screensStatus.dock||{screen:null,side:'right',bar:'across'};
    const pending=(live.virtual_sessions||[]).some(s=>['starting','selecting-virtual-monitor','creating-virtual-monitor'].includes(s.phase));
    actions(action('Add Virtual Monitor',()=>screenAction('virtual_add'),'',screensBusy||pending||!live.connected||!features.multiple_virtual||
      !streaming||Math.max(conf.virtual_count||0,(live.screens||[]).filter(s=>s.kind==='virtual').length)>=8||monitors.length>=8),
      action(streaming?'Stop Desktop Sharing':'Resume Desktop Sharing',()=>screenAction(streaming?'pause':'resume'),streaming?'':'fw-on',screensBusy||!live.connected||!features.stream_pause),
      // Monitors keep their place in the playspace; after a new playspace or a reset they come
      // into view on their own, and this brings them there on demand.
      action('Bring In Front of Me',()=>screenAction('center_view'),'',screensBusy||!live.connected||!features.center_view||!monitors.length));
    if(pending)statusBanner('warn',windows?'Adding the new monitor':'Approve the new monitor',
      windows?'Windows is adding a virtual monitor to your desktop.':'Confirm the sharing dialog on your PC.');
    for(const session of live.virtual_sessions||[])if(session.error)block(node('p',session.error,'fw-error'));
    if(saved)group(name(saved.id),()=>{
      if(features.monitor_budget){
        const primary=(conf.primary_screen||monitors[0]?.id)===saved.id;
        setting('Priority',primary?node('span','Primary monitor','fw-set-value'):
          action('Use as Primary',()=>screenAction('primary',{screen:saved.id}),'',screensBusy),
          'Primary gets the first share of the capture budget. Additional monitors are capped independently.');
        setting('Secondary Limit',segmented('Secondary monitor FPS limit',[[15,'15 FPS'],[30,'30 FPS'],[45,'45 FPS'],[60,'60 FPS']],conf.secondary_fps||30,
          secondary_fps=>screenAction('budget',{settings:{secondary_fps}}),screensBusy), 'Additional monitors share the remaining capture budget and never inherit the primary monitor’s high frame rate automatically.');
        const budget=live.rate_budget||{},transport=budget.transport||{};
        block(node('p',`${budget.pixel_budget_mpps||800} MP/s shared capture budget. Secondary cap: ${budget.secondary_fps_cap||15} FPS. `+
          (transport.measured?`Measured stream capacity: ${transport.measured_mbps} Mbit/s; safe ceiling: ${budget.stream_limit_mbps||transport.usable_mbps} Mbit/s. `:transport.note||'Awaiting measured connection capacity. ')+
          'Multi-Link does not automatically multiply this budget.','fw-muted'));
      }
      if(features.monitor_remove)actions(action(screensRemoveArmed===saved.id?'Confirm Remove Monitor':'Remove Monitor',()=>{
        if(screensRemoveArmed===saved.id){screensRemoveArmed=null;clearTimeout(screensRemoveTimer);screenAction('remove',{screen:saved.id,value:true});}
        else{screensRemoveArmed=saved.id;clearTimeout(screensRemoveTimer);screensRemoveTimer=setTimeout(()=>{screensRemoveArmed=null;renderSoon();},4000);render();}
      },screensRemoveArmed===saved.id?'fw-danger':'',screensBusy));
      switchSetting('Visible',!!saved.visible,on=>screenAction(on?'show':'hide',{screen:saved.id}),{disabled:screensBusy});
      if(features.workspace_visibility){
        switchSetting('Keep Visible in Games',saved.pinned??conf.pinned??true,
          pinned=>screenAction('set',{screen:saved.id,settings:{pinned}}),
          {disabled:screensBusy,hint:'Keep this monitor floating when the Steam Dashboard closes.'});
        // Passthrough with monitors: Opaque Pass-Through (it shows streamed content), and SteamVR's
        // camera at the room's edge off: it is drawn over anything past the play area's edge, so a
        // monitor placed there vanished. Read from SteamVR, so the switch shows what is set.
        const room=appearance?.values;
        if(!appearance)refreshAppearance();
        const inPassthrough=!!room && room.passthrough_style===4 && room.passthrough_room_edge===false;
        switchSetting('Monitors in Passthrough',inPassthrough,async on=>{
          const reply=await call('set_appearance',{changes:on?{passthrough_style:4,passthrough_room_edge:false}:{passthrough_room_edge:true}});
          if(!reply.ok){setError(reply.error||'SteamVR refused the setting');refreshAppearance();return;}
          appearance=reply.value;
          if(on)await screenAction('set',{screen:saved.id,settings:{pinned:true}});
          else render();
        },{disabled:screensBusy||!room,hint:room?'Monitors stay in view past the play area’s edge. Turn passthrough on as usual.':
          appearance?'SteamVR settings are unavailable.':'Reading SteamVR settings…'});
      }
      if(item.input_error)block(node('p',item.input_error,'fw-error'));
      if(features.resolution && item.resolution_modes?.length)dropdownSetting('Resolution','Screen resolution',
        item.resolution_modes.find(mode=>mode.id===item.resolution_current)?.label||`${item.width||0} × ${item.height||0}`,screensResolutionOpen,
        ()=>{screensResolutionOpen=!screensResolutionOpen;render();},options=>{
          for(const mode of item.resolution_modes){const button=action(mode.label,()=>{screensResolutionOpen=false;screenAction('resolution',{screen:saved.id,value:mode.id});},mode.id===item.resolution_current?'fw-on':'',screensBusy);
            button.setAttribute('role','option');button.setAttribute('aria-selected',String(mode.id===item.resolution_current));options.appendChild(button);}
        });
      if(features.per_monitor_fps) {
        // Stacked: nine choices across the card, and the live rates as one line under the label.
        const options=[[0,'Auto','Default ('+(conf.fps||30)+' FPS)'],[15,'15'],[30,'30'],[45,'45'],[60,'60'],[72,'72'],[90,'90'],[120,'120'],[144,'144']];
        const selected=Number(saved.fps||0);
        const rates=[`Cap ${item.fps_cap||Math.min(selected||conf.fps||30,live.headset_refresh_cap||144)} FPS`,
          item.source_fps?`source ${item.source_fps}`:'',
          typeof item.observed_upload_fps==='number'?`sending ${item.observed_upload_fps.toFixed(1)}`:''].filter(Boolean).join(' · ');
        setting('Frame Rate',segmented('Monitor frame rate',options,selected,
          fps=>screenAction('set',{screen:saved.id,settings:{fps}}),screensBusy,true),
          rates+'. The headset and Steam streaming can lower it.',{stack:true});
      }
      // Settings acknowledge the user's choice before the helper's next poll.
      // An older live sample must not immediately flip the switch back.
      const locked=!conf.arrange||!!saved.locked;
      switchSetting('Lock placement',!!locked,on=>screenAction('lock',{screen:saved.id,value:on}),
        {disabled:screensBusy,hint:locked?'Unlock to move, resize or bend.':'Grab the top to move, a corner to resize, or a side to bend.'});
      actions(action(screensPrecise?'Hide Fine Adjustments':'Fine Adjustments',()=>{screensPrecise=!screensPrecise;render();}));
      if(screensPrecise){
      setting('Width',slideControl('Monitor width',0.3,8,0.05,Number(saved.width||2),v=>v.toFixed(2)+' m',
        value=>screenAction('set',{screen:saved.id,settings:{width:value}}),screensBusy),'',{stack:true});
      setting('Curvature',slideControl('Monitor curvature',0,35,1,Math.round((saved.curvature||0)*100),v=>v+'%',
        value=>screenAction('set',{screen:saved.id,settings:{curvature:value/100}}),screensBusy||!features.curvature),'',{stack:true});
      setting('Tilt',slideControl('Monitor tilt',-90,90,1,Number(saved.pitch||0),v=>Math.round(v)+'°',
        pitch=>screenAction('set',{screen:saved.id,settings:{pitch}}),screensBusy||!features.orientation),'',{stack:true});
      }
      if(!locked)block(node('p','Trigger + the grip in the button row below: move. Hold Grip to rotate or tilt. Stick: push/pull; Grip + stick sideways: turn. The eye hides '+(item.linked_left||item.linked_right||item.linked_above||item.linked_below?'this linked group.':'this monitor.')+' Click × twice to remove a monitor.','fw-muted'));
      block(node('p','Resize with the corner; nearby monitors snap to matching height. Pull past the snap to keep resizing. Pull a side grip toward you to bend, push to flatten.','fw-muted'));
      if(features.monitor_linking){
        const linked=!!(item.linked_left||item.linked_right||item.linked_above||item.linked_below);
        actions(action(linked?'Unlink Monitor':item.link_candidate?'Link Nearby Edges':'Link Nearby Edges',()=>screenAction(linked?'unlink':'link',{screen:saved.id}),'',screensBusy||(!linked&&!item.link_candidate)));
        block(node('p',linked?'Linked monitors move, scale and bend together. Use the centered group controls to move, lock or unlink.':'Side, top and bottom edges snap into alignment. Click the chain or Link Nearby Edges to link them explicitly.','fw-muted'));
      }
      if(features.vertical_linking && item.vertical_linked)setting('Vertical bend',slideControl('Linked row inward bend',0,60,1,Number(item.vertical_bend||0),v=>Math.round(v)+'°',
        value=>screenAction('vertical_curve',{screen:saved.id,value}),screensBusy||locked),'Brings the outer top and bottom edges inward around the center of the stack.',{stack:true});
      if(item.error)block(node('p',item.error,'fw-error'));
      if(live.input?.desktop_control)block(node('p','Trigger to click · joystick to scroll.','fw-muted'));
      else block(node('p',windows?'Desktop control starts with the monitor’s capture.':'Approve pointer access in the PC sharing dialog to control desktop windows.','fw-muted'));
    });
    if(saved)group('Docking',()=>{
      block(node('p','Drag the Panel or Command Bar toward a monitor or Steam Dashboard. Release when the docking outline appears. The Panel also docks at either side.','fw-muted'));
      const unavailable=screensBusy||!item.visible;
      setting('Panel',segmented('Attach Panel',[['left','Left','Attach Panel: Left'],['right','Right','Attach Panel: Right']],
        docked.screen===saved.id?docked.side:'',side=>monitorDock({screen:saved.id,side,
          bar_screen:docked.bar_screen||(['left','center','right','across'].includes(docked.bar)?docked.screen:null),
          bar:!docked.screen&&!docked.bar_screen&&!docked.bar.startsWith('steam-')?'free':docked.bar}),unavailable,true),'',{stack:true});
      setting('Panel above',segmented('Attach Panel above',[['top-left','Left','Attach Panel above: Left'],['top-center','Center','Attach Panel above: Center'],['top-right','Right','Attach Panel above: Right']],
        docked.screen===saved.id?docked.side:'',side=>monitorDock({screen:saved.id,side,
          bar_screen:docked.bar_screen||(['left','center','right','across'].includes(docked.bar)?docked.screen:null),
          bar:!docked.screen&&!docked.bar_screen&&!docked.bar.startsWith('steam-')?'free':docked.bar}),unavailable,true),'',{stack:true});
      const barScreen=['left','center','right','across'].includes(docked.bar)?(docked.bar_screen||docked.screen):null;
      setting('Command Bar',segmented('Attach Command Bar',[['left','Left','Attach Command Bar: Left'],['center','Center','Attach Command Bar: Center'],['right','Right','Attach Command Bar: Right']],
        barScreen===saved.id?docked.bar:'',bar=>monitorDock({bar_screen:saved.id,bar}),unavailable,true),'',{stack:true});
      if(docked.screen===saved.id || barScreen===saved.id)actions(
        action('Undock from Monitor',()=>monitorDock({screen:docked.screen===saved.id?null:docked.screen,
          bar_screen:barScreen===saved.id?null:docked.bar_screen,bar:barScreen===saved.id?'free':docked.bar}),'',screensBusy));
      if(screensStatus.dock_status?.reason)
        block(node('p',screensStatus.dock_status.reason,'fw-muted'));
    });
    group('Workspace',()=>{
      switchSetting('Show all monitors',conf.visible!==false,on=>screenAction(on?'show':'hide'),{disabled:screensBusy||!conf.enabled});
      actions(action('Lock All',()=>screenAction('lock',{value:true}),'',screensBusy),
        action(windows?'Restore Removed Monitors':'Choose Monitors…',()=>screenAction('select'),'',screensBusy));
      if(live.selection_pending)block(node('p',windows?'Removed monitors return next time SteamVR starts.':'The new selection opens next time SteamVR starts.','fw-muted'));
    });
  }

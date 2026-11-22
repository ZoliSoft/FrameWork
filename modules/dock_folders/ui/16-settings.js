  // A list of on/off settings in two columns (modules, Command Bar items).
  function switchGrid(items) {
    const grid = node('div', null, 'fw-set-grid'), outer = content;
    content = grid;
    try { for (const [label, checked, apply, options] of items) switchSetting(label, checked, apply, options); }
    finally { content = outer; }
    return content.appendChild(grid);
  }
  // Settings: General (interface sounds, streaming, eye tracking), Panel (appearance, Command
  // Bar, docking, apps), Bracers, and System (modules, monitors, storage, backup, version).
  let monitorService = null, monitorServiceBusy = false;
  async function refreshMonitorService() {
    if (monitorServiceBusy) return;
    monitorServiceBusy = true;
    const reply = await call('screens_service_status');
    monitorServiceBusy = false;
    monitorService = reply.ok ? reply.value : {error:reply.error || 'PC unavailable'};
    if (visible && page === 'manage') render();
  }
  async function setMonitorService(enabled) {
    if (monitorServiceBusy) return;
    monitorServiceBusy = true; render();
    const reply = await call('screens_service_enabled', {enabled});
    monitorServiceBusy = false;
    if (reply.ok) { monitorService = reply.value; error = ''; render(); }
    else setError(reply.error || 'PC monitor service could not be changed');
  }
  // Space between the active window and a panel or Command Bar docked beside or above it (cm).
  function gapSetting(key, label) {
    const value = typeof dock()[key] === 'number' ? dock()[key] : 3;
    const set = next => request('set_panel_gaps', {[key]:Math.round(Math.max(0, Math.min(15, next)) * 10) / 10});
    setting(label, stepControl(label, value.toFixed(1) + ' cm', () => set(value - 0.5), () => set(value + 0.5),
      {lessLabel:'smaller', moreLabel:'larger', canLess:value > 0, canMore:value < 15}));
  }
  // The Command Bar: its own feature (Settings → Command Bar in the headset; Frame Controls →
  // Command Bar on the PC): on or off, its sizes and items, and where it docks.
  function renderBarSettings(panelHost) {
    group('Command Bar', () => {
      switchSetting('Command Bar', stripEnabled(), enabled => request('set_module_enabled', {module_id:'control_strip', enabled}),
        {aria:'Enable Command Bar module', hint:'Status and quick controls above the panel.'});
      if (!stripEnabled()) return;
      switchSetting('Hide Migrated System Tools', snapshot.config.modules.control_strip?.hide_tray !== false,
        enabled => request('set_strip_hide_tray', {enabled}), {hint:"Hides Steam's own taskbar icons for the items the bar shows."});
      setting('Clock Size', sizeControl('clock', clockSize(), size => request('set_clock_size', {size}), 'fwClockSize'),
        '', {group:'Clock Size'});
      setting('Battery Size', sizeControl('battery', batterySize(), size => request('set_battery_size', {size}), 'fwBatterySize'),
        '', {group:'Battery Size'});
    });
    if (!stripEnabled()) return;
    group('Command Bar Items', () => {
      switchGrid([['clock', 'Clock'], ['wifi', 'Wi-Fi'], ['bluetooth', 'Bluetooth'],
        ['airplane', 'Airplane Mode'], ['audio', 'Audio'], ['room_view', 'Room View'], ['playspace', 'Playspace'],
        ['streaming', 'PC Streaming'], ['notifications', 'Notifications'], ['battery', 'Battery']]
        .map(([id, label]) => [label, stripItem(id), enabled => request('set_strip_item', {item:id, enabled}),
          {aria:`Show ${label} on the Command Bar`, data:{fwStripItem:id}}]));
    });
    if (!panelHost) return;
    const native = panelHost;
    group('Docking', () => {
      gapSetting('bar_gap', 'Command Bar Gap');
      // A Command Bar docked above the window can span the window's whole width (room for more controls).
      const across = native.stripDock === 3;
      // A width dragged at the bar's right end is neither: Panel brings back the panel's width.
      const width = across ? 'window' : !native.stripSized ? 'panel' : '';
      setting('Command Bar Width', segmented('Command Bar Width', [
        ['panel', 'Panel', 'Command Bar as wide as the panel'],
        ['window', 'Window', 'Command Bar across the top of the window']], width,
        next => native.stripPlace?.(next === 'window' ? 3 : 1)), 'Window spans the top of the window while docked.');
      // The Command Bar's own button returns it too; this one is here in case the bar is out of reach.
      if (native.stripDetached && native.strip) actions(action('Return Command Bar', () => native.strip(false)));
      block(node('p', native.remote ? 'These change the Command Bar in the headset; dock it there by dropping it above ' +
        'the window.' : "Dock by dropping the Command Bar just above the window's left end, middle or right end. A " +
        'detached bar can be resized by holding and moving its right end.', 'fw-muted'));
    });
  }
  // The Visor: FrameWork modules held in view (framework/visor.py). Its button chord turns
  // interaction on and off so a game keeps the controllers the rest of the time.
  const VISOR_PLACES = [['top-left','↖','Top left'],['top','↑','Top'],['top-right','↗','Top right'],
    ['left','←','Left'],null,['right','→','Right'],['bottom-left','↙','Bottom left'],['bottom','↓','Bottom'],
    ['bottom-right','↘','Bottom right']];
  // The Command Bar and the Panel mount in slots (top or bottom, left or right); the clock and
  // battery cards, shown while the Command Bar is not, go at any of eight places.
  const VISOR_ITEMS = [
    ['bar','Command Bar','Grows away from its slot as its cards open: down from the top, up from the bottom. It carries the clock and battery.',
      [['top','Top','Command Bar at the top of the view'],['bottom','Bottom','Command Bar at the bottom of the view']]],
    ['panel','Panel','Waits as the FrameWork button and opens from it toward the middle: leftward from the right, rightward from the left. It folds back into the button when interaction turns off.',
      [['left','Left','Panel at the left of the view'],['right','Right','Panel at the right of the view']]],
    ['clock','Clock','A card with the time, while the Command Bar is not on the Visor.'],
    ['battery','Battery','A card with the headset’s charge, while the Command Bar is not on the Visor.']];
  // The eye tracking's state for Look modules (the native panel's report).
  const VISOR_GAZE = {
    off:'Set a module’s Visible to Look to show it when you look toward its slot.',
    waiting:'Waiting for eye tracking. It starts once the headset is on; check Eye Tracking is on in Settings → General.',
    tracking:'Eye tracking is working.',
    unavailable:'Eye tracking is not available: SteamVR did not give FrameWork the gaze. Update SteamVR, then FrameWork.'};
  const VISOR_BUTTON_NAMES = {grip:'Grip', trigger:'Trigger', thumbstick:'Stick Click', bumper:'Bumper', a:'A', b:'B',
    x:'X', y:'Y', menu:'Menu', view:'View', dpad_up:'D-pad Up', dpad_down:'D-pad Down', dpad_left:'D-pad Left',
    dpad_right:'D-pad Right'};
  function visorButtonName(id) {
    const [hand, name] = id.split('.');
    const label = name === 'thumbstick' ? (hand === 'left' ? 'L3' : 'R3') : VISOR_BUTTON_NAMES[name] || name;
    return (hand === 'left' ? 'Left ' : 'Right ') + label;
  }
  function setVisor(changes) { return request('set_visor', {changes}); }
  function visorPlaces(item, current) {
    const grid = node('div', null, 'fw-visor-places');
    grid.setAttribute('role', 'group'); grid.setAttribute('aria-label', 'Visor place for ' + item);
    for (const place of VISOR_PLACES) {
      if (!place) { grid.appendChild(node('span', null, 'fw-visor-centre')); continue; }
      const [value, arrow, label] = place, chosen = value === current.place;
      const btn = action(arrow, () => { if (!chosen) setVisor({items:{[item]:{place:value}}}); }, chosen ? 'fw-on' : '');
      btn.setAttribute('aria-label', label); btn.setAttribute('aria-pressed', String(chosen));
      grid.appendChild(btn);
    }
    return grid;
  }
  function renderVisorSettings() {
    const visor = snapshot?.visor;
    if (!visor) { statusBanner('off', 'Visor unavailable', 'Update FrameWork on the Frame to use the Visor.'); return; }
    const off = !visor.enabled, chord = visor.chord || {buttons:[], hold_ms:2000};
    group('Visor', () => {
      switchSetting('Visor', visor.enabled, enabled => setVisor({enabled}), {aria:'Visor',
        hint:'FrameWork in view wherever you look. Hold the button chord to point at it; it lets the controllers go again ' +
          'with the same chord or when left unused.'});
      if (!off) block(node('p', visor.armed ? 'Interaction is on now.' : 'Interaction is off: the controllers are with the game.',
        'fw-muted'));
      setting('Follow', segmented('Visor follow', [['hard','Hard','Hard follow: fixed in view'],
        ['soft','Soft','Soft follow: catches up once you turn your head']], visor.follow || 'hard', follow => setVisor({follow}), off),
        'Hard stays fixed in view. Soft waits until you turn past a few degrees, then catches up.');
      setting('Distance', slideControl('Visor distance', 0.5, 2, 0.1, visor.distance, value => value.toFixed(1) + ' m',
        distance => setVisor({distance}), off));
    });
    group('Visor Edges', () => {
      const edges = visor.edges || {side:30, top:20, bottom:20};
      const degrees = value => value + '°';
      setting('Sides', slideControl('Visor side edges', 10, 60, 1, edges.side ?? 30, degrees,
        side => setVisor({edges:{side}}), off), 'The Panel and the left and right places sit here.');
      setting('Top', slideControl('Visor top edge', 5, 50, 1, edges.top ?? 20, degrees,
        top => setVisor({edges:{top}}), off));
      setting('Bottom', slideControl('Visor bottom edge', 5, 50, 1, edges.bottom ?? 20, degrees,
        bottom => setVisor({edges:{bottom}}), off));
      block(node('p', 'How far out the Visor reaches, in degrees from the middle of your view. Set each to the edge of what ' +
        'you can see: a frame shows where the edges are for a few seconds after each change.', 'fw-muted'));
    });
    const looks = VISOR_ITEMS.some(([item]) => visor.items?.[item]?.on !== false && visor.items?.[item]?.show === 'look');
    group('Look', () => {
      const look = visor.look || {dwell_ms:300, linger_ms:1500};
      block(node('p', VISOR_GAZE[looks ? (visor.gaze || 'waiting') : 'off'], visor.gaze === 'unavailable' && looks ? 'fw-error' : 'fw-muted'));
      setting('Look For', slideControl('Look time', 0, 2, 0.1, (look.dwell_ms ?? 300) / 1000,
        value => value === 0 ? 'Instant' : value.toFixed(1) + ' s', value => setVisor({look:{dwell_ms:Math.round(value * 10) * 100}}), off),
        'How long a look toward a slot takes to show what is there.');
      setting('Stays For', slideControl('Stay time after looking away', 0, 10, 0.5, (look.linger_ms ?? 1500) / 1000,
        value => value.toFixed(1) + ' s', value => setVisor({look:{linger_ms:Math.round(value * 10) * 100}}), off),
        'After you look away.');
    });
    group('Button Chord', () => {
      const chosen = new Set(chord.buttons || []);
      const toggleButton = id => {
        const next = chosen.has(id) ? [...chosen].filter(b => b !== id) : [...chosen, id];
        if (next.length >= 1 && next.length <= 4) setVisor({chord:{buttons:next}});
      };
      for (const hand of ['left', 'right']) {
        const row = node('div', null, 'fw-visor-chord');
        row.setAttribute('role', 'group'); row.setAttribute('aria-label', (hand === 'left' ? 'Left' : 'Right') + ' hand buttons');
        for (const name of visor.buttons?.[hand] || []) {
          const id = hand + '.' + name, on = chosen.has(id);
          const full = !on && chosen.size >= 4, last = on && chosen.size === 1;
          const btn = action(visorButtonName(id).replace(/^(Left|Right) /, ''), () => toggleButton(id), on ? 'fw-on' : '',
            off || full || last);
          btn.setAttribute('aria-label', visorButtonName(id)); btn.setAttribute('aria-pressed', String(on));
          row.appendChild(btn);
        }
        setting(hand === 'left' ? 'Left Hand' : 'Right Hand', row, '', {stack:true});
      }
      setting('Hold For', slideControl('Chord hold time', 0, 5, 0.1, (chord.hold_ms ?? 2000) / 1000,
        value => value === 0 ? 'Instant' : value.toFixed(1) + ' s', value => setVisor({chord:{hold_ms:Math.round(value * 10) * 100}}), off),
        'Instant turns interaction on as soon as every button is down.');
      setting('Turn Off After', slideControl('Turn interaction off after', 0, 120, 5, visor.idle_seconds ?? 20,
        value => value === 0 ? 'Never' : value + ' s', idle_seconds => setVisor({idle_seconds}), off),
        'Unused for this long, the Visor lets the controllers go.');
      block(node('p', 'Chord: ' + [...chosen].map(visorButtonName).join(' + ') + '. Up to four buttons. The game still sees ' +
        'these presses, so pick buttons it does not need while you hold them.', 'fw-muted'));
    });
    for (const [item, label, hint, slots] of VISOR_ITEMS) {
      const current = visor.items?.[item] || {};
      group(label, () => {
        switchSetting('Show ' + label, current.on !== false, on => setVisor({items:{[item]:{on}}}),
          {hint, aria:'Show ' + label + ' on the Visor', disabled:off});
        if (current.on === false) return;
        if (slots) setting('Slot', segmented(label + ' slot', slots, current.place, place => setVisor({items:{[item]:{place}}}), off));
        else setting('Place', visorPlaces(item, current), 'Where in view.');
        setting('Visible', segmented(label + ' visible', [['always','Always'],['armed','Interacting'],
          ['look','Look','Shown when you look toward it']], current.show || 'always', show => setVisor({items:{[item]:{show}}}), off),
          'Interacting: only while the chord has interaction on. Look: when you look toward its slot (eye tracking), ' +
          'and while interacting.');
        setting('Opacity', slideControl(label + ' opacity', 20, 100, 5, current.opacity ?? 100, value => value + '%',
          opacity => setVisor({items:{[item]:{opacity}}}), off));
      });
    }
  }
  function renderSettings() {
    if(!snapshot?.config){statusBanner('off','Waiting for Frame settings','The controls will appear when the Frame responds.');return;}
    if(snapshot.recovered)block(node('p','Configuration recovered. Review saved content before making changes.','fw-error'));
    const panelHost=panelControls(),wristHost=panelHost?.wristSettings&&typeof panelHost.wrist==='function';
    // The PC app's Settings tab: Panel, Command Bar and Bracer settings sit beside their VR preview under Frame
    // Controls there, and folders, backups and the capture service under Settings → PC Companion.
    const pcSettings=desktopControls&&!desktopPanelSetup;
    const tab=desktopPanelSetup||subnav('manage','Settings sections',pcSettings?[['general','General'],['visor','Visor'],['system','System']]:[
      ['general','General'],['panel','Panel'],['bar','Command Bar'],['bracers','Bracers'],['visor','Visor'],['system','System']]);
    if(pcSettings)block(node('p','Settings for the Panel, Command Bar and Bracers are in Frame Controls, beside their VR preview. Folders, '+
      'backups and the PC capture service are in Settings → PC Companion.','fw-muted'));
    if(tab==='general'){
      group('Interface',()=>{
        switchSetting('Interface Sounds',dock().sound_enabled!==false,async enabled=>{
          const result=await request('set_sounds',{enabled});if(result&&enabled)playSound('tab');
        },{aria:'Interface sounds',hint:'Play feedback for FrameWork buttons and menus.'});
      });
      renderVrSettings();
    }else if(tab==='panel'){
      // One pane, like the Command Bar's and the Bracers': how the panel looks, how it docks, its apps.
      group('Panel Appearance', () => {
        setting('Icon Size', sizeControl('icons', dock().icon_size || 'medium', size => request('set_icon_size', {size}),
          'fwIconSize'), '', {group:'Icon Size'});
        if (panelHost) {
          // The panel's text magnification (kept by the native panel with its size and position).
          const native = panelHost;
          const level = typeof native.zoomLevel === 'number' ? native.zoomLevel : 0;
          const current = Object.entries(TEXT_SIZES).find(([, value]) => Math.abs(value - level) < 0.02)?.[0] || '';
          setting('Text Size', sizeControl('text', current, size => {
            if (native.zoomTo) native.zoomTo(TEXT_SIZES[size]);
            else if (level > 0) native.zoom?.(TEXT_SIZES[size] / level);
          }, 'fwTextSize'), '', {group:'Text Size'});
        }
        switchSetting('Hide Over PC Tabs', dock().hide_over_pc_tabs !== false,
          enabled => request('set_hide_over_pc_tabs', {enabled}), {aria:'Hide over the PC tabs',
            hint:'While streaming, the Panel and Command Bar step aside on the PC’s Desktop, Library and Settings ' +
              'tabs, where docking can’t attach. The FrameWork button brings them back.'});
        block(node('p', 'Unlock the Panel layout using its padlock to drag module buttons into order. Settings stays at the end.',
          'fw-muted'));
      });
      group('Docking', () => {
        // Space between the active window and the docked panel.
        gapSetting('dock_gap', 'Panel Gap');
        if (panelHost) actions(action('Reset Panel', () => panelHost.reset()));
        block(node('p', panelHost?.remote ? 'These change the panel in the headset; dock it there by dropping it beside ' +
          'the window.' : "Dock by dropping the panel beside the window's left or right edge. The Command Bar's " +
          'docking is in its own settings.', 'fw-muted'));
      });
      group('Apps', () => {
        switchSetting('Hide Original Icons', !!dock().hide_grouped_icons, enabled => request('set_consolidation', {enabled}),
          {aria:'Hide assigned original icons', hint:'For apps assigned to the panel or a folder.'});
        const ignored = dock().ignored_apps || [];
        const toggle = action(null, () => { ignoredOpen = !ignoredOpen; render(); }, 'fw-swatch-button');
        toggle.setAttribute('aria-label', 'Ignored Apps');
        toggle.setAttribute('aria-expanded', String(ignoredOpen));
        toggle.appendChild(node('span', (ignoredOpen ? 'Hide' : 'Show') + ' ▾'));
        setting(`Ignored Apps (${ignored.length})`, toggle, 'Apps left out of Add.');
        if (ignoredOpen) {
          const body = block();
          if (!ignored.length) body.appendChild(node('p', 'No ignored apps.', 'fw-muted'));
          for (const item of ignored) {
            const restore = action('Restore', async () => { await request('restore_app', {key:item.key}); }, 'fw-restore');
            restore.setAttribute('aria-label', 'Restore ' + item.label);
            body.appendChild(append(node('div', null, 'fw-ignored-row'), node('span', item.label), restore));
          }
        }
      });
    }else if(tab==='bar'){
      renderBarSettings(panelHost);
    }else if(tab==='visor'){
      renderVisorSettings();
    }else if(tab==='bracers'){
      if(wristHost)wristSettings(panelHost);
      else statusBanner('off','Bracer controls unavailable','Connect the Frame’s native panel to configure its bracers.');
    }else{
      group('Modules', () => switchGrid([
        ['dock_folders', 'Apps', appsEnabled()], ['cooling', 'Cooling', coolingEnabled()],
        ['diagnostics', 'Diagnostics', diagnosticsEnabled()], ['devices', 'Devices', devicesEnabled()],
        ['controls', 'Controls', controlsEnabled()],
        ['customization', 'Customization', customizationEnabled()], ['tweaks', 'Tweaks', tweaksEnabled()],
      ].map(([id, label, enabled]) => [label, enabled, on => request('set_module_enabled', {module_id:id, enabled:on}),
        {aria:`Enable ${label} module`}])));
      if(!pcSettings&&!monitorService&&!monitorServiceBusy)refreshMonitorService();
      group('Monitors', () => {
        switchSetting('Frame Integration', screensEnabled(), enabled =>
          request('set_module_enabled', {module_id:'screens', enabled}),
          {aria:'Enable Monitors module', hint:'Monitor docking, controller input and tracking on the Frame. Turn this and '+
            'the PC Capture Service off to disable Monitors completely.'});
        if (pcSettings) return;  // the PC's own switch is in Settings → PC Companion → Monitors
        if (typeof monitorService?.enabled === 'boolean') {
          switchSetting('PC Capture Service', monitorService.enabled, setMonitorService,
            {disabled:monitorServiceBusy, hint:monitorService.note || ''});
        } else {
          setting('PC Capture Service', action(monitorServiceBusy ? 'Checking…' : 'Check PC', refreshMonitorService, '', monitorServiceBusy),
            monitorService?.error || 'Connect the paired PC to change its monitor capture service.');
        }
        block(node('p', 'With PC capture disabled, monitors stop rendering and capturing. Quit SteamVR normally to release all monitor resources; they stay off next session. Other FrameWork modules keep running.', 'fw-muted'));
      });
      if(!pcSettings){
      group('Storage', () => {
        if (customizationEnabled()) {
          const root = field('Root directory', contentRoot(), 'frame-content-root');
          root.maxLength = 480; root.setAttribute('aria-label', 'Root directory');
          const save = saveButton('Save root directory', () => request('set_content_folders', {frame_root: root.value.trim().replace(/\/+$/, ''),
            pc_transfer_folder: snapshot.config.modules.customization?.pc_transfer_folder || '~/Documents/FrameWork/Transfer'}));
          setting('Root Folder', null, 'Transfer, Logs, Boot_Videos and Splash_Images are kept inside it.');
          block(fieldRow(root, save));
        }
      });
      group('Backup', () => {
        if (!backupStatus && !backupBusy) backupAction('backup_status');
        setting('Configuration Backups', node('span', backupStatus?.count ? String(backupStatus.count) : '', 'fw-set-value'),
          backupNote || (backupStatus?.unavailable ? 'Backup needs FrameWork 1.0.22 or newer on the Frame.' :
          backupStatus ? (backupStatus.count ? `Latest: ${backupStatus.latest} in ${backupStatus.folder}` :
          `Backups are saved in ${backupStatus.folder}`) : 'Checking backups…'));
        const restore = action(backupConfirm ? 'Confirm Restore' : 'Restore Latest Backup', () => {
          if (!backupConfirm) { backupConfirm = true; render(); return; }
          backupAction('backup_restore', {confirm:true});
        }, backupConfirm ? 'fw-danger' : '', backupBusy || !backupStatus?.count);
        actions(action('Back Up Configuration', () => backupAction('backup_save'), 'fw-primary', backupBusy),
          restore, backupConfirm ? action('Cancel', () => { backupConfirm = false; render(); }) : null);
      });
      }
      group('About', () => {
        const about = append(node('div', null, 'fw-about'), append(node('span', null, 'fw-set-text'),
          node('span', 'FrameWork ' + (snapshot.version || ''), 'fw-set-label'),
          node('span', window.FrameWorkDesktop ? 'Showing the Frame’s settings from this PC' : 'Running on this Frame', 'fw-set-hint')));
        about.appendChild(action(window.FrameWorkDesktop ? 'Exit on Frame' : 'Exit FrameWork',
          () => { exitConfirm = true; render(); }, 'fw-danger'));
        content.appendChild(about);
      });
    }
    if (exitConfirm) {
      const backdrop = node('div', null, 'fw-confirm-backdrop');
      const confirm = node('div', null, 'fw-confirm');
      confirm.setAttribute('role', 'alertdialog'); confirm.setAttribute('aria-label', 'Exit FrameWork?');
      append(confirm, node('p', window.FrameWorkDesktop ?
        'Close FrameWork on the Frame until the next login or manual start? The PC companion stays open.' :
        'Close FrameWork until the next login or manual start?'),
        line(action('Cancel', () => { exitConfirm = false; render(); }),
          action('Exit', async () => { await request('exit_framework'); }, 'fw-danger')));
      showDialog(append(backdrop, confirm));
    }
  }

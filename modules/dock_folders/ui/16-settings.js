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
  function renderSettings() {
    if(!snapshot?.config){statusBanner('off','Waiting for Frame settings','The controls will appear when the Frame responds.');return;}
    if(snapshot.recovered)block(node('p','Configuration recovered. Review saved content before making changes.','fw-error'));
    const panelHost=panelControls(),wristHost=panelHost?.wristSettings&&typeof panelHost.wrist==='function';
    // The PC app's Settings tab: Panel, Command Bar and Bracer settings sit beside their VR preview under Frame
    // Controls there, and folders, backups and the capture service under Settings → PC Companion.
    const pcSettings=desktopControls&&!desktopPanelSetup;
    const tab=desktopPanelSetup||subnav('manage','Settings sections',pcSettings?[['general','General'],['system','System']]:[
      ['general','General'],['panel','Panel'],['bar','Command Bar'],['bracers','Bracers'],['system','System']]);
    if(pcSettings)block(node('p','Panel, Command Bar and Bracer settings are in Frame Controls, beside their VR preview. Folders, '+
      'backups and the PC capture service are in Settings → PC Companion.','fw-muted'));
    if(tab==='general'){
      group('Interface',()=>{
        switchSetting('Interface Sounds',dock().sound_enabled!==false,async enabled=>{
          const result=await request('set_sounds',{enabled});if(result&&enabled)playSound('tab');
        },{aria:'Interface sounds',hint:'Play feedback for FrameWork buttons and menus.'});
      });
      renderVrSettings();
    }else if(tab==='panel'){
      const section=subnav('manage-panel','Panel settings',[['appearance','Appearance'],['docking','Docking'],['apps','Apps']]);
      if(section==='appearance')group('Panel Appearance',()=>{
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
        // Which side of the panel its navigation bar is on. (Where the panel and the Command Bar
        // dock is chosen by dropping them beside or above the window.)
        const side = dock().nav_side === 'left' ? 'left' : 'right';
        const sides = segmented('NavBar Side', [['left', 'Left'], ['right', 'Right']], side,
          next => request('set_panel_sides', {nav_side:next}));
        for (const button of sides.children) button.dataset.fwSide = 'nav_side:' + (button.textContent === 'Left' ? 'left' : 'right');
        setting('NavBar Side', sides, 'The side of the panel its module icons are on.');
        switchSetting('Hide Over PC Tabs', dock().hide_over_pc_tabs !== false,
          enabled => request('set_hide_over_pc_tabs', {enabled}), {aria:'Hide over the PC tabs',
            hint:'While streaming, the Panel and Command Bar step aside on the PC’s Desktop, Library and Settings ' +
              'tabs, where docking can’t attach. The FrameWork button brings them back.'});

        block(node('p','Unlock the Panel layout using its padlock to drag module buttons into order. Settings stays at the end.','fw-muted'));
      });
      else if(section==='docking'){
      if (panelHost) {
        const native = panelHost;
        group('Docking', () => {
          // Space between the active window and the docked panel.
          gapSetting('dock_gap', 'Panel Gap');
          actions(action('Reset Panel', () => native.reset()));
          block(node('p', native.remote ? 'These change the panel in the headset; dock it there by dropping it beside ' +
            'the window.' : "Dock by dropping the panel beside the window's left or right edge. The Command Bar's " +
            'docking is in its own settings.', 'fw-muted'));
        });
      }
        if(!panelHost)statusBanner('off','Panel docking unavailable','Connect the native Frame panel to change docking.');
      }else{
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
      }
    }else if(tab==='bar'){
      renderBarSettings(panelHost);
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

  async function refreshDevices() {
    if (devicesLoading || !visible || page !== 'devices' || !devicesEnabled()) return;
    devicesLoading = true;
    const reply = await call('devices_status');
    devicesLoading = false;
    if (!visible || page !== 'devices') return;
    devicesStatus = reply.ok ? reply.value : {error:reply.error || 'Bluetooth unavailable'};
    if (replyChanged('devices', devicesStatus)) renderSoon();
  }
  async function deviceRequest(act, arg, working = null) {
    deviceWorking = working; render();
    const reply = await call(act, arg);
    deviceWorking = null;
    if (!reply.ok) { setError(reply.error || 'Bluetooth action failed'); return; }
    error = ''; devicesStatus = reply.value; render();
  }
  function stopDeviceScan() {
    if (devicesStatus?.scanning) { devicesStatus = {...devicesStatus, scanning:false}; call('devices_scan', {enabled:false}); }
  }
  function leavePage() { if (page === 'devices') stopDeviceScan(); themePreview = ''; themeDraft = null;
    themeModalOpen = false; themeColorKey = ''; themeDeleteConfirm = ''; movieDropdownOpen = false; movieModalOpen = false; splashPreview = false; splashOpen = ''; splashRemoveConfirm = false;
    moviePreviewId = ''; movieRemoveConfirm = ''; forgetConfirm = null; stopGameConfirm = '';
    controlsOpen = ''; controlsConfirm = ''; controlsNotice = '';
    if (page === 'cooling') { stopCoolingEdit(); coolingDraft = null; coolingPickerOpen = false; } }
  async function tweakAction(act, arg) {
    const reply = await call(act, arg);
    if (!reply.ok) { setError(reply.error || 'Action failed'); return; }
    error = ''; tweaksStatus = reply.value; render();
  }
  function folders() { return dock().folders || []; }
  // The folder that holds Transfer, Logs, Boot_Videos, Splash_Images and Screenshots on the Frame.
  function contentRoot() {
    const conf = snapshot?.config?.modules?.customization || {};
    const from = (path, tail) => typeof path === 'string' && path.endsWith('/' + tail) ? path.slice(0, -tail.length - 1) : '';
    return from(conf.logs_folder, 'Logs') || from(conf.movie_folder, 'Boot_Videos') ||
      from(conf.splash_folder, 'Splash_Images') || from(conf.transfer_folder, 'Transfer') || '~/Documents/FrameWork';
  }
  function members(location) {
    return location === PANEL ? (dock().root_members || []) :
      (folders().find(f => f.id === location)?.members || []);
  }
  function receiveState(state, force = false) {
    if (!state?.config?.modules?.dock_folders) return;
    // The same state again (a refresh, or a push for something this page does not show)
    // leaves the panel as it is.
    const native = window.frameworkPanel;
    const changed = replyChanged('state', [state, native && [native.attached, native.stripDetached, native.stripDock,
      native.stripSized, native.zoomLevel]]) || force;
    snapshot = state;
    const controls = state.config.modules.controls;
    if (desktopControls && controlsStatus && controls?.screenshots && controls.osc) {
      controlsStatus = {...controlsStatus, settings:{...controlsStatus.settings, ...controls}, error:null};
    }
    if (changed) try { bracerChild()?.FrameWorkUI.receiveState(state); } catch (_) {}
    // The PC app's Modules tab keeps a switched-off module's page: its switch is there (pcModuleSwitch).
    if (!appsEnabled() && ['add','edit','folder_edit'].includes(page)) page = desktopControls ? 'home' : firstPage();
    if (!desktopControls) {
      if (!appsEnabled() && page === 'home') page = firstPage();
      if (page === 'cooling' && !coolingEnabled()) page = firstPage();
      if (page === 'diagnostics' && !diagnosticsEnabled()) page = firstPage();
      if (page === 'devices' && !devicesEnabled()) page = firstPage();
      if (page === 'controls' && !controlsEnabled()) page = firstPage();
      if (page === 'screens' && !screensEnabled()) page = firstPage();
      if (page === 'customization' && !customizationEnabled()) page = firstPage();
      if (page === 'capture' && !captureEnabled()) page = firstPage();
    }
    if (addDestination !== PANEL && !folders().some(f => f.id === addDestination)) addDestination = PANEL;
    if (folderEditId && !folders().some(f => f.id === folderEditId)) {
      folderEditId = ''; folderEditName = '';
    }
    if (removeFolderId && !folders().some(f => f.id === removeFolderId)) removeFolderId = '';
    if (visible) {
      if (changed && !deferForTyping()) render();
      if (page === 'cooling' && !coolingStatus) refreshCooling();
      if (page === 'diagnostics' && !diagnosticsStatus) refreshDiagnostics();
      if (page === 'capture' && !controlsStatus) refreshControls();
      if (page === 'devices' && !devicesStatus) refreshDevices();
      if (page === 'controls' && !controlsStatus) refreshControls();
      if (page === 'screens' && !screensStatus) refreshScreens();
      if (page === 'customization' && !customizationStatus) refreshCustomization();
    } else {
      // Hidden, the theme's colours are still kept current: the Bracer button and the arm's
      // buttons take theirs from this page.
      applyTheme();
    }
  }
  // On the PC, a state pushed from the headset must not rebuild the form under a field being
  // typed in: it is applied when the field loses focus. Only a field typed in: a slider or switch
  // keeps the focus after it is used, and its own change must show at once.
  let typingDeferred = false;
  const TYPED = new Set(['text', 'search', 'number', 'password', 'email', 'url', 'tel']);
  function deferForTyping() {
    const active = document.activeElement;
    if (!window.FrameWorkDesktop || !active || active.tagName !== 'INPUT' || !panel.contains?.(active)) return false;
    if (!TYPED.has(String(active.type || 'text').toLowerCase())) return false;
    if (!typingDeferred) {
      typingDeferred = true;
      active.addEventListener('blur', () => { typingDeferred = false; if (visible && !stopped) setTimeout(render, 0); }, {once:true});
    }
    return true;
  }
  function toggleMenu() {
    if (visible) { hide(); return false; }
    // In the headset, the rail alone: the panel slides out once a module is chosen.
    if (railFirst) { if (panelSlide) stopSlide(); moduleClosed = true; }
    visible = true; page = snapshot ? firstPage() : 'home'; error = ''; render();
    if (!moduleClosed) {
      if (page === 'cooling') refreshCooling();
      if (page === 'diagnostics') refreshDiagnostics();
      if (page === 'devices') refreshDevices();
      if (page === 'controls') refreshControls();
      if (page === 'customization') refreshCustomization();
    }
    refreshStrip(true);
    call('get_state').then(r => { if (r.ok) receiveState(r.value);
      else setError(r.error || 'Could not refresh panel'); });
    call('menu_state', {open:true});
    return true;
  }
  function hide() {
    onPointerCancel();
    visible = false; layoutUnlocked = false; selected = null; edit = null; folderEditId = ''; folderEditName = '';
    removeFolderId = ''; exitConfirm = false; wristResetConfirm = false; repairConfirm = false; backupConfirm = false; backupNote = '';
    themePreview = ''; themeDraft = null; themeDeleteConfirm = '';
    themeModalOpen = false; themeColorKey = ''; movieDropdownOpen = false; moviePreviewId = ''; movieModalOpen = false; splashPreview = false; splashOpen = ''; splashRemoveConfirm = false;
    movieRemoveConfirm = ''; renderHeld = false; renderPending = false;
    stopDeviceScan(); forgetConfirm = null;
    render(); call('menu_state', {open:false});
  }
  // A headset menu closes when its page is hidden. The PC window's pages do not: Chromium reports
  // them hidden while the window is minimized or the screen sleeps, nothing showed them again, and
  // Frame Controls and the VR Preview stayed blank. The window says when they show (desktopVisibility).
  function onVisibilityChange() {
    if (!window.frameworkPanel && !window.FrameWorkDesktop && document.visibilityState === 'hidden' && visible) hide();
  }

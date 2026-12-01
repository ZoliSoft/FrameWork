  async function refreshCustomization() {
    if (customizationLoading || !visible || page !== 'customization' || !customizationEnabled()) return;
    refreshAppearance(); refreshSplash();
    customizationLoading = true;
    const reply = await call('customization_status');
    customizationLoading = false;
    if (!visible || page !== 'customization') return;
    customizationStatus = reply.ok ? reply.value : {error:reply.error || 'Customization unavailable'};
    if (reply.ok) {
      const selection = customizationStatus.selection || {};
      movieChoice = customizationStatus.movies?.find(m => selection.id !== '0' ? m.item_id === selection.id :
        m.source !== 'Owned' && m.steam_url === selection.path)?.id || 'default';
    }
    renderSoon();
  }
  function coolingConfig() { return snapshot?.config?.modules?.cooling || {profile:'stock'}; }
  function fanPercent(pwm, maximum = 98) { return Math.round(pwm * 100 / maximum) + '%'; }
  async function refreshCooling() {
    if (coolingLoading || !visible || page !== 'cooling' || !coolingEnabled()) return;
    coolingLoading = true;
    const reply = await call('cooling_status');
    coolingLoading = false;
    if (!visible || page !== 'cooling') return;
    coolingStatus = reply.ok ? reply.value : {error:reply.error || 'Readings unavailable'};
    if (!replyChanged('cooling', coolingStatus) && (coolingLiveElement?.isConnected || coolingStatus.error)) return;
    if (coolingLiveElement && !coolingStatus.error) coolingLiveElement.replaceChildren(...coolingLive(coolingStatus));
    else renderSoon();
  }
  async function refreshDiagnostics() {
    if (diagnosticsLoading || !visible || page !== 'diagnostics' || !diagnosticsEnabled()) return;
    diagnosticsLoading = true;
    const reply = await call('diagnostics_status');
    diagnosticsLoading = false;
    if (!visible || page !== 'diagnostics') return;
    diagnosticsStatus = reply.ok ? reply.value : {error:reply.error || 'Readings unavailable'};
    updateDiagnosticsTime();
    if (diagnosticsElement) diagnosticsElement.replaceChildren(...diagnosticCards(diagnosticsStatus));
    else render();
  }
  function updateDiagnosticsTime() {
    if (diagnosticsTimeElement) diagnosticsTimeElement.textContent = diagnosticsStatus?.sampled_at ?
      `Updated: ${new Date(diagnosticsStatus.sampled_at * 1000).toLocaleTimeString()}` : '';
  }
  async function refreshTweaks() {
    if (tweaksLoading || !visible || !['tweaks','manage'].includes(page) || (page==='tweaks' && !tweaksEnabled())) return;
    tweaksLoading = true;
    let reply = await call(page==='manage'?'settings_status':'tweaks_status');
    if(!reply.ok && page==='manage' && /unknown.*action/i.test(reply.error||''))reply=await call('tweaks_status');
    tweaksLoading = false;
    if (!visible || !['tweaks','manage'].includes(page)) return;
    tweaksStatus = reply.ok ? reply.value : {error:reply.error || 'Tweaks unavailable'};
    if (replyChanged('tweaks', tweaksStatus)) renderSoon();
  }
  // Whether this view draws the Command Bar (the Visor's own Panel and the PC's settings pane never do).
  function stripShown() {
    return !desktopControls && !visorPanelView && stripEnabled() && !!snapshot &&
      ((page !== 'bracer' && page !== 'visor' && page !== 'arrangement') || visorBarView);
  }
  // The bar's status is read only where something shows it: the bar, or the Visor map's clock and battery.
  function stripUsed() { return stripShown() || page === 'visor'; }
  async function refreshStrip(fresh = false) {
    if (stripLoading || !visible || !stripEnabled() || frameOffline || !stripUsed()) return;
    stripLoading = true;
    const reply = await call('strip_status', {fresh});
    stripLoading = false;
    if (!visible) return;
    if (reply.ok && (replyChanged('strip', reply.value) || (stripShown() && !stripElement?.isConnected))) { stripStatus = reply.value; updateStrip(); }
  }
  // Only the strip changes on its own refresh, so the page below keeps its scroll and edits.
  function updateStrip() {
    if (renderHeld && visible) { renderPending = true; return; }  // a slider is being dragged
    // Where no bar is drawn, a whole-page rebuild only for the Visor map, which shows its clock and
    // battery; anywhere else the status waits for the bar to be shown. (Rebuilding on every poll
    // replaced the page under the pointer every few seconds.)
    if (!stripElement?.isConnected || !visible) {
      if (!visible || stripShown() || (page === 'visor' && replyChanged('visorMapStrip',
        [stripStatus?.battery?.percent, stripStatus?.clock?.hour24, stripStatus?.clock?.zone]))) render();
      return;
    }
    patchStrip(stripElement, renderStrip());
    watchBar();
    if (bodyElement?.isConnected) reportLayout(bodyElement, looseStripNow);
  }
  // The bar showing takes a fresh build's state: unchanged buttons and tabs stay as drawn.
  function patchStrip(shown, fresh) {
    if (shown.className !== fresh.className) shown.className = fresh.className;
    for (const [name, value] of Object.entries(fresh.fwVars || {})) setVar(shown, name, value);
    shown.fwVars = fresh.fwVars;
    const moved = morphChildren(shown, Array.from(fresh.children));
    clockElement = moved.get(clockElement) || clockElement;
    speakerButton = moved.get(speakerButton) || speakerButton;
    return shown;
  }
  // A strip control uses the same validated action as its page, then rereads the strip and,
  // when that page is open, the page too.
  async function stripAction(name, act, arg) {
    stripBusy = name; updateStrip();
    const reply = await call(act, arg);
    if (!reply.ok) setError(reply.error || 'Action failed');
    stripBusy = '';
    if (reply.ok && act === 'strip_action' && reply.value) {
      stripStatus = reply.value;
      updateStrip();
    } else refreshStrip(true);
    if (page === 'devices') refreshDevices();
    if (page === 'tweaks' || page === 'capture') refreshTweaks();
  }
  function openPage(target) {
    if (!['home','cooling','diagnostics','devices','controls','screens','customization','capture','tweaks','manage','accessibility'].includes(target)) return;
    desktopPanelSetup = false;
    leavePage(); page = target; setModuleClosed(false); error = ''; exitConfirm = false; wristResetConfirm = false; render();
    if (target === 'manage') refreshTweaks();
    // The PC app answers its own capture service (pc_monitors_*); the headset asks through the Frame.
    if (target === 'screens' && !desktopControls) refreshMonitorService();
    if (target === 'cooling') refreshCooling();
    if (target === 'diagnostics') refreshDiagnostics();
    if (target === 'tweaks') { refreshTweaks(); refreshControls(); }
    if (target === 'devices') refreshDevices();
    if (target === 'controls') refreshControls();
    if (target === 'screens') refreshScreens();
    if (target === 'customization') refreshCustomization();
    if (target === 'capture') { refreshControls(); refreshTweaks(); }  // screenshots; the PC's Desktop Capture
  }

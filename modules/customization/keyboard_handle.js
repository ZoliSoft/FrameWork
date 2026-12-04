// SteamVR mounts the keyboard and its move handle as siblings. Scale only the handle's
// transform about the keyboard's origin so its bar and its laser target move together.
(config => {
  const key = '__frameworkKeyboardHandle';
  const existing = window[key];
  if (existing && config?.baseWidth === existing.baseWidth) return;
  existing?.stop();
  delete window[key];
  const baseWidth = config?.baseWidth;
  if (!(baseWidth >= .1 && baseWidth <= 3)) return;

  const overlayKey = 'valve.steam.gamepadui.keyboard';
  let transform, original, applied, overlay, timer, scanPending = false;
  // SteamVR assigns a standalone overlay keyboard focus when its laser button is pressed.
  // Ask Steam to forward keyboard input from the grip to the overlay that opened it.
  let forwardedGrip, forwardedOwner;
  function forward(owner) {
    const api = window.VRHTML?.VROverlay;
    if (!api?.SetKeyboardForwarding || !owner || owner === 'framework.keyboard.sizing') return;
    const grip = api.FindOverlay('framework.keyboard.sizing'), target = api.FindOverlay(owner);
    if (!grip || !target || (grip === forwardedGrip && target === forwardedOwner)) return;
    api.SetKeyboardForwarding(grip, target);
    forwardedGrip = grip; forwardedOwner = target;
  }
  const vector = text => {
    const values = text?.trim().split(/\s+/).map(Number);
    return values?.length === 3 && values.every(Number.isFinite) ? values : null;
  };
  function restore() {
    clearInterval(timer);
    if (transform && applied) {
      for (const name of ['scale', 'translation'])
        if (transform.getAttribute(name) === applied[name]) transform.setAttribute(name, original[name]);
      window.forceLayoutUpdate?.();
    }
    transform = original = applied = overlay = null;
  }
  function update() {
    if (!transform?.isConnected) { restore(); return; }
    try {
      const api = VRHTML.VROverlay;
      forward(window.DashboardStore?.m_sKeyboardOverlayKey);
      overlay ||= api.FindOverlay(overlayKey);
      const width = api.GetWidthInMeters(overlay);
      const ratio = width / baseWidth;
      if (!(ratio >= .49 && ratio <= 2.01)) return;
      const next = {};
      for (const name of ['scale', 'translation']) {
        const value = transform.getAttribute(name);
        if (value !== applied?.[name]) original[name] = value; // Steam re-mounted or repositioned it.
        const coords = vector(original[name]);
        if (!coords) return;
        // Steam has already placed the bar under the keys for this keyboard mode. Scale
        // its complete offset and hit target together. A fixed gap in metres leaves the
        // bar too far away at 50% and too close at 200%.
        next[name] = ratio === 1 ? original[name] : coords.map(v => +(v * ratio).toFixed(6)).join(' ');
      }
      if (Object.keys(next).some(name => transform.getAttribute(name) !== next[name])) {
        for (const name of Object.keys(next)) transform.setAttribute(name, next[name]);
        window.forceLayoutUpdate?.();
      }
      applied = next;
    } catch (_) { overlay = null; }
  }
  function scan() {
    scanPending = false;
    if (transform?.isConnected) return;
    restore();
    for (const mount of document.querySelectorAll('[vsg-type="mountedscenegraph"]')) {
      let id;
      try { id = mount.buildNode?.({}, mount)?.[1]?.properties?.mountable_id; } catch (_) { continue; }
      if (id !== 'system.standalone::' + overlayKey) continue;
      const sibling = mount.parentElement?.nextElementSibling;
      if (sibling?.tagName !== 'VSG-TRANSFORM' || !sibling.querySelector('[class*="GrabHandleBar"]')) continue;
      transform = sibling;
      original = {};
      update();
      timer = setInterval(update, 40);
      break;
    }
  }
  const relevant = '[vsg-type="mountedscenegraph"], [class*="GrabHandleBar"]';
  const observer = new MutationObserver(records => {
    if (transform?.isConnected || scanPending) return;
    if (!transform && !records.some(record => Array.from(record.addedNodes).some(
      node => node.matches?.(relevant) || node.querySelector?.(relevant)))) return;
    scanPending = true;
    queueMicrotask(() => { if (window[key] === state) scan(); });
  });
  observer.observe(document.body, {childList:true, subtree:true});
  const state = window[key] = {baseWidth, stop() {
    observer.disconnect();
    restore();
    if (forwardedGrip) {
      try { VRHTML.VROverlay.SetKeyboardForwarding(forwardedGrip, null); } catch (_) {}
    }
  }};
  scan();
})

/* FrameWork Dock Folders module: Steam taskbar context.
 * No modifications to Valve bundles or React internals. Never reparent native icons.
 */
(() => {
  'use strict';
  if (window.FrameWorkBar && typeof window.FrameWorkBar.dispose === 'function') {
    window.FrameWorkBar.dispose();
  }
  const owned = new Set();
  const hidden = new Map();
  const callbacks = new Map();
  const candidates = new Map();
  const protectedLabels = new Set(['home', 'library', 'steam', 'quick access', 'settings',
    'search', 'desktop', 'notifications', 'power', 'friends', 'downloads', 'store']);
  // Tab names Computer Streaming gives the connected PC's tabs (see describe()).
  const STREAM_TABS = ['Desktop', 'Library', 'Settings', 'Steam'];
  let sequence = 0, stopped = false, timer = 0, observer = null, watchdog = 0;
  let lease = Date.now(), root = null, appStrip = null, mountedMenu = null;
  let current = { enabled: true, hide_grouped_icons: false, folders: [] };
  let armed = null, armUntil = 0, lastReport = '', lastError = '', verified = new Set(), ambiguous = new Set();
  let aliases = {};
  let programIcons = {};
  let programNames = [];
  let themeColors = {};
  let menuOpen = false;
  let audioContext = null;
  function playToggleSound(opening) {
    if (current.sound_enabled === false) return;
    const Audio = window.AudioContext || window.webkitAudioContext;
    if (!Audio) return;
    try {
      if (!audioContext) audioContext = new Audio();
      audioContext.resume?.().catch?.(() => {});
      const start = audioContext.currentTime;
      (opening ? [520, 700] : [560, 390]).forEach((frequency, index) => {
        const oscillator = audioContext.createOscillator();
        const gain = audioContext.createGain();
        const at = start + index * 0.055;
        oscillator.type = 'sine'; oscillator.frequency.value = frequency;
        gain.gain.setValueAtTime(0.0001, at);
        gain.gain.exponentialRampToValueAtTime(0.028, at + 0.012);
        gain.gain.exponentialRampToValueAtTime(0.0001, at + 0.095);
        oscillator.connect(gain); gain.connect(audioContext.destination);
        oscillator.start(at); oscillator.stop(at + 0.1);
      });
    } catch (_) { /* Sound is optional when the dashboard cannot play it. */ }
  }
  const CSS = `
    .fw-bar-button{flex:none;align-self:center;box-sizing:border-box;margin:0 3px;
    min-width:44px;width:44px;height:48px;border:0;border-radius:9px;
    --fw-puzzle-off:var(--fw-theme-inactive,#8793a2);--fw-puzzle-on:var(--fw-theme-accent,#a675ff);
    background:transparent;color:#fff;font:600 23px sans-serif;
    cursor:pointer;display:flex;align-items:center;justify-content:center;
    position:relative;z-index:99999;}
    .fw-bar-button:hover{background:rgba(79,137,174,.3)}
    .fw-bar-button:focus-visible{outline:2px solid var(--fw-puzzle-on)}
    /* The icon's role colours (framework/app_icon.py): grey when off, the theme's when on. */
    .fw-bar-button{--fw-icon-face:#17283b;--fw-icon-blue:var(--fw-puzzle-off);--fw-icon-accent:var(--fw-puzzle-off);
      --fw-icon-edge:var(--fw-theme-inactive-edge,#aab3bf);--fw-icon-background:var(--fw-theme-surface-raised,#101c2b)}
    .fw-bar-button[aria-pressed="true"]{--fw-icon-blue:var(--fw-theme-blue,#30b9ff);--fw-icon-accent:var(--fw-theme-accent,#9d66ff);
      --fw-icon-edge:var(--fw-theme-accent-edge,#dfcaff)}
    .fw-bar-button[aria-pressed="true"] .fw-bar-logo{filter:drop-shadow(0 0 5px var(--fw-puzzle-on))}
    .fw-bar-logo{width:36px;height:36px;display:block}
  `;
  function addOwn(node) { node.dataset.framework = '1'; owned.add(node); return node; }
  const style = addOwn(document.createElement('style'));
  style.textContent = CSS;
  (document.head || document.documentElement).appendChild(style);
  function call(action, arg = {}) {
    return new Promise(resolve => {
      if (stopped || typeof window.frameworkCall !== 'function') { resolve({ok:false,error:'CDP unavailable'}); return; }
      const id = ++sequence;
      callbacks.set(id, resolve);
      try { window.frameworkCall(JSON.stringify({id, action, arg})); }
      catch (e) { callbacks.delete(id); resolve({ok:false,error:String(e)}); }
      setTimeout(() => { if (callbacks.has(id)) { callbacks.delete(id); resolve({ok:false,error:'timeout'}); } }, 6000);
    });
  }
  function receive(id, message) {
    const cb = callbacks.get(id);
    if (cb) { callbacks.delete(id); cb(message); }
  }
  function getRoot() {
    // Same independent mount landmark Framey uses; fail closed if Valve changes it.
    let el = document.querySelector('img.avatar');
    while (el && el.getBoundingClientRect().width < 200) el = el.parentElement;
    if (!el || el === document.body || el.children.length < 2 || !el.isConnected) return null;
    return el;
  }
  function getAppStrip(mount) {
    // On the tested Frame the running apps are a separate left-hand sibling of
    // the avatar-side mount. Require one plausible app strip or discover nothing.
    if (!mount || !mount.parentElement) return null;
    const edge = mount.getBoundingClientRect().left;
    const matches = Array.from(mount.parentElement.children).filter(el => {
      if (el === mount || el.hasAttribute('data-framework')) return false;
      const r = el.getBoundingClientRect();
      return r.width >= 80 && r.height >= 50 && r.right <= edge + 2 &&
        el.querySelectorAll('[role="button"]').length >= 1 &&
        (el.querySelectorAll('img').length >= 1 ||
         Array.from(el.querySelectorAll('[role="button"]')).some(node=>Number.isSafeInteger(tabInfo(node).tabId)));
    });
    return matches.length === 1 ? matches[0] : null;
  }
  function describe(node, img) {
    if (img) {
      try {
        const url = new URL(img.getAttribute('src') || '', document.baseURI);
        if (url.pathname === '/overlays/thumbnail') {
          // Steam's running-overlay thumbnails share a path and differ by the
          // stable `key` parameter. Ignore the changing `cachebust` parameter.
          const overlay = url.searchParams.get('key') || '';
          if (!overlay || overlay.length > 240 || /[\x00-\x1f\x7f]/.test(overlay)) return null;
          const parts = overlay.split(/[.:/]/).filter(Boolean);
          const label = tabName(node) || (parts.slice(-2).join(' ') || overlay)
            .replace(/([a-z])([A-Z])/g, '$1 $2').replace(/[-_]+/g, ' ').trim().slice(0, 100);
          return { key:'overlay:' + overlay, label:label || 'Running overlay',
            icon:'/overlays/thumbnail?key=' + encodeURIComponent(overlay) };
        }
      } catch (_) { return null; }
    }
    // A launched program's window (gamescope) often has no thumbnail; Steam then draws a
    // placeholder glyph. Identify it by the overlay key in its tab instead.
    const tab = tabInfo(node);
    if (!img && tab.name && /^gamescope\.[A-Za-z0-9._-]{1,200}$/.test(tab.overlay))
      return { key:'overlay:' + tab.overlay, label:tab.name, icon:'' };
    // Computer Streaming adds the connected PC's tabs to the bar with no thumbnail or
    // overlay: Desktop, Library and Settings (Steam builds before November 2026: Desktop
    // and Steam). Steam numbers them as one run of consecutive tab and frame IDs, apart
    // from the Frame's own tabs, so a tab is the PC's only when it is part of such a run
    // with another of these names. Keys stay stable across streaming reconnects (the
    // numeric IDs change); 'stream:desktop' keeps Desktop tiles saved before the update.
    // Stable SteamVR (December 2026) gives each of the PC's monitors its own tab beside Steam:
    // Desktop 1, Desktop 2… Desktop 1 keeps the plain Desktop key, so its saved tiles carry over.
    const streamParts = name => {
      const m = /^(.+?)(?: ([1-9][0-9]?))?$/.exec(String(name || ''));
      return m && STREAM_TABS.includes(m[1]) ? {base:m[1], number:m[2] ? Number(m[2]) : 0} : null;
    };
    const streamName = name => !!streamParts(name);
    const plain = info => streamName(info.name) && !info.overlay &&
      Number.isSafeInteger(info.tabId) && Number.isSafeInteger(info.frameId);
    if (!img && plain(tab) && appStrip) {
      const others = Array.from(appStrip.querySelectorAll('[role="button"]'))
        .filter(el => el !== node).map(tabInfo).filter(plain);
      const run = [tab];
      for (let grown = true; grown;) {
        grown = false;
        for (const other of others) {
          if (run.includes(other)) continue;
          if (run.some(member => Math.abs(member.tabId - other.tabId) === 1 &&
                                 Math.abs(member.frameId - other.frameId) === 1)) {
            run.push(other); grown = true;
          }
        }
      }
      if (run.some(member => member.name !== tab.name)) {
        const {base, number} = streamParts(tab.name), shown = base === 'Steam' ? 'Library' : base;
        return {key:'stream:' + shown.toLowerCase() + (number > 1 ? '-' + number : ''),
          label:'PC ' + shown + (number ? ' ' + number : ''), icon:''};
      }
    }
    const lookup = (el) => el && (el.getAttribute('aria-label') || el.getAttribute('title') ||
      el.getAttribute('data-tooltip-text') || el.getAttribute('data-tooltip') || '');
    let label = lookup(node) || lookup(img) || (img && img.getAttribute('alt')) || '';
    if (!label && node) {
      const descendant = node.querySelector('[aria-label],[title]');
      label = lookup(descendant);
    }
    label = String(label || '').replace(/\s+/g, ' ').trim().slice(0, 100);
    let icon = '';
    if (img) {
      const s = img.getAttribute('src') || '';
      // A URL with a session-bound query token should not be used as a persisted ID.
      if (s.length < 400 && !s.startsWith('data:') && !s.startsWith('blob:')) icon = s.split('?')[0];
    }
    if (!icon && node && window.getComputedStyle) {
      // Some utility icons (including Framey's own button) are CSS backgrounds.
      const bg = window.getComputedStyle(node).backgroundImage || '';
      const match = /^url\(["']?([^"')]+)["']?\)$/.exec(bg);
      if (match && match[1].length < 400 && !/^(data:|blob:)/.test(match[1])) {
        icon = match[1].split('?')[0];
      }
    }
    if (!label && icon) {
      const file = icon.split('/').pop() || '';
      try { label = decodeURIComponent(file).replace(/\.(png|svg|jpg|webp)$/i, '').replace(/[-_]/g, ' ').slice(0, 100); } catch (_) { label = file.slice(0, 100); }
    }
    if (!label || /^avatar$|^framework$/i.test(label) || protectedLabels.has(label.toLowerCase())) return null;
    const key = label.toLowerCase() !== 'icon' ? 'label:' + label.toLowerCase() : 'icon:' + icon;
    if (key.length > 512 || key === 'icon:') return null;
    return { key, label, icon: icon.startsWith('/') && !icon.startsWith('//') ? icon : '' };
  }
  function tabInfo(node) {
    // Steam's bar item component carries its tab ({display_name, icon:{overlay}}); the
    // visible DOM has no title. Read-only and best effort.
    try {
      const fiberKey = Object.keys(node).find(k => k.startsWith('__reactFiber'));
      let fiber = fiberKey && node[fiberKey];
      for (let i = 0; fiber && i < 14; i++, fiber = fiber.return) {
        const tab = fiber.memoizedProps?.tab;
        if (!tab || typeof tab !== 'object') continue;
        const name = typeof tab.display_name === 'string' ? tab.display_name.replace(/\s+/g, ' ').trim().slice(0, 100) : '';
        const overlay = typeof tab.icon?.overlay === 'string' ? tab.icon.overlay : '';
        return {name, overlay, tabId:tab.tab_id, frameId:tab.associated_frame_id};
      }
    } catch (_) {}
    return {name:'', overlay:''};
  }
  function tabName(node) { return tabInfo(node).name; }
  // SteamVR's own tray buttons that the Control Strip can carry, found by the tooltip Steam
  // gives them (not by build-specific class names or positions).
  const TRAY = {room_view: t => t === 'Toggle Room View', playspace: t => t === 'Playspace Menu',
                streaming: t => t === 'Streaming Status' || t === 'VR Streaming Ready' ||
                  t === 'No Streaming Hosts' || /^Streaming (from|to) /.test(t)};
  // `trayItems`: which items the Command Bar shows; only those are hidden from Steam's bar.
  let trayHide = false, lastTray = '', trayItems = {};
  function trayProps(node) {
    try {
      const fiberKey = Object.keys(node).find(k => k.startsWith('__reactFiber'));
      let fiber = fiberKey && node[fiberKey];
      let found = null;
      for (let i = 0; fiber && i < 10; i++, fiber = fiber.return) {
        const props = fiber.memoizedProps || {};
        if (typeof props.tooltip === 'string') found = found || {tooltip:props.tooltip, active:false};
        if (found && props.active === true) found.active = true;
      }
      return found;
    } catch (_) { return null; }
  }
  function trayButtons() {
    const out = {};
    for (const node of document.querySelectorAll('[role="button"],button,.VRDashboardBarSmallButton')) {
      if (node.closest('[data-framework]')) continue;
      const props = trayProps(node);
      if (!props) continue;
      for (const [name, match] of Object.entries(TRAY))
        if (!out[name] && match(props.tooltip)) out[name] = {node, ...props};
    }
    return out;
  }
  // The button's own icon as plain shapes (path data and fill rule only), so the Control
  // Strip can draw SteamVR's original icon, in its current state, in FrameWork's colours.
  function trayIcon(node) {
    const svg = node.querySelector('svg');
    if (!svg || svg.getAttribute('viewBox') !== '0 0 36 36') return [];
    return Array.from(svg.querySelectorAll('path')).slice(0, 8).map(path => ({
      d:String(path.getAttribute('d') || '').slice(0, 6000),
      evenodd:path.getAttribute('fill-rule') === 'evenodd'})).filter(path => path.d);
  }
  function reportTray(found, icons = systemIcons()) {
    const report = {};
    // Steam's clock format, so the Command Bar's clock reads the same (12 or 24 hours).
    if (icons.clock) report.clock = {hour24:!/[ap]\.?\s*m\.?/i.test(icons.clock.text)};
    for (const name of Object.keys(TRAY)) {
      const item = found[name];
      report[name] = item ? {present:true, active:item.active, icon:trayIcon(item.node),
        label:name === 'streaming' ? item.tooltip.slice(0, 80) : ''} : {present:false, active:false, label:'', icon:[]};
    }
    const data = JSON.stringify(report);
    if (data !== lastTray) { lastTray = data; call('tray', report); }
  }
  function showTarget(node) {
    const previous = hidden.get(node);
    if (!previous) return;
    if (previous.value) node.style.setProperty('display', previous.value, previous.priority);
    else node.style.removeProperty('display');
    hidden.delete(node);
    node.removeAttribute('data-framework-hidden');
  }
  // Steam's clock and the status icons under it (battery, Wi-Fi, volume, and the notification
  // bell it shows while notifications are unviewed), all inside its Quick Access button, which
  // the Command Bar replaces. Icons are found by what Steam says they open, or for volume by its
  // speaker drawing; the clock by its time. `menu` (not enumerable) is the button itself.
  // Steam redraws these from time to time, so each is found in layers: what Steam says it is,
  // then its drawing, then by elimination (one unrecognised icon where one is missing).
  // `unknown` (not enumerable) holds icons none of these matched.
  const CLOCK_TEXT = /^\d{1,2}[:.]\d{2}(\s*[ap]\.?\s*m\.?)?$/i;
  const ICON_WORDS = [['battery', /power|battery/i], ['wifi', /internet|wi-?fi|network|ethernet/i],
    ['notifications', /notification/i], ['audio', /volume|audio|sound|speaker|mute/i]];
  const STATUS_ICONS = ['audio', 'battery', 'wifi'];
  // The speaker's body starts near (14.15, 6) in Steam's 36-unit box; the waves after it come
  // and go with the volume. Seen as "M14.16 6L5.11 13.4…" and, from late 2026, "M14.15 6.00818…".
  function speakerDrawing(svg) {
    return Array.from(svg.querySelectorAll('path')).some(path => {
      const m = /^M\s*(-?\d*\.?\d+)[\s,]+(-?\d*\.?\d+)/.exec(String(path.getAttribute('d') || ''));
      return !!m && Math.abs(Number(m[1]) - 14.15) < 0.25 && Math.abs(Number(m[2]) - 6) < 0.25;
    });
  }
  function iconWords(holder) {
    let words = '';
    try {
      if (typeof holder.getAttribute === 'function') words += ' ' + (holder.getAttribute('aria-label') || '');
      const fiberKey = Object.keys(holder).find(k => k.startsWith('__reactFiber'));
      let fiber = fiberKey && holder[fiberKey];
      for (let i = 0; fiber && i < 3; i++, fiber = fiber.return) {
        const props = fiber.memoizedProps || {};
        for (const key of ['description', 'aria-label'])
          if (typeof props[key] === 'string') words += ' ' + props[key];
      }
    } catch (_) {}
    return words;
  }
  function iconName(holder, svg) {
    const words = iconWords(holder);
    for (const [name, pattern] of ICON_WORDS) if (pattern.test(words)) return name;
    return speakerDrawing(svg) ? 'audio' : '';
  }
  function quickAccessButton() {
    for (const node of document.querySelectorAll('[role="button"],button,.Panel.Focusable')) {
      if (node.closest('[data-framework]')) continue;
      if (trayProps(node)?.tooltip === 'Quick Access Menu') return node;
    }
    return null;
  }
  function systemIcons() {
    const out = {};
    const unknown = [];
    Object.defineProperty(out, 'unknown', {value:unknown});
    try {
      // Current Steam builds can give VR audio its own multi-channel popup.
      // Keep the older Quick Access speaker-path detection below as well.
      for(const node of document.querySelectorAll('[role="button"],button,.Panel.Focusable')){
        if(node.closest('[data-framework]'))continue;
        const tooltip=trayProps(node)?.tooltip||'';
        if(/^(Volume|Audio|Audio Settings|Sound Settings)$/i.test(tooltip)&&node.querySelector('svg')){
          out.audio={node};break;
        }
      }
      const menu = quickAccessButton();
      if (!menu) return out;
      Object.defineProperty(out, 'menu', {value:menu});
      for (const el of menu.querySelectorAll('div,span')) {
        const own = Array.from(el.childNodes).filter(n => n.nodeType === 3).map(n => n.textContent).join('').trim();
        if (CLOCK_TEXT.test(own)) { out.clock = {node:el, text:own}; break; }
      }
      for (const svg of menu.querySelectorAll('svg')) {
        const holder = svg.parentElement;
        if (!holder || holder === menu) continue;
        const name = iconName(holder, svg);
        if (name && !out[name]) out[name] = {node:holder};
        else if (!name && !unknown.some(item => item.node === holder)) unknown.push({node:holder, svg});
      }
      // Steam redrew one of its status icons and nothing else identifies it: with exactly one
      // unrecognised icon and exactly one status icon missing, they are the same icon.
      const missing = STATUS_ICONS.filter(name => !out[name]);
      if (unknown.length === 1 && missing.length === 1) {
        out[missing[0]] = {node:unknown[0].node, inferred:true};
        unknown.length = 0;
      }
    } catch (_) {}
    return out;
  }
  // Whether everything the Quick Access button shows (text and icons) is hidden by FrameWork.
  function paneEmpty(menu) {
    const hiddenIn = el => { for (let e = el; e && e !== menu; e = e.parentElement)
      if (e.hasAttribute && e.hasAttribute('data-framework-hidden')) return true; return false; };
    const walker = document.createTreeWalker(menu, NodeFilter.SHOW_TEXT);
    for (let n = walker.nextNode(); n; n = walker.nextNode())
      if (n.textContent.trim() && !hiddenIn(n.parentElement)) return false;
    for (const svg of menu.querySelectorAll('svg')) if (!hiddenIn(svg)) return false;
    return true;
  }
  function hideTray(found, icons = systemIcons()) {
    const active = trayHide && mountedMenu && mountedMenu.isConnected;
    for (const [name, item] of [...Object.entries(found), ...Object.entries(icons)]) {
      if (active && trayItems[name] !== false) hideTarget(item.node);
      else showTarget(item.node);
    }
    // With the clock and every icon in it carried by the Command Bar, Steam's Quick Access
    // button is an empty space on the taskbar, so it is hidden too. Switching any of them off
    // the bar, or turning hiding off, brings it back.
    if (icons.menu) {
      if (active && paneEmpty(icons.menu)) hideTarget(icons.menu); else showTarget(icons.menu);
    }
    reportDrift(active, icons);
  }
  // With everything in the Quick Access button carried by the Command Bar, it should be hidden.
  // When it is not, Steam has drawn something none of the layers above recognise: say what is
  // left (drawing and text prefixes only), once per change, for FrameWork's log. Icons found by
  // elimination are named too, so the next release can recognise them directly.
  const QUICK_ACCESS_ITEMS = ['clock', 'battery', 'wifi', 'audio', 'notifications'];
  let lastDrift = '';
  function reportDrift(active, icons) {
    const left = [], inferred = [];
    if (active && icons.menu && QUICK_ACCESS_ITEMS.every(name => trayItems[name] !== false) && !paneEmpty(icons.menu)) {
      for (const item of icons.unknown || []) {
        const d = item.svg.querySelectorAll('path')[0]?.getAttribute('d');
        left.push('icon ' + String(d || '').slice(0, 24));
      }
      if (!icons.clock) left.push('no clock found');
    }
    for (const [name, item] of Object.entries(icons))
      if (item.inferred) inferred.push(name + ' ' + String(item.node.querySelector?.('path')?.getAttribute('d') || '').slice(0, 24));
    const data = JSON.stringify([left, inferred]);
    if (data === lastDrift) return;
    lastDrift = data;
    if (left.length || inferred.length) call('tray_drift', {left:left.slice(0, 8), inferred:inferred.slice(0, 4)});
  }
  // Press a tray button for the Control Strip. A hidden button is shown for the click so
  // Steam's handler (and any popup it anchors to the button) behaves as if pressed in place.
  function pressTray(name) {
    if (!TRAY[name]) return false;
    const item = trayButtons()[name];
    if (!item || !item.node.isConnected) return false;
    showTarget(item.node);
    try { item.node.click(); } catch (e) { lastError = String(e); return false; }
    setTimeout(() => schedule(), name === 'room_view' ? 300 : 900);
    return true;
  }
  function candidateNode(start, bar) {
    if (!start || !bar || (start.closest && start.closest('[data-framework]'))) return null;
    let el = start;
    let selected = null;
    while (el && el !== bar) {
      if (el.matches && el.matches('button,a,[role="button"]')) { selected = el; break; }
      el = el.parentElement;
    }
    if (!selected) {
      el = start;
      while (el && el !== bar) {
        if (el.nodeType !== 1) break;
        const r = el.getBoundingClientRect();
        if (r.width >= 28 && r.width <= 125 && r.height >= 25 && r.height <= 110) selected = el;
        if (selected && el.parentElement === bar) break;
        el = el.parentElement;
      }
    }
    if (!selected || selected === bar || selected.closest('[data-framework]')) return null;
    const rect = selected.getBoundingClientRect();
    if (rect.width > 150 || rect.height > 115) return null;
    return selected;
  }
  function restoreAll() {
    for (const [element, previous] of hidden) {
      try {
        if (element && element.style) {
          if (previous.value) element.style.setProperty('display', previous.value, previous.priority);
          else element.style.removeProperty('display');
          element.removeAttribute('data-framework-hidden');
        }
      } catch (_) {}
    }
    hidden.clear();
  }
  function scan() {
    if (stopped) return;
    restoreAll(); // Scan the real taskbar, including previously grouped windows.
    removeOwnedButtons(); // Our program icons must not be mistaken for Steam's own images.
    root = getRoot();
    appStrip = getAppStrip(root);
    candidates.clear();
    if (!appStrip) {
      if (lastReport !== '[]') { lastReport = '[]'; call('report', {candidates:[]}); }
      render();
      return;
    }
    const entries = Array.from(appStrip.querySelectorAll('img,button,[role="button"],a,[title],[aria-label],[style*="background-image"]')).slice(0, 180);
    const duplicates = new Set();
    for (const entry of entries) {
      if (entry.closest('[data-framework]') || entry.matches('img.avatar')) continue;
      const target = candidateNode(entry, appStrip);
      if (!target || target.contains(document.querySelector('img.avatar'))) continue;
      const img = entry.matches('img') ? entry : target.querySelector('img');
      const item = describe(target, img);
      if (!item) continue;
      if (candidates.has(item.key)) {
        if (candidates.get(item.key).target !== target) duplicates.add(item.key);
        continue;
      }
      candidates.set(item.key, { ...item, target });
    }
    // Never group an ambiguous label that matches more than one real element.
    for (const key of duplicates) candidates.delete(key);
    ambiguous = duplicates;
    const report = Array.from(candidates.values()).slice(0, 96).map(x => ({key:x.key,label:x.label,icon:x.icon || ''}));
    const data = JSON.stringify(report);
    if (data !== lastReport) { lastReport = data; call('report', {candidates:report}); }
    render();
  }
  // FrameWork's icon (native/framework.svg) from the checked tree framework/app_icon.py makes:
  // drawn into `svg` with its role colours as CSS variables so each place themes it,
  // and its ids made unique to this copy. (Kept the same in
  // bar.js and ui/03-widgets.js: tests/test_bar_button.mjs compares them.)
  let iconCopies = 0;
  function drawIcon(svg, tree) {
    const roles = {'#17283b':'face', '#30b9ff':'blue', '#9d66ff':'accent', '#dfcaff':'edge', '#101c2b':'background'};
    const suffix = '-fwi' + (++iconCopies);
    const value = (name, text) => name === 'id' || name === 'href' ? text + suffix :
      roles[text] ? 'var(--fw-icon-' + roles[text] + ',' + text + ')' :
      text.replace(/url\(\s*#([\w.-]+)\s*\)/g, (_, id) => 'url(#' + id + suffix + ')');
    const add = (parent, [tag, attributes, children]) => {
      const el = document.createElementNS('http://www.w3.org/2000/svg', tag);
      for (const [name, text] of Object.entries(attributes)) el.setAttribute(name, value(name, String(text)));
      for (const child of children) add(el, child);
      parent.appendChild(el);
    };
    for (const [name, text] of Object.entries(tree[1])) if (name !== 'viewBox') svg.setAttribute(name, value(name, String(text)));
    for (const child of tree[2]) add(svg, child);
    return svg;
  }
  // The button's mark: drawn when the service hands over the icon (asked for at the start, and
  // again a while later if the service could not answer).
  let iconTree = null, iconAsked = 0;
  const blankLogos = new Set();
  function askIcon() {
    if (iconTree || stopped || Date.now() - iconAsked < 30000) return;
    iconAsked = Date.now();
    call('framework_icon').then(reply => {
      if (!reply.ok || !Array.isArray(reply.value) || stopped) return;
      iconTree = reply.value;
      for (const svg of blankLogos) if (svg.isConnected) drawIcon(svg, iconTree);
      blankLogos.clear();
    });
  }
  function logo() {
    const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
    svg.setAttribute('viewBox', '0 0 64 64');
    svg.setAttribute('class', 'fw-bar-logo');
    svg.setAttribute('aria-hidden', 'true');
    if (iconTree) drawIcon(svg, iconTree); else { blankLogos.add(svg); askIcon(); }
    return svg;
  }
  function button(title, click) {
    const el = addOwn(document.createElement('div'));
    el.setAttribute('role', 'button'); el.tabIndex = 0; el.className = 'fw-bar-button';
    el.title = title; el.setAttribute('aria-label', title);
    el.setAttribute('data-tooltip-text', title);
    el.setAttribute('aria-pressed', String(menuOpen));
    applyBarTheme(el);
    el.appendChild(logo());
    const activate = () => { el.blur(); playToggleSound(!menuOpen); click().then(reply => {
      if (reply?.ok && reply.value?.ok && typeof reply.value.open === 'boolean')
        setMenuOpen(reply.value.open);
    }); };
    el.addEventListener('click', activate);
    el.addEventListener('keydown', event => {
      if (event.key === 'Enter' || event.key === ' ') { event.preventDefault(); activate(); }
    });
    return el;
  }
  function applyBarTheme(el) {
    for (const name of ['accent', 'blue', 'inactive', 'surface-raised'])
      el.style?.setProperty?.('--fw-theme-' + name, themeColors[name] || '');
  }
  function removeOwnedButtons() {
    mountedMenu = null;
    for (const element of owned) {
      if (element === style) continue;
      if (element.isConnected) element.remove();
      owned.delete(element);
    }
  }
  function render() {
    if (stopped) return;
    // Keep the FrameWork entry available when Apps is disabled so Settings can re-enable it.
    if (!root || !root.isConnected) {
      restoreAll();
      removeOwnedButtons();
      return;
    }
    removeOwnedButtons();
    // Framey owns position #1 on this exact Steam bar. Never compete for that slot.
    const framey = Array.from(root.children).find(el => el.hasAttribute('data-fy'));
    const mountAt = framey ? framey.nextSibling : root.children[1];
    if (!mountAt && !framey) return;
    const menu = button('FrameWork', () => call('toggle_menu'));
    root.insertBefore(menu, mountAt);
    mountedMenu = menu;
    if (current.enabled) showProgramIcons();
    else restoreAll();
    // Never hide an icon unless the single replacement menu is mounted and its
    // original click target is known and connected.
    if (canHide()) {
      const assigned = assignedKeys();
      for (const item of candidates.values())
        if (covered(item, assigned)) hideTarget(item.target);
    }
    const tray = trayButtons(), icons = systemIcons();
    reportTray(tray, icons);
    // Only while FrameWork's own button is mounted, so the controls are never just lost.
    hideTray(tray, icons);
  }
  function canHide() {
    return !!(current.enabled && current.hide_grouped_icons && mountedMenu && mountedMenu.isConnected);
  }
  function assignedKeys() {
    return new Set([current.root_members || [], ...(current.folders || []).map(folder => folder.members || [])]
      .flat().map(member => member.key));
  }
  const TITLE_SEPARATORS = [' - ', ' — ', ' – ', ': '];
  function programFor(key, label) {
    // Mirrors framework/programs.py: a window belongs to a launch-menu program when its
    // title is "<program>" or "<something> - <program>" and exactly one program matches.
    // Done here too so a new window is recognised the moment Steam adds it.
    if (aliases[key]) return aliases[key];
    if (typeof key !== 'string' || !key.startsWith('overlay:gamescope.')) return '';
    const title = String(label || '').trim().toLowerCase(); const hits = [];
    for (const program of programNames) {
      const name = program.label.trim().toLowerCase();
      if (name && (title === name || TITLE_SEPARATORS.some(sep => title.endsWith(sep + name) || title.startsWith(name + sep))))
        hits.push(program.key);
    }
    return hits.length === 1 ? hits[0] : '';
  }
  function covered(item, assigned) {
    // A program tile also covers its running window (whatever that launch's window number).
    return assigned.has(item.key) || assigned.has(programFor(item.key, item.label));
  }
  function hideTarget(target) {
    if (!target || !target.isConnected) return false;
    if (target.contains(mountedMenu) || target.closest('[data-framework]')) return false;
    if (hidden.has(target)) {
      // Steam may reuse a button and reset its inline style without replacing the node.
      if (target.style.getPropertyValue('display') !== 'none' ||
          target.style.getPropertyPriority('display') !== 'important')
        target.style.setProperty('display', 'none', 'important');
      return true;
    }
    hidden.set(target, {value:target.style.getPropertyValue('display'),
                        priority:target.style.getPropertyPriority('display')});
    target.style.setProperty('display', 'none', 'important');
    target.setAttribute('data-framework-hidden', '1');
    return true;
  }
  function quickHide(records) {
    // MutationObserver callbacks run before the next paint: hiding a newly added bar item
    // here means a grouped app never flashes on the taskbar while the full scan is pending.
    if (stopped || !appStrip || !appStrip.isConnected || !canHide()) return;
    const assigned = assignedKeys(); const seen = new Set();
    for (const record of records) for (const el of record.addedNodes) {
      if (el.nodeType !== 1 || !appStrip.contains(el) || el.closest('[data-framework]')) continue;
      const starts = [el, ...Array.from(el.querySelectorAll('img,[role="button"]')).slice(0, 40)];
      for (const start of starts) {
        const target = candidateNode(start, appStrip);
        if (!target || seen.has(target) || hidden.has(target)) continue;
        seen.add(target);
        const item = describe(target, start.matches('img') ? start : target.querySelector('img'));
        if (item && covered(item, assigned) && hideTarget(target) && !candidates.has(item.key))
          candidates.set(item.key, {...item, target});
      }
    }
  }
  function showProgramIcons() {
    // Steam has no thumbnail for a launched program's window and draws a small grey
    // placeholder; show the program's own icon there instead. Fully undone by restoreAll.
    for (const item of candidates.values()) {
      const icon = programIcons[programFor(item.key, item.label)];
      if (!item || !icon || !item.target.isConnected || hidden.has(item.target)) continue;
      if (item.target.querySelector('img')) continue;
      const placeholder = item.target.querySelector('svg');
      const holder = placeholder && placeholder.parentElement;
      if (!holder || !item.target.contains(holder)) continue;
      const img = addOwn(document.createElement('img'));
      img.src = icon; img.alt = ''; img.draggable = false;
      img.style.cssText = 'width:38px;height:38px;object-fit:contain;pointer-events:none';
      if (!hidden.has(placeholder)) hidden.set(placeholder, {value:placeholder.style.getPropertyValue('display'),
                               priority:placeholder.style.getPropertyPriority('display')});
      placeholder.style.setProperty('display', 'none', 'important');
      placeholder.setAttribute('data-framework-hidden', '1');
      holder.appendChild(img);
    }
  }
  function preferHeadsetLibrary(tabId) {
    if(!Number.isSafeInteger(tabId))return false;
    for(const node of document.querySelectorAll('[role="button"]')) {
      const tab=tabInfo(node);
      if(tab.tabId!==tabId || tab.overlay || !['Steam','Library'].includes(tab.name))continue;
      showTarget(node);node.click();return true;
    }
    return false;
  }
  function activate(key) {
    let item = candidates.get(key);
    // Steam re-renders taskbar items; find the current element before giving up.
    if (!item || !item.target.isConnected) { scan(); item = candidates.get(key); }
    if (!item || !item.target.isConnected) return false;
    const el = item.target;
    // Unhide briefly so the underlying Steam handler receives a normal click.
    const previous = hidden.get(el);
    if (previous) {
      if (previous.value) el.style.setProperty('display', previous.value, previous.priority);
      else el.style.removeProperty('display');
    }
    try { el.click(); } catch (e) { lastError = String(e); return false; }
    // Reconcile asynchronously after Steam handles the activation.
    setTimeout(() => schedule(), 900);
    return true;
  }
  function schedule() {
    if (stopped || timer) return;
    timer = setTimeout(() => {timer = 0; scan();}, 700);
  }
  function arm(folderId) { armed = folderId; armUntil = Date.now() + 30000; return true; }
  function onCapture(event) {
    if (!armed) return;
    if (Date.now() > armUntil) { armed = null; return; }
    root = getRoot();
    appStrip = getAppStrip(root);
    if (!appStrip || !appStrip.contains(event.target) || event.target.closest('[data-framework]')) return;
    const target = candidateNode(event.target, appStrip);
    if (!target) return;
    const img = event.target.matches && event.target.matches('img') ? event.target : target.querySelector('img');
    const item = describe(target, img);
    if (!item || ambiguous.has(item.key)) return;
    event.preventDefault(); event.stopPropagation(); event.stopImmediatePropagation();
    const id = armed; armed = null;
    candidates.set(item.key, {...item, target});
    const report = Array.from(candidates.values()).slice(0, 96).map(x => ({key:x.key,label:x.label,icon:x.icon || ''}));
    lastReport = JSON.stringify(report);
    call('report', {candidates: report}).then(() => call('capture', {
      folder_id:id,key:item.key
    })).then(reply => { if (!reply.ok) lastError = reply.error || 'capture failed'; });
  }
  document.addEventListener('click', onCapture, true);
  observer = new MutationObserver(records => {
    // Our own button re-render must never create an endless mutation loop.
    const external = records.some(record => [...record.addedNodes, ...record.removedNodes].some(el => {
      if (el.nodeType !== 1) return false;
      return !(el.hasAttribute('data-framework') || (el.closest && el.closest('[data-framework]')));
    }));
    if (external) {
      quickHide(records);
      hideTray(trayButtons());
    }
    if (external || (mountedMenu && !mountedMenu.isConnected)) schedule();
  });
  observer.observe(document.body || document.documentElement, {childList:true,subtree:true});
  watchdog = setInterval(() => {
    if (Date.now() - lease > 18000) { dispose(); return; }
    try {
      const tray = trayButtons(), icons = systemIcons();
      reportTray(tray, icons);
      hideTray(tray, icons);  // Steam can restore a reused button's inline style without adding a node.
    } catch (_) {}
  }, 4000);
  function dispose() {
    if (stopped) return;
    stopped = true;
    if (timer) clearTimeout(timer);
    if (watchdog) clearInterval(watchdog);
    if (observer) observer.disconnect();
    document.removeEventListener('click', onCapture, true);
    restoreAll();
    for (const element of owned) if (element.isConnected) element.remove();
    callbacks.forEach(cb => cb({ok:false,error:'unloaded'})); callbacks.clear();
    if (window.FrameWorkBar === api) delete window.FrameWorkBar;
  }
  function setMenuOpen(open) {
    menuOpen = !!open;
    for (const element of owned) if (element.className === 'fw-bar-button')
      element.setAttribute('aria-pressed', String(menuOpen));
  }
  const api = { preferHeadsetLibrary, receive, dispose, setMenuOpen, heartbeat:() => {lease = Date.now();},
    setState: (state, verifiedKeys, windowAliases, icons, programs, strip) => {if (!state || !Array.isArray(state.folders)) return;
      current = state; trayHide = !!(strip && strip.hide_tray === true);
      trayItems = strip?.items && typeof strip.items === 'object' ? strip.items : {}; verified = new Set(Array.isArray(verifiedKeys) ? verifiedKeys : []);
      themeColors = strip?.theme && typeof strip.theme === 'object' ? strip.theme : {};
      for (const element of owned) if (element.className === 'fw-bar-button') applyBarTheme(element);
      aliases = windowAliases && typeof windowAliases === 'object' ? windowAliases : {};
      programIcons = {};
      programNames = Array.isArray(programs) ? programs.filter(p => p && typeof p.key === 'string' &&
        typeof p.label === 'string' && p.label.trim()).slice(0, 64) : [];
      if (icons && typeof icons === 'object') for (const [key, icon] of Object.entries(icons))
        if (typeof icon === 'string' && /^data:image\/(png|jpeg);base64,[A-Za-z0-9+/=]+$/.test(icon)) programIcons[key] = icon;
      lease = Date.now(); scan();},
    arm, activate, pressTray };
  window.FrameWorkBar = api;
  schedule();
})();

// FrameWork "Apply System-Wide": recolors Steam's and SteamVR's own UI pages.
// Evaluated by frameworkd as `(source)(config)` in each page. config is
// {hash, accent:[h,s,l], surface:[h,s,l]} to apply, or null to restore Steam's colors.
//
// Steam's UI hard-codes most colors, so variables alone cannot theme it. Instead every
// color in Steam's own stylesheets is classified by hue and saturation:
//   - Steam-blue accents (saturated blues) take the theme accent's hue and saturation;
//   - blue-grey surfaces take the theme background's hue and a scaled saturation;
//   - greys, white text, status colors and tag colors are left alone.
// Lightness is always kept, so Steam's contrast and legibility survive any palette.
// Rules are edited in place (the cascade is untouched) and every edit is logged so a
// revert restores Steam's exact values. FrameWork's own styles (data-framework) are skipped.
//
// Some surfaces are neutral greys and white, which the hue rules leave alone. With the
// theme's palette (config.colors) a FrameWork stylesheet themes them directly: SteamVR's
// window move handle and resize corner (grey, the accent when pointed at), and the icons and
// labels of its window buttons (keyboard, theater, float, more), Steam's side menu and the
// taskbar's Steam and + buttons. Steam's own backgrounds are left as they are. Steam's own class names are
// scrambled per build, so those elements are tagged (data-fw-sys) by what Steam calls them.
(config => {
  const KEY = '__frameworkSystemTheme';
  const SLICE_MS = 12;
  const COLOR = /#[0-9a-fA-F]{3,8}\b|rgba?\(\s*[\d.]+\s*,\s*[\d.]+\s*,\s*[\d.]+\s*(?:,\s*[\d.%]+\s*)?\)/g;
  const PROPS = /^(--.*|color|background-color|background-image|border-(top|right|bottom|left)-color|outline-color|fill|stroke|box-shadow|text-shadow|caret-color|text-decoration-color|column-rule-color|stop-color|accent-color)$/;
  const state = window[KEY] ||= {hash:null, log:[], seen:new WeakSet(), observer:null, run:0, pending:false};

  function parse(text) {
    let r, g, b, a = null;
    if (text[0] === '#') {
      let hex = text.slice(1);
      if (hex.length === 3 || hex.length === 4) hex = [...hex].map(c => c + c).join('');
      if (hex.length !== 6 && hex.length !== 8) return null;
      [r, g, b] = [0, 2, 4].map(i => parseInt(hex.slice(i, i + 2), 16));
      if (hex.length === 8) a = +(parseInt(hex.slice(6, 8), 16) / 255).toFixed(3);
    } else {
      const parts = text.slice(text.indexOf('(') + 1, -1).split(',').map(s => s.trim());
      [r, g, b] = parts.slice(0, 3).map(Number);
      if (parts[3] !== undefined) a = parts[3].endsWith('%') ? parseFloat(parts[3]) / 100 : Number(parts[3]);
    }
    if (![r, g, b].every(v => v >= 0 && v <= 255)) return null;
    const [h, s, l] = toHsl(r / 255, g / 255, b / 255);
    return {h, s, l, a};
  }
  function toHsl(r, g, b) {
    const max = Math.max(r, g, b), min = Math.min(r, g, b), l = (max + min) / 2, d = max - min;
    if (!d) return [0, 0, l];
    const s = d / (1 - Math.abs(2 * l - 1));
    let h = max === r ? ((g - b) / d) % 6 : max === g ? (b - r) / d + 2 : (r - g) / d + 4;
    return [(h * 60 + 360) % 360, s, l];
  }
  function format(h, s, l, a) {
    const k = n => (n + h / 30) % 12, t = s * Math.min(l, 1 - l);
    const f = n => Math.round(255 * (l - t * Math.max(-1, Math.min(k(n) - 3, 9 - k(n), 1))));
    return a === null ? `rgb(${f(0)}, ${f(8)}, ${f(4)})` : `rgba(${f(0)}, ${f(8)}, ${f(4)}, ${a})`;
  }
  // One color in, its themed replacement (or null to leave it) out.
  function remap(text, theme) {
    const c = parse(text);
    if (!c) return null;
    const tag = Math.abs(c.s - 0.69) < 0.02 && Math.abs(c.l - 0.255) < 0.02;  // Steam's collection tag palette
    if (!tag && c.s >= 0.5 && c.h >= 186 && c.h <= 226 && c.l >= 0.18 && c.l <= 0.88) {
      return format(theme.accent[0], Math.min(1, theme.accent[1] * c.s), c.l, c.a);
    }
    if (c.s > 0.025 && c.s < 0.5 && c.h >= 192 && c.h <= 242 && c.l < 0.9) {
      const scale = Math.min(3, theme.surface[1] / 0.15);
      return format(theme.surface[0], Math.min(0.7, c.s * scale), c.l, c.a);
    }
    return null;
  }

  const STYLE_ID = 'framework-system-theme-style', DEFS_ID = 'framework-system-theme-defs';
  const HEX = /^#[0-9a-fA-F]{6}$/;
  const ICON = ':is(path,circle,rect,polygon,ellipse)';
  function sheetText(c) {
    const fill = `{fill:url(#fw-sys-gradient)!important}`;
    return `:root{--fws-accent:${c.accent};--fws-blue:${c.blue};--fws-surface:${c.surface};--fws-raised:${c['surface-raised']};` +
      `--fws-hover:${c['control-hover']};--fws-selected:${c.selected};--fws-inactive:${c.inactive}}` +
      // Steam's side menu: only what is inside each tile (gradient icons, accent labels); the
      // tiles themselves keep Steam's look.
      `[data-fw-sys] svg ${ICON}:not([fill="none"])${fill}` +
      `[data-fw-sys="menu-tile"] :is(div,span){color:var(--fws-accent)!important}` +
      // The taskbar's Steam and + buttons glow in the accent when pointed at.
      `[data-fw-sys="bar-button"]:is(:hover,.gpfocus) svg{filter:drop-shadow(0 0 4px var(--fws-accent))}` +
      // SteamVR's window move handle and resize corner: grey, the accent with a glow when held
      // or pointed at, like FrameWork's own handles.
      `[class*="grabhandle_GrabHandleBar"]{background-color:var(--fws-inactive)!important}` +
      `[class*="grabhandle_GrabHandleButton"]:hover [class*="grabhandle_GrabHandleBar"],` +
      `[class*="grabhandle_GrabHandleBar"][class*="grabhandle_ForceActive"]` +
      `{background-color:var(--fws-accent)!important;box-shadow:0 0 14px var(--fws-accent)}` +
      `[class*="frameresizehandle_ResizeSVG"]{color:var(--fws-inactive)!important}` +
      `[class*="frameresizehandle_ResizeHandleButton"]:hover [class*="frameresizehandle_ResizeSVG"],` +
      `[class*="frameresizehandle_ForceActive"] [class*="frameresizehandle_ResizeSVG"]` +
      `{color:var(--fws-accent)!important;filter:drop-shadow(0 0 6px var(--fws-accent))}` +
      // The window buttons under each window and the More Options list they open: icons and
      // labels only, on Steam's own buttons.
      `[class*="legacydashboardframecontrols_"] .ButtonControl svg ${ICON}:not([fill="none"])${fill}` +
      `[class*="legacydashboardframecontrols_AdditionalOptionsLabel"]{color:var(--fws-accent)!important}`;
  }
  const tipOf = (el, depth) => {
    const key = Object.keys(el).find(k => k.startsWith('__reactFiber'));
    let fiber = key && el[key];
    for (let i = 0; fiber && i < depth; i++, fiber = fiber.return) {
      const props = fiber.memoizedProps || {};
      if (typeof props.tooltip === 'string') return props.tooltip;
      if (typeof props.label === 'string') return props.label;
    }
    return '';
  };
  // Tags the Steam elements the stylesheet themes: the side menu's tiles and the taskbar's
  // Steam and + buttons.
  function tag() {
    const title = document.title || '';
    if (title.includes('gamepadui.frame.menu')) {
      for (const el of document.querySelectorAll('div')) {
        if (el.dataset.fwSys) continue;
        const r = el.getBoundingClientRect();
        if (r.width < 30 || r.width > 90 || r.height < 30 || r.height > 90 || !el.querySelector('svg')) continue;
        // The tile's name (Home, Library…) is a prop of the component just above the element.
        if (tipOf(el, 3)) el.dataset.fwSys = 'menu-tile';
      }
    } else if (title.includes('gamepadui.bar')) {
      for (const el of document.querySelectorAll('.Panel,[role="button"],.VRDashboardBarSmallButton')) {
        if (el.dataset.fwSys || el.closest('[data-framework]')) continue;
        const r = el.getBoundingClientRect();
        if (r.width < 30 || r.height < 30) continue;
        if (['Steam', 'Launch Program'].includes(tipOf(el, 6))) el.dataset.fwSys = 'bar-button';
      }
    }
  }
  function applyStyle(colors) {
    if (typeof document.createElement !== 'function' || !document.body) return;
    let style = document.getElementById(STYLE_ID);
    if (!style) {
      style = document.createElement('style'); style.id = STYLE_ID; style.dataset.framework = 'system-theme';
      (document.head || document.documentElement).appendChild(style);
    }
    style.textContent = sheetText(colors);
    document.getElementById(DEFS_ID)?.remove();
    const ns = 'http://www.w3.org/2000/svg', make = (name, attrs) => {
      const el = document.createElementNS(ns, name);
      for (const [k, v] of Object.entries(attrs)) el.setAttribute(k, v);
      return el;
    };
    const svg = make('svg', {id:DEFS_ID, 'data-framework':'system-theme', width:'0', height:'0', 'aria-hidden':'true',
      style:'position:absolute;width:0;height:0;overflow:hidden'});
    const gradient = make('linearGradient', {id:'fw-sys-gradient', x1:'0%', y1:'0%', x2:'100%', y2:'100%'});
    gradient.append(make('stop', {offset:'0%', 'stop-color':colors.blue}), make('stop', {offset:'100%', 'stop-color':colors.accent}));
    svg.appendChild(make('defs', {})).appendChild(gradient);
    document.body.appendChild(svg);
    tag();
    // Steam re-renders its menu and taskbar: new elements are tagged as they appear.
    let queued = false;
    state.tagger = new MutationObserver(() => {
      if (queued) return;
      queued = true;
      setTimeout(() => { queued = false; tag(); }, 150);
    });
    state.tagger.observe(document.body, {childList:true, subtree:true});
  }
  function removeStyle() {
    state.tagger?.disconnect(); state.tagger = null;
    if (typeof document.getElementById !== 'function') return;
    document.getElementById(STYLE_ID)?.remove();
    document.getElementById(DEFS_ID)?.remove();
    for (const el of document.querySelectorAll('[data-fw-sys]')) delete el.dataset.fwSys;
  }

  function revert() {
    removeStyle();
    for (let i = state.log.length - 1; i >= 0; i--) {
      const [style, prop, value, priority] = state.log[i];
      try { style.setProperty(prop, value, priority); } catch (_) { /* rule went away */ }
    }
    state.log = []; state.seen = new WeakSet(); state.hash = null;
    state.observer?.disconnect(); state.observer = null;
  }
  function ownSheet(sheet) {
    const owner = sheet.ownerNode;
    return !!owner?.dataset?.framework || !!owner?.closest?.('[data-framework]');
  }
  // Collect rule styles, then edit them in small time slices so the dashboard never hitches.
  function styles(sheet, out) {
    let rules;
    try { rules = sheet.cssRules; } catch (_) { return; }
    const walk = list => { for (const rule of list) {
      if (rule.cssRules) walk(rule.cssRules);
      if (rule.style) out.push(rule.style);
    } };
    if (rules) walk(rules);
  }
  function edit(style, theme) {
    for (let i = 0; i < style.length; i++) {
      const prop = style[i];
      if (!PROPS.test(prop)) continue;
      const value = style.getPropertyValue(prop);
      if (!value || !/#|rgb/.test(value)) continue;
      let changed = false;
      const next = value.replace(COLOR, text => {
        const mapped = remap(text, theme);
        if (mapped) changed = true;
        return mapped || text;
      });
      if (!changed) continue;
      const priority = style.getPropertyPriority(prop);
      state.log.push([style, prop, value, priority]);
      style.setProperty(prop, next, priority);
    }
  }
  function process(theme, run) {
    const queue = [];
    for (const sheet of document.styleSheets) {
      if (state.seen.has(sheet) || ownSheet(sheet)) continue;
      state.seen.add(sheet);
      styles(sheet, queue);
    }
    let index = 0;
    const step = () => {
      if (state.run !== run) return;  // a newer apply or revert took over
      // Hidden popups (tooltips, menus) get throttled timers, so slicing would leave them
      // half-themed when they appear; nobody sees them, so finish them in one pass.
      const end = document.hidden ? Infinity : performance.now() + SLICE_MS;
      while (index < queue.length && performance.now() < end) edit(queue[index++], theme);
      if (index < queue.length) setTimeout(step, 0);
    };
    step();
  }
  function watch(theme, run) {
    // Steam adds stylesheets as views load; theme them as they arrive.
    state.observer = new MutationObserver(records => {
      if (state.run !== run) return;
      for (const record of records) for (const added of record.addedNodes) {
        if (added.tagName === 'LINK') added.addEventListener('load', () => process(theme, run), {once:true});
      }
      process(theme, run);
    });
    state.observer.observe(document.head || document.documentElement, {childList:true, subtree:true});
  }

  if (!config) {
    state.run++;
    const had = state.log.length;
    revert();
    return {applied:false, restored:had};
  }
  if (state.hash === config.hash) return {applied:true, unchanged:true, edits:state.log.length};
  state.run++;
  revert();
  state.hash = config.hash;
  const run = state.run;
  process(config, run);
  watch(config, run);
  const colors = config.colors && typeof config.colors === 'object' ? config.colors : null;
  if (colors && ['accent', 'blue', 'surface', 'surface-raised', 'control-hover', 'selected', 'inactive']
      .every(key => HEX.test(colors[key] || ''))) applyStyle(colors);
  return {applied:true, edits:state.log.length};
})

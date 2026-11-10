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

  function revert() {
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
  return {applied:true, edits:state.log.length};
})

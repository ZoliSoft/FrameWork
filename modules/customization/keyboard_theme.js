// FrameWork keyboard theme: the FrameWork look on Steam's headset keyboard.
// Evaluated by frameworkd as `(source)(config)` in Steam's keyboard page. config is
// {hash, style, roundness, key_opacity, background_opacity, colors:{background, key, label,
// special, highlight, active, hover, pressed}} to apply, or null to give Steam its own keyboard
// back. (hover, the key pointed at, and pressed, the key being pressed, are the highlight when
// absent.)
//
// Steam's keyboard draws every colour from CSS variables (--key-color, --key-background-color,
// --key-focused-background-color, ...) that its own keyboard themes set on the keyboard's root
// element. One FrameWork stylesheet gives those variables FrameWork's values (!important, so it
// wins over whichever Steam keyboard theme is chosen) and shapes the keys. Steam's class names are
// scrambled per build, so the root and key classes, and the focused (pointed at) and touched
// (pressed) key states, are found from the rules that use those variables. Nothing of Steam's is
// edited: removing the stylesheet is a complete revert.
(config => {
  const KEY = '__frameworkKeyboardTheme';
  const STYLE_ID = 'framework-keyboard-theme-style';
  const HEX = /^#[0-9a-fA-F]{6}$/;
  const state = window[KEY] ||= {hash:null, found:false};

  function remove() {
    if (typeof document.getElementById === 'function') document.getElementById(STYLE_ID)?.remove();
    state.hash = null; state.found = false;
  }
  if (!config) {
    const had = state.hash !== null;
    remove();
    return {applied:false, restored:had};
  }
  const colors = config.colors || {};
  if (!['background', 'key', 'label', 'special', 'highlight', 'active'].every(role => HEX.test(colors[role] || '')) ||
      ![colors.hover, colors.pressed].every(color => color === undefined || HEX.test(color)))
    return {applied:false, error:'colours'};
  if (state.hash === config.hash && state.found && document.getElementById(STYLE_ID))
    return {applied:true, unchanged:true};

  const rgb = hex => [1, 3, 5].map(i => parseInt(hex.slice(i, i + 2), 16));
  const rgba = (hex, alpha) => `rgba(${rgb(hex).join(', ')}, ${Math.max(0, Math.min(1, alpha)).toFixed(3)})`;
  const light = hex => { const [r, g, b] = rgb(hex).map(v => v / 255); return 0.2126 * r + 0.7152 * g + 0.0722 * b > 0.55; };

  // Steam's own rules: which class carries the keyboard's variables, which is a key, and which
  // selectors draw a focused (pointed at) or touched (pressed) key.
  let base = '', keyClass = '';
  const stateSelectors = {focused:new Set(), touched:new Set()};
  const sample = document.querySelector('[class*="KeyTheme_"]');
  if (sample) keyClass = [...sample.classList].find(c => !/^(KeyTheme_|Col_|Row_|Panel$|Focusable$)/.test(c)) || '';
  for (const sheet of document.styleSheets) {
    if (sheet.ownerNode?.id === STYLE_ID) continue;
    let rules;
    try { rules = sheet.cssRules; } catch (_) { continue; }
    const walk = list => { for (const rule of list) {
      if (rule.cssRules) walk(rule.cssRules);
      if (!rule.style || !rule.selectorText) continue;
      if (!base && rule.style.getPropertyValue('--key-background-color')) {
        const first = rule.selectorText.split(',')[0].trim().match(/^\.([A-Za-z0-9_-]+)/);
        if (first) base = first[1];
      }
      const background = rule.style.getPropertyValue('background-color');
      const kind = keyClass && background.match(/var\(--key-(focused|touched)-background-color\)/)?.[1];
      if (kind)
        for (const part of rule.selectorText.split(','))
          // (Steam's touched rule also lists some keys' :hover: that is a key pointed at.)
          if (part.includes('.' + keyClass) && !part.includes('::'))
            stateSelectors[part.includes(':hover') ? 'focused' : kind].add(part.trim());
    } };
    walk(rules);
  }
  const root = base ? '.' + base : '[class*="Layout_"]';
  const keys = `${root} [class*="KeyTheme_"]`;

  const keyAlpha = config.key_opacity / 100 * (config.style === 'outline' ? 0.3 : 1);
  const hi = colors.highlight, label = colors.label, onHi = light(hi) ? '#000000' : '#ffffff';
  const hover = colors.hover || hi, onHover = light(hover) ? '#000000' : '#ffffff';
  const pressed = colors.pressed || hi, onPressed = light(pressed) ? '#000000' : '#ffffff';
  const key = rgba(colors.key, keyAlpha), special = rgba(colors.special, keyAlpha);
  const active = rgba(colors.active, Math.max(keyAlpha, 0.85));
  const vars = {
    'background-color': rgba(colors.background, config.background_opacity / 100), 'foreground-color': label,
    'key-color': label, 'key-background-color': key, 'key-shift-label-color': label,
    'key-focused-color': onHover, 'key-focused-background-color': hover, 'key-focused-shift-label-color': onHover,
    'key-action-button-glyph-color': label, 'key-focused-action-button-left-color': onHover,
    'key-focused-action-button-right-color': onHover, 'key-enter-action-button-glyph-color': label,
    'key-touched-background-color': pressed, 'key-touched-color': onPressed,
    'key-spacebar-color': label, 'key-spacebar-background-color': key, 'key-spacer-background-color': 'transparent',
    'key-extendedkey-background-color': special, 'key-extendedkey-color': label,
    'key-extendedkey-focused-background-color': hover, 'key-extendedkey-focused-color': onHover,
    'key-extendedkey-hover-background-color': hover, 'key-extendedkey-hover-color': onHover,
    'key-toggleon-background-color': active, 'key-toggleon-color': label,
    'key-toggleoneshot-background-color': active, 'key-toggleoneshot-color': hi,
    'key-emoji-category-background-color': 'transparent', 'key-emoji-category-highlight-background-color': special,
    'key-emoji-row-background-color': 'transparent', 'key-emoji-background-color': 'transparent',
    'key-emoji-color': label, 'key-emoji-focused-color': onHover, 'key-emoji-focused-background-color': hover,
    'key-pointer-stroke-color': colors.background, 'key-pointer-background-color': hi,
    'key-deadkey-background-color': special, 'key-deadkeyinactive-color': label, 'key-deadkeyactive-color': hi,
    'key-glow-color': hi, 'key-glow-color2': hi, 'key-glow-color3': hi, 'key-bg-glow': hi,
  };
  for (const name of ['meta', 'tab', 'caps', 'shift', 'enter', 'backspace']) {
    vars[`key-${name}-color`] = label; vars[`key-${name}-background-color`] = special;
  }
  // A key at rest, and (in `c`) a key pointed at or pressed.
  const lit = c => ({
    glow: `0 0 10px ${rgba(c, 0.85)}, inset 0 0 8px ${rgba(c, 0.5)}`,
    flat: `inset 0 0 0 2px ${c}`,
    outline: `inset 0 0 0 2px ${c}, 0 0 8px ${rgba(c, 0.5)}`,
    raised: `inset 0 0 0 2px ${c}, 0 2px 0 rgba(0, 0, 0, 0.5)`,
  }[config.style] || `inset 0 0 0 2px ${c}`);
  const rest = {
    glow: `0 0 0 1px ${rgba(hi, 0.35)}, inset 0 0 6px ${rgba(hi, 0.18)}`,
    outline: `inset 0 0 0 1.5px ${rgba(label, 0.45)}`,
    raised: 'inset 0 1px 0 rgba(255, 255, 255, 0.14), 0 2px 0 rgba(0, 0, 0, 0.5)',
  }[config.style] || 'none';
  const glow = config.style === 'glow';
  const scoped = set => [...set].map(part => `${root} ${part}`);
  const hovered = [...scoped(stateSelectors.focused), `${keys}:hover`, `${keys}:focus`];
  // Pressed: Steam's touched state, and :active (which Steam's own keyboard themes colour).
  const pressing = [...scoped(stateSelectors.touched), `${keys}:active`];
  const shine = c => `text-shadow:${glow ? `0 0 4px ${rgba(c, 0.6)}` : 'none'}!important`;
  const css =
    `${root}{${Object.entries(vars).map(([name, value]) => `--${name}:${value}!important`).join(';')};` +
      `background:var(--background-color)!important}` +
    `${keys}{border-radius:${config.roundness}px!important;border-color:transparent!important;` +
      `box-shadow:${rest}!important;text-shadow:none!important}` +
    // Steam's keyboard skins (NightShift, DEX, Candy, ...) give the pointed-at key a fill of their
    // own (a red one in some): the key pointed at is filled in the Hover colour instead.
    `${hovered.join(',')}{background:${hover}!important;color:${onHover}!important;` +
      `box-shadow:${lit(hover)}!important;${shine(hover)}}` +
    // After the pointed-at rule: a key pressed is also pointed at, and shows as pressed.
    `${pressing.join(',')}{background:${pressed}!important;color:${onPressed}!important;` +
      `box-shadow:${lit(pressed)}!important;${shine(pressed)}}` +
    // Steam's keyboard themes add glows and a press flash on the keys' ::before and ::after,
    // in their own colours: in FrameWork's instead (the flash in the pressed colour).
    `${keys}::before{box-shadow:none!important}` +
    `${[...hovered, ...pressing].map(part => part + '::before').join(',')}{background:none!important}` +
    `${keys}::after{border-radius:${config.roundness}px!important;` +
      (glow ? `background-color:transparent!important;box-shadow:0 0 10px 3px ${pressed}!important}`
            : `background-color:${rgba(pressed, 0.35)}!important;box-shadow:none!important}`) +
    // Key icons (Backspace, Enter, ...) are images Steam tints with filters: light or dark to match.
    `${keys} img{filter:brightness(0) invert(${light(label) ? 1 : 0})!important;opacity:0.9}`;

  let style = document.getElementById(STYLE_ID);
  if (!style) {
    style = document.createElement('style');
    style.id = STYLE_ID; style.dataset.framework = 'keyboard-theme';  // the system theme leaves it alone
    (document.head || document.documentElement).appendChild(style);
  }
  style.textContent = css;
  state.hash = config.hash; state.found = !!(base && keyClass);
  return {applied:true, found:state.found, states:stateSelectors.focused.size + stateSelectors.touched.size};
})

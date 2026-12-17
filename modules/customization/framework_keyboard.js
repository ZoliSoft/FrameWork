// FrameWork Keyboard: FrameWork's own keyboard in place of Steam's headset keyboard.
// Evaluated by frameworkd (framework/framework_keyboard.py) as `(source)(config)` in Steam's keyboard
// page (valve.steam.gamepadui.keyboard), or with config.host in FrameWork's own keyboard panel
// (native/keyboard.html). config is {hash, layout_id, layout:{rows, fn}, labels, shifted,
// mode:'text'|'desktop'|'field', host?, target?:{to:'pc'|'frame', switchable}, pc_keyboard?:'pc'|'frame'|null,
// swipe?:{digest, words?}, look:{style,
// roundness, key_opacity, background_opacity, colors}} (Swipe Typing's words only when the page asks: need_words),
// or null to give Steam its own keyboard back.
//
// On Steam's page it types through Steam's keyboard manager, the object every Steam keyboard key calls
// (HandleVirtualKeyDown), so text goes wherever Steam's keyboard would have sent it. The manager is
// found by what it does, never by Steam's scrambled names. Until it is found, or as soon as it is
// lost, this keyboard removes itself and Steam's keyboard is back: nothing of Steam's is changed
// apart from hiding its keys while FrameWork's are shown. Returns {active, error?}.
//
// In the panel (host) every key goes to the page's window.frameworkKeyboardHost: {type:'key', text}
// (desktop: terminal sequences; field: characters, \b and \n), {type:'close'} (Hide), or
// {type:'switch', which:'pc_keyboard'|'swipe', on}. Below the keys it draws the panel's move handle
// and resize grip, and it reports its size (`host`, key units) for the panel to fit.
(config => {
  const KEY = '__frameworkKeyboard';
  const ROOT_ID = 'framework-keyboard', STYLE_ID = 'framework-keyboard-style';
  const state = window[KEY] ||= {hash:null, active:false, manager:null};
  const host = config?.host === true && typeof window.frameworkKeyboardHost === 'function';

  function teardown() {
    clearTimeout(state.repeatDelay); clearInterval(state.repeatTimer);
    state.observer?.disconnect(); state.observer = null;
    state.cursorSubscription?.unregister(); state.cursorSubscription = null;
    for (const [target, type, listener] of state.listeners || []) target.removeEventListener(type, listener, true);
    state.listeners = [];
    document.getElementById(ROOT_ID)?.remove();
    document.getElementById(STYLE_ID)?.remove();
    state.active = false; state.hash = null;
  }
  if (!config) {
    const had = state.active;
    teardown();
    return {active:false, restored:had};
  }
  // Swipe Typing's words come once per page: asked for while this page doesn't have them. Its picks
  // (words chosen from the strip) come with every check, and go back with what this page picked.
  if (config.swipe && state.swipeIndex?.digest !== config.swipe.digest && typeof config.swipe.words !== 'string')
    return {active:!!state.active, need_words:true};
  const picks = state.picks ||= {};
  for (const [word, count] of Object.entries(config.swipe?.picks || {}))
    if (Number.isInteger(count) && count > (picks[word] || 0)) picks[word] = count;
  const report = config.swipe ? {picks} : {};

  // Steam's keyboard manager, from the React tree of Steam's own keys.
  const isManager = object => {
    try { return !!object && typeof object.HandleVirtualKeyDown === 'function' && typeof object.SetVirtualKeyboardHidden === 'function'; }
    catch (_) { return false; }
  };
  function findManager() {
    if (isManager(state.manager)) return state.manager;
    state.manager = null;
    const seen = new Set();
    const look = (object, depth) => {
      if (!object || typeof object !== 'object' || depth > 3 || seen.has(object) || object instanceof Node) return null;
      seen.add(object);
      if (isManager(object)) return object;
      let names;
      try { names = Object.keys(object).slice(0, 80); } catch (_) { return null; }
      for (const name of names) {
        if (name === 'children' || name === 'return' || name === '_owner' || name.startsWith('__react')) continue;
        let value;
        try { value = object[name]; } catch (_) { continue; }
        const hit = look(value, depth + 1);
        if (hit) return hit;
      }
      return null;
    };
    let tried = 0;
    for (const element of document.querySelectorAll('body *')) {
      if (element.closest('#' + ROOT_ID)) continue;
      const fiberKey = Object.keys(element).find(name => name.startsWith('__reactFiber'));
      if (!fiberKey) continue;
      let fiber = element[fiberKey];
      for (let depth = 0; fiber && depth < 60; depth++, fiber = fiber.return) {
        const stateNode = fiber.stateNode instanceof Node ? null : fiber.stateNode;
        const hit = look(fiber.memoizedProps, 0) || look(stateNode, 0);
        if (hit) return state.manager = hit;
      }
      if (++tried >= 4) break;  // the first elements' ancestors are the whole keyboard
    }
    return null;
  }

  const colors = config.look?.colors || {};
  const HEX = /^#[0-9a-fA-F]{6}$/;
  if (!config.layout?.rows || !['background', 'key', 'label', 'special', 'highlight', 'active', 'hover', 'pressed']
      .every(role => HEX.test(colors[role] || ''))) {
    teardown();
    return {active:false, error:'config'};
  }
  if (config.host && !host) {
    teardown();
    return {active:false, error:'no keyboard panel'};
  }
  if (!host && !findManager()) {
    teardown();
    return {active:false, error:'Steam keyboard not found'};
  }
  if (state.hash === config.hash && document.getElementById(ROOT_ID) && document.getElementById(STYLE_ID))
    return {active:true, unchanged:true, corner:state.corner, ...(host ? {host:state.hostSize} : {}), ...report};
  teardown();
  state.listeners = [];

  const desktop = config.mode === 'desktop', field = config.mode === 'field';
  const labels = config.labels || {}, shifted = config.shifted || {}, fnMap = config.layout.fn || {};
  const MODIFIERS = {ShiftL:'shift', ShiftR:'shift', CtrlL:'ctrl', CtrlR:'ctrl', AltL:'alt', AltR:'alt', SuperL:'super'};
  const BITS = {shift:1, alt:2, ctrl:4, super:8};
  const KEYPAD = {KP_Divide:'/', KP_Multiply:'*', KP_Subtract:'-', KP_Add:'+', KP_Decimal:'.'};
  for (let n = 0; n < 10; n++) KEYPAD['KP_' + n] = String(n);
  // Steam's own names for the keys its text channel carries (Enter's label and Done, Backspace and the
  // arrows, which it sends on as \b and xterm's ESC [ D…). Nothing else gets through it: a lone ESC
  // reads as Escape (the keyboard closes) and the rest as typed text. So the other keys (Delete, Home,
  // End, the page keys, selection and Ctrl shortcuts) edit Steam's own focused field directly
  // (editField), and do nothing in a game's or an app's text box rather than type junk there.
  const EDIT = '\u0000edit:';
  // NumLock off (text mode): the keypad's second meanings.
  const NAV = {KP_7:'Home', KP_8:'Up', KP_9:'PageUp', KP_4:'Left', KP_5:'Clear', KP_6:'Right', KP_1:'End',
    KP_2:'Down', KP_3:'PageDown', KP_0:'Insert', KP_Decimal:'Delete'};
  const TEXT_KEYS = {Backspace:'Backspace', Enter:'Enter', KP_Enter:'Enter', Tab:'Tab', Space:' ',
    Left:'ArrowLeft', Right:'ArrowRight', Up:'ArrowUp', Down:'ArrowDown'};
  // The desktop keyboard's keys as xterm/kitty terminal sequences (framework/desktop_keys.py).
  const CSI = '\x1b[';
  const LETTER = {Up:'A', Down:'B', Right:'C', Left:'D', Home:'H', End:'F'};
  const SS3 = {F1:'P', F2:'Q', F3:'R', F4:'S'};
  const TILDE = {Insert:2, Delete:3, PageUp:5, PageDown:6, F5:15, F6:17, F7:18, F8:19, F9:20, F10:21, F11:23, F12:24};
  const KITTY = {CapsLock:57358, ScrollLock:57359, NumLock:57360, PrintScreen:57361, Pause:57362, Menu:57363,
    KP_Decimal:57409, KP_Divide:57410, KP_Multiply:57411, KP_Subtract:57412, KP_Add:57413, KP_Enter:57414,
    Enter:13, Tab:9, Escape:27, Backspace:127, Space:32};
  for (let n = 0; n < 10; n++) KITTY['KP_' + n] = 57399 + n;
  // The Type on key (FrameWork's own keyboard): where the keys go, the PC or the Frame. Pressed, it
  // sends FrameWork's own code (framework/desktop_keys.py SWITCH_TARGET) and the service switches it.
  const TARGET = 'Target', SWITCH_TARGET = `${CSI}57600u`;
  // A Steam field's keyboard (text mode) cannot send FrameWork a key: its key tells the Panel's page
  // (modules/dock_folders/ui/21-host.js), which asks for Type on PC.
  const HAND_TO_PC = 'FrameWork:type_on_pc', KEYBOARD_CHANNEL = 'framework-keyboard';
  const typingOnPc = config.target?.to === 'pc';
  // Its other buttons (framework/framework_keyboard.py BUTTONS) also tell the Panel's page, which
  // switches them as its own switches do: PCKB, where the PC's keyboard types (Keyboard to Frame;
  // config.pc_keyboard null: not streaming), and Swipe Typing.
  const PC_KEYS = 'PcKeys', SWIPE = 'Swipe';
  const PC_KEYS_SWITCH = 'FrameWork:pc_keyboard', SWIPE_SWITCH = 'FrameWork:swipe';
  const pcKeysHere = config.pc_keyboard === 'frame', swipeOn = !!config.swipe;
  // Each button: its name over where it goes now (or whether it is on).
  const BUTTON_TEXT = {[TARGET]:['VKB >', () => labels[TARGET]], [PC_KEYS]:['PCKB >', () => pcKeysHere ? 'Frame' : 'PC'],
    [SWIPE]:['Swipe', () => swipeOn ? 'ON' : 'OFF']};
  // Swipe Typing (config.swipe: the words, from tools/build_swipe_words.py, most common first): a
  // slide across the letters types the word whose own path, key centre to key centre, it follows most
  // closely (where it goes, its shape, and how near it passes each letter in turn); a more common word
  // wins a close call. The strip above the keys offers the next best; Backspace straight after takes the
  // whole word back; a word swiped after a word gets its space. The words come in bands, most common
  // first (a word's tier is its band).
  // The words this page has (sent once: a rebuild after that brings only their digest).
  const swipeWords = !config.swipe ? null : state.swipeIndex?.digest === config.swipe.digest ? state.swipeIndex :
    typeof config.swipe.words === 'string' ? swipeIndex(config.swipe) : null;
  function swipeIndex({digest, words}) {
    if (state.swipeIndex?.digest === digest) return state.swipeIndex;
    const byEnds = new Map();   // first and last letter -> [{word, letters, tier}]
    words.split('\n\n').forEach((block, tier) => {
      for (const word of block.split('\n')) {
        const letters = word.toLowerCase().replaceAll("'", '');
        if (!/^[a-z]{2,}$/.test(letters)) continue;
        const ends = letters[0] + letters.at(-1);
        if (!byEnds.has(ends)) byEnds.set(ends, []);
        byEnds.get(ends).push({word, letters, tier});
      }
    });
    return state.swipeIndex = {digest, byEnds};
  }
  // The path's fit (key units): where it goes, its shape, how near it passes each letter in turn and
  // where it starts and ends; past GIVE_UP, no word. A word's band (how common) adds BAND_WEIGHT each.
  const SAMPLES = 48, TAP_REACH = 0.7, SHAPE_WEIGHT = 0.25, ALIGN_WEIGHT = 1.0, ENDS_WEIGHT = 1.0, BAND_WEIGHT = 0.03, GIVE_UP = 2.2;
  // A word picked from the strip before wins close calls: PICK_WEIGHT a pick, up to three.
  const PICK_WEIGHT = 0.1, MAX_PICKS = 500;
  const between = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]);
  const lengthOf = points => points.reduce((sum, point, i) => i ? sum + between(points[i - 1], point) : 0, 0);
  // `points` as `count` points evenly spaced along it.
  function resample(points, count = SAMPLES) {
    const along = [0];
    for (let i = 1; i < points.length; i++) along.push(along[i - 1] + between(points[i - 1], points[i]));
    const total = along.at(-1), out = [];
    if (!total) return Array.from({length:count}, () => points[0]);
    for (let k = 0, j = 1; k < count; k++) {
      const at = total * k / (count - 1);
      while (j < points.length - 1 && along[j] < at) j++;
      const span = along[j] - along[j - 1], t = span ? Math.min(1, Math.max(0, (at - along[j - 1]) / span)) : 0;
      out.push([points[j - 1][0] + (points[j][0] - points[j - 1][0]) * t, points[j - 1][1] + (points[j][1] - points[j - 1][1]) * t]);
    }
    return out;
  }
  // The shape alone: centred, and scaled to its larger side (at least a key).
  function shapeOf(points) {
    const xs = points.map(p => p[0]), ys = points.map(p => p[1]);
    const cx = xs.reduce((a, b) => a + b) / xs.length, cy = ys.reduce((a, b) => a + b) / ys.length;
    const size = Math.max(1, Math.max(...xs) - Math.min(...xs), Math.max(...ys) - Math.min(...ys));
    return points.map(([x, y]) => [(x - cx) / size, (y - cy) / size]);
  }
  // How near the path passes each letter, in order: the mean distance of the best in-order match.
  function alignment(letters, samples) {
    let previous = new Float64Array(samples.length);
    for (const letter of letters) {
      const next = new Float64Array(samples.length);
      let best = Infinity;
      for (let k = 0; k < samples.length; k++) {
        best = Math.min(best, previous[k]);
        next[k] = best + between(letter, samples[k]);
      }
      previous = next;
    }
    return Math.min(...previous) / letters.length;
  }
  // The words a path (in key units) traced, best first; none when nothing comes close.
  function decodeSwipe(path, centers, ideals) {
    const user = resample(path), userShape = shapeOf(user), userLength = lengthOf(path);
    const near = (point, radius) => Object.entries(centers).map(([letter, c]) => [letter, between(point, c)])
      .sort((a, b) => a[1] - b[1]).filter(([, d], i) => i === 0 || d < radius).slice(0, 3).map(([letter]) => letter);
    const scored = [];
    for (const first of near(path[0], 0.8)) for (const last of near(path.at(-1), 1.0)) {
      for (const entry of swipeWords.byEnds.get(first + last) || []) {
        let ideal = ideals.get(entry.letters);
        if (!ideal) {
          const points = [...entry.letters].filter((c, i, all) => c !== all[i - 1]).map(c => centers[c]);
          const samples = points.every(Boolean) && points.length > 1 ? resample(points) : null;
          ideals.set(entry.letters, ideal = samples && {points, samples, shape:shapeOf(samples), length:lengthOf(points)});
        }
        if (!ideal || ideal.length > userLength * 1.6 + 1.5 || ideal.length < userLength * 0.5 - 1.5) continue;
        let place = 0, shape = 0;
        for (let i = 0; i < SAMPLES; i++) {
          place += between(user[i], ideal.samples[i]);
          shape += between(userShape[i], ideal.shape[i]);
        }
        place /= SAMPLES; shape /= SAMPLES;
        if (place > GIVE_UP) continue;
        const ends = between(path[0], ideal.points[0]) + between(path.at(-1), ideal.points.at(-1));
        const fit = place + SHAPE_WEIGHT * shape + ALIGN_WEIGHT * alignment(ideal.points, user) + ENDS_WEIGHT * ends;
        if (fit < GIVE_UP)
          scored.push([fit + BAND_WEIGHT * entry.tier - PICK_WEIGHT * Math.min(3, picks[entry.word] || 0), entry.word]);
      }
    }
    return scored.sort((a, b) => a[0] - b[0]).map(([, word]) => word);
  }
  const NO_REPEAT = new Set([TARGET, PC_KEYS, SWIPE, 'Enter', 'KP_Enter', 'Escape', 'Hide', 'Tab', 'CapsLock', 'NumLock', 'ScrollLock', 'Pause',
    'PrintScreen', 'Menu', 'Fn', 'Insert', 'F1', 'F2', 'F3', 'F4', 'F5', 'F6', 'F7', 'F8', 'F9', 'F10', 'F11', 'F12']);

  // Latches: Shift is one key (tap) or locked (tap twice); Ctrl, Alt, Super and Fn last one key.
  const latch = {shift:0, ctrl:0, alt:0, super:0, fn:0, caps:false, num:true};
  const isChar = id => [...id].length === 1;
  const target = id => (latch.fn && fnMap[id]) || id;
  const bits = () => Object.entries(BITS).reduce((sum, [name, bit]) => sum + (latch[name] ? bit : 0), 0);
  const charFor = id => {
    if (/^[a-z]$/.test(id)) return (!!latch.shift !== latch.caps) ? id.toUpperCase() : id;
    return latch.shift ? shifted[id] || id : id;
  };
  // What the key does now: a string for Steam's keyboard manager, or null when it does nothing here.
  function meaning(id) {
    let key = target(id);
    const mods = bits();
    if (key === 'Hide') return 'VKClose';
    // To the Frame always; to the PC only while streaming from it.
    if (key === TARGET) {
      if (!desktop) return config.target?.switchable ? HAND_TO_PC : null;
      return typingOnPc || config.target?.switchable ? SWITCH_TARGET : null;
    }
    if (key === PC_KEYS) return config.pc_keyboard ? PC_KEYS_SWITCH : null;
    if (key === SWIPE) return SWIPE_SWITCH;
    // A FrameWork field's keyboard (its own panel): characters, Backspace and Enter (done).
    if (field) {
      if (key === 'NumLock' || !latch.num && NAV[key] || mods & ~BITS.shift) return null;
      if (isChar(key) || KEYPAD[key]) return KEYPAD[key] || charFor(key);
      if (key === 'Space') return ' ';
      if (key === 'Enter' || key === 'KP_Enter') return '\n';
      return !mods && key === 'Backspace' ? '\b' : null;
    }
    if (!desktop) {
      if (key === 'NumLock') return null;   // a switch here (press)
      if (!latch.num && NAV[key]) key = NAV[key];
      if (mods === BITS.ctrl && key === 'v') return 'VKPaste';  // Steam's paste
      if (!(mods & ~BITS.shift) && (isChar(key) || KEYPAD[key])) return KEYPAD[key] || charFor(key);
      if (!mods && TEXT_KEYS[key]) return TEXT_KEYS[key];
      if (mods === BITS.shift && ['Space', 'Enter', 'KP_Enter', 'Backspace'].includes(key)) return TEXT_KEYS[key];
      if (!mods && key === 'Escape') return '\x1b';  // Steam's Escape: the keyboard closes
      return EDIT + key + ':' + mods;
    }
    const param = 1 + mods;
    if (isChar(key) || key === 'Space') {
      const base = key === 'Space' ? ' ' : key;
      if (mods & ~BITS.shift) return `${CSI}${base.codePointAt(0)};${param}u`;
      return key === 'Space' ? ' ' : charFor(base);
    }
    if (LETTER[key]) return mods ? `${CSI}1;${param}${LETTER[key]}` : CSI + LETTER[key];
    if (SS3[key]) return mods ? `${CSI}1;${param}${SS3[key]}` : '\x1bO' + SS3[key];
    if (TILDE[key]) return mods ? `${CSI}${TILDE[key]};${param}~` : `${CSI}${TILDE[key]}~`;
    if (key === 'Tab' && mods === BITS.shift) return CSI + 'Z';
    if (!mods && key === 'Tab') return '\t';
    if (!mods && key === 'Enter') return '\n';
    if (!mods && key === 'Backspace') return '\b';
    if (KITTY[key]) return mods ? `${CSI}${KITTY[key]};${param}u` : `${CSI}${KITTY[key]}u`;
    return null;
  }

  function fallBack(reason) {
    teardown();
    state.error = reason;
    return false;
  }
  // ---- Editing Steam's own field: the window Steam's keyboard types into, while it is open for one
  // of Steam's fields (never a game's or an app's: Steam's flag for that is off then). ----
  function steamField() {
    try {
      const manager = findManager();
      if (manager?.m_bVRKeyboardOpenForThisInstance?.Value !== true) return null;
      const win = manager.m_ownerWindow, element = win?.document?.activeElement;
      if (!element) return null;
      if (element.isContentEditable) return {win, element, rich:true};
      if (element.tagName === 'TEXTAREA' || element.tagName === 'INPUT' && typeof element.selectionStart === 'number')
        return {win, element, rich:false};
    } catch (_) {}
    return null;
  }
  const WORD = /[\p{L}\p{N}_]/u;
  const wordEnd = (text, at) => { while (at < text.length && !WORD.test(text[at])) at++; while (at < text.length && WORD.test(text[at])) at++; return at; };
  const wordStart = (text, at) => { while (at > 0 && !WORD.test(text[at - 1])) at--; while (at > 0 && WORD.test(text[at - 1])) at--; return at; };
  const lineStart = (text, at) => text.lastIndexOf('\n', at - 1) + 1;
  const lineEnd = (text, at) => { const end = text.indexOf('\n', at); return end < 0 ? text.length : end; };
  function editField(key, mods) {
    const field = steamField();
    if (!field) return;   // a game's or an app's text box: only Steam's text channel reaches it
    const {win, element, rich} = field, doc = win.document;
    const shift = !!(mods & BITS.shift), ctrl = !!(mods & BITS.ctrl);
    if (mods & (BITS.alt | BITS.super)) return;
    const exec = command => { try { doc.execCommand(command, false); } catch (_) {} };
    if (ctrl && !shift && ({a:1, z:1, y:1, c:1, x:1})[key]) {
      if (key === 'a') rich ? exec('selectAll') : element.select();
      else exec({z:'undo', y:'redo', c:'copy', x:'cut'}[key]);
      return;
    }
    if (ctrl && shift && key === 'z') return exec('redo');
    if (rich) {
      const selection = win.getSelection();
      if (!selection) return;
      if (key === 'Delete' || key === 'Backspace') {
        if (ctrl && selection.isCollapsed) selection.modify('extend', key === 'Delete' ? 'forward' : 'backward', 'word');
        return exec(selection.isCollapsed ? (key === 'Delete' ? 'forwardDelete' : 'delete') : 'delete');
      }
      const move = {Home:['backward', ctrl ? 'documentboundary' : 'lineboundary'], End:['forward', ctrl ? 'documentboundary' : 'lineboundary'],
        Left:['backward', ctrl ? 'word' : 'character'], Right:['forward', ctrl ? 'word' : 'character'], Up:['backward', 'line'],
        Down:['forward', 'line'], PageUp:['backward', 'documentboundary'], PageDown:['forward', 'documentboundary']}[key];
      if (move) selection.modify(shift ? 'extend' : 'move', ...move);
      return;
    }
    const text = element.value || '', start = element.selectionStart, end = element.selectionEnd;
    if (start === null || end === null) return;
    const backward = element.selectionDirection === 'backward';
    const anchor = backward ? end : start, focus = backward ? start : end;
    const multi = element.tagName === 'TEXTAREA';
    if (key === 'Delete' || key === 'Backspace') {
      if (start === end && ctrl) {
        if (key === 'Delete') element.setSelectionRange(start, wordEnd(text, start));
        else element.setSelectionRange(wordStart(text, start), start);
      }
      return exec(element.selectionStart === element.selectionEnd && key === 'Delete' ? 'forwardDelete' : 'delete');
    }
    let to = null;
    if (key === 'Left') to = ctrl ? wordStart(text, focus) : shift ? Math.max(0, focus - 1) : Math.min(start, end);
    else if (key === 'Right') to = ctrl ? wordEnd(text, focus) : shift ? Math.min(text.length, focus + 1) : Math.max(start, end);
    else if (key === 'Home') to = ctrl || !multi ? 0 : lineStart(text, focus);
    else if (key === 'End') to = ctrl || !multi ? text.length : lineEnd(text, focus);
    else if (key === 'PageUp') to = 0;
    else if (key === 'PageDown') to = text.length;
    else if (key === 'Up' || key === 'Down') {
      if (!multi) to = key === 'Up' ? 0 : text.length;
      else {
        const column = focus - lineStart(text, focus);
        if (key === 'Up') { const here = lineStart(text, focus); to = here ? Math.min(lineStart(text, here - 1) + column, here - 1) : 0; }
        else { const next = lineEnd(text, focus); to = next < text.length ? Math.min(next + 1 + column, lineEnd(text, next + 1)) : text.length; }
      }
    }
    if (to === null) return;   // F-keys, Insert, Print Screen…: nothing in a text box
    if (shift) element.setSelectionRange(Math.min(anchor, to), Math.max(anchor, to), to < anchor ? 'backward' : 'forward');
    else element.setSelectionRange(to, to);
  }

  function type(text) {
    if (host) {
      try { window.frameworkKeyboardHost(text === 'VKClose' ? {type:'close'} : {type:'key', text}); } catch (_) { return false; }
      return true;
    }
    if (text.startsWith(EDIT)) {
      const [key, mods] = text.slice(EDIT.length).split(':');
      try { editField(key, Number(mods) || 0); } catch (_) {}
      return true;
    }
    const manager = findManager();
    if (!manager) return fallBack('Steam keyboard lost');
    try { manager.HandleVirtualKeyDown(text); } catch (_) { return fallBack('Steam keyboard refused a key'); }
    return true;
  }

  // ---- Drawing ----
  const look = config.look;
  const rgb = hex => [1, 3, 5].map(i => parseInt(hex.slice(i, i + 2), 16));
  const rgba = (hex, alpha) => `rgba(${rgb(hex).join(',')},${Math.max(0, Math.min(1, alpha)).toFixed(3)})`;
  const light = hex => { const [r, g, b] = rgb(hex).map(v => v / 255); return 0.2126 * r + 0.7152 * g + 0.0722 * b > 0.55; };
  const alpha = look.key_opacity / 100 * (look.style === 'outline' ? 0.3 : 1);
  const hover = colors.hover, pressed = colors.pressed, hi = colors.highlight, label = colors.label;
  const lit = c => ({glow:`0 0 10px ${rgba(c, .85)}, inset 0 0 8px ${rgba(c, .5)}`, flat:`inset 0 0 0 2px ${c}`,
    outline:`inset 0 0 0 2px ${c}, 0 0 8px ${rgba(c, .5)}`, raised:`inset 0 0 0 2px ${c}, 0 2px 0 rgba(0,0,0,.5)`}[look.style] ||
    `inset 0 0 0 2px ${c}`);
  const rest = {glow:`0 0 0 1px ${rgba(hi, .35)}, inset 0 0 6px ${rgba(hi, .18)}`, outline:`inset 0 0 0 1.5px ${rgba(label, .45)}`,
    raised:'inset 0 1px 0 rgba(255,255,255,.14), 0 2px 0 rgba(0,0,0,.5)'}[look.style] || 'none';
  const glow = look.style === 'glow';
  const R = '#' + ROOT_ID;
  const style = document.createElement('style');
  style.id = STYLE_ID; style.dataset.framework = 'framework-keyboard';  // the system theme leaves it alone
  style.textContent =
    `body>:not(${R}):not(style):not(script){visibility:hidden!important}` +
    `${R}{position:fixed;inset:0;z-index:2147483647;background:transparent;pointer-events:none;` +
      `font:600 12px/1 "Motiva Sans","Noto Sans",Arial,sans-serif;color:${label};user-select:none;overflow:hidden;touch-action:none}` +
    // The background is a panel just around the keys (Background Opacity); the rest stays clear.
    `${R} .panel{position:absolute;box-sizing:border-box;border-radius:${look.roundness + 4}px;` +
      `background:${rgba(colors.background, look.background_opacity / 100)};pointer-events:none}` +
    `${R} .k{position:absolute;pointer-events:auto;box-sizing:border-box;display:flex;align-items:center;justify-content:center;flex-direction:column;` +
      `border-radius:${look.roundness}px;background:${rgba(colors.key, alpha)};box-shadow:${rest};color:${label};` +
      `white-space:nowrap;overflow:hidden;cursor:default;transition:background .06s,box-shadow .06s}` +
    `${R} .k.s{background:${rgba(colors.special, alpha)}}` +
    `${R} .k small{font-size:.72em;opacity:.7;margin-bottom:2px}` +
    `${R} .k.on{background:${rgba(colors.active, Math.max(alpha, .85))};color:${label}}` +
    `${R} .k.locked{box-shadow:inset 0 0 0 2px ${hi}}` +
    `${R} .k.fn{color:${hi}}` +
    `${R} .k.off{opacity:.3}` +
    `${R} .k:is(:hover,.aimed):not(.off){background:${hover};color:${light(hover) ? '#000' : '#fff'};box-shadow:${lit(hover)};` +
      `text-shadow:${glow ? `0 0 4px ${rgba(hover, .6)}` : 'none'}}` +
    `${R} .k.down:not(.off){background:${pressed};color:${light(pressed) ? '#000' : '#fff'};box-shadow:${lit(pressed)}}` +
    `${R} .k.chip.empty{visibility:hidden}` +
    `${R} svg.trail{position:absolute;left:0;top:0;width:100%;height:100%;pointer-events:none;overflow:visible}` +
    `${R} svg.trail polyline{fill:none;stroke:${hi};stroke-opacity:.7;stroke-linecap:round;stroke-linejoin:round}` +
    `${R} .handle{position:absolute;pointer-events:auto;background:${rgba(colors.special, Math.max(alpha, .9))};box-shadow:${rest}}` +
    `${R} .grip{position:absolute;box-sizing:border-box;pointer-events:auto;border-style:solid;border-color:${rgba(hi, .85)}}` +
    `${R} .handle:hover{background:${hover}}${R} .grip:hover{border-color:${hover}}`;
  const root = document.createElement('div');
  root.id = ROOT_ID;
  root.setAttribute('role', 'group');
  root.setAttribute('aria-label', 'FrameWork Keyboard');
  const keys = [];   // [element, id, x, y, w, h] in key units
  const panel = document.createElement('div');
  panel.className = 'panel';
  root.appendChild(panel);

  // Rows of [id, width, height] and {gap}; "gap_after" adds space below a row. Swipe Typing's strip
  // of words sits above them: its room is kept with Swipe off too, so switching it leaves the keys
  // as large and where they were (only the panel behind them grows up into the strip). "side": keys
  // in a column at the rows' right, sharing their height in "side_slots" slots (Hide and the
  // keyboard's buttons on most layouts).
  const STRIP = 0.8, SIDE_GAP = 0.25, SIDE_WIDTH = 1.5;
  function addKey(id, x, keyY, w, h) {
    const element = document.createElement('div');
    element.className = 'k' + (isChar(id) || KEYPAD[id] || id === 'Space' ? '' : ' s');
    element.dataset.key = String(id);
    keys.push([element, String(id), x, keyY, w, h]);
    root.appendChild(element);
  }
  let y = STRIP, widest = 0;
  for (const row of config.layout.rows) {
    const items = Array.isArray(row) ? row : row.keys || [];
    let x = 0;
    for (const item of items) {
      if (item && typeof item === 'object' && !Array.isArray(item)) { x += Number(item.gap) || 0; continue; }
      const [id, w = 1, h = 1] = Array.isArray(item) ? item : [item];
      addKey(id, x, y, w, h);
      x += w;
    }
    widest = Math.max(widest, x);
    y += 1 + (Array.isArray(row) ? 0 : Number(row.gap_after) || 0);
  }
  const side = Array.isArray(config.layout.side) ? config.layout.side : [];
  if (side.length) {
    const x = widest + SIDE_GAP, h = (y - STRIP) / Math.max(side.length, config.layout.side_slots | 0);
    side.forEach((id, i) => addKey(id, x, STRIP + i * h, SIDE_WIDTH, h));
    widest = x + SIDE_WIDTH;
  }
  const tall = y;
  const centers = {}, ideals = new Map();   // the letters' centres (key units); each word's own path
  for (const [, id, x, keyY, w, h] of keys) if (/^[a-z]$/.test(id)) centers[id] = [x + w / 2, keyY + h / 2];
  const chips = [];
  let trail = null, geometry = {left:0, top:0, unit:1};
  if (swipeWords) {
    for (let i = 0; i < 4; i++) {
      const chip = document.createElement('div');
      chip.className = 'k s chip empty';
      chips.push(chip);
      root.appendChild(chip);
    }
    if (typeof document.createElementNS === 'function') {
      const SVG = 'http://www.w3.org/2000/svg';
      trail = document.createElementNS(SVG, 'svg');
      trail.setAttribute('class', 'trail');
      trail.appendChild(document.createElementNS(SVG, 'polyline'));
      root.appendChild(trail);
    }
  }
  // The panel's move handle and resize grip (host): drawn here, held by the panel itself.
  let handle = null, grip = null;
  if (host) {
    handle = Object.assign(document.createElement('div'), {className:'handle'});
    grip = Object.assign(document.createElement('div'), {className:'grip'});
    root.appendChild(handle); root.appendChild(grip);
  }
  // Where Steam's own keys are (hidden, still laid out): SteamVR's grab handle sits on the strip below
  // them, so FrameWork's keys stay out of it. Without them, the strip Steam leaves (15%).
  // In the panel: its whole page, less a margin (HOST_PAD) and the strip below the keys for the
  // move handle and the resize grip (HOST_BELOW), in key units.
  const HOST_PAD = 0.15, HOST_BELOW = 0.65;
  function area() {
    if (host) {
      const unit = Math.min(innerWidth / (widest + 2 * HOST_PAD), innerHeight / (tall + HOST_BELOW + 2 * HOST_PAD));
      return {l:HOST_PAD * unit, t:HOST_PAD * unit, r:innerWidth - HOST_PAD * unit, b:(HOST_PAD + tall) * unit};
    }
    let l = Infinity, t = Infinity, r = -Infinity, b = -Infinity;
    for (const element of document.querySelectorAll('[class*="KeyTheme_"]')) {
      if (element.closest('#' + ROOT_ID)) continue;
      const box = element.getBoundingClientRect();
      if (!box.width || !box.height) continue;
      l = Math.min(l, box.left); t = Math.min(t, box.top); r = Math.max(r, box.right); b = Math.max(b, box.bottom);
    }
    if (!(r - l > innerWidth * 0.5 && b - t > innerHeight * 0.4 && b <= innerHeight))
      return {l:5, t:6, r:innerWidth - 6, b:Math.round(innerHeight * 0.85)};
    return {l, t, r, b};
  }
  function place() {
    const gap = 0.08, box = area(), width = box.r - box.l, height = box.b - box.t;
    const unit = Math.max(8, Math.min(width / widest, height / tall));
    const left = box.l + (width - widest * unit) / 2, top = box.t + (height - tall * unit) / 2;
    root.style.fontSize = Math.round(unit * 0.34) + 'px';
    const pad = Math.max(3, unit * 0.12);
    const strip = swipeWords ? 0 : STRIP * unit;   // without Swipe, the panel starts at the keys
    Object.assign(panel.style, {left:left - pad + 'px', top:top + strip - pad + 'px', width:widest * unit + 2 * pad + 'px',
      height:tall * unit - strip + 2 * pad + 'px'});
    // OpenVR's page coordinates start at the lower left. Keep the target on the visible panel
    // even when a compact layout leaves empty space on either side of the viewport.
    state.corner = [Math.min(1, (left + widest * unit + pad) / innerWidth),
      Math.max(0, 1 - (top + tall * unit + pad) / innerHeight)];
    for (const [element, , x, y, w, h] of keys) {
      Object.assign(element.style, {left:left + (x + gap / 2) * unit + 'px', top:top + (y + gap / 2) * unit + 'px',
        width:(w - gap) * unit + 'px', height:(h - gap) * unit + 'px'});
    }
    geometry = {left, top, unit};
    const chipWidth = widest / (chips.length || 1);
    chips.forEach((chip, i) => Object.assign(chip.style, {left:left + (i * chipWidth + gap / 2) * unit + 'px',
      top:top + gap / 2 * unit + 'px', width:(chipWidth - gap) * unit + 'px', height:(STRIP - gap) * unit + 'px'}));
    trail?.firstChild.setAttribute('stroke-width', (unit * 0.14).toFixed(1));
    if (handle) {
      const below = top + tall * unit + pad + (HOST_BELOW * unit - pad) / 2, thick = Math.max(4, unit * 0.16);
      Object.assign(handle.style, {left:left + (widest / 2 - 1.75) * unit + 'px', top:below - thick / 2 + 'px',
        width:3.5 * unit + 'px', height:thick + 'px', borderRadius:thick + 'px'});
      const size = unit * 0.5;
      Object.assign(grip.style, {left:left + widest * unit + pad - size + 'px', top:below - size / 2 + 'px',
        width:size + 'px', height:size + 'px', borderWidth:'0 ' + thick * 0.6 + 'px ' + thick * 0.6 + 'px 0'});
    }
  }
  function enterLabel() {
    try { return !desktop && !host && findManager()?.GetEnterKeyLabel?.() || labels.Enter || 'Enter'; } catch (_) { return 'Enter'; }
  }
  function paint() {
    for (const [element, id] of keys) {
      const shown = target(id), modifier = MODIFIERS[shown];
      let text = shown === 'Enter' ? enterLabel() : labels[shown] ?? shown;
      let small = '';
      if (isChar(shown)) {
        text = charFor(shown);
        if (!latch.shift && shifted[shown]) small = shifted[shown];
      } else if (KEYPAD[shown]) text = KEYPAD[shown];
      else if (BUTTON_TEXT[shown]) { small = BUTTON_TEXT[shown][0]; text = BUTTON_TEXT[shown][1](); }
      element.replaceChildren(...(small ? [Object.assign(document.createElement('small'), {textContent:small})] : []),
        document.createTextNode(text));
      if (text.length > 4) element.style.fontSize = '.78em'; else element.style.fontSize = '';
      const lockedNow = modifier === 'shift' ? latch.shift === 2 : id === 'CapsLock' && latch.caps;
      const numLock = !desktop && shown === 'NumLock';
      const on = modifier ? !!latch[modifier] : id === 'Fn' ? !!latch.fn : numLock ? latch.num :
        id === TARGET ? typingOnPc : id === PC_KEYS ? pcKeysHere : id === SWIPE ? swipeOn : id === 'CapsLock' && latch.caps;
      const works = !!modifier || id === 'Fn' || id === 'CapsLock' || numLock || meaning(id) !== null;
      element.classList.toggle('on', on);
      element.classList.toggle('locked', lockedNow);
      element.classList.toggle('fn', !!latch.fn && !!fnMap[id]);
      element.classList.toggle('off', !works);
      element.setAttribute('aria-label', BUTTON_TEXT[shown] ? `${small} ${text}: switch` : labels[shown] ?? text);
    }
  }
  const clearOneShots = () => {
    for (const name of ['ctrl', 'alt', 'super', 'fn']) latch[name] = 0;
    if (latch.shift === 1) latch.shift = 0;
  };
  function press(id) {
    const modifier = MODIFIERS[target(id)];
    if (modifier) {
      if (modifier === 'shift') latch.shift = (latch.shift + 1) % 3;
      else if (latch[modifier]) {
        // A modifier tapped again with nothing between: the modifiers alone (Super opens the start menu).
        if (desktop) type(`${CSI}0;${1 + bits()}u`);
        clearOneShots();
      } else latch[modifier] = 1;
      paint();
      return;
    }
    if (id === 'Fn') { latch.fn = latch.fn ? 0 : 1; paint(); return; }
    if (id === 'CapsLock') { latch.caps = !latch.caps; paint(); return; }
    if (!desktop && target(id) === 'NumLock') { latch.num = !latch.num; paint(); return; }
    if (swiped && target(id) === 'Backspace' && !bits()) { unswipe(); return; }
    const text = meaning(id);
    if (text === null) return;
    const panelMessage = {[HAND_TO_PC]:{type:'type_on_pc'}, [PC_KEYS_SWITCH]:{type:'pc_keyboard', on:!pcKeysHere},
      [SWIPE_SWITCH]:{type:'swipe', on:!swipeOn}}[text];
    if (panelMessage && host) {
      if (panelMessage.type === 'type_on_pc') return;
      try { window.frameworkKeyboardHost({type:'switch', which:panelMessage.type, on:panelMessage.on}); } catch (_) {}
      return;
    }
    if (panelMessage) {
      try {
        const channel = new BroadcastChannel(KEYBOARD_CHANNEL);
        channel.postMessage(panelMessage);
        channel.close();
      } catch (_) {}
      return;
    }
    // A letter or digit after a swiped word starts the next word; punctuation sticks to it.
    const spaced = !!swiped && /^[\p{L}\p{N}]$/u.test(text);
    if (spaced && type(' ') === false) return null;
    if (type(text) === false) return null;
    lastTyped = [...text].length === 1 ? text : null;
    if (swiped) { swiped = null; paintChips(); }
    clearOneShots();
    paint();
    return (spaced ? ' ' : '') + text;   // what it typed (a swipe that follows takes it back)
  }

  // ---- Swipe Typing ----
  const BACK = desktop || field ? '\b' : 'Backspace';
  const WORDLIKE = /[\p{L}\p{N}.,!?;:)\]"']/u;
  let gesture = null, swiped = null, lastTyped = null;   // swiped: {space, word, options, words: shown -> listed}
  const cursors = new Map();   // Steam's cursors: where each last was (page px)
  // Steam's laser holds its pointerdown for as long as the trigger is held, but sends no pointermove
  // while it does: the slide comes through Steam's cursor callback (the cursor that pressed).
  const casingNow = () => latch.shift === 2 || latch.caps && !latch.shift ? 'upper' : latch.shift && !latch.caps ? 'first' : '';
  const typeText = text => [...text].every(char => type(char) !== false);
  function paintChips() {
    chips.forEach((chip, i) => {
      const word = swiped?.options[i] || '';
      chip.textContent = word;
      chip.dataset.word = word;
      chip.classList.toggle('empty', !word);
      chip.classList.toggle('on', !!word && word === swiped.word);
      chip.setAttribute('aria-label', word ? 'Use ' + word : '');
    });
  }
  function learn(word) {
    if (!word) return;
    picks[word] = Math.min(99, (picks[word] || 0) + 1);
    const kept = Object.entries(picks);
    if (kept.length > MAX_PICKS) delete picks[kept.sort((a, b) => a[1] - b[1])[0][0]];
  }
  function unswipe() {
    for (let i = [...swiped.space + swiped.word].length; i > 0; i--) if (type(BACK) === false) return;
    swiped = null; lastTyped = null;
    paintChips();
  }
  function choose(word) {
    if (!swiped || !word || word === swiped.word) return;
    for (let i = [...swiped.word].length; i > 0; i--) if (type(BACK) === false) return;
    if (!typeText(word)) return;
    swiped.word = word; lastTyped = word.at(-1);
    learn(swiped.words[word]);
    paintChips();
  }
  for (const chip of chips) {
    chip.addEventListener('pointerdown', event => { event.preventDefault(); choose(chip.dataset.word); });
  }
  function drawTrail() {
    trail?.firstChild.setAttribute('points', gesture ? pathOf(gesture).map(p => p[0].toFixed(1) + ',' + p[1].toFixed(1)).join(' ') : '');
  }
  // A letter types as it is pressed, as on any keyboard; if the press then slides away across the
  // letters, it was a swipe, and the word it traced takes that letter's place when it is let go.
  function startSwipe(id, element, event) {
    const at = [event.clientX, event.clientY];
    const casing = casingNow();
    const before = lastTyped, typed = press(id);
    if (!at.every(Number.isFinite) || typed == null) return;
    // The cursor that pressed: whichever Steam last saw nearest to where the press landed.
    let cursor = null, nearest = geometry.unit;
    for (const [which, point] of cursors) if (between(point, at) < nearest) { nearest = between(point, at); cursor = which; }
    gesture = {id, element, tracks:{page:[at], cursor:[at]}, cursor, pointerId:event.pointerId, casing, before, typed};
  }
  // The press's path. Steam's cursor and the page's own moves of its pointer both follow the laser, but
  // the cursor runs a few pixels behind: folded together they zigzag along the slide, and a longer word
  // wins (seen 2026-12-15: 'alien' typed 'acetaminophen'). So each is kept on its own and the one that
  // heard more is the path (Steam has sent the page no moves at all during a press, or only one).
  const pathOf = done => done.tracks.page.length >= done.tracks.cursor.length ? done.tracks.page : done.tracks.cursor;
  // Whether a press has left its key (in key units): from then on it is a swipe, not a tap.
  const strayed = done => pathOf(done).some(point => between(point, done.tracks.page[0]) >= TAP_REACH * geometry.unit);
  function follow(at, track) {
    const points = gesture?.tracks[track];
    if (!points || !at.every(Number.isFinite) || between(at, points.at(-1)) < 1) return;
    points.push(at);
    drawTrail();
  }
  function cancelSwipe() {
    gesture?.element.classList.remove('down');
    gesture = null;
    drawTrail();
  }
  function endSwipe() {
    const done = gesture;
    cancelSwipe();
    if (!strayed(done)) return;   // a tap: its letter typed when pressed
    finishSwipe(done);
  }
  function finishSwipe(done) {
    const toKeys = ([x, y]) => [(x - geometry.left) / geometry.unit, (y - geometry.top) / geometry.unit];
    const path = pathOf(done).map(toKeys);
    const cased = word => done.casing === 'upper' ? word.toUpperCase() :
      done.casing === 'first' ? word[0].toUpperCase() + word.slice(1) : word;
    const found = decodeSwipe(path, centers, ideals), options = [], words = {};
    for (const word of found) {
      if (options.length === chips.length) break;
      if (!words[cased(word)]) { words[cased(word)] = word; options.push(cased(word)); }
    }
    if (!options.length) return;   // no word: the letter pressed stays
    for (let i = [...done.typed].length; i > 0; i--) if (type(BACK) === false) return;
    const space = done.before && WORDLIKE.test(done.before) ? ' ' : '';
    if (!typeText(space + options[0])) return;
    swiped = {space, word:options[0], options, words};
    lastTyped = options[0].at(-1);
    clearOneShots();
    paint(); paintChips();
  }
  function repeatable(id) {
    const key = target(id);
    return !MODIFIERS[key] && !NO_REPEAT.has(key);
  }
  const stopRepeat = () => {
    clearTimeout(state.repeatDelay); clearInterval(state.repeatTimer);
    for (const [element] of keys) element.classList.remove('down');
  };
  for (const [element, id] of keys) {
    element.addEventListener('pointerdown', event => {
      event.preventDefault();
      stopRepeat();
      if (element.classList.contains('off')) return;
      if (gesture) cancelSwipe();
      element.classList.add('down');
      const again = repeatable(id) && meaning(id);
      // A letter, with nothing but Shift held, may also start a swipe (typed now either way).
      if (swipeWords && /^[a-z]$/.test(target(id)) && !(bits() & ~BITS.shift)) startSwipe(id, element, event);
      else press(id);
      const held = gesture?.element === element ? gesture : null;
      if (again && state.active) {
        let count = 0;
        state.repeatDelay = setTimeout(() => {
          state.repeatTimer = setInterval(() => {
            // A press that slid away is a swipe: it never repeats its letter.
            if (held && (gesture !== held || strayed(held))) { stopRepeat(); return; }
            if (++count > 200 || !state.active || type(again) === false) { stopRepeat(); return; }
            if (held) held.typed += again;
          }, 50);
        }, 420);
      }
    });
    for (const kind of ['pointerup', 'pointerleave', 'pointercancel']) element.addEventListener(kind, stopRepeat);
  }
  // Steam's VR cursors can move over the keyboard without producing browser :hover.
  // Its cursor callback reports viewport coordinates for each hand independently.
  const aimed = new Map();
  function aim(cursor, next) {
    const previous = aimed.get(cursor);
    if (previous === next) return;
    if (next) aimed.set(cursor, next); else aimed.delete(cursor);
    if (previous && ![...aimed.values()].includes(previous)) previous.classList.remove('aimed');
    next?.classList.add('aimed');
  }
  function clearAim() {
    for (const element of aimed.values()) element.classList.remove('aimed');
    aimed.clear();
  }
  const cursorApi = window.SteamClient?.OpenVR?.VROverlay;
  if (cursorApi?.RegisterForCursorMovement) {
    state.cursorSubscription = cursorApi.RegisterForCursorMovement((cursor, active, x, y) => {
      const on = active && Number.isFinite(x) && Number.isFinite(y);
      const hit = on ? document.elementFromPoint(x, y) : null;
      aim(cursor, hit?.closest('#' + ROOT_ID + ' .k'));
      if (!on) return;
      cursors.set(cursor, [x, y]);
      // A swipe follows the cursor that pressed, beside the page's own moves of its pointer (pathOf).
      if (gesture) {
        if (gesture.cursor === null && between([x, y], pathOf(gesture).at(-1)) < geometry.unit) gesture.cursor = cursor;
        if (gesture.cursor === cursor) follow([x, y], 'cursor');
      }
    });
  }
  // Shown again: latches start released, and Enter shows what the field calls it.
  const listen = (where, kind, listener) => { where.addEventListener(kind, listener, true); state.listeners.push([where, kind, listener]); };
  state.reset = () => {
    stopRepeat(); clearAim(); cancelSwipe();
    Object.assign(latch, {shift:0, ctrl:0, alt:0, super:0, fn:0});
    swiped = null; lastTyped = null;
    paint(); paintChips();
  };
  listen(document, 'visibilitychange', state.reset);
  listen(window, 'resize', place);
  // Steam moves focus about while its laser holds a press: a swipe ends only with its own pointer.
  listen(window, 'blur', () => { stopRepeat(); clearAim(); });
  if (swipeWords) {
    // Only the press's own pointer: Steam's hover pointer (or the other hand's) never steers it.
    const own = event => gesture && (gesture.pointerId == null || event.pointerId === gesture.pointerId);
    listen(document, 'pointermove', event => {
      if (own(event)) follow([event.clientX, event.clientY], 'page');
    });
    listen(document, 'pointerup', event => { if (own(event)) endSwipe(); });
    listen(document, 'pointercancel', event => { if (own(event)) cancelSwipe(); });
  }

  (document.head || document.documentElement).appendChild(style);
  document.body.appendChild(root);
  place(); paint();
  // The panel's size for these keys (key units), and where its handle strip starts.
  if (host) state.hostSize = {width:widest + 2 * HOST_PAD, height:tall + HOST_BELOW + 2 * HOST_PAD, keys:HOST_PAD + tall};
  // Steam re-rendering its page must not drop FrameWork's keyboard.
  state.observer = new MutationObserver(() => {
    if (!state.active) return;
    if (!style.isConnected) (document.head || document.documentElement).appendChild(style);
    if (!root.isConnected) document.body.appendChild(root);
  });
  for (const parent of new Set([document.body, style.parentNode])) state.observer.observe(parent, {childList:true});
  state.active = true; state.hash = config.hash; state.error = '';
  return {active:true, layout:config.layout_id, mode:config.mode, corner:state.corner, ...(host ? {host:state.hostSize} : {}),
    ...(swipeWords ? {swipe:true, ...report} : {})};
})

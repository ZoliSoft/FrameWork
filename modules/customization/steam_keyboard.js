// FrameWork's keyboard for Steam's own text fields. Runs on Steam's dashboard page
// (valve.steam.gamepadui.main), whose `frameworkCall` binding reaches the service.
//
// Steam shows its headset keyboard for one of its fields through its keyboard manager (the object behind
// every Steam keyboard key; one class for all of Steam's windows): SetVirtualKeyboardShownInternal, which
// asks SteamVR for its keyboard (SteamClient.OpenVR.Keyboard.Show). While SteamVR's keyboard shows,
// SteamVR hides the controllers from every other app, so the PC's monitors, moving the Panel and the
// Bracer's touch stop working. Here that one method asks FrameWork instead (steam_keyboard {open, field}):
// FrameWork's keyboard panel opens for the field, and its keys come back to key(), which types them into
// the field Steam opened it for. Steam's keyboard button (its standalone keyboard: no field) gets
// FrameWork's own keyboard, which types on the PC or the Frame (framework/steam_keys.py).
//
// Steam keeps its own state as if its keyboard showed (SetVRKeyboardOpenForThisInstance), so its fields
// and its standalone keyboard behave as they do with it; closing it (Hide, Enter, the field going) goes
// through Steam's own way too. Should FrameWork's not show, fallback() shows Steam's after all, and with
// the switch off (enabled false) the method is Steam's own again. A game's keyboard, and a web page's in
// Steam, are SteamVR's: they never come through here.
//
// Called again with its config (the service re-checks every few seconds): the patch is kept on the
// class itself, with Steam's own method beside it, so a reloaded page replaces it rather than adding one.
(config) => {
  const NAME = 'FrameWorkSteamKeys';
  const ORIGINAL = '__frameworkShownInternal', STATE = '__frameworkSteamKeys';
  const FOCUS_MS = 60;
  const enabled = config?.enabled === true;

  const isManager = object => {
    try {
      return !!object && typeof object.HandleVirtualKeyDown === 'function' &&
        typeof object.SetVirtualKeyboardShownInternal === 'function' && typeof object.BUseVRKeyboard === 'function' &&
        typeof object.SetVRKeyboardOpenForThisInstance === 'function';
    } catch (_) { return false; }
  };
  // This window's manager, from the React tree of Steam's own page (as framework_keyboard.js finds it).
  function findManager() {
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
    for (const element of document.querySelectorAll('body *')) {
      const fiberKey = Object.keys(element).find(name => name.startsWith('__reactFiber'));
      if (!fiberKey) continue;
      let fiber = element[fiberKey];
      for (let depth = 0; fiber && depth < 60; depth++, fiber = fiber.return) {
        const stateNode = fiber.stateNode instanceof Node ? null : fiber.stateNode;
        const hit = look(fiber.memoizedProps, 0) || look(stateNode, 0);
        if (hit) return hit;
      }
    }
    return null;
  }

  const proto = window[NAME]?.proto || Object.getPrototypeOf(findManager() || {});
  if (!proto || typeof proto.SetVirtualKeyboardShownInternal !== 'function')
    return {installed:false, error:'Steam keyboard manager not found'};
  const original = proto[ORIGINAL] || proto.SetVirtualKeyboardShownInternal;
  const state = proto[STATE] || (proto[STATE] = {active:null, seq:2000000000});

  // The text box Steam's keyboard would type into: the focused one of the window it is open for.
  const fieldOf = win => {
    try {
      const element = win?.document?.activeElement;
      if (!element) return null;
      if (element.isContentEditable) return {win, element, multi:true};
      if (element.tagName === 'TEXTAREA') return {win, element, multi:true};
      if (element.tagName === 'INPUT' && typeof element.selectionStart === 'number') return {win, element, multi:false};
    } catch (_) {}
    return null;
  };
  // To the service; false when the binding isn't there (the page is being replaced).
  const tell = arg => {
    try {
      state.seq = state.seq >= 2147483000 ? 2000000000 : state.seq + 1;
      window.frameworkCall(JSON.stringify({id:state.seq, action:'steam_keyboard', arg}));
      return true;
    } catch (_) { return false; }
  };
  // Steam's keyboard closed for `active`, as if SteamVR's had: Steam's own state follows.
  const close = (active, quiet) => {
    if (state.active === active) state.active = null;
    try { active.manager.SetVRKeyboardOpenForThisInstance(false); } catch (_) {}
    if (!quiet) tell({open:false, field:active.field});
  };

  if (!enabled) {
    if (proto[ORIGINAL]) { proto.SetVirtualKeyboardShownInternal = proto[ORIGINAL]; delete proto[ORIGINAL]; }
    if (state.active) close(state.active, true);
    delete window[NAME];
    return {installed:false, error:''};
  }

  proto[ORIGINAL] = original;
  proto.SetVirtualKeyboardShownInternal = function (show) {
    try {
      if (this.m_KeyboardOwners?.size && this.BUseVRKeyboard() && typeof window.frameworkCall === 'function') {
        if (show) {
          if (state.active && state.active.manager !== this) close(state.active, true);
          const active = {manager:this, field:false};
          state.active = active;
          this.SetVRKeyboardOpenForThisInstance(true);
          // Which keyboard: a field's, once Steam has focused it (its rich text box focuses only after
          // asking), or its standalone keyboard's (no field).
          setTimeout(() => {
            if (state.active !== active) return;
            active.field = !!fieldOf(active.manager.m_ownerWindow);
            if (tell({open:true, field:active.field})) return;
            close(active, true);
            try { original.call(active.manager, true); } catch (_) {}
          }, FOCUS_MS);
          return;
        } else if (state.active?.manager === this) {
          close(state.active, false);
          return;
        }
      }
    } catch (_) {}
    return original.call(this, show);
  };

  // Enter in Steam's field: Steam's own handler for it if the field has one, else a new line in a
  // multi-line box, else the key itself (Steam's fields act on its keydown). Then the field is done.
  function enter(active, field) {
    const {win, element, multi} = field;
    if (active.manager.m_ActiveElementProps?.onEnterKeyPress) active.manager.HandleVirtualKeyDown('Enter');
    else if (multi) win.document.execCommand('insertLineBreak', false);
    else for (const type of ['keydown', 'keypress', 'keyup'])
      element.dispatchEvent(new win.KeyboardEvent(type, {key:'Enter', code:'Enter', keyCode:13, which:13, bubbles:true, cancelable:true}));
    if (state.active === active) active.manager.SetVirtualKeyboardHidden();
  }

  window[NAME] = {
    proto,
    version: 1,
    // Characters, \b (Backspace) and \n (Enter) from FrameWork's keyboard panel: false when there is
    // no field of Steam's to type into (its keyboard is closed, or the field lost focus).
    key(text) {
      const active = state.active;
      const field = active?.field ? fieldOf(active.manager.m_ownerWindow) : null;
      if (!field || typeof text !== 'string') return false;
      // A field with its own key handler (Steam's chat, a game's remote box) takes the keys as Steam's
      // keyboard sends them; its override (SteamVR's text channel) would take nothing here.
      const own = !active.manager.m_fnVROnTextEnteredOverride && active.manager.m_ActiveElementProps?.onTextEntered;
      for (const ch of text) {
        if (ch === '\n') { enter(active, field); return true; }
        if (own) active.manager.HandleVirtualKeyDown(ch === '\b' ? 'Backspace' : ch);
        else if (ch === '\b') field.win.document.execCommand('delete', false);
        else if (ch >= ' ') field.win.document.execCommand('insertText', false, ch);
      }
      return true;
    },
    // FrameWork's keyboard closed (Hide, the Bracer, another keyboard): Steam's is closed too, by its
    // own state alone (Steam's method would close SteamVR's keyboard, perhaps a game's).
    dismiss() {
      const active = state.active;
      if (!active) return false;
      close(active, true);
      return true;
    },
    // FrameWork's keyboard couldn't show: Steam's own, for the same field.
    fallback() {
      const active = state.active;
      if (!active) return false;
      close(active, true);
      try { original.call(active.manager, true); } catch (_) { return false; }
      return true;
    },
    status() { return {active:!!state.active, field:!!state.active?.field}; },
  };
  return {installed:true, error:''};
}

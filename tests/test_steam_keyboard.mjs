import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

const source = readFileSync(new URL('../modules/customization/steam_keyboard.js', import.meta.url), 'utf8');

// Steam's keyboard manager as probed on the Frame (2026-12-16): one class for all of Steam's windows,
// SetVirtualKeyboardShownInternal asking SteamVR for its keyboard (OpenVR.Keyboard.Show/Hide).
function steam() {
  const vr = [], typed = [], keyDowns = [];
  class Manager {
    constructor(win) {
      this.m_ownerWindow = win; this.m_KeyboardOwners = new Set([1]); this.open = false; this.cleared = 0;
      this.m_fnVROnTextEnteredOverride = null; this.m_ActiveElementProps = {};
    }
    BUseVRKeyboard() { return true; }
    HandleVirtualKeyDown(key) { keyDowns.push(key); if (key === 'Enter') this.m_ActiveElementProps?.onEnterKeyPress?.(); }
    SetVirtualKeyboardShownInternal(show) { vr.push(show ? 'Show' : 'Hide'); }
    SetVirtualKeyboardVisible() { this.SetVirtualKeyboardShownInternal(true); }
    SetVirtualKeyboardHidden() { this.SetVirtualKeyboardShownInternal(false); }
    SetVRKeyboardOpenForThisInstance(open) { if (!open) this.cleared++; this.open = open; }
  }
  const input = {tagName:'INPUT', selectionStart:0, isContentEditable:false, events:[],
    dispatchEvent(event) { this.events.push(event.type + ':' + event.key); return true; }};
  const document = {activeElement:input, execCommand:(command, _ui, value) => { typed.push(value === undefined ? command : command + ':' + value); return true; }};
  const win = {document, KeyboardEvent:class { constructor(type, init) { this.type = type; this.key = init.key; } }};
  const manager = new Manager(win);
  const calls = [], timers = [];
  const element = {__reactFiber$x:{memoizedProps:{manager}, return:null}};
  const window = {frameworkCall:payload => calls.push(JSON.parse(payload))};
  const context = vm.createContext({window, document:{querySelectorAll:() => [element]}, Node:class {}, JSON,
    setTimeout:fn => timers.push(fn)});
  const run = config => vm.runInContext('(' + source + ')', context)(config);
  const settle = () => { while (timers.length) timers.shift()(); };
  return {Manager, manager, win, input, document, window, calls, vr, typed, keyDowns, run, settle};
}

test("Steam's field gets FrameWork's keyboard, never SteamVR's, and its keys type into the field", () => {
  const s = steam();
  assert.deepEqual({...s.run({enabled:true})}, {installed:true, error:''});
  s.manager.SetVirtualKeyboardVisible();
  assert.deepEqual(s.vr, [], 'SteamVR was never asked for its keyboard');
  assert.equal(s.manager.open, true, "Steam's own state: its keyboard is up");
  s.settle();
  assert.deepEqual(s.calls.map(c => c.arg), [{open:true, field:true}]);
  assert.ok(s.calls.every(c => c.action === 'steam_keyboard' && Number.isInteger(c.id) && c.id >= 2000000000));
  assert.equal(s.window.FrameWorkSteamKeys.key('hé\b'), true);
  assert.deepEqual(s.typed, ['insertText:h', 'insertText:é', 'delete']);
  // Enter: the field's keydown, then Steam closes its keyboard its own way (and FrameWork hears).
  assert.equal(s.window.FrameWorkSteamKeys.key('\n'), true);
  assert.deepEqual(s.input.events, ['keydown:Enter', 'keypress:Enter', 'keyup:Enter']);
  assert.equal(s.manager.open, false);
  assert.deepEqual(s.calls.at(-1).arg, {open:false, field:true});
  assert.deepEqual(s.vr, []);
  assert.equal(s.window.FrameWorkSteamKeys.key('x'), false, 'closed: nothing to type into');
});

test("a field's own handlers take the keys as Steam's keyboard sends them", () => {
  const s = steam();
  s.run({enabled:true});
  let entered = 0;
  s.manager.m_ActiveElementProps = {onTextEntered:() => {}, onEnterKeyPress:() => { entered++; }};
  s.manager.SetVirtualKeyboardVisible(); s.settle();
  s.window.FrameWorkSteamKeys.key('a\b');
  assert.deepEqual(s.keyDowns, ['a', 'Backspace']);
  assert.deepEqual(s.typed, []);
  s.window.FrameWorkSteamKeys.key('\n');
  assert.equal(entered, 1);
});

test("Steam's keyboard button (no field), closing, fallback, and the switch off", () => {
  const s = steam();
  s.run({enabled:true});
  s.document.activeElement = {tagName:'DIV', isContentEditable:false};
  s.manager.SetVirtualKeyboardVisible(); s.settle();
  assert.deepEqual(s.calls.at(-1).arg, {open:true, field:false}, "its standalone keyboard: FrameWork's own opens");
  assert.equal(s.window.FrameWorkSteamKeys.key('a'), false);
  // FrameWork's closed: Steam's state follows, without SteamVR (it might close a game's keyboard).
  assert.equal(s.window.FrameWorkSteamKeys.dismiss(), true);
  assert.equal(s.manager.open, false);
  assert.deepEqual(s.vr, []);
  assert.equal(s.calls.length, 1, 'a dismissal FrameWork asked for is not reported back');
  // FrameWork's couldn't show: Steam's own keyboard after all.
  s.document.activeElement = s.input;
  s.manager.SetVirtualKeyboardVisible(); s.settle();
  assert.equal(s.window.FrameWorkSteamKeys.fallback(), true);
  assert.deepEqual(s.vr, ['Show']);
  // Applied again (a reloaded page): one patch, Steam's own method kept beside it.
  s.run({enabled:true});
  s.manager.SetVirtualKeyboardVisible(); s.settle();
  assert.deepEqual(s.vr, ['Show']);
  // Off: Steam's own method again.
  assert.deepEqual({...s.run({enabled:false})}, {installed:false, error:''});
  assert.equal(s.window.FrameWorkSteamKeys, undefined);
  s.manager.SetVirtualKeyboardVisible();
  assert.deepEqual(s.vr, ['Show', 'Show']);
});

test('without the binding (the page being replaced) Steam keeps its own keyboard', () => {
  const s = steam();
  s.run({enabled:true});
  delete s.window.frameworkCall;
  s.manager.SetVirtualKeyboardVisible();
  assert.deepEqual(s.vr, ['Show']);
  assert.equal(s.calls.length, 0);
});

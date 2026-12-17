"""FrameWork Keyboard: its settings, layouts, the watcher, and the script in a stand-in for Steam's
keyboard page (typing through Steam's keyboard manager, desktop keys, falling back to Steam's) and for
FrameWork's own keyboard panel (native/keyboard.html)."""
import asyncio
import json
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

from framework.customization import theme_colors
from framework.desktop_keys import decode, split_unfinished, strokes
from framework.framework_keyboard import (KEYBOARD_LAYOUTS, LAYOUT_IDS, SWIPE_DIGEST, SWIPE_WORDS, FrameworkKeyboard,
                                          KeyboardHandle, layout_catalog, takeover_config)
from framework.keyboard_theme import change_keyboard, keyboard_config, validate_keyboard
from framework.pc_keys import FrameTyping

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'modules/customization/framework_keyboard.js'

HARNESS = r'''
const fs = require('fs');
const source = fs.readFileSync(process.argv[1], 'utf8');
const steps = JSON.parse(fs.readFileSync(0, 'utf8'));  // stdin: a config with Swipe Typing's words is large
class Node {}
class El extends Node {
  constructor(tag) {
    super(); this.tag = tag; this.children = []; this.parent = null; this.dataset = {}; this.style = {};
    this.handlers = {}; this.attrs = {}; this.cls = new Set(); this.text = '';
    this.classList = {add: n => this.cls.add(n), remove: n => this.cls.delete(n), contains: n => this.cls.has(n),
      toggle: (n, on) => { (on ?? !this.cls.has(n)) ? this.cls.add(n) : this.cls.delete(n); return this.cls.has(n); }};
  }
  set className(v) { this.cls = new Set(String(v).split(' ').filter(Boolean)); }
  get className() { return [...this.cls].join(' '); }
  get isConnected() { let e = this; while (e.parent) e = e.parent; return e === doc.documentElement; }
  get textContent() { return this.text + this.children.map(c => c.textContent).join(''); }
  set textContent(v) { this.text = String(v); this.children = []; }
  appendChild(c) { c.remove?.(); c.parent = this; this.children.push(c); return c; }
  replaceChildren(...cs) { this.children = []; this.text = ''; cs.forEach(c => this.appendChild(c)); }
  remove() { if (this.parent) this.parent.children.splice(this.parent.children.indexOf(this), 1); this.parent = null; }
  setAttribute(n, v) { this.attrs[n] = String(v); }
  addEventListener(t, f) { (this.handlers[t] ||= []).push(f); }
  removeEventListener(t, f) { this.handlers[t] = (this.handlers[t] || []).filter(g => g !== f); }
  getBoundingClientRect() { return {left: 0, top: 0, right: innerWidth, bottom: innerHeight}; }
  closest(sel) { for (let e = this; e; e = e.parent) if (sel === '#' + e.id || sel === '#framework-keyboard .k' && e.cls.has('k') && e.closest('#framework-keyboard')) return e; return null; }
  all() { return this.children.flatMap(c => c instanceof El ? [c, ...c.all()] : []); }
}
const typed = [];
const manager = {HandleVirtualKeyDown: k => { if (manager.broken) throw new Error('gone'); typed.push(k); },
                 SetVirtualKeyboardHidden() {}, GetEnterKeyLabel: () => 'Search'};
const doc = {documentElement: new El('html')};
doc.head = doc.documentElement.appendChild(new El('head'));
doc.body = doc.documentElement.appendChild(new El('body'));
const steam = doc.body.appendChild(new El('div')); steam.id = 'popup_target';
const steamKey = steam.appendChild(new El('div'));
// Steam's keys: the manager sits a few fibers up, in props, as in Steam's keyboard.
let fiber = {memoizedProps: {}, return: null};
const top = {memoizedProps: {2: {props: {VirtualKeyboardManager: manager}}}, return: null};
fiber.return = {memoizedProps: {className: 'x'}, return: top};
const docHandlers = {};
Object.assign(doc, {
  getElementById: id => doc.documentElement.all().find(e => e.id === id) || null,
  querySelectorAll: sel => sel === 'body *' ? doc.body.all() : sel.includes('KeyTheme_') ? doc.steamKeys || [] : [],
  createElement: tag => new El(tag), createTextNode: t => { const e = new El('#text'); e.text = t; return e; },
  addEventListener: (t, f) => { (docHandlers[t] ||= []).push(f); },
  removeEventListener: (t, f) => { docHandlers[t] = (docHandlers[t] || []).filter(g => g !== f); },
});
const fire = (type, event) => (docHandlers[type] || []).forEach(f => f(event));
global.Node = Node; global.document = doc;
global.window = {addEventListener() {}, removeEventListener() {}};
let cursorMove, underCursor;
window.SteamClient = {OpenVR:{VROverlay:{RegisterForCursorMovement(fn) {
  cursorMove = fn; return {unregister() { cursorMove = undefined; }};
}}}};
doc.elementFromPoint = () => underCursor;
global.innerWidth = 854; global.innerHeight = 280;
global.MutationObserver = class { constructor(f) { this.f = f; } observe() {} disconnect() {} };
const posted = [];  // what the page told other Steam pages (its Type on key in a field's keyboard)
global.BroadcastChannel = class { constructor(name) { this.name = name; } postMessage(data) { posted.push([this.name, data]); } close() {} };
// FrameWork's keyboard panel (config.host): its keys typed, the rest of what it sends posted.
window.frameworkKeyboardHost = message => message.type === 'key' ? typed.push(message.text) : posted.push(['host', message]);
const run = config => eval('(' + source + ')')(config);
const key = id => doc.documentElement.all().find(e => e.dataset.key === id);
const out = [];
for (const step of steps) {
  if (step.config !== undefined) {
    if (step.steamless) { steamKey.remove(); }
    else if (!steamKey.parent) steam.appendChild(steamKey);
    steamKey['__reactFiber$abc'] = fiber;
    if (step.forget) window.__frameworkKeyboard.manager = null;
    out.push({result: run(step.config), root: !!doc.getElementById('framework-keyboard'),
              keys: doc.documentElement.all().filter(e => e.dataset.key).length});
  } else if (step.aim) {
    const [cursor, id] = step.aim;
    underCursor = key(id);
    cursorMove?.(cursor, !!underCursor, 100, 50);
    out.push({aimed:doc.documentElement.all().filter(e => e.cls.has('aimed')).map(e => e.dataset.key),
              subscribed:!!cursorMove, typed:typed.splice(0)});
  } else if (step.down) {
    // Held, not let go yet: what has typed so far.
    (key(step.down).handlers.pointerdown || []).forEach(f => f({preventDefault() {}, clientX: 0, clientY: 0}));
    out.push({typed: typed.splice(0)});
  } else if (step.up) {
    fire('pointerup', {});
    out.push({typed: typed.splice(0)});
  } else if (step.press) {
    for (const id of step.press) {
      const k = key(id);
      if (!k) { out.push({missing: id}); continue; }
      (k.handlers.pointerdown || []).forEach(f => f({preventDefault() {}, clientX: 0, clientY: 0}));
      (k.handlers.pointerup || []).forEach(f => f({}));
      fire('pointerup', {});
    }
    out.push(posted.length ? {typed: typed.splice(0), posted: posted.splice(0)} : {typed: typed.splice(0)});
  } else if (step.swipe) {
    // A slide through the letters' centres, each turn off-centre by up to `noise` keys (seeded), sent as
    // the page's pointer moves or (via: 'cursor') only as Steam's cursor callback.
    let seed = step.seed || 1;
    const random = () => (seed = (seed * 16807) % 2147483647) / 2147483647 - 0.5;
    const centre = id => {
      const [l, t, w, h] = ['left', 'top', 'width', 'height'].map(n => parseFloat(key(id).style[n]));
      return [l + w / 2, t + h / 2, w];
    };
    let anchors = [...step.swipe].map(id => {
      const [x, y, w] = centre(id);
      return [x + random() * 2 * (step.noise || 0) * w, y + random() * 2 * (step.noise || 0) * w];
    });
    // smooth: a hand's slide, turning up to `smooth` keys short of each letter (towards its neighbours'
    // midpoint) and rounding between them (Catmull-Rom through the turns).
    if (step.smooth && anchors.length > 2) {
      const width = centre(step.swipe[0])[2];
      const turns = anchors.map((p, i) => {
        if (!i || i === anchors.length - 1) return p;
        const mid = [(anchors[i - 1][0] + anchors[i + 1][0]) / 2, (anchors[i - 1][1] + anchors[i + 1][1]) / 2];
        const away = Math.hypot(mid[0] - p[0], mid[1] - p[1]), by = away && Math.min(away, step.smooth * width) / away;
        return [p[0] + (mid[0] - p[0]) * by, p[1] + (mid[1] - p[1]) * by];
      });
      const curve = [turns[0]];
      for (let i = 0; i < turns.length - 1; i++) {
        const [a, b, c, d] = [turns[Math.max(0, i - 1)], turns[i], turns[i + 1], turns[Math.min(turns.length - 1, i + 2)]];
        for (let t = .25; t <= 1; t += .25) {
          const t2 = t * t, t3 = t2 * t;
          curve.push([0, 1].map(k => .5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t2 + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t3)));
        }
      }
      anchors = curve;
    }
    // via 'both': the page's moves of the press's pointer and Steam's cursor a step behind them (as on
    // the Frame, 2026-12-15).
    let behind = anchors[0];
    const move = ([x, y]) => {
      if (step.via !== 'cursor') fire('pointermove', {clientX: x, clientY: y});
      if (step.via === 'cursor') cursorMove?.(0, true, x, y);
      if (step.via === 'both') { cursorMove?.(0, true, ...behind); behind = [x, y]; }
    };
    underCursor = null;
    if (step.via === 'cursor' || step.via === 'both') cursorMove?.(0, true, ...anchors[0]);
    (key(step.swipe[0]).handlers.pointerdown || []).forEach(f => f({preventDefault() {}, clientX: anchors[0][0], clientY: anchors[0][1]}));
    for (let i = 1; i < anchors.length; i++) {
      const [a, b] = [anchors[i - 1], anchors[i]], steps = Math.max(2, Math.ceil(Math.hypot(b[0] - a[0], b[1] - a[1]) / 6));
      for (let j = 1; j <= steps; j++) move([a[0] + (b[0] - a[0]) * j / steps, a[1] + (b[1] - a[1]) * j / steps]);
    }
    if (step.swipe.length > 1) (key(step.swipe[0]).handlers.pointerleave || []).forEach(f => f({}));
    fire('pointerup', {});
    const chips = doc.documentElement.all().filter(e => e.cls.has('chip') && !e.cls.has('empty'));
    out.push({typed: typed.splice(0), chips: chips.map(e => e.dataset.word), chosen: chips.filter(e => e.cls.has('on')).map(e => e.dataset.word)});
  } else if (step.held) {
    // Steam's laser as the Frame showed it (2026-12-14): a pointerdown held for as long as the trigger
    // is (pointer id 50+), no pointermove while it slides: the slide comes only through Steam's cursor
    // callback (`cursor`), while its hover pointer (id 1, the other hand's) moves elsewhere.
    const centre = id => {
      const [l, t, w, h] = ['left', 'top', 'width', 'height'].map(n => parseFloat(key(id).style[n]));
      return [l + w / 2, t + h / 2];
    };
    const ids = [...step.held], cursor = step.cursor || 0, pointerId = 50 + (step.cursor || 0);
    const moveTo = ([x, y]) => cursorMove?.(cursor, true, x, y);
    moveTo(centre(ids[0]));
    (key(ids[0]).handlers.pointerdown || []).forEach(f => f({preventDefault() {}, pointerId, clientX: centre(ids[0])[0], clientY: centre(ids[0])[1]}));
    // still: one page move of the press's own pointer where it landed, and the other pointer cancelled.
    if (step.still) {
      fire('pointermove', {pointerId, clientX: centre(ids[0])[0], clientY: centre(ids[0])[1]});
      fire('pointercancel', {pointerId: 1});
    }
    for (let i = 1; i < ids.length; i++) {
      const [a, b] = [centre(ids[i - 1]), centre(ids[i])];
      for (let j = 1; j <= 8; j++) {
        moveTo([a[0] + (b[0] - a[0]) * j / 8, a[1] + (b[1] - a[1]) * j / 8]);
        if (step.hover) fire('pointermove', {pointerId: 1, clientX: step.hover[0], clientY: step.hover[1]});
      }
    }
    (key(ids.at(-1)).handlers.pointerleave || []).forEach(f => f({}));
    if (step.hover) fire('pointerup', {pointerId: 1});   // the other hand's own click: not this press
    fire('pointerup', {pointerId});
    const chips = doc.documentElement.all().filter(e => e.cls.has('chip') && !e.cls.has('empty'));
    out.push({typed: typed.splice(0), chips: chips.map(e => e.dataset.word)});
  } else if (step.chip) {
    const chip = doc.documentElement.all().find(e => e.cls.has('chip') && e.dataset.word === step.chip);
    (chip?.handlers.pointerdown || []).forEach(f => f({preventDefault() {}}));
    out.push({typed: typed.splice(0)});
  } else if (step.look) {
    const k = key(step.look);
    out.push({label: k && k.textContent, off: k && k.cls.has('off'), on: k && k.cls.has('on')});
  } else if (step.steam_box) {
    const [left, top, right, bottom] = step.steam_box;
    doc.steamKeys = [{closest: () => null, getBoundingClientRect: () => ({left, top, right, bottom, width: right - left, height: bottom - top})}];
  } else if (step.handle) {
    const box = e => ['left', 'top', 'width', 'height'].map(n => parseFloat(e.style[n]));
    const find = name => doc.documentElement.all().find(e => e.cls.has(name));
    out.push({handle: find('handle') ? box(find('handle')) : null, grip: find('grip') ? box(find('grip')) : null});
  } else if (step.bounds) {
    const boxes = doc.documentElement.all().filter(e => e.dataset.key).map(e => {
      const [l, t, w, h] = ['left', 'top', 'width', 'height'].map(n => parseFloat(e.style[n]));
      return [l, t, l + w, t + h];
    });
    out.push({left: Math.min(...boxes.map(b => b[0])), top: Math.min(...boxes.map(b => b[1])),
              right: Math.max(...boxes.map(b => b[2])), bottom: Math.max(...boxes.map(b => b[3]))});
  } else if (step.break) manager.broken = true;
  else if (step.field) {
    // A Steam text field the keyboard is open for (or, open:false, a game's keyboard).
    const f = step.field, commands = [];
    const input = {tagName: f.tag || 'INPUT', value: f.value, selectionStart: f.start, selectionEnd: f.end ?? f.start,
      selectionDirection: 'forward', isContentEditable: false,
      setSelectionRange(s, e, d) { this.selectionStart = s; this.selectionEnd = e; this.selectionDirection = d || 'forward'; },
      select() { this.setSelectionRange(0, this.value.length); }};
    const exec = command => {
      commands.push(command);
      const s = input.selectionStart, e = input.selectionEnd;
      if (command === 'delete') { const from = s === e ? Math.max(0, s - 1) : s; input.value = input.value.slice(0, from) + input.value.slice(e); input.setSelectionRange(from, from); }
      if (command === 'forwardDelete') { const to = s === e ? Math.min(input.value.length, e + 1) : e; input.value = input.value.slice(0, s) + input.value.slice(to); input.setSelectionRange(s, s); }
      return true;
    };
    manager.m_bVRKeyboardOpenForThisInstance = {Value: f.open !== false};
    manager.m_ownerWindow = {document: {activeElement: input, execCommand: exec}};
    manager.field = {input, commands};
  } else if (step.read_field) {
    const {input, commands} = manager.field;
    out.push({value: input.value, start: input.selectionStart, end: input.selectionEnd, commands: commands.splice(0)});
  }
}
console.log(JSON.stringify(out));
'''


def net(typed):
    """The text `typed` leaves, its Backspaces applied."""
    text = []
    for key in typed:
        if key in ('Backspace', '\b'):
            text.pop()
        else:
            text.append(key)
    return ''.join(text)


def run_page(steps):
    out = subprocess.run(['node', '-e', HARNESS, str(SOURCE)], input=json.dumps(steps), capture_output=True, text=True)
    if out.returncode:
        raise AssertionError(out.stderr)
    return json.loads(out.stdout)


def config_for(layout='60', mode='text', target=None, pc_keyboard=None, host=False, **settings):
    conf = {'theme': 'ember', 'keyboard': {'takeover': True, 'layout': layout, **settings}}
    return takeover_config(conf, theme_colors(conf), True, mode, target=target, pc_keyboard=pc_keyboard, host=host)


class SettingsTest(unittest.TestCase):
    def test_off_by_default_and_on_with_its_own_switch(self):
        conf = {'theme': 'ember'}
        self.assertIsNone(takeover_config(conf, theme_colors(conf)))
        change_keyboard(conf, {'takeover': True, 'layout': 'tkl'})
        config = takeover_config(conf, theme_colors(conf))
        self.assertEqual((config['layout_id'], config['mode']), ('tkl', 'text'))
        self.assertEqual(config['layout'], {**KEYBOARD_LAYOUTS['layouts']['tkl'], 'side': ['Hide'], 'side_slots': 4})
        self.assertIsNone(keyboard_config(conf, theme_colors(conf)), 'the keyboard theme keeps its own switch')
        self.assertIsNone(takeover_config(conf, theme_colors(conf), enabled=False), 'Customization off')
        self.assertNotEqual(takeover_config(conf, theme_colors(conf), mode='desktop')['hash'], config['hash'])
        # The keyboard theme's look, even with the theme switch off.
        change_keyboard(conf, {'style': 'outline', 'colors': {'highlight': '#ff0000'}})
        look = takeover_config(conf, theme_colors(conf))['look']
        self.assertEqual((look['style'], look['colors']['highlight'], look['colors']['hover']), ('outline', '#ff0000', '#ff0000'))

    def test_swipe_typing_has_its_own_switch_and_sends_its_words_only_when_on(self):
        conf = {'theme': 'ember', 'keyboard': {'takeover': True}}
        self.assertNotIn('swipe', takeover_config(conf, theme_colors(conf)), 'off by default')
        plain = takeover_config(conf, theme_colors(conf))['hash']
        change_keyboard(conf, {'swipe': True})
        config = takeover_config(conf, theme_colors(conf))
        self.assertEqual(config['swipe']['digest'], SWIPE_DIGEST)
        self.assertEqual(config['swipe']['words'], SWIPE_WORDS)
        self.assertNotEqual(config['hash'], plain)
        self.assertNotIn(SWIPE_WORDS[:40], json.dumps({k: v for k, v in config.items() if k != 'swipe'}))
        with self.assertRaises(ValueError):
            change_keyboard(conf, {'swipe': 'on'})

    def test_the_swipe_words(self):
        """Bands, most common first; letters (and a contraction's apostrophe) only, no possessives, nothing
        twice; common words ahead of rare look-alikes."""
        blocks = [block.split('\n') for block in SWIPE_WORDS.rstrip('\n').split('\n\n')]
        band = {word: index for index, block in enumerate(blocks) for word in block if word}
        self.assertEqual(len(band), sum(len([word for word in block if word]) for block in blocks), 'nothing twice')
        self.assertGreater(len(band), 80000)
        self.assertTrue(all(re.fullmatch(r"[A-Za-z]+('[A-Za-z]+)?", word) for word in band))
        self.assertFalse([word for word in band if word.endswith("'s") and word not in ("it's", "that's", "let's",
                         "there's", "what's", "here's", "he's", "she's", "who's", "where's")])
        for common, rare in (('the', 'thee'), ('was', 'hath'), ('for', 'fir'), ('time', 'tome'), ("don't", 'dont')):
            self.assertLess(band[common], band.get(rare, 99), (common, rare))
        self.assertNotIn('mayest', band, 'no archaic forms SCOWL leaves out')

    def test_validation(self):
        validate_keyboard({'takeover': True, 'layout': '100'})
        for bad in ({'takeover': 'yes'}, {'layout': '65'}, {'layout': 75}):
            with self.assertRaises(ValueError):
                validate_keyboard(bad)
        self.assertEqual(LAYOUT_IDS, ('40', '60', '75', 'tkl', '1800', '100'))

    def test_every_layout_is_a_clean_grid(self):
        """Every row of a layout ends at the same width (allowing for keys two rows tall), every key
        the script can draw has a label or is a character, and each layout has the keys it should."""
        labels = KEYBOARD_LAYOUTS['labels']
        must = {'40': {'Escape', 'Fn', 'AltR'}, '60': {'1', 'Fn', 'AltR'}, '75': {'F12', 'Home', 'Up', 'AltR'},
                'tkl': {'F12', 'Insert', 'PageDown', 'Up', 'Menu'}, '1800': {'F12', 'KP_Enter', 'NumLock', 'Up'},
                '100': {'F12', 'Insert', 'KP_Enter', 'NumLock', 'ScrollLock', 'Pause'}}
        for layout_id, layout in KEYBOARD_LAYOUTS['layouts'].items():
            widths, carried, ids, xs = [], [0.0] * 10, set(), {}
            for index, row in enumerate(layout['rows']):
                items = row['keys'] if isinstance(row, dict) else row
                width = 0.0
                for item in items:
                    if isinstance(item, dict):
                        width += item['gap']
                        continue
                    key, w, h = (item + [1, 1])[:3] if isinstance(item, list) else (item, 1, 1)
                    ids.add(key)
                    xs[key] = width
                    width += w
                    if h == 2:
                        carried[index + 1] += w
                    self.assertTrue(len(key) == 1 or key in labels or key.startswith('F'), (layout_id, key))
                widths.append(width + carried[index])  # a key two rows tall ends the row above
            self.assertEqual(widths[-1], max(widths), (layout_id, widths))
            self.assertEqual(xs.get('Up'), xs.get('Down'), (layout_id, 'Up sits over Down'))
            self.assertLessEqual(must[layout_id], ids, layout_id)
            self.assertNotIn('Hide', ids, 'Hide is one of the keyboard\'s own keys (with_buttons)')
            last = [item if isinstance(item, str) else item[0] for item in layout['rows'][-1]
                    if not isinstance(item, dict)]
            space = last.index('Space')
            self.assertEqual(last[space + 1:space + 4], ['AltR', 'Fn' if 'fn' in layout else 'Menu', 'CtrlR'], layout_id)
            for key, mapped in layout.get('fn', {}).items():
                self.assertIn(key, ids, (layout_id, key))
        self.assertEqual(set(layout_catalog()['layouts']), set(LAYOUT_IDS))


class PageTest(unittest.TestCase):
    def test_types_through_steams_keyboard(self):
        config = config_for('60')
        out = run_page([{'config': config}, {'press': ['h', 'ShiftL', 'i', 'Space', 'Backspace', 'Enter', 'Hide']},
                        {'look': 'Enter'}, {'look': 'AltL'},
                        {'press': ['CtrlL', 'v', 'CtrlL', 'a']}, {'config': config}, {'config': None}])
        corner = out[0]['result'].pop('corner')
        self.assertTrue(.5 < corner[0] <= 1 and 0 <= corner[1] < .5)
        self.assertEqual(out[0], {'result': {'active': True, 'layout': '60', 'mode': 'text'}, 'root': True, 'keys': 61})
        self.assertEqual(out[1]['typed'], ['h', 'I', ' ', 'Backspace', 'Enter', 'VKClose'])
        self.assertEqual(out[2]['label'], 'Search', "Enter says what Steam's field calls it")
        self.assertFalse(out[3]['off'], 'Alt works in a text field too')
        self.assertEqual(out[4]['typed'], ['VKPaste'], "Ctrl+V is Steam's paste; Ctrl+A never types junk")
        self.assertEqual(out[5]['result'], {'active': True, 'unchanged': True, 'corner': corner})
        self.assertEqual(out[6], {'result': {'active': False, 'restored': True}, 'root': False, 'keys': 0})

    def test_steam_laser_highlights_follow_both_hands_without_typing(self):
        out = run_page([{'config': config_for('60')}, {'aim': [0, 'a']}, {'aim': [1, 'a']},
                        {'aim': [0, 's']}, {'aim': [1, None]}, {'aim': [0, None]},
                        {'config': None}, {'aim': [0, 'a']}])
        self.assertEqual([step['aimed'] for step in out[1:6]], [['a'], ['a'], ['a', 's'], ['s'], []])
        self.assertTrue(all(not step['typed'] for step in out[1:6]))
        self.assertFalse(out[-1]['subscribed'])

    def test_swipe_typing_types_the_word_a_slide_traced(self):
        out = run_page([{'config': config_for('75', swipe=True)},
                        {'swipe': 'hello'}, {'swipe': 'world', 'noise': .2, 'seed': 5},
                        {'press': ['.']}, {'swipe': 'house'}, {'chip': 'horse'}, {'press': ['Backspace']},
                        {'press': ['ShiftL']}, {'swipe': 'there', 'via': 'cursor'}, {'press': ['h', 'i']},
                        {'press': ['Space']}, {'swipe': 'great'}, {'press': ['CtrlL']}, {'swipe': 'as'}, {'press': ['a']}])
        self.assertTrue(out[0]['result']['swipe'])
        self.assertEqual(out[1]['typed'][:2], ['h', 'Backspace'], 'the letter typed on the press, then the word in its place')
        self.assertEqual((net(out[1]['typed']), out[1]['chosen'], out[1]['chips'][0]), ('hello', ['hello'], 'hello'))
        self.assertLessEqual(len(out[1]['chips']), 4, 'the strip: the word and the next best')
        self.assertEqual(net(out[2]['typed']), ' world', 'a word after a word gets its space')
        self.assertEqual(out[3]['typed'], ['.'], 'punctuation sticks to the word')
        self.assertEqual((net(out[4]['typed']), out[4]['chips'][0]), (' house', 'house'))
        self.assertIn('horse', out[4]['chips'])
        self.assertEqual(out[5]['typed'], ['Backspace'] * 5 + list('horse'), 'the strip swaps the word')
        self.assertEqual(out[6]['typed'], ['Backspace'] * 6, 'Backspace straight after takes the word and its space back')
        self.assertEqual(net(out[8]['typed']), 'There', "Shift capitalises; Steam's cursor alone carries the slide")
        self.assertEqual(out[9]['typed'], [' ', 'h', 'i'], 'a letter tapped after a swiped word starts the next one')
        self.assertEqual(net(out[11]['typed']), 'great', 'no space after a space')
        self.assertEqual((out[13]['typed'], out[13]['chips']), ([], []), 'Ctrl and a letter: a shortcut, never a swipe')
        self.assertEqual(out[14]['typed'], ['a'], 'a tap types its letter')

    def test_a_swipe_heard_twice_reads_one_path(self):
        # On the Frame the page heard its pointer's moves and Steam's cursor callback both, the cursor a
        # step behind: folded together they zigzagged, and longer words won ('alien' typed 'acetaminophen').
        words = ['alien', 'lanes', 'happy', 'hello', 'world', 'great']
        steps = [{'config': config_for('75', swipe=True)}]
        for word in words:
            steps += [{'swipe': word, 'via': 'both', 'smooth': .3}, {'press': ['Enter']}]
        out = run_page(steps)
        self.assertEqual([net(step['typed']).strip() for step in out[1::2]], words)

    def test_keys_type_as_they_are_pressed(self):
        # A keyboard types on the press, not the release; with Swipe Typing on, a letter too.
        for swipe in (False, True):
            out = run_page([{'config': config_for('75', swipe=swipe)}, {'down': 'a'}, {'up': True},
                            {'down': 'Space'}, {'up': True}])
            self.assertEqual([step['typed'] for step in out[1:]], [['a'], [], [' '], []], f'swipe={swipe}')

    def test_steams_held_press_and_cursor_swipe(self):
        """Steam's laser holds its pointerdown for the trigger's hold but sends no moves: the slide is
        its cursor's (a relay of the trigger from the service made the page wait for news that never
        came while the keyboard showed, and only the first letter typed)."""
        out = run_page([{'config': config_for('75', swipe=True)}, {'held': 'hello'},
                        {'held': 'world', 'hover': [5, 5]}, {'held': 'there', 'cursor': 1}, {'held': 'a'}])
        self.assertEqual(out[1]['typed'][0], 'h', 'the letter types as the press lands')
        self.assertEqual((net(out[1]['typed']), out[1]['chips'][0]), ('hello', 'hello'), 'the word in its place')
        self.assertEqual(net(out[2]['typed']), ' world', "the other pointer's moves and click never steer or end it")
        self.assertEqual(net(out[3]['typed']), ' there', 'the other hand follows its own cursor')
        self.assertEqual(out[4]['typed'], [' ', 'a'], 'a press that never left its key: its letter')

    def test_a_page_move_at_the_press_leaves_the_cursor_heard(self):
        """Steam can send one page move for the press where it landed (then none while it slides): the swipe
        still follows the cursor, and another pointer's cancel doesn't end it."""
        out = run_page([{'config': config_for('75', mode='desktop', swipe=True)}, {'held': 'hello', 'still': True}])
        self.assertEqual((net(out[1]['typed']), out[1]['chips'][0]), ('hello', 'hello'))

    def test_a_word_picked_from_the_strip_wins_close_calls_after(self):
        # C, H and O are almost in a line: a slide through them reads as the commoner "cop".
        config = config_for('75', swipe=True)
        out = run_page([{'config': config}, {'swipe': 'chop'}, {'chip': 'chop'}, {'press': ['Space']}, {'swipe': 'chop'},
                        {'config': config}])
        self.assertEqual((out[1]['chosen'], out[4]['chosen']), (['cop'], ['chop']))
        self.assertEqual(out[5]['result']['picks'], {'chop': 1}, 'reported for keeping')
        kept = {**config, 'swipe': {**config['swipe'], 'picks': {'chop': 1}}}
        self.assertEqual(run_page([{'config': kept}, {'swipe': 'chop'}])[1]['chosen'], ['chop'], 'kept picks come back')

    def test_the_words_come_once_per_page(self):
        light = config_for('60', swipe=True)
        light = {**light, 'swipe': {'digest': light['swipe']['digest']}}
        out = run_page([{'config': light}, {'config': config_for('60', swipe=True)}, {'config': light}, {'swipe': 'hello'}])
        self.assertEqual((out[0]['result'], out[0]['root']), ({'active': False, 'need_words': True}, False))
        self.assertTrue(out[1]['result']['swipe'])
        self.assertTrue(out[2]['result']['unchanged'], 'the page keeps them: later checks carry only the digest')
        self.assertEqual(out[3]['chosen'], ['hello'])
        # Rebuilt (another layout, the keyboard's mode) with only the digest: still swipes.
        other = config_for('75', mode='desktop', swipe=True)
        other = {**other, 'swipe': {'digest': other['swipe']['digest']}}
        out = run_page([{'config': config_for('60', swipe=True)}, {'config': other}, {'swipe': 'hello'}])
        self.assertTrue(out[1]['result'].get('swipe'))
        self.assertEqual(out[2]['chosen'], ['hello'])

    def test_swipe_typing_on_frameworks_own_keyboard_and_off(self):
        out = run_page([{'config': config_for('40', mode='desktop', swipe=True)}, {'swipe': 'keyboard'}, {'press': ['Backspace']},
                        {'config': config_for('40', mode='desktop')}, {'swipe': 'keyboard'}])
        self.assertEqual(net(out[1]['typed']), 'keyboard')
        self.assertEqual(out[2]['typed'], ['\b'] * 8)
        self.assertNotIn('swipe', out[3]['result'])
        self.assertEqual((out[4]['typed'], out[4]['chips']), (['k'], []), 'off: the first key, as before')

    def test_shift_lock_caps_and_fn(self):
        out = run_page([{'config': config_for('40')},
                        {'press': ['ShiftL', 'ShiftL', 'a', 'b', 'ShiftL', 'c', 'Fn', 'q', 'q', 'Fn', 'h']},
                        {'look': 'F1'}])
        # Shift twice locks it; Fn lasts one key (q types 1 then q); Fn+h is Left.
        self.assertEqual(out[1]['typed'], ['A', 'B', 'c', '1', 'q', 'ArrowLeft'])

    def test_text_mode_types_only_what_steam_can_carry(self):
        # Steam's text channel takes characters, Backspace, Enter, Tab and the arrows (a lone ESC is
        # Escape and closes the keyboard). The other keys never type junk into a game's text box.
        out = run_page([{'config': config_for('100')}, {'field': {'value': 'abc', 'start': 1, 'open': False}},
                        {'press': ['F5', 'Home', 'Delete', 'PageDown', 'KP_7', 'KP_Add', 'KP_Enter', 'Up', 'ShiftL', 'Space',
                                   'AltL', 'x', 'ShiftL', 'Left', 'Escape']},
                        {'look': 'F5'}, {'look': 'SuperL'}, {'look': 'PrintScreen'}, {'look': 'NumLock'}, {'read_field': True}])
        self.assertEqual(out[1]['typed'], ['7', '+', 'Enter', 'ArrowUp', ' ', '\x1b'])
        self.assertFalse(any(look['off'] for look in out[2:6]), 'nothing is greyed out')
        self.assertTrue(out[5]['on'], 'NumLock starts on')
        self.assertEqual(out[6], {'value': 'abc', 'start': 1, 'end': 1, 'commands': []}, "a game's field is left alone")

    def test_steams_own_field_gets_real_editing_keys(self):
        steps = [{'config': config_for('100')}, {'field': {'value': 'hello big world', 'start': 5}}]
        for keys in (['Delete'], ['End'], ['ShiftL', 'Home'], ['Home', 'CtrlL', 'Right'], ['CtrlL', 'Delete'],
                     ['CtrlL', 'a'], ['End', 'CtrlL', 'Backspace'], ['NumLock', 'KP_7', 'KP_4', 'NumLock', 'KP_4'],
                     ['CtrlL', 'z'], ['F5', 'Insert']):
            steps += [{'press': keys}, {'read_field': True}]
        out = run_page(steps)
        fields = out[2::2]
        self.assertEqual(fields[0], {'value': 'hellobig world', 'start': 5, 'end': 5, 'commands': ['forwardDelete']})
        self.assertEqual(fields[1]['start'], 14, 'End')
        self.assertEqual((fields[2]['start'], fields[2]['end']), (0, 14), 'Shift+Home selects back to the start')
        self.assertEqual(fields[3]['start'], 8, 'Ctrl+Right jumps a word')
        self.assertEqual(fields[4]['value'], 'hellobig', 'Ctrl+Delete removes the next word')
        self.assertEqual((fields[5]['start'], fields[5]['end']), (0, 8), 'Ctrl+A selects all')
        self.assertEqual(fields[6]['value'], '', 'Ctrl+Backspace removes the word before')
        self.assertEqual(out[15]['typed'], ['ArrowLeft', '4'], 'NumLock off: 7 is Home, 4 is Left; on again: 4')
        self.assertEqual(fields[8]['commands'], ['undo'])
        self.assertEqual(out[19]['typed'], [], 'F-keys and Insert do nothing in a text box')

    def test_desktop_keys_round_trip_through_the_frames_decoder(self):
        out = run_page([{'config': config_for('100', 'desktop')},
                        {'press': ['F5', 'F1', 'Home', 'Delete', 'KP_7', 'KP_Enter', 'Escape', 'a', 'Tab']},
                        {'press': ['CtrlL', 'ShiftL', 't', 'AltL', 'F4', 'ShiftL', 'Tab', 'SuperL', 'SuperL',
                                   'CtrlL', 'Left', 'Space', 'Hide']}])
        first = out[1]['typed']
        self.assertEqual(first[:4], ['\x1b[15~', '\x1bOP', '\x1b[H', '\x1b[3~'])
        self.assertEqual([r for k in first for r in decode(k)],
                         [{'key': 'F5'}, {'key': 'F1'}, {'key': 'Home'}, {'key': 'Delete'}, {'key': 'KP_7'},
                          {'key': 'KP_Enter'}, {'key': 'Escape'}, {'text': 'a'}, {'key': 'Tab'}])
        chords = out[2]['typed']
        self.assertEqual(chords[-1], 'VKClose')
        self.assertEqual([r for k in chords[:-1] for r in decode(k)],
                         [{'key': 't', 'mods': ['shift', 'ctrl']}, {'key': 'F4', 'mods': ['alt']},
                          {'key': 'Tab', 'mods': ['shift']}, {'key': '', 'mods': ['super']},
                          {'key': 'Left', 'mods': ['ctrl']}, {'text': ' '}])

    def test_the_type_on_key_shows_where_keys_go_and_switches(self):
        # Typing on the PC while streaming: lit, and pressed it sends FrameWork's switch code.
        out = run_page([{'config': config_for('60', 'desktop', {'to': 'pc', 'switchable': True})},
                        {'look': 'Target'}, {'press': ['Target', 'Target']}])
        self.assertEqual(out[1], {'label': 'VKB >PC', 'off': False, 'on': True})
        self.assertEqual([r for k in out[2]['typed'] for r in decode(k)], [{'switch': 'target'}] * 2)
        # On the Frame with no PC to switch to: dimmed, and pressing it does nothing.
        out = run_page([{'config': config_for('60', 'desktop', {'to': 'frame', 'switchable': False})},
                        {'look': 'Target'}, {'press': ['Target']}])
        self.assertEqual(out[1], {'label': 'VKB >Frame', 'off': True, 'on': False})
        self.assertEqual(out[2]['typed'], [])
        # A Steam field's keyboard (text mode) types on the Frame; while streaming its key types nothing
        # into the field and asks the Panel's page for Type on PC instead.
        out = run_page([{'config': config_for('60', 'text', {'to': 'frame', 'switchable': True})},
                        {'look': 'Target'}, {'press': ['Target']}])
        self.assertEqual(out[1], {'label': 'VKB >Frame', 'off': False, 'on': False})
        self.assertEqual(out[2], {'typed': [], 'posted': [['framework-keyboard', {'type': 'type_on_pc'}]]})
        out = run_page([{'config': config_for('60', 'text', {'to': 'frame', 'switchable': False})},
                        {'look': 'Target'}, {'press': ['Target']}])
        self.assertEqual((out[1]['off'], out[2]), (True, {'typed': []}), 'no PC: dimmed')

    def test_the_pc_keyboard_and_swipe_buttons_tell_the_panel(self):
        # PCKB: where the PC's keyboard types; pressed, the Panel's page switches Keyboard to Frame.
        target = {'to': 'pc', 'switchable': True}
        out = run_page([{'config': config_for('75', 'desktop', target, 'pc')},
                        {'look': 'PcKeys'}, {'press': ['PcKeys']}, {'look': 'Swipe'}, {'press': ['Swipe']}])
        self.assertEqual(out[1], {'label': 'PCKB >PC', 'off': False, 'on': False})
        self.assertEqual(out[2], {'typed': [], 'posted': [['framework-keyboard', {'type': 'pc_keyboard', 'on': True}]]})
        self.assertEqual(out[3], {'label': 'SwipeOFF', 'off': False, 'on': False})
        self.assertEqual(out[4], {'typed': [], 'posted': [['framework-keyboard', {'type': 'swipe', 'on': True}]]})
        out = run_page([{'config': config_for('75', 'text', target, 'frame', swipe=True)},
                        {'look': 'PcKeys'}, {'press': ['PcKeys']}, {'look': 'Swipe'}, {'press': ['Swipe']}])
        self.assertEqual(out[1], {'label': 'PCKB >Frame', 'off': False, 'on': True})
        self.assertEqual(out[2]['posted'], [['framework-keyboard', {'type': 'pc_keyboard', 'on': False}]])
        self.assertEqual(out[3], {'label': 'SwipeON', 'off': False, 'on': True})
        self.assertEqual(out[4]['posted'], [['framework-keyboard', {'type': 'swipe', 'on': False}]])
        # Not streaming: no PC keyboard to switch.
        out = run_page([{'config': config_for('75', 'desktop', {'to': 'frame'})}, {'look': 'PcKeys'}, {'press': ['PcKeys']}])
        self.assertEqual((out[1]['off'], out[2]), (True, {'typed': []}))

    def test_keys_stay_clear_of_the_grab_handle(self):
        # Inside the area Steam's own keys take (SteamVR's grab handle is on the strip below them).
        out = run_page([{'steam_box': [5, 6, 848, 238]}, {'config': config_for('75')}, {'bounds': True}])
        box = out[1]
        self.assertGreaterEqual(box['left'], 5)
        self.assertGreaterEqual(box['top'], 6)
        self.assertLessEqual(box['right'], 848.01)
        self.assertLessEqual(box['bottom'], 238.01)
        self.assertGreater(box['bottom'], 220, 'and uses it')
        # Without Steam's keys to measure, the same strip is left free.
        out = run_page([{'config': config_for('tkl')}, {'bounds': True}])
        self.assertLessEqual(out[1]['bottom'], 238.01)

    def test_switching_swipe_or_where_it_types_leaves_the_keys_in_place(self):
        # Swipe's strip of words took a row's room when switched on: every key shrank and moved.
        steps = [{'steam_box': [5, 6, 848, 238]}]
        field = {'to': 'frame', 'switchable': False}   # a Steam field's keyboard: its buttons too
        for config in (config_for('tkl', 'text', field), config_for('tkl', 'text', field, swipe=True),
                       config_for('tkl', 'desktop', {'to': 'pc', 'switchable': True}),
                       config_for('tkl', 'desktop', {'to': 'frame', 'switchable': True}, swipe=True)):
            steps += [{'config': config}, {'bounds': True}]
        out = run_page(steps)
        bounds = [box for box in out if 'left' in box]
        self.assertEqual(len(bounds), 4)
        self.assertTrue(all(box == bounds[0] for box in bounds), bounds)

    def test_the_keyboard_panel_types_without_steams_keyboard(self):
        # FrameWork's own panel: no Steam keyboard manager on the page; keys, Hide and the buttons go to it.
        config = config_for('60', 'desktop', target={'to': 'pc', 'switchable': True}, pc_keyboard='pc', host=True)
        steps = [{'config': config, 'steamless': True}, {'press': ['a', 'Tab', 'Hide', 'PcKeys', 'Swipe']}, {'handle': True},
                 {'bounds': True}]
        result, typed, handle, bounds = run_page(steps)
        self.assertTrue(result['result']['active'])
        size = result['result']['host']
        self.assertGreater(size['height'], size['keys'])
        self.assertEqual(typed['typed'], ['a', '\t'])
        self.assertEqual(typed['posted'], [['host', {'type': 'close'}], ['host', {'type': 'switch', 'which': 'pc_keyboard', 'on': True}],
                                           ['host', {'type': 'switch', 'which': 'swipe', 'on': True}]])
        # The move handle and the resize grip sit below the keys, the grip at their right.
        self.assertGreater(handle['handle'][1], bounds['bottom'])
        self.assertGreater(handle['grip'][0], handle['handle'][0] + handle['handle'][2])

    def test_a_fields_keyboard_types_characters_backspace_and_enter(self):
        config = config_for('75', 'field', host=True)
        result, typed, f5, enter = run_page([{'config': config, 'steamless': True},
                                             {'press': ['ShiftL', 'a', 'b', 'Backspace', 'Space', '1', 'Enter', 'F5', 'Left']},
                                             {'look': 'F5'}, {'look': 'Enter'}])
        self.assertTrue(result['result']['active'])
        self.assertEqual(typed['typed'], ['A', 'b', '\b', ' ', '1', '\n'])
        self.assertTrue(f5['off'])
        self.assertFalse(enter['off'])

    def test_falls_back_to_steams_keyboard(self):
        config = config_for('75')
        out = run_page([{'config': config, 'steamless': True}, {'config': config},
                        {'break': True}, {'press': ['a']}, {'config': config, 'forget': True}])
        self.assertEqual(out[0], {'result': {'active': False, 'error': 'Steam keyboard not found'}, 'root': False, 'keys': 0},
                         'never hides Steam\'s keyboard without a way to type')
        self.assertTrue(out[1]['result']['active'], 'takes over once Steam\'s keyboard is there')
        self.assertEqual(out[2]['typed'], [])
        self.assertTrue(out[3]['result']['active'], 'heals on the next check')


class DesktopChunksTest(unittest.TestCase):
    def test_sequences_split_by_steamvr_join_up(self):
        self.assertEqual(split_unfinished('ab\x1b[574'), ('ab', '\x1b[574'))
        self.assertEqual(split_unfinished('\x1b'), ('', '\x1b'))
        self.assertEqual(split_unfinished('\x1bO'), ('', '\x1bO'))
        self.assertEqual(split_unfinished('a\x1b[A'), ('a\x1b[A', ''))
        whole = '\x1b[57399;5u'
        done, rest = split_unfinished(whole[:8])
        self.assertEqual((done, decode(rest + whole[8:])), ('', [{'key': 'KP_0', 'mods': ['ctrl']}]))


class TargetTest(unittest.TestCase):
    def test_the_buttons_sit_above_the_numpad_or_in_a_column_at_the_right(self):
        width = lambda row: sum(item[1] if isinstance(item, list) and len(item) > 1 else
                                item.get('gap', 0) if isinstance(item, dict) else 1
                                for item in (row if isinstance(row, list) else row['keys']))
        for layout_id in LAYOUT_IDS:
            plain = KEYBOARD_LAYOUTS['layouts'][layout_id]
            hidden = config_for(layout_id, 'desktop')['layout']   # Steam's keyboard in FrameWork's look: Hide alone
            keyed = config_for(layout_id, 'desktop', {'to': 'frame'})['layout']
            own = ['Hide', 'Target', 'PcKeys', 'Swipe']
            if layout_id == '100':
                # The first row reaches the numpad's right edge, Hide and the buttons filling the room above it.
                self.assertNotIn('side', keyed)
                self.assertEqual(width(keyed['rows'][0]), max(width(row) for row in plain['rows']))
                self.assertEqual([item[0] for item in keyed['rows'][0]['keys'][-4:]], own)
                self.assertEqual([item[0] for item in hidden['rows'][0]['keys'][-1:]], ['Hide'])
                self.assertEqual(hidden['rows'][0]['keys'][-1][1], keyed['rows'][0]['keys'][-4][1], 'Hide as wide')
            else:
                self.assertEqual((keyed['rows'], keyed['side'], keyed['side_slots']), (plain['rows'], own, 4), layout_id)
                self.assertEqual((hidden['side'], hidden['side_slots']), (['Hide'], 4), 'Hide at the top of the column')
            self.assertEqual(layout_catalog()['layouts'][layout_id], keyed, 'the preview shows it as the headset does')
        self.assertNotIn('target', config_for('60', 'text'), 'no target given: no key')
        out = run_page([{'config': config_for('75', 'desktop', {'to': 'frame'})}, {'bounds': True}])
        self.assertTrue(out[1], 'the column fits the keyboard\'s area')

    def test_opens_on_the_pc_while_streaming_otherwise_on_the_frame(self):
        streaming, targets, now = [False], [], [0.0]
        keyboard = FrameworkKeyboard(list_pages=None, pc_streaming=lambda: streaming[0], on_target=targets.append,
                                     clock=lambda: now[0])
        conf = {'theme': 'ember', 'keyboard': {'takeover': True}}
        keyboard.configure(conf, theme_colors(conf))
        keyboard.set_mode('desktop')
        self.assertEqual((keyboard.target, keyboard.wanted['target']), ('frame', {'to': 'frame', 'switchable': False}))
        self.assertEqual(keyboard.switch_target(), 'frame')   # no PC to switch to
        keyboard.set_mode('text')
        streaming[0] = True
        now[0] += 10
        keyboard.set_mode('desktop')
        self.assertTrue(keyboard.typing_on_pc)
        self.assertEqual(keyboard.switch_target(), 'frame')
        self.assertEqual(keyboard.wanted['labels']['Target'], 'Frame')
        self.assertEqual(keyboard.switch_target(), 'pc')
        keyboard.set_mode('text')
        self.assertEqual(targets, ['frame', None, 'pc', 'frame', 'pc', None])
        # Type on PC asks before it opens; a request the keyboard never opened for runs out.
        streaming[0] = False
        keyboard.want_target('pc')
        keyboard.set_mode('desktop')
        self.assertEqual(keyboard.target, 'pc')
        keyboard.set_mode('text')
        keyboard.want_target('pc')
        now[0] += 6
        keyboard.set_mode('desktop')
        self.assertEqual(keyboard.target, 'frame')
        # Open: asked for the PC, it switches at once.
        keyboard.want_target('pc')
        self.assertTrue(keyboard.typing_on_pc)

    def test_open_again_at_once_it_types_where_it_did(self):
        # Steam shows the keyboard anew when its page changes (Swipe Typing switched): typing on the
        # Frame, it stayed on the Frame, not back on the PC (2026-12-15).
        streaming, now = [True], [0.0]
        keyboard = FrameworkKeyboard(list_pages=None, pc_streaming=lambda: streaming[0], clock=lambda: now[0])
        conf = {'theme': 'ember', 'keyboard': {'takeover': True}}
        keyboard.configure(conf, theme_colors(conf))
        keyboard.set_mode('desktop')
        self.assertEqual(keyboard.switch_target(), 'frame')
        keyboard.set_mode('text')
        now[0] += 0.6
        keyboard.set_mode('desktop')
        self.assertEqual(keyboard.target, 'frame')
        keyboard.set_mode('text')
        now[0] += 10
        keyboard.set_mode('desktop')
        self.assertEqual(keyboard.target, 'pc', 'opened later: the PC while streaming')
        keyboard.set_mode('text')
        streaming[0] = False
        now[0] += 1
        keyboard.set_mode('desktop')
        self.assertEqual(keyboard.target, 'frame', 'the PC kept only while there is one')

    def test_streaming_starting_makes_the_key_usable(self):
        streaming = [False]
        keyboard = FrameworkKeyboard(list_pages=lambda port: asyncio.sleep(0, []), pc_streaming=lambda: streaming[0])
        conf = {'theme': 'ember', 'keyboard': {'takeover': True}}
        keyboard.configure(conf, theme_colors(conf))
        keyboard.set_mode('desktop')
        streaming[0] = True
        asyncio.run(keyboard.sync(0))
        self.assertEqual(keyboard.wanted['target'], {'to': 'frame', 'switchable': True})

    def test_a_steam_fields_keyboard_has_the_key_on_the_frame(self):
        # It types into that field (the Frame); usable only while streaming, to hand typing to the PC.
        streaming = [False]
        keyboard = FrameworkKeyboard(list_pages=lambda port: asyncio.sleep(0, []), pc_streaming=lambda: streaming[0])
        conf = {'theme': 'ember', 'keyboard': {'takeover': True}}
        keyboard.configure(conf, theme_colors(conf))
        self.assertEqual((keyboard.wanted['mode'], keyboard.wanted['target']), ('text', {'to': 'frame', 'switchable': False}))
        self.assertEqual(keyboard.wanted['labels']['Target'], 'Frame')
        streaming[0] = True
        asyncio.run(keyboard.sync(0))
        self.assertEqual(keyboard.wanted['target'], {'to': 'frame', 'switchable': True})
        self.assertIsNone(keyboard.switch_target(), 'the switch itself is the Panel page\'s Type on PC')


class FrameTypingTest(unittest.TestCase):
    def test_keys_type_on_a_keyboard_of_its_own_while_on_the_frame(self):
        events = []

        class Board:
            fd = None

            def open(self):  # as VirtualKeyboard: once
                if self.fd is None:
                    self.fd = 1
                    events.append('open')

            def key(self, code, down):
                events.append((code, down))

            def close(self):
                self.fd = None
                events.append('close')
        typing = FrameTyping(Board())
        typing.target('frame')
        typing.type({'text': 'A1'})
        typing.type({'key': 'z', 'mods': ['ctrl']})
        typing.type({'text': '\u00e9'})                 # no US key for it: nothing
        typing.target(None)
        self.assertEqual(events, ['open', (42, True), (30, True), (30, False), (42, False), (2, True), (2, False),
                                  (29, True), (44, True), (44, False), (29, False), 'close'])

    def test_strokes(self):
        self.assertEqual(strokes({'key': 'F11'}), [(87, True), (87, False)])
        self.assertEqual(strokes({'key': '', 'mods': ['super']}), [(125, True), (125, False)])
        self.assertEqual(strokes({'key': '?', 'mods': ['ctrl']}), [(42, True), (29, True), (53, True), (53, False),
                                                                   (29, False), (42, False)])
        self.assertEqual(strokes({'text': '"|~\n'})[::4], [(42, True), (42, True), (42, True), (28, True)])
        self.assertEqual(strokes({'key': 'Nope'}), [])


class WatcherTest(unittest.TestCase):
    def test_handle_follows_steamvr_settings_navigation(self):
        url = 'http://127.0.0.1:27062/dashboard/systemui.html'
        pages = [{'title': 'systemui', 'url': location, 'webSocketDebuggerUrl': 'ws://local'}
                 for location in (url, url + '#video_settings', url + '?lang=en#home', url + '.old')]
        self.assertEqual(KeyboardHandle().targets(pages, 8087), pages[:3])

    def test_mode_follows_the_desktop_keyboard_and_status_reports_failures(self):
        keyboard = FrameworkKeyboard(list_pages=None)
        conf = {'theme': 'ember', 'keyboard': {'takeover': True}}
        keyboard.configure(conf, theme_colors(conf))
        self.assertEqual(keyboard.wanted['mode'], 'text')
        keyboard.set_mode('desktop')
        self.assertEqual(keyboard.wanted['mode'], 'desktop')
        keyboard.results = {('p', 'k'): {'active': False, 'error': 'Steam keyboard not found'}}
        self.assertEqual(keyboard.status(), {'wanted': True, 'active': False, 'error': 'Steam keyboard not found',
                                             'mode': 'desktop', 'docked': False, 'target': 'frame',
                                             'panel': None, 'panel_error': ''})
        keyboard.results = {('p', 'k'): {'active': True}}
        self.assertEqual(keyboard.status()['active'], True)

    def test_docked_on_a_bracer_it_uses_the_bracer_layout(self):
        keyboard = FrameworkKeyboard(list_pages=None)
        conf = {'theme': 'ember', 'keyboard': {'takeover': True, 'layout': '1800', 'bracer_layout': '60'}}
        keyboard.configure(conf, theme_colors(conf))
        self.assertEqual(keyboard.wanted['layout_id'], '1800')
        keyboard.set_docked(True)
        self.assertEqual(keyboard.wanted['layout_id'], '60')
        keyboard.set_docked(False)
        self.assertEqual(keyboard.wanted['layout_id'], '1800')
        same = {'theme': 'ember', 'keyboard': {'takeover': True, 'layout': '1800'}}
        keyboard.configure(same, theme_colors(same))
        keyboard.set_docked(True)
        self.assertEqual(keyboard.wanted['layout_id'], '1800', 'Same: the base layout on the arm too')

    def test_the_watcher_sends_the_words_only_when_a_page_asks(self):
        tab = {'type': 'page', 'id': 'kb', 'webSocketDebuggerUrl': 'ws://x/devtools/page/kb',
               'url': 'about:blank?vrOverlayKey=valve.steam.gamepadui.keyboard'}

        async def list_pages(port):
            return [tab]
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        picks_file = Path(folder.name) / 'swipe_picks.json'
        picks_file.write_text(json.dumps({'chop': 2, 'not a word': 1}))
        keyboard = FrameworkKeyboard(list_pages=list_pages, picks_file=picks_file)
        conf = {'keyboard': {'takeover': True, 'swipe': True}}
        keyboard.configure(conf, theme_colors(conf))
        sent, has = [], set()

        async def fake(self_, tab_, port, config):
            sent.append(('words' in config['swipe'], config['swipe']['picks']))
            if 'words' in config['swipe']:
                has.add(config['swipe']['digest'])
            if config['swipe']['digest'] not in has:
                return {'active': False, 'need_words': True}
            return {'active': True, 'picks': {'chop': 1, 'horse': 1}}
        from framework.system_theme import SystemTheme
        original = SystemTheme.evaluate
        SystemTheme.evaluate = fake
        try:
            asyncio.run(keyboard.sync(0, force=True))
            asyncio.run(keyboard.sync(100, force=True))
        finally:
            SystemTheme.evaluate = original
        self.assertEqual([words for words, _ in sent], [False, True, False])
        self.assertEqual(sent[0][1], {'chop': 2}, 'saved picks go to the page; junk is dropped')
        self.assertTrue(keyboard.status()['active'])
        self.assertEqual(json.loads(picks_file.read_text()), {'chop': 2, 'horse': 1}, "the page's picks are kept")
        self.assertEqual(sent[-1][1], {'chop': 2, 'horse': 1})

    def test_frameworks_own_keyboards_go_to_its_panel(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        sent = []

        async def send_own(message):
            sent.append(message)
            return True
        keyboard = FrameworkKeyboard(list_pages=lambda port: asyncio.sleep(0, []), send_own=send_own,
                                     picks_file=Path(folder.name) / 'swipe_picks.json')
        conf = {'theme': 'ember', 'keyboard': {'takeover': True, 'swipe': True}}
        keyboard.configure(conf, theme_colors(conf))
        asyncio.run(keyboard.sync(0))
        asyncio.run(keyboard.sync(1))
        # The panel learns its keyboard at once (the desktop one until it shows a field), once, without the words.
        self.assertEqual(len(sent), 1)
        self.assertIn('"host": true', sent[0]['script'])
        self.assertIn('"mode": "desktop"', sent[0]['script'])
        self.assertNotIn('"words"', sent[0]['script'])
        # Opened for typing: Steam's page keeps the keyboard for Steam's fields; the panel types on the Frame.
        keyboard.set_own('desktop')
        keyboard.set_mode('desktop')
        self.assertEqual(keyboard.wanted['mode'], 'text')
        self.assertEqual((keyboard.own_config['mode'], keyboard.own_config['target']['to']), ('desktop', 'frame'))
        self.assertEqual(keyboard.status()['panel'], 'desktop')
        # Swipe Typing's words go only when the panel's page asks; its picks are kept.
        self.assertIn(json.dumps(SWIPE_WORDS[:200])[1:-1], keyboard.own_result({'active': False, 'need_words': True})['script'])
        self.assertIsNone(keyboard.own_result({'active': True, 'picks': {'horse': 1}}))
        self.assertEqual(keyboard.picks, {'horse': 1})
        # A FrameWork field: characters only, no buttons; closed, the page keeps the field's keyboard.
        keyboard.set_mode('text')
        keyboard.set_own('field')
        self.assertEqual((keyboard.own_config['mode'], 'target' in keyboard.own_config), ('field', False))
        keyboard.set_own(None)
        self.assertEqual(keyboard.own_config['mode'], 'field')
        self.assertEqual(keyboard.status()['panel'], None)
        # The switch off: no panel (SteamVR's keyboard), and the native overlay restarted learns again.
        off = {'theme': 'ember', 'keyboard': {'takeover': False}}
        keyboard.configure(off, theme_colors(off))
        asyncio.run(keyboard.sync(2))
        self.assertEqual(sent[-1], {'type': 'own_keyboard', 'script': ''})
        count = len(sent)
        keyboard.own_reset()
        asyncio.run(keyboard.sync(3))
        self.assertEqual((len(sent), sent[-1]['script']), (count + 1, ''))
        # A panel that can't draw is reported once.
        keyboard.configure(conf, theme_colors(conf))
        with self.assertLogs('framework', 'WARNING'):
            keyboard.own_result({'active': False, 'error': 'config'})
        self.assertEqual(keyboard.status()['panel_error'], 'config')

    def test_a_page_that_did_not_take_is_tried_again(self):
        tab = {'type': 'page', 'id': 'kb', 'webSocketDebuggerUrl': 'ws://x/devtools/page/kb',
               'url': 'about:blank?vrOverlayKey=valve.steam.gamepadui.keyboard'}

        async def list_pages(port):
            return [tab]
        keyboard = FrameworkKeyboard(list_pages=list_pages)
        conf = {'keyboard': {'takeover': True}}
        keyboard.configure(conf, theme_colors(conf))
        answers = [{'active': False, 'error': 'Steam keyboard not found'}, {'active': True}]

        async def fake(self_, tab_, port, config):
            return answers.pop(0)
        from framework.system_theme import SystemTheme
        original = SystemTheme.evaluate
        SystemTheme.evaluate = fake
        try:
            asyncio.run(keyboard.sync(0, force=True))
            self.assertEqual(keyboard.applied, {})
            self.assertFalse(keyboard.status()['active'])
            asyncio.run(keyboard.sync(1))
            self.assertTrue(keyboard.status()['active'])
            self.assertEqual(len(keyboard.applied), 1)
        finally:
            SystemTheme.evaluate = original


if __name__ == '__main__':
    unittest.main()

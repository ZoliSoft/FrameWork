"""FrameWork Keyboard: FrameWork's own keyboard in place of Steam's headset keyboard.

A keyboard Steam shows (for its own fields, and games asking SteamVR for text) is Steam's
`valve.steam.gamepadui.keyboard` page. modules/customization/framework_keyboard.js draws FrameWork's
keyboard over that page, in the chosen layout (keyboard_layouts.json) and the keyboard theme's style and
colours, and types through Steam's own keyboard manager (the object behind every Steam keyboard key), so
text goes wherever Steam's keyboard would have sent it.

FrameWork's own keyboards (the desktop keyboard: the Bracer's Keyboard button, Type on PC; and FrameWork's
own text fields) show on a panel of FrameWork's (native/overlay/own_keyboard.hpp) instead: the same
script in its host mode (config `host`), sent to the native overlay (own_message), whose keys come back as
desktop keys or field text. While any SteamVR keyboard shows, SteamVR hides the controllers from every
other app, so nothing else that follows a controller works then (the PC's monitors, moving the Panel, the
Bracer's touch); FrameWork's panel keeps them working. With the switch off, or the panel unable to
show, they fall back to Steam's keyboard as before.

Resilience: nothing on disk changes, and the script only takes over once it has found Steam's
keyboard manager by what it does (HandleVirtualKeyDown), never by Steam's scrambled names. When it
can't, or loses it later, it removes itself and Steam's keyboard is back at once. The watcher
(SystemTheme) re-applies it to every new or reloaded keyboard page and re-checks every 30 s, so it
heals itself after Steam updates or restarts; switching it off restores Steam's keyboard exactly.

Modes: 'text' (Steam's page) types characters and the keys Steam's text channel carries (Backspace, Enter, Tab, the
arrows, Paste); in Steam's own fields the rest (Delete, Home, End, the page keys, selection, Ctrl
shortcuts) edit the focused field directly, and in a game's or an app's they do nothing; 'desktop'
(FrameWork's own keyboard is open: the Bracer's Keyboard, Type on PC) also sends F-keys, navigation
keys, the numpad and chords, as terminal escape sequences that framework/desktop_keys.py turns back
into key presses; 'field' (the panel, for a FrameWork field) types characters, Backspace and Enter.

Swipe Typing (`swipe`): a slide across the letters types the word it traced, from the words in
swipe_words.txt (tools/build_swipe_words.py). They go to a page once, when it asks (need_words), and
only while Swipe Typing is on; the checks after that carry only their digest. A word picked from the
strip wins close calls after that: the page reports its picks with every check, and they are kept in
swipe_picks.json (dictionary words only, so nothing typed in a password field is ever learned).

Target: FrameWork's own keyboard types on the PC or on the Frame. Its Type on key (beside Space)
switches between them; it opens typing on the PC while streaming from one (and always for Type on PC),
otherwise on the Frame, where a keyboard of FrameWork's own types into whatever has focus. A keyboard a
Steam field or a game opened ('text') has the key too, reading Frame: while streaming, it hands typing
to the PC (the page tells the Panel's page over a BroadcastChannel, which asks for Type on PC, and
FrameWork's own keyboard opens in place of that one).
"""
import hashlib
import json
import logging
import re
import time
from pathlib import Path

from . import storage
from .cdp import STEAM_PORT, STEAMVR_PORT, pages
from .config import ROOT as CONFIG_ROOT
from .keyboard_theme import keyboard_pages, keyboard_settings, resolved_colors
from .system_theme import SystemTheme

LOG = logging.getLogger('framework')

MODULE = Path(__file__).resolve().parents[1] / 'modules' / 'customization'
SOURCE = MODULE / 'framework_keyboard.js'
LAYOUTS_FILE = MODULE / 'keyboard_layouts.json'
SWIPE_WORDS_FILE = MODULE / 'swipe_words.txt'
SWIPE_WORDS = SWIPE_WORDS_FILE.read_text('utf-8')
SWIPE_DIGEST = hashlib.sha256(SWIPE_WORDS.encode()).hexdigest()[:12]
PICKS_FILE = CONFIG_ROOT / 'swipe_picks.json'
MAX_PICKS, MOST_PICKS = 500, 99
KEY = '__frameworkKeyboard'   # the page's state (framework_keyboard.js)
PICK_WORD = re.compile(r"[A-Za-z]{1,40}(?:'[A-Za-z]{1,10})?")


def clean_picks(picks):
    """Swipe Typing's picks ({word: times picked}) as far as they are valid, the most picked kept."""
    valid = {word: count for word, count in (picks if isinstance(picks, dict) else {}).items()
             if isinstance(word, str) and PICK_WORD.fullmatch(word) and type(count) is int and count > 0}
    kept = sorted(valid.items(), key=lambda item: -item[1])[:MAX_PICKS]
    return {word: min(count, MOST_PICKS) for word, count in kept}
SOURCE_DIGEST = hashlib.sha256(SOURCE.read_bytes() + LAYOUTS_FILE.read_bytes()).hexdigest()[:12]
KEYBOARD_LAYOUTS = json.loads(LAYOUTS_FILE.read_text('utf-8'))
LAYOUT_IDS = tuple(KEYBOARD_LAYOUTS['order'])
DEFAULT_LAYOUT = '75'
MODES = ('text', 'desktop', 'field')
OWN_MODES = ('desktop', 'field')   # what the keyboard panel shows
UNSENT = object()   # the keyboard panel hasn't been sent a script yet (or the native overlay restarted)
TARGETS = ('pc', 'frame')
# The keyboard's own keys, in this order: Hide (closes it), then FrameWork's own keyboard's buttons: where
# its keys go (VKB, the virtual keyboard: the PC or the Frame), where the PC's keyboard types (PCKB:
# Keyboard to Frame), and Swipe Typing. On a 100% layout they fill the room above the numpad; on the
# others, a column at the keyboard's right with a slot for each, Hide at its top.
HIDE_KEY, TARGET_KEY, PC_KEYS_KEY, SWIPE_KEY = 'Hide', 'Target', 'PcKeys', 'Swipe'
BUTTONS = (TARGET_KEY, PC_KEYS_KEY, SWIPE_KEY)
OWN_KEYS = (HIDE_KEY, *BUTTONS)
OWN_LABELS = {TARGET_KEY: 'VKB', PC_KEYS_KEY: 'PCKB', SWIPE_KEY: 'Swipe'}   # the Customization preview's
ABOVE_NUMPAD = {'100': 4.0}   # layouts with room above the numpad: its width (key units)
PC_KEYBOARD = ('pc', 'frame')
TARGET_WAIT = 5.0  # a target asked for before the keyboard opens holds this long
# The keyboard closed and open again within this long (Steam shows it anew when its page changes, as
# when Swipe Typing is switched): still typing where it was, not back to the PC while streaming.
REOPEN_KEEP = 3.0


def layout_catalog():
    """The layouts as the Customization page draws them: as FrameWork's own keyboard shows them."""
    catalog = {key: KEYBOARD_LAYOUTS[key] for key in ('order', 'names', 'shifted')}
    catalog['labels'] = {**KEYBOARD_LAYOUTS['labels'], **OWN_LABELS}
    catalog['layouts'] = {key: with_buttons(layout, key, OWN_KEYS) for key, layout in KEYBOARD_LAYOUTS['layouts'].items()}
    return catalog


def with_buttons(layout, layout_id, keys=OWN_KEYS):
    """`layout` with the keyboard's own `keys` (of OWN_KEYS, in its order): above the numpad where there
    is room for them (the first row's end lines up with the numpad's left), otherwise in `side`, a column
    at its right of `side_slots` slots, the first at its top."""
    room = ABOVE_NUMPAD.get(layout_id)
    if not room:
        return {**layout, 'side': list(keys), 'side_slots': len(OWN_KEYS)}
    first, *rest = layout['rows']
    row = first if isinstance(first, list) else first['keys']
    row = [*row, {'gap': 0.25}, *([key, room / len(OWN_KEYS)] for key in keys)]
    return {**layout, 'rows': [row if isinstance(first, list) else {**first, 'keys': row}, *rest]}


def takeover_config(customization, theme, enabled=True, mode='text', docked=False, target=None, pc_keyboard=None,
                    host=False):
    """What framework_keyboard.js applies, or None for Steam's own keyboard. `docked`: the keyboard
    sits on a Bracer, where its own layout (`bracer_layout`, '' for the same one) is used. `target`
    (FrameWork's own keyboard): {'to': 'pc' or 'frame', 'switchable'}, and with it the keyboard's
    buttons (BUTTONS) after its Hide key (always there); `pc_keyboard`, where the PC's keyboard types
    ('pc' or 'frame'; None: no PC keyboard to switch, not streaming). `host`: for FrameWork's own
    keyboard panel, not Steam's page."""
    keyboard = keyboard_settings(customization)
    if not enabled or not keyboard.get('takeover'):
        return None
    layout_id = keyboard.get('layout') if keyboard.get('layout') in LAYOUT_IDS else DEFAULT_LAYOUT
    if docked and keyboard.get('bracer_layout') in LAYOUT_IDS:
        layout_id = keyboard['bracer_layout']
    mode = mode if mode in MODES else 'text'
    layout, labels = KEYBOARD_LAYOUTS['layouts'][layout_id], KEYBOARD_LAYOUTS['labels']
    if target and target.get('to') in TARGETS:
        layout = with_buttons(layout, layout_id)
        labels = {**labels, TARGET_KEY: 'PC' if target['to'] == 'pc' else 'Frame'}
    else:
        layout = with_buttons(layout, layout_id, (HIDE_KEY,))
    config = {'layout_id': layout_id, 'layout': layout, 'labels': labels, 'shifted': KEYBOARD_LAYOUTS['shifted'],
              'mode': mode,
              'look': {'style': keyboard['style'], 'roundness': keyboard['roundness'],
                       'key_opacity': keyboard['key_opacity'], 'background_opacity': keyboard['background_opacity'],
                       'colors': resolved_colors(keyboard, theme)}}
    if target and target.get('to') in TARGETS:
        config['target'] = {'to': target['to'], 'switchable': target.get('switchable') is True}
        config['pc_keyboard'] = pc_keyboard if pc_keyboard in PC_KEYBOARD else None
    if keyboard.get('swipe') is True:
        config['swipe'] = {'digest': SWIPE_DIGEST}
    if host:
        config['host'] = True
    config['hash'] = hashlib.sha256((json.dumps(config, sort_keys=True) + SOURCE_DIGEST).encode()).hexdigest()[:16]
    if 'swipe' in config:
        config['swipe']['words'] = SWIPE_WORDS   # its digest is in the hash
    return config


class FrameworkKeyboard(SystemTheme):
    """Keeps FrameWork's keyboard on Steam's keyboard page (or Steam's own), and remembers whether
    it took: `status()['active']` is False when it couldn't find Steam's keyboard manager. Also keeps
    the keyboard panel's script up to date (`send_own`: sends a native overlay message)."""
    PORTS = (STEAM_PORT,)
    NAME = 'FrameWork keyboard'

    def __init__(self, source=SOURCE, list_pages=pages, on_corner=None, pc_streaming=lambda: False, on_target=None,
                 clock=time.monotonic, picks_file=PICKS_FILE, pc_keyboard=lambda: None, send_own=None):
        super().__init__(source, list_pages)
        self.picks_file = Path(picks_file)
        self.picks = clean_picks(storage.read_json(self.picks_file, {}, dict))
        self.results = {}   # (port, page id) -> what the script said there
        self.touched = set()
        self.on_corner = on_corner
        self.corner = None
        self.settings = None
        self.mode = 'text'
        self.docked = False
        # Where FrameWork's own keyboard types ('pc' or 'frame'), while it is open ('desktop').
        self.pc_streaming, self.on_target = pc_streaming, on_target
        self.pc_keyboard = pc_keyboard   # where the PC's keyboard types, for its button (takeover_config)
        self.target, self.next_target, self.switchable = 'frame', None, False
        self.clock, self.next_until = clock, 0.0
        self.closed_at, self.closed_target = -REOPEN_KEEP, None  # the last close (REOPEN_KEEP)
        # The keyboard panel: what it shows now (OWN_MODES, or None while closed), what it showed last
        # (its page keeps that, so it opens again at once), its config and the hash it was last sent.
        self.send_own = send_own
        self.own_mode, self.own_last, self.own_config, self.own_sent = None, 'desktop', None, UNSENT
        self.own_error = ''

    def targets(self, tabs, port):
        return keyboard_pages(tabs, port)

    def configure(self, customization, theme, enabled=True):
        self.settings = (customization, theme, enabled)
        if self.mode != 'desktop':
            self.switchable = self.pc_streaming() is True
        # A Steam field's keyboard types on the Frame; its key hands typing to the PC while streaming.
        own = {'to': self.target if self.mode == 'desktop' else 'frame', 'switchable': self.switchable}
        # Steam's page shows FrameWork's own keyboard only when the panel doesn't.
        steam_mode = 'desktop' if self.mode == 'desktop' and self.own_mode != 'desktop' else 'text'
        target = own if steam_mode == 'desktop' else {'to': 'frame', 'switchable': self.switchable}
        self.want(takeover_config(customization, theme, enabled, steam_mode, self.docked, target, self.pc_keyboard()))
        desktop = self.own_last == 'desktop'
        self.own_config = takeover_config(customization, theme, enabled, self.own_last, False, own if desktop else None,
                                          self.pc_keyboard() if desktop else None, host=True)
        if self.own_hash() != self.own_sent:
            self.changed.set()

    def own_hash(self):
        return (self.own_config or {}).get('hash')

    def own_message(self, words=False):
        """What the keyboard panel runs: the script with the panel's config ('': no panel, SteamVR's
        keyboard). Swipe Typing's words only with `words` (the page asked for them: need_words)."""
        config = self.own_config
        if config is None:
            return {'type': 'own_keyboard', 'script': ''}
        if 'swipe' in config:
            swipe = {'digest': config['swipe']['digest'], 'picks': self.picks}
            config = {**config, 'swipe': {**swipe, 'words': config['swipe']['words']} if words else swipe}
        return {'type': 'own_keyboard', 'script': '(' + self.source + ')(' + json.dumps(config) + ')'}

    def own_reset(self):
        """The native overlay (re)started: its panel has no script yet."""
        self.own_sent = UNSENT
        self.changed.set()

    def set_own(self, mode):
        """The keyboard panel opened ('desktop', 'field') or closed (None)."""
        mode = mode if mode in OWN_MODES else None
        if mode != self.own_mode:
            self.own_mode = mode
            self.own_last = mode or self.own_last
            if self.settings:
                self.configure(*self.settings)

    def own_result(self, result):
        """What the panel's script answered: the message to send it when it asks for Swipe Typing's
        words, else None. Its strip picks are kept as a Steam page's are."""
        if not isinstance(result, dict):
            return None
        if result.get('picks'):
            self._keep_picks(result['picks'])
        if result.get('need_words'):
            return self.own_message(words=True)
        error = '' if result.get('active') or self.own_config is None else str(result.get('error') or 'not shown')[:120]
        if error and error != self.own_error:
            LOG.warning('FrameWork keyboard panel: %s', error)
        self.own_error = error
        return None

    def pc_keyboard_changed(self):
        """Keyboard to Frame switched (or streaming started or stopped): its button shows it."""
        if self.settings:
            self.configure(*self.settings)

    def _changed(self):
        if self.settings:
            self.configure(*self.settings)
        if self.on_target:
            self.on_target(self.target if self.mode == 'desktop' else None)

    @property
    def typing_on_pc(self):
        return self.mode == 'desktop' and self.target == 'pc'

    def set_mode(self, mode):
        """'desktop' while FrameWork's own keyboard is open, otherwise 'text'. Opening, it types on the
        PC when asked to (want_target) or while streaming from one, otherwise on the Frame; open again
        within REOPEN_KEEP of closing, where it typed before."""
        mode = mode if mode in MODES else 'text'
        if mode != self.mode:
            self.mode = mode
            if mode == 'desktop':
                self.switchable = self.pc_streaming() is True
                asked = self.next_target if self.clock() < self.next_until else None
                kept = self.closed_target if self.clock() - self.closed_at < REOPEN_KEEP else None
                if kept == 'pc' and not self.switchable:
                    kept = None
                self.target = asked or kept or ('pc' if self.switchable else 'frame')
            else:
                self.closed_at, self.closed_target = self.clock(), self.target
            self.next_target = None
            self._changed()

    def want_target(self, target):
        """Type on `target`: now if the keyboard is open, otherwise once it opens."""
        if target not in TARGETS:
            raise ValueError('Invalid keyboard target')
        if self.mode != 'desktop':
            self.next_target, self.next_until = target, self.clock() + TARGET_WAIT
        elif target != self.target:
            self.target = target
            self._changed()

    def switch_target(self):
        """The keyboard's Type on key: the other one (the PC only while streaming from it)."""
        if self.mode != 'desktop':
            return None
        self.switchable = self.pc_streaming() is True
        target = 'frame' if self.target == 'pc' else 'pc' if self.switchable else 'frame'
        if target != self.target:
            self.target = target
            self._changed()
        return self.target

    def set_docked(self, docked):
        """True while SteamVR's keyboard is docked on a Bracer."""
        docked = docked is True
        if docked != self.docked:
            self.docked = docked
            if self.settings:
                self.configure(*self.settings)

    async def evaluate(self, tab, port, config):
        swipe = config.get('swipe') if config else None
        if swipe:
            # The words only when the page asks; the picks (outside the hash) with every check.
            light = {**config, 'swipe': {'digest': swipe['digest'], 'picks': self.picks}}
            config = {**config, 'swipe': {**swipe, 'picks': self.picks}}
        else:
            light = config
        result = await super().evaluate(tab, port, light)
        if isinstance(result, dict) and result.get('need_words'):
            result = await super().evaluate(tab, port, config)
        if isinstance(result, dict) and result.get('picks'):
            self._keep_picks(result['picks'])
        key = (port, tab.get('id') or tab['webSocketDebuggerUrl'])
        self.touched.add(key)
        self.results[key] = result if isinstance(result, dict) else {}
        if config is not None and not self.results[key].get('active'):
            # Not taken over (Steam's keyboard is still there): try again on the next check.
            raise RuntimeError(self.results[key].get('error') or 'not attached')
        return result

    def _keep_picks(self, reported):
        merged = dict(self.picks)
        for word, count in clean_picks(reported).items():
            merged[word] = max(count, merged.get(word, 0))
        merged = clean_picks(merged)
        if merged != self.picks:
            self.picks = merged
            try:
                storage.write_json(self.picks_file, merged)
            except OSError as exc:
                LOG.warning('Swipe Typing picks not saved: %s', exc)

    async def sync(self, now, force=False):
        if self.send_own and self.own_hash() != self.own_sent:
            sent = self.own_hash()
            if await self.send_own(self.own_message()):
                self.own_sent = sent
        if self.switchable != (self.pc_streaming() is True):
            # Streaming started or stopped: the Type on key is usable or not (it stays on the PC, whose
            # keys then go nowhere, rather than typing PC keystrokes into the Frame unasked).
            self.switchable = not self.switchable
            if self.settings:
                self.configure(*self.settings)
        self.touched = set()
        await super().sync(now, force)
        # Forget pages that are gone (a Steam restart makes new ones).
        for key in set(self.results) - self.touched - set(self.applied):
            del self.results[key]

        corner = next((result['corner'] for result in self.results.values()
                       if self.wanted and result.get('active') and result.get('corner')), None)
        if self.corner != corner:
            self.corner = corner
            if self.on_corner:
                await self.on_corner({'type': 'keyboard_corner', 'corner': corner})

    def status(self):
        wanted = self.wanted is not None
        results = list(self.results.values())
        active = wanted and any(result.get('active') for result in results)
        error = '' if active or not wanted else next((result.get('error') for result in results if result.get('error')), '')
        return {'wanted': wanted, 'active': active, 'error': error or ('' if active or not wanted else 'waiting'),
                'mode': self.mode, 'docked': self.docked, 'target': self.target if self.mode == 'desktop' else None,
                'panel': self.own_mode, 'panel_error': self.own_error}


class KeyboardHandle(SystemTheme):
    """Scale only the keyboard's move handle in SteamVR's dashboard scene."""
    NAME = 'Steam keyboard handle'
    PORTS = (STEAMVR_PORT,)

    def __init__(self):
        super().__init__(MODULE / 'keyboard_handle.js')
        self.base_width = None
        self.enabled = False

    def configure(self, enabled, base_width):
        self.base_width = base_width
        self.enabled = enabled
        self.want({'hash': str(base_width), 'baseWidth': base_width} if enabled and base_width else None)

    def targets(self, tabs, port):
        return [tab for tab in tabs if tab.get('title') == 'systemui' and tab.get('webSocketDebuggerUrl')
                and str(tab.get('url', '')).partition('#')[0].partition('?')[0] == 'http://127.0.0.1:27062/dashboard/systemui.html']

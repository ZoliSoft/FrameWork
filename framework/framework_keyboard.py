"""FrameWork Keyboard: FrameWork's own keyboard in place of Steam's headset keyboard.

Every keyboard the wearer sees in the headset (Steam's fields, games asking SteamVR for text,
FrameWork's own fields and the Monitors desktop keyboard) is Steam's `valve.steam.gamepadui.keyboard`
page. modules/customization/framework_keyboard.js draws FrameWork's keyboard over that page, in the
chosen layout (keyboard_layouts.json) and the keyboard theme's style and colours, and types through
Steam's own keyboard manager (the object behind every Steam keyboard key), so text goes wherever
Steam's keyboard would have sent it.

Resilience: nothing on disk changes, and the script only takes over once it has found Steam's
keyboard manager by what it does (HandleVirtualKeyDown), never by Steam's scrambled names. When it
can't, or loses it later, it removes itself and Steam's keyboard is back at once. The watcher
(SystemTheme) re-applies it to every new or reloaded keyboard page and re-checks every 30 s, so it
heals itself after Steam updates or restarts; switching it off restores Steam's keyboard exactly.

Modes: 'text' types characters and the keys Steam's text channel carries (Backspace, Enter, Tab, the
arrows, Paste); in Steam's own fields the rest (Delete, Home, End, the page keys, selection, Ctrl
shortcuts) edit the focused field directly, and in a game's or an app's they do nothing; 'desktop' (the Monitors desktop keyboard is open) also sends F-keys, navigation
keys, the numpad and chords, as terminal escape sequences that framework/desktop_keys.py turns
back into PC key presses.
"""
import hashlib
import json
from pathlib import Path

from .cdp import STEAM_PORT, STEAMVR_PORT, pages
from .keyboard_theme import keyboard_pages, keyboard_settings, resolved_colors
from .system_theme import SystemTheme

MODULE = Path(__file__).resolve().parents[1] / 'modules' / 'customization'
SOURCE = MODULE / 'framework_keyboard.js'
LAYOUTS_FILE = MODULE / 'keyboard_layouts.json'
SOURCE_DIGEST = hashlib.sha256(SOURCE.read_bytes() + LAYOUTS_FILE.read_bytes()).hexdigest()[:12]
KEYBOARD_LAYOUTS = json.loads(LAYOUTS_FILE.read_text('utf-8'))
LAYOUT_IDS = tuple(KEYBOARD_LAYOUTS['order'])
DEFAULT_LAYOUT = '75'
MODES = ('text', 'desktop')


def layout_catalog():
    """The layouts as the Customization page draws them."""
    return {key: KEYBOARD_LAYOUTS[key] for key in ('order', 'names', 'labels', 'shifted', 'layouts')}


def takeover_config(customization, theme, enabled=True, mode='text', docked=False):
    """What framework_keyboard.js applies, or None for Steam's own keyboard. `docked`: the keyboard
    sits on a Bracer, where its own layout (`bracer_layout`, '' for the same one) is used."""
    keyboard = keyboard_settings(customization)
    if not enabled or not keyboard.get('takeover'):
        return None
    layout_id = keyboard.get('layout') if keyboard.get('layout') in LAYOUT_IDS else DEFAULT_LAYOUT
    if docked and keyboard.get('bracer_layout') in LAYOUT_IDS:
        layout_id = keyboard['bracer_layout']
    config = {'layout_id': layout_id, 'layout': KEYBOARD_LAYOUTS['layouts'][layout_id],
              'labels': KEYBOARD_LAYOUTS['labels'], 'shifted': KEYBOARD_LAYOUTS['shifted'],
              'mode': mode if mode in MODES else 'text',
              'look': {'style': keyboard['style'], 'roundness': keyboard['roundness'],
                       'key_opacity': keyboard['key_opacity'], 'background_opacity': keyboard['background_opacity'],
                       'colors': resolved_colors(keyboard, theme)}}
    config['hash'] = hashlib.sha256((json.dumps(config, sort_keys=True) + SOURCE_DIGEST).encode()).hexdigest()[:16]
    return config


class FrameworkKeyboard(SystemTheme):
    """Keeps FrameWork's keyboard on Steam's keyboard page (or Steam's own), and remembers whether
    it took: `status()['active']` is False when it couldn't find Steam's keyboard manager."""
    PORTS = (STEAM_PORT,)
    NAME = 'FrameWork keyboard'

    def __init__(self, source=SOURCE, list_pages=pages, on_corner=None):
        super().__init__(source, list_pages)
        self.results = {}   # (port, page id) -> what the script said there
        self.touched = set()
        self.on_corner = on_corner
        self.corner = None
        self.settings = None
        self.mode = 'text'
        self.docked = False

    def targets(self, tabs, port):
        return keyboard_pages(tabs, port)

    def configure(self, customization, theme, enabled=True):
        self.settings = (customization, theme, enabled)
        self.want(takeover_config(customization, theme, enabled, self.mode, self.docked))

    def set_mode(self, mode):
        """'desktop' while the Monitors desktop keyboard is open, otherwise 'text'."""
        mode = mode if mode in MODES else 'text'
        if mode != self.mode:
            self.mode = mode
            if self.settings:
                self.configure(*self.settings)

    def set_docked(self, docked):
        """True while SteamVR's keyboard is docked on a Bracer."""
        docked = docked is True
        if docked != self.docked:
            self.docked = docked
            if self.settings:
                self.configure(*self.settings)

    async def evaluate(self, tab, port, config):
        result = await super().evaluate(tab, port, config)
        key = (port, tab.get('id') or tab['webSocketDebuggerUrl'])
        self.touched.add(key)
        self.results[key] = result if isinstance(result, dict) else {}
        if config is not None and not self.results[key].get('active'):
            # Not taken over (Steam's keyboard is still there): try again on the next check.
            raise RuntimeError(self.results[key].get('error') or 'not attached')
        return result

    async def sync(self, now, force=False):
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
                'mode': self.mode, 'docked': self.docked}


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

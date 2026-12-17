"""Keyboard theme: the FrameWork look on Steam's headset keyboard, its style and colours.

Steam's keyboard (the `valve.steam.gamepadui.keyboard` page) draws every colour from a fixed set
of CSS variables (--key-color, --key-focused-background-color, ...) that its own keyboard themes
set. modules/customization/keyboard_theme.js gives those variables FrameWork's values and shapes
the keys, in a stylesheet of its own; removing it brings back Steam's keyboard exactly. Nothing on
disk is changed, and a Steam restart always shows the stock keyboard.

Settings live in modules.customization.keyboard: on/off, a style, key roundness, key and
background opacity, and colours; `takeover`, `layout` and `swipe` (Swipe Typing) are the FrameWork
Keyboard's (framework/framework_keyboard.py), which wears the same style and colours. Each colour follows the FrameWork theme unless one is chosen;
the key pointed at (hover) and the key being pressed follow the Highlight colour.
"""
import hashlib
import json
from pathlib import Path

from .cdp import STEAM_PORT, overlay_key, pages
from .customization import CLASSIC_COLORS, HEX_COLOR, KEYBOARD_COLOR_SOURCES as COLOR_ROLES
from .system_theme import SystemTheme

SOURCE = Path(__file__).resolve().parents[1] / 'modules' / 'customization' / 'keyboard_theme.js'
SOURCE_DIGEST = hashlib.sha256(SOURCE.read_bytes()).hexdigest()[:12]
KEYBOARD_PAGE = 'valve.steam.gamepadui.keyboard'
LAYOUTS = tuple(json.loads((SOURCE.parent / 'keyboard_layouts.json').read_text('utf-8'))['order'])

STYLES = ('glow', 'flat', 'outline', 'raised')
# These follow another keyboard colour instead (the key pointed at, and the key being pressed,
# are the Highlight until chosen: as they were before they could be chosen).
FOLLOWS_ROLE = {'hover': 'highlight', 'pressed': 'highlight'}
DEFAULTS = {'enabled': False, 'style': 'glow', 'roundness': 6, 'key_opacity': 100,
            'background_opacity': 92, 'colors': {}, 'takeover': False, 'layout': '75', 'bracer_layout': '', 'size': 100,
            'swipe': False}
# size: the keyboard's width in the room, in % of Steam's own.
LIMITS = {'roundness': (0, 16), 'key_opacity': (20, 100), 'background_opacity': (0, 100), 'size': (50, 200)}


def keyboard_settings(customization):
    """The saved keyboard settings with defaults filled in."""
    saved = (customization or {}).get('keyboard')
    saved = saved if isinstance(saved, dict) else {}
    return {**DEFAULTS, **saved, 'colors': dict(saved.get('colors') or {})}


def validate_keyboard(keyboard):
    """Raises ValueError unless `keyboard` is a valid modules.customization.keyboard value."""
    if not isinstance(keyboard, dict) or set(keyboard) - set(DEFAULTS):
        raise ValueError('Invalid keyboard theme settings')
    if not isinstance(keyboard.get('enabled', False), bool):
        raise ValueError('Invalid keyboard theme switch')
    if not isinstance(keyboard.get('takeover', False), bool):
        raise ValueError('Invalid FrameWork Keyboard switch')
    if not isinstance(keyboard.get('swipe', False), bool):
        raise ValueError('Invalid Swipe Typing switch')
    if keyboard.get('layout', '75') not in LAYOUTS:
        raise ValueError('Choose a keyboard layout')
    if keyboard.get('bracer_layout', '') not in ('',) + LAYOUTS:
        raise ValueError('Choose a keyboard layout for the Bracer')
    if keyboard.get('style', 'glow') not in STYLES:
        raise ValueError('Choose a keyboard style')
    for name, (low, high) in LIMITS.items():
        value = keyboard.get(name, DEFAULTS[name])
        if type(value) is not int or not low <= value <= high:
            raise ValueError(f'Keyboard {name.replace("_", " ")} must be {low} to {high}')
    colors = keyboard.get('colors', {})
    if (not isinstance(colors, dict) or set(colors) - set(COLOR_ROLES) or
            any(not isinstance(value, str) or not HEX_COLOR.fullmatch(value) for value in colors.values())):
        raise ValueError('Keyboard colours must be six-digit hex colours such as #30b9ff')


def change_keyboard(customization, changes):
    """`customization` with `changes` applied to its keyboard settings. A colour of None goes back
    to following the theme. Raises ValueError (and changes nothing) when the result is invalid."""
    if not isinstance(changes, dict) or not changes or set(changes) - set(DEFAULTS):
        raise ValueError('Choose a keyboard setting to change')
    current = (customization or {}).get('keyboard')
    current = dict(current) if isinstance(current, dict) else {}
    for name, value in changes.items():
        if name == 'colors':
            if not isinstance(value, dict) or not value:
                raise ValueError('Choose a keyboard colour')
            colors = dict(current.get('colors') or {})
            for role, color in value.items():
                if role not in COLOR_ROLES:
                    raise ValueError('Unknown keyboard colour')
                if color is None:
                    colors.pop(role, None)
                else:
                    colors[role] = color.lower() if isinstance(color, str) else color
            current['colors'] = colors
        else:
            current[name] = value
    validate_keyboard(current)
    customization['keyboard'] = current
    return customization


def resolved_colors(keyboard, theme):
    """Every keyboard colour: the chosen one, or the theme (or keyboard) colour it follows."""
    palette = {**CLASSIC_COLORS, **{key: value for key, value in (theme or {}).items() if HEX_COLOR.fullmatch(str(value))}}
    chosen = {role: keyboard['colors'].get(role) or palette.get('keyboard-' + role) for role in COLOR_ROLES}
    colors = {role: chosen[role] or palette[source] for role, source in COLOR_ROLES.items() if role not in FOLLOWS_ROLE}
    for role, follows in FOLLOWS_ROLE.items():
        colors[role] = chosen[role] or colors[follows]
    return colors


def keyboard_config(customization, theme, enabled=True):
    """What keyboard_theme.js applies, or None for Steam's own keyboard."""
    keyboard = keyboard_settings(customization)
    if not enabled or not keyboard['enabled']:
        return None
    config = {'style': keyboard['style'], 'roundness': keyboard['roundness'],
              'key_opacity': keyboard['key_opacity'], 'background_opacity': keyboard['background_opacity'],
              'colors': resolved_colors(keyboard, theme)}
    config['hash'] = hashlib.sha256((json.dumps(config, sort_keys=True) + SOURCE_DIGEST).encode()).hexdigest()[:16]
    return config


def keyboard_pages(tabs, port):
    """Steam's headset keyboard page, and nothing else."""
    if port != STEAM_PORT or not isinstance(tabs, list):
        return []
    return [tab for tab in tabs if isinstance(tab, dict) and tab.get('type') == 'page'
            and tab.get('webSocketDebuggerUrl') and overlay_key(tab) == KEYBOARD_PAGE]


class KeyboardTheme(SystemTheme):
    """Keeps Steam's keyboard page in the wanted keyboard theme (or stock), as SystemTheme does
    for Steam's other pages."""
    PORTS = (STEAM_PORT,)
    NAME = 'Keyboard theme'

    def __init__(self, source=SOURCE, list_pages=pages):
        super().__init__(source, list_pages)

    def targets(self, tabs, port):
        return keyboard_pages(tabs, port)

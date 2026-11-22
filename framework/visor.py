"""Visor: FrameWork modules that stay in view, following the headset.

The Visor has slots round the edge of the view (native/overlay/visor.hpp): the Command Bar
mounts at the top or bottom, and grows away from that edge (down from the top, up from the
bottom) as its cards open; the Panel mounts at the left or right as its FrameWork button, and
opens from there toward the middle. The clock and battery are in the Command Bar when it is
mounted, else cards of their own at any of eight places. Interaction is off until the wearer turns
it on with a button chord, so a game keeps its controllers: the Visor takes SteamVR's laser only
while interaction is on. The same chord turns it off again, as does a spell without using the
Visor; the Panel then folds back into its button.

Settings live in modules.visor (see DEFAULTS). Buttons are read from SteamVR's controller feed
(framework/monitor_input.py), which reports the physical buttons whatever a game has bound; the
chord is worked out here (ChordDetector) and the native overlay is told when it completes.
"""
import copy

# The buttons a chord may use, by hand, as SteamVR's controller feed names them
# (/input/<name>/click). The System buttons are Steam's own and are left out.
BUTTONS = {
    'left': ('grip', 'trigger', 'thumbstick', 'bumper', 'dpad_up', 'dpad_down', 'dpad_left', 'dpad_right', 'view'),
    'right': ('grip', 'trigger', 'thumbstick', 'bumper', 'a', 'b', 'x', 'y', 'menu'),
}
BUTTON_IDS = tuple(f'{hand}.{name}' for hand, names in BUTTONS.items() for name in names)
PLACES = ('top-left', 'top', 'top-right', 'left', 'right', 'bottom-left', 'bottom', 'bottom-right')
# Each module and where it may go: the Command Bar's and the Panel's slots, the cards' places.
ITEM_PLACES = {'bar': ('top', 'bottom'), 'panel': ('left', 'right'), 'clock': PLACES, 'battery': PLACES}
ITEMS = tuple(ITEM_PLACES)
SHOW = ('always', 'armed')
FOLLOW = ('soft', 'hard')
MAX_CHORD = 4
HOLD_LIMIT_MS = 5000
IDLE_LIMIT_S = 300

DEFAULTS = {
    'enabled': False,
    'follow': 'soft',
    'distance': 1.0,
    'items': {
        'bar': {'on': True, 'place': 'top', 'show': 'always', 'opacity': 100},
        'panel': {'on': True, 'place': 'right', 'show': 'always', 'opacity': 100},
        'clock': {'on': True, 'place': 'top-right', 'show': 'always', 'opacity': 90},
        'battery': {'on': True, 'place': 'top-right', 'show': 'always', 'opacity': 90},
    },
    'chord': {'buttons': ['left.grip', 'right.grip', 'left.thumbstick', 'right.thumbstick'], 'hold_ms': 2000},
    'idle_seconds': 20,
}


def visor_settings(visor):
    """The saved Visor settings with every default filled in."""
    saved = visor if isinstance(visor, dict) else {}
    out = copy.deepcopy(DEFAULTS)
    for key in ('enabled', 'follow', 'distance', 'idle_seconds'):
        if key in saved:
            out[key] = saved[key]
    for item, values in (saved.get('items') or {}).items():
        if item in out['items'] and isinstance(values, dict):
            out['items'][item].update(values)
    if isinstance(saved.get('chord'), dict):
        out['chord'].update(saved['chord'])
    return out


def validate_visor(visor):
    """Raises ValueError unless `visor` is a valid modules.visor value (defaults may be left out)."""
    if not isinstance(visor, dict) or set(visor) - set(DEFAULTS):
        raise ValueError('Invalid Visor settings')
    if not isinstance(visor.get('enabled', False), bool):
        raise ValueError('Invalid Visor switch')
    if visor.get('follow', 'soft') not in FOLLOW:
        raise ValueError('Choose Soft or Hard follow')
    distance = visor.get('distance', 1.0)
    if type(distance) not in (int, float) or not 0.5 <= distance <= 2.0:
        raise ValueError('Visor distance must be 0.5 to 2 m')
    idle = visor.get('idle_seconds', 20)
    if type(idle) is not int or not 0 <= idle <= IDLE_LIMIT_S:
        raise ValueError(f'Turning interaction off must be after 0 (never) to {IDLE_LIMIT_S} seconds')
    items = visor.get('items', {})
    if not isinstance(items, dict) or set(items) - set(ITEMS):
        raise ValueError('Unknown Visor module')
    for name, item in items.items():
        if not isinstance(item, dict) or set(item) - {'on', 'place', 'show', 'opacity'}:
            raise ValueError('Invalid Visor module settings')
        if not isinstance(item.get('on', True), bool) or item.get('show', 'always') not in SHOW:
            raise ValueError('Invalid Visor module settings')
        if item.get('place', DEFAULTS['items'][name]['place']) not in ITEM_PLACES[name]:
            raise ValueError({'bar': 'The Command Bar mounts at the top or bottom',
                              'panel': 'The Panel mounts at the left or right'}.get(name, 'Choose a place in view'))
        opacity = item.get('opacity', 100)
        if type(opacity) is not int or not 20 <= opacity <= 100:
            raise ValueError('Visor module opacity must be 20 to 100%')
    chord = visor.get('chord', {})
    if not isinstance(chord, dict) or set(chord) - {'buttons', 'hold_ms'}:
        raise ValueError('Invalid Visor chord')
    buttons = chord.get('buttons', DEFAULTS['chord']['buttons'])
    if (not isinstance(buttons, list) or not 1 <= len(buttons) <= MAX_CHORD or
            len(set(buttons)) != len(buttons) or any(button not in BUTTON_IDS for button in buttons)):
        raise ValueError(f'A Visor chord is 1 to {MAX_CHORD} different buttons')
    hold = chord.get('hold_ms', 2000)
    if type(hold) is not int or not 0 <= hold <= HOLD_LIMIT_MS or hold % 100:
        raise ValueError('Hold the chord for 0 to 5 seconds, in tenths of a second')


def change_visor(modules, changes):
    """`modules` with `changes` merged into modules.visor (items and chord merge one level down).
    Raises ValueError, changing nothing, when the result is invalid."""
    if not isinstance(changes, dict) or not changes or set(changes) - set(DEFAULTS):
        raise ValueError('Choose a Visor setting to change')
    current = copy.deepcopy(modules.get('visor')) if isinstance(modules.get('visor'), dict) else {}
    for key, value in changes.items():
        if key == 'items':
            if not isinstance(value, dict) or not value:
                raise ValueError('Choose a Visor module')
            items = current.setdefault('items', {})
            for name, item in value.items():
                if not isinstance(item, dict):
                    raise ValueError('Invalid Visor module settings')
                items[name] = {**(items.get(name) or {}), **item}
        elif key == 'chord':
            if not isinstance(value, dict) or not value:
                raise ValueError('Invalid Visor chord')
            current['chord'] = {**(current.get('chord') or {}), **value}
        else:
            current[key] = value
    validate_visor(current)
    modules['visor'] = current
    return modules


def pressed_buttons(hands):
    """The chord buttons held now, from MonitorGripInput.hands ({'left': {'buttons': {...}}})."""
    out = set()
    for hand in ('left', 'right'):
        state = hands.get(hand) if isinstance(hands, dict) else None
        if isinstance(state, dict):
            out.update(f'{hand}.{name}' for name in state.get('buttons', ()) if name in BUTTONS[hand])
    return out


class ChordDetector:
    """Fires once each time every button of the chord has been held together for `hold_ms`.

    Another firing needs one of the buttons let go first. `progress` (0-1) is how far through the
    hold the wearer is, for the Visor to show; it falls back to 0 when a button is let go."""

    def __init__(self, buttons=(), hold_ms=2000):
        self.buttons, self.hold_ms = frozenset(buttons), hold_ms
        self.since = None
        self.spent = False
        self.progress = 0.0

    def configure(self, buttons, hold_ms):
        if frozenset(buttons) != self.buttons or hold_ms != self.hold_ms:
            self.buttons, self.hold_ms = frozenset(buttons), hold_ms
            self.since, self.spent, self.progress = None, False, 0.0

    def update(self, pressed, now):
        """`pressed`: the buttons held now; `now`: seconds (monotonic). True when the chord completes."""
        held = bool(self.buttons) and self.buttons <= set(pressed)
        if not held:
            self.since, self.spent, self.progress = None, False, 0.0
            return False
        if self.spent:
            return False
        if self.since is None:
            self.since = now
        elapsed = (now - self.since) * 1000
        self.progress = 1.0 if self.hold_ms <= 0 else min(1.0, elapsed / self.hold_ms)
        if elapsed >= self.hold_ms:
            self.spent = True
            self.progress = 0.0
            return True
        return False

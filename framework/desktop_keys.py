"""What a headset keyboard types for a PC monitor, as the PC's keyboard requests.

SteamVR hands keyboard input over as text. Steam's keyboard writes its arrow keys as terminal
escape sequences (ESC [ D ...), and the FrameWork keyboard writes every key a text field has no
character for the same way, as xterm and kitty terminals do: F-keys, Home/End, Page Up/Down,
Insert/Delete, the numpad, and chords (a modifier parameter: 1 + Shift 1, Alt 2, Ctrl 4, Super 8).
Each piece of text becomes {'text'} to type, or {'key', 'mods'} for the PC to press
(pc/framework_pc.py valid_desktop_key).
"""
import re

MODIFIERS = ((1, 'shift'), (2, 'alt'), (4, 'ctrl'), (8, 'super'))
CSI = re.compile(r'\x1b\[([0-9;]*)([A-Za-z~])')
SS3 = re.compile(r'\x1bO([PQRS])')
LETTER_KEYS = {'A': 'Up', 'B': 'Down', 'C': 'Right', 'D': 'Left', 'H': 'Home', 'F': 'End',
               'P': 'F1', 'Q': 'F2', 'R': 'F3', 'S': 'F4'}
TILDE_KEYS = {2: 'Insert', 3: 'Delete', 5: 'PageUp', 6: 'PageDown', 15: 'F5', 17: 'F6', 18: 'F7', 19: 'F8',
              20: 'F9', 21: 'F10', 23: 'F11', 24: 'F12'}
# kitty's codes for keys without a character (CSI code ; modifiers u).
KITTY_KEYS = {57358: 'CapsLock', 57359: 'ScrollLock', 57360: 'NumLock', 57361: 'PrintScreen', 57362: 'Pause',
              57363: 'Menu', **{57399 + n: 'KP_%d' % n for n in range(10)}, 57409: 'KP_Decimal', 57410: 'KP_Divide',
              57411: 'KP_Multiply', 57412: 'KP_Subtract', 57413: 'KP_Add', 57414: 'KP_Enter',
              13: 'Enter', 9: 'Tab', 27: 'Escape', 127: 'Backspace', 8: 'Backspace'}
CONTROL_KEYS = {'\b': 'Backspace', '\x7f': 'Backspace', '\t': 'Tab', '\n': 'Enter', '\r': 'Enter'}


UNFINISHED = re.compile(r'\x1b(?:\[[0-9;]*|O)?\Z')


def split_unfinished(text):
    """`text` split before an escape sequence still being typed at its end: SteamVR hands keyboard
    text over eight bytes at a time, so a long sequence (a chord, a numpad key) comes in pieces."""
    match = UNFINISHED.search(text)
    return (text[:match.start()], text[match.start():]) if match else (text, '')


def modifiers(value):
    """An xterm modifier parameter (1 + bits) as the PC's modifier names."""
    bits = max(0, value - 1)
    return [name for bit, name in MODIFIERS if bits & bit]


def press(key, mods=()):
    return {'key': key, **({'mods': list(mods)} if mods else {})}


def decode(chunk):
    """The PC keyboard requests for one piece of keyboard text, in order."""
    out, text, i = [], '', 0

    def flush():
        nonlocal text
        while text:
            out.append({'text': text[:32]})
            text = text[32:]

    while i < len(chunk):
        char = chunk[i]
        if char == '\x1b':
            match = CSI.match(chunk, i) or SS3.match(chunk, i)
            flush()
            if match and match.re is SS3:
                out.append(press(LETTER_KEYS[match.group(1)]))
                i = match.end()
                continue
            if match:
                params = [int(p) if p.isdigit() else 0 for p in match.group(1).split(';')] if match.group(1) else []
                final = match.group(2)
                mods = modifiers(params[1]) if len(params) > 1 else []
                if final in LETTER_KEYS:
                    out.append(press(LETTER_KEYS[final], mods))
                elif final == '~' and params and params[0] in TILDE_KEYS:
                    out.append(press(TILDE_KEYS[params[0]], mods))
                elif final == 'Z':
                    out.append(press('Tab', ['shift']))
                elif final == 'u' and params:
                    code = params[0]
                    if code == 0:
                        if mods:
                            out.append(press('', mods))
                    elif code in KITTY_KEYS:
                        out.append(press(KITTY_KEYS[code], mods))
                    elif 32 <= code <= 0x10ffff and chr(code).isprintable():
                        out.append(press(chr(code), mods) if mods else {'text': chr(code)})
                i = match.end()
                continue
            following = chunk[i + 1] if i + 1 < len(chunk) else ''
            if following and following.isprintable():
                out.append(press(following, ['alt']))  # Alt+character, as terminals send it
                i += 2
            else:
                out.append(press('Escape'))
                i += 1
            continue
        if char in CONTROL_KEYS:
            flush()
            out.append(press(CONTROL_KEYS[char]))
        elif '\x01' <= char <= '\x1a':
            flush()
            out.append(press(chr(ord(char) + 96), ['ctrl']))  # Ctrl+letter
        elif char.isprintable():
            text += char
        i += 1
    flush()
    return out

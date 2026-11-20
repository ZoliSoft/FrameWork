#!/usr/bin/env python3
"""Builds modules/dock_folders/main_ui.js from its parts in modules/dock_folders/ui/.

main_ui.js runs as one script (in Steam's overlay, the headset's native panel, the PC app and its
preview), so its parts are pieces of one function, joined in file-name order. Edit the parts, then
run this; tests/test_ui_build.py fails while main_ui.js and its parts differ.

    python3 tools/build_main_ui.py          # write main_ui.js
    python3 tools/build_main_ui.py --check  # exit 1 if main_ui.js is out of date
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PARTS = ROOT / 'modules/dock_folders/ui'
OUTPUT = ROOT / 'modules/dock_folders/main_ui.js'
BANNER = '// Built by tools/build_main_ui.py from modules/dock_folders/ui/ — edit those files, not this one.\n'


def build(parts=PARTS):
    files = sorted(parts.glob('*.js'))
    if not files:
        raise SystemExit('No parts in ' + str(parts))
    text = BANNER
    for path in files:
        part = path.read_text('utf-8')
        if not part.endswith('\n'):
            raise SystemExit(path.name + ' must end with a newline')
        text += f'  // ── ui/{path.name} ──\n' + part
    return text


def main(argv):
    text = build()
    if '--check' in argv:
        current = OUTPUT.read_text('utf-8') if OUTPUT.exists() else ''
        if current != text:
            print('main_ui.js is out of date: run python3 tools/build_main_ui.py', file=sys.stderr)
            return 1
        return 0
    OUTPUT.write_text(text, 'utf-8')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))

#!/usr/bin/env python3
"""Runs every check the way CI does: tools/run_tests.py [-v] [name filter]

Static checks (tools/check_code.py, main_ui.js built from its parts), then each Python test module
in its own process (they set up Qt and import paths of their own), then each JavaScript test.
Exits non-zero if anything fails, and prints what failed.
"""
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def run(label, command, verbose, env=None):
    started = time.monotonic()
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, env=env, check=False)
    seconds = time.monotonic() - started
    output = (result.stdout + result.stderr).strip()
    print(f"{'ok  ' if result.returncode == 0 else 'FAIL'} {label} ({seconds:.1f} s)", flush=True)
    if result.returncode or verbose:
        print('\n'.join('    ' + line for line in output.splitlines()[-60:]), flush=True)
    return result.returncode == 0


def main(argv):
    verbose = '-v' in argv
    wanted = [a for a in argv if a != '-v']
    keep = lambda name: not wanted or any(w in name for w in wanted)
    env = {**os.environ, 'QT_QPA_PLATFORM': os.environ.get('QT_QPA_PLATFORM', 'offscreen'),
           'PYTHONDONTWRITEBYTECODE': '1'}
    results = []
    if not wanted:
        results.append(('static checks', run('static checks', [sys.executable, 'tools/check_code.py'], verbose)))
        results.append(('main_ui.js build', run('main_ui.js build', [sys.executable, 'tools/build_main_ui.py', '--check'],
                                                 verbose)))
    for test in sorted((ROOT / 'tests').glob('test_*.py')):
        if keep(test.stem):
            results.append((test.stem, run(test.stem, [sys.executable, '-m', 'unittest', 'tests.' + test.stem],
                                           verbose, env)))
    node = shutil.which('node')
    for test in sorted((ROOT / 'tests').glob('*.mjs')):
        if not keep(test.stem):
            continue
        if not node:
            print(f'skip {test.name} (node is not installed)')
            continue
        results.append((test.name, run(test.name, [node, str(test.relative_to(ROOT))], verbose)))
    failed = [name for name, ok in results if not ok]
    print(f'\n{len(results) - len(failed)} of {len(results)} passed' + (': failed ' + ', '.join(failed) if failed else ''))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))

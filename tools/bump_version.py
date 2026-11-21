#!/usr/bin/env python3
"""Moves every copy of the release version to a new one: tools/bump_version.py 1.0.29
(a stable release, tagged on `main`) or 1.0.29-test.1 (a test release, tagged on `dev`).

The version is written in several places because the Frame service, its installer, the module
manifests and the PC companion (installed without the `framework` package) each carry their own.
tests/test_versions.py checks they all agree. Release notes are written by hand.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MODULES = sorted((ROOT / 'modules').glob('*/manifest.json'))
# (file, pattern with one group around the version). Each must match exactly once.
PLACES = [
    ('framework/__init__.py', r"^__version__ = '(\d+\.\d+\.\d+(?:-test\.\d+)?)'$"),
    ('install.sh', r"^VERSION='v(\d+\.\d+\.\d+(?:-test\.\d+)?)'$"),
    ('pc/frame_install.py', r"^SOURCE_VERSION = '(\d+\.\d+\.\d+(?:-test\.\d+)?)'$"),
    ('pc/framework_pc.py', r"^VERSION = '(\d+\.\d+\.\d+(?:-test\.\d+)?)'$"),
    ('release.json', r'"tag": "v(\d+\.\d+\.\d+(?:-test\.\d+)?)"'),
    ('release.json', r'"frame_version": "(\d+\.\d+\.\d+(?:-test\.\d+)?)"'),
    ('release.json', r'"pc_version": "(\d+\.\d+\.\d+(?:-test\.\d+)?)"'),
    ('README.md', r'^# FrameWork v(\d+\.\d+\.\d+(?:-test\.\d+)?)$'),
    ('README.md', r'^\*\*Status: v(\d+\.\d+\.\d+(?:-test\.\d+)?) (?:stable|test|development) source'),
    ('README.md', r'required for this v(\d+\.\d+\.\d+(?:-test\.\d+)?) development build\.'),
    *[(path.relative_to(ROOT).as_posix(), r'"version": ?"(\d+\.\d+\.\d+(?:-test\.\d+)?)"') for path in MODULES],
]


def versions():
    """{(file, pattern): version} for every place."""
    found = {}
    for path, pattern in PLACES:
        matches = re.findall(pattern, (ROOT / path).read_text('utf-8'), re.MULTILINE)
        if len(matches) != 1:
            raise ValueError(f'{path}: expected one version for {pattern!r}, found {len(matches)}')
        found[(path, pattern)] = matches[0]
    return found


def bump(new):
    if not re.fullmatch(r'\d+\.\d+\.\d+(?:-test\.\d+)?', new):
        raise ValueError('Give the version as X.Y.Z, or X.Y.Z-test.N for a test release')
    versions()  # every place is where it should be before anything changes
    for path, pattern in PLACES:
        file = ROOT / path
        text = file.read_text('utf-8')
        match = re.search(pattern, text, re.MULTILINE)
        file.write_text(text[:match.start(1)] + new + text[match.end(1):], encoding='utf-8')
    json.loads((ROOT / 'release.json').read_text('utf-8'))
    return sorted({path for path, _ in PLACES})


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__.strip().splitlines()[0])
    try:
        changed = bump(sys.argv[1])
    except ValueError as exc:
        sys.exit('bump_version: ' + str(exc))
    print(f'Version {sys.argv[1]} written to {len(changed)} files. Add its section to docs/RELEASE_NOTES.md, '
          'rebuild nothing else (main_ui.js carries no version), then run the tests.')

#!/usr/bin/env python3
"""Moves every copy of the release version to a new one: tools/bump_version.py 1.0.29
(stable), 1.0.30-beta.1 (beta), or 1.0.30-RC.1 (release candidate).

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
VERSION = r'\d+\.\d+\.\d+(?:-(?:beta|test|(?i:rc))\.\d+)?'

# (file, pattern with one group around the version). Each must match exactly once.
PLACES = [
    ('framework/__init__.py', rf"^__version__ = '({VERSION})'$"),
    ('install.sh', rf"^VERSION='v({VERSION})'$"),
    ('pc/frame_install.py', rf"^SOURCE_VERSION = '({VERSION})'$"),
    ('pc/framework_pc.py', rf"^VERSION = '({VERSION})'$"),
    ('release.json', rf'"tag": "v({VERSION})"'),
    ('release.json', rf'"frame_version": "({VERSION})"'),
    ('release.json', rf'"pc_version": "({VERSION})"'),
    *[(path.relative_to(ROOT).as_posix(), rf'"version": ?"({VERSION})"') for path in MODULES],
]


# The README's Current State names both branches: Main/Stable (the last stable release) and Dev.
# A beta or RC bump moves the Dev line; a stable bump (cut on dev, then main moves to it) moves both.
STABLE_LINE = ('docs/README.md', rf'^\*\*Main/Stable\*\* · v({VERSION})$')
DEV_LINE = ('docs/README.md', rf'^\*\*Dev\*\* · v({VERSION})$')


def stable(version):
    return '-' not in version


def current():
    path, pattern = PLACES[0]
    return re.search(pattern, (ROOT / path).read_text('utf-8'), re.MULTILINE).group(1)


def versions():
    """{(file, pattern): version} for every place that names this release: the README's Main/Stable
    line on a stable release, its Dev line on a beta or RC (the other line names the other branch)."""
    found = {}
    for path, pattern in [*PLACES, STABLE_LINE if stable(current()) else DEV_LINE]:
        matches = re.findall(pattern, (ROOT / path).read_text('utf-8'), re.MULTILINE)
        if len(matches) != 1:
            raise ValueError(f'{path}: expected one version for {pattern!r}, found {len(matches)}')
        found[(path, pattern)] = matches[0]
    return found


def bump(new):
    # -test.N was the Beta channel's first name; v1.0.30-test.1 is the bridge that v1.0.29 installs
    # on its Test channel can see. Every later beta is -beta.N.
    if not re.fullmatch(VERSION, new):
        raise ValueError('Give the version as X.Y.Z, X.Y.Z-beta.N or X.Y.Z-RC.N')
    versions()  # every place is where it should be before anything changes
    for path, pattern in [*PLACES, DEV_LINE, *([STABLE_LINE] if stable(new) else [])]:
        file = ROOT / path
        text = file.read_text('utf-8')
        match = re.search(pattern, text, re.MULTILINE)
        file.write_text(text[:match.start(1)] + new + text[match.end(1):], encoding='utf-8')
    json.loads((ROOT / 'release.json').read_text('utf-8'))
    return sorted({path for path, _ in [*PLACES, DEV_LINE]})


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__.strip().splitlines()[0])
    try:
        changed = bump(sys.argv[1])
    except ValueError as exc:
        sys.exit('bump_version: ' + str(exc))
    print(f'Version {sys.argv[1]} written to {len(changed)} files. Add its section to docs/RELEASE_NOTES.md, '
          'rebuild nothing else (main_ui.js carries no version), then run the tests.')

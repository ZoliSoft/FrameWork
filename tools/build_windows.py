#!/usr/bin/env python3
"""Builds FrameWork-PC-Setup.exe, FrameWork PC's Windows installer (run on Windows x64).

    python tools/build_windows.py OUT_DIR [--cache DIR] [--iscc PATH\\ISCC.exe]
    python tools/build_windows.py --stage-app DIR    (the app's files only, on any system: for tests)

It stages Python (python-build-standalone, the build the Linux AppImage uses) with PySide6, the
app's files as pc/install-pc.sh installs them on Linux, the Frame's install archive and the icon,
then compiles tools/windows/framework-pc.iss with Inno Setup 6 (installed into the cache when
--iscc is not given). Every download is pinned to its SHA-256.
"""
import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PYTHON = ('cpython-3.14.10+20261124-x86_64-pc-windows-msvc-install_only_stripped.tar.gz',
          '72d45d2d16c509293999550c684003b0411ab9ec6e473675d1df2af5be050790',
          'https://github.com/astral-sh/python-build-standalone/releases/download/20261124/'
          'cpython-3.14.10%2B20261124-x86_64-pc-windows-msvc-install_only_stripped.tar.gz')
QT_LICENSE = ('QT-LGPL-3.0.txt', 'da7eabb7bafdf7d3ae5e9f223aa5bdc1eece45ac569dc21b3b037520b4464768',
              'https://raw.githubusercontent.com/qt/qtbase/v6.12.0/LICENSES/LGPL-3.0-only.txt')
INNO_SETUP = ('innosetup-6.7.4.exe', 'a549929319f9120716677c685535ca4671e4b937b5fdc87e2585f32d8eb30e8c',
              'https://github.com/jrsoftware/issrc/releases/download/is-6_7_4/innosetup-6.7.4.exe')
QT = ('PySide6==6.12.0', 'PySide6-WebEngine==6.12.0.140', 'PySide6-Pdf==6.12.0.140')
RUNTIME_ID = 'cpython-3.14.10-20261124-pyside6-6.12.0'  # as the AppImage names the same pair
SETUP = 'FrameWork-PC-Setup.exe'
# Windows refuses paths over 259 characters (MAX_PATH), so the setup takes install folders up to
# MAX_ROOT characters and the build checks every installed path fits under one that long.
MAX_PATH, MAX_ROOT = 259, 100
# Runtime parts FrameWork PC never loads (it uses Qt Widgets and WebEngine widgets, not QML): QML
# modules with their build leftovers (the deepest paths in Qt), and headers and type systems for
# building bindings.
UNUSED_RUNTIME = ('include', 'Lib/test', 'Lib/site-packages/PySide6/qml', 'Lib/site-packages/PySide6/include',
                  'Lib/site-packages/PySide6/typesystems', 'Lib/site-packages/PySide6/glue')
ICON_SIZES = (16, 20, 24, 32, 40, 48, 64, 128, 256)

# The app's files, (source in the repository, name in the app folder): what install-pc.sh installs
# on Linux, less the Linux-only Monitors helper and runtime marker (tests/test_windows_package.py
# compares the two), plus the installer's own helper.
APP_FILES = (
    *((f'pc/{name}', name) for name in (
        'framework_pc.py', 'framework_gui.py', 'frame_panel.html', 'frame_install.py', 'screens_probe.py',
        'screensctl.py', 'hostos.py', 'selfsigned.py', 'winproc.py', 'steam_windows.py', 'stream_budget.py',
        'windows_setup.py')),
    *((f'framework/{name}', name) for name in (
        'cdp.py', 'controls.py', 'customization.py', 'desktop_utilities.py', 'release_files.py', 'vrsettings.py',
        'screen_docking.py', 'icon_artwork.py', 'app_icon.py')),
    ('modules/dock_folders/main_ui.js', 'main_ui.js'),
    ('native/framework.svg', 'framework.svg'),
    ('native/framework.svg', 'framework-template.svg'),
)
# What the Frame's install needs (pc/frame_install.py FRAME_SOURCES).
FRAME_SOURCES = ('framework', 'modules', 'native', 'tools', 'frameworkd.py', 'frameworkctl.py', 'install.sh')


def say(text):
    print('build_windows: ' + text, flush=True)


def sha256(path):
    with open(path, 'rb') as file:
        return hashlib.file_digest(file, 'sha256').hexdigest()


def fetch(cache, pin):
    name, digest, url = pin
    target = Path(cache) / name
    if target.is_file() and sha256(target) == digest:
        return target
    say('downloading ' + name)
    part = target.with_name(name + '.part')
    with urllib.request.urlopen(url, timeout=120) as reply, open(part, 'wb') as out:
        shutil.copyfileobj(reply, out)
    if sha256(part) != digest:
        part.unlink()
        raise SystemExit(f'{name}: SHA-256 does not match the pinned one')
    os.replace(part, target)
    return target


def version():
    manifest = json.loads((ROOT / 'release.json').read_text('utf-8'))
    return manifest['pc_version']


def numeric_version(value):
    """Windows' four-number file version: 1.1.1-beta.7 is 1.1.1.7, a stable 1.1.1 is 1.1.1.65535."""
    core, _, pre = value.partition('-')
    major, minor, patch = (int(part) for part in core.split('.'))
    return f'{major}.{minor}.{patch}.{int(pre.rsplit(".", 1)[1]) if pre else 65535}'


def tracked(names):
    """The repository's tracked files under `names` (the release archives hold the same)."""
    try:
        out = subprocess.run(['git', 'ls-files', '-z', '--', *names], cwd=ROOT, capture_output=True,
                             check=True).stdout
    except (OSError, subprocess.CalledProcessError):
        out = b''
    files = [name for name in out.decode('utf-8').split('\0') if name]
    if files:
        return files
    found = []
    for name in names:
        path = ROOT / name
        items = [path] if path.is_file() else sorted(p for p in path.rglob('*') if p.is_file())
        found += [str(p.relative_to(ROOT)).replace(os.sep, '/') for p in items
                  if '__pycache__' not in p.parts and p.suffix != '.pyc']
    return found


def frame_archive(target):
    with tarfile.open(target, 'w:gz') as archive:
        for name in tracked(FRAME_SOURCES):
            info = archive.gettarinfo(ROOT / name, name)
            info.uid = info.gid = 0
            info.uname = info.gname = ''
            with open(ROOT / name, 'rb') as file:
                archive.addfile(info, file)


def stage_app(dest, app_version=None, runtime_id=RUNTIME_ID):
    """The app folder (versions\\<version>\\app on Windows)."""
    dest = Path(dest)
    (dest / 'pc_gui').mkdir(parents=True, exist_ok=True)
    for source, name in APP_FILES:
        shutil.copyfile(ROOT / source, dest / name)
    for part in sorted((ROOT / 'pc/pc_gui').glob('*.py')):
        shutil.copyfile(part, dest / 'pc_gui' / part.name)
    frame_archive(dest / 'frame-install.tar.gz')
    shutil.copyfile(ROOT / 'LICENSE', dest / 'LICENSE.txt')
    shutil.copyfile(ROOT / 'THIRD_PARTY_NOTICES.md', dest / 'THIRD_PARTY_NOTICES.md')
    marker = {'version': app_version or version(), 'runtime': runtime_id}
    (dest / 'windows-install.json').write_text(json.dumps(marker, indent=1) + '\n', 'utf-8')
    return dest


def stage_runtime(dest, cache):
    dest = Path(dest)
    with tarfile.open(fetch(cache, PYTHON)) as archive:
        for member in archive.getmembers():
            parts = member.name.split('/', 1)
            if parts[0] != 'python' or len(parts) < 2:
                continue
            member.name = parts[1]
            archive.extract(member, dest, filter='data')
    python = dest / 'python.exe'
    say('installing PySide6 into the runtime')
    subprocess.run([str(python), '-I', '-m', 'pip', 'install', '--disable-pip-version-check', '--no-warn-script-location',
                    '--only-binary=:all:', '--cache-dir', str(Path(cache) / 'pip'), *QT], check=True)
    for name in UNUSED_RUNTIME:
        shutil.rmtree(dest / name, ignore_errors=True)
    for folder in sorted(dest.rglob('*'), reverse=True):
        if folder.is_dir() and (folder.name == '__pycache__' or folder.name.startswith('objects-')):
            shutil.rmtree(folder, ignore_errors=True)
    subprocess.run([str(python), '-I', '-B', '-c', 'from PySide6 import QtSvg, QtWebChannel, QtWebEngineWidgets'],
                   check=True)
    (dest / 'licenses').mkdir(exist_ok=True)
    shutil.copyfile(fetch(cache, QT_LICENSE), dest / 'licenses' / QT_LICENSE[0])
    (dest / 'runtime-id').write_text(RUNTIME_ID + '\n', 'ascii')
    return python


ICON_SCRIPT = r'''
import sys
from pathlib import Path
from PySide6.QtCore import QBuffer, QByteArray, QIODevice, Qt
from PySide6.QtGui import QGuiApplication, QImage, QPainter
from PySide6.QtSvg import QSvgRenderer
app = QGuiApplication([])
renderer = QSvgRenderer(sys.argv[1])
for size in map(int, sys.argv[3:]):
    image = QImage(size, size, QImage.Format.Format_ARGB32_Premultiplied)
    image.fill(Qt.GlobalColor.transparent)
    painter = QPainter(image)
    renderer.render(painter)
    painter.end()
    image.save(str(Path(sys.argv[2]) / f'{size}.png'), 'PNG')
'''


def ico(pngs):
    """A Windows .ico holding PNG images: [(size, png bytes)] (256 is written as 0, as the format says)."""
    header = struct.pack('<HHH', 0, 1, len(pngs))
    offset, entries, data = 6 + 16 * len(pngs), b'', b''
    for size, png in pngs:
        entries += struct.pack('<BBBBHHII', size % 256, size % 256, 0, 0, 1, 32, len(png), offset + len(data))
        data += png
    return header + entries + data


def make_icon(python, target):
    with tempfile.TemporaryDirectory() as folder:
        env = dict(os.environ, QT_QPA_PLATFORM='offscreen')
        subprocess.run([str(python), '-I', '-c', ICON_SCRIPT, str(ROOT / 'native/framework.svg'), folder,
                        *map(str, ICON_SIZES)], check=True, env=env)
        Path(target).write_bytes(ico([(size, (Path(folder) / f'{size}.png').read_bytes()) for size in ICON_SIZES]))


def inno_compiler(cache, given):
    if given:
        return Path(given)
    folder = Path(cache) / 'innosetup-6.7.4'
    compiler = folder / 'ISCC.exe'
    if not compiler.is_file():
        say('installing Inno Setup into the cache')
        subprocess.run([str(fetch(cache, INNO_SETUP)), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/SP-',
                        '/CURRENTUSER', '/NOICONS', '/DIR=' + str(folder)], check=True)
    return compiler


def installed_paths(stage, app_version, runtime_id=RUNTIME_ID):
    """Each staged file's path under the install folder, as framework-pc.iss places it."""
    for staged, installed in (('runtime', f'runtimes\\{runtime_id}'), ('app', f'versions\\{app_version}\\app')):
        folder = Path(stage) / staged
        for path in folder.rglob('*'):
            if path.is_file():
                yield '\\'.join((installed, *path.relative_to(folder).parts))


def check_path_lengths(stage, app_version, runtime_id=RUNTIME_ID):
    """Fails when a file would pass MAX_PATH inside an install folder MAX_ROOT characters long."""
    room = MAX_PATH - MAX_ROOT - 1
    longest = sorted(installed_paths(stage, app_version, runtime_id), key=len, reverse=True)
    say(f'longest installed path: {len(longest[0])} of {room} characters ({longest[0]})')
    too_long = [path for path in longest if len(path) > room]
    if too_long:
        raise SystemExit('build_windows: paths too long for Windows:\n  ' + '\n  '.join(too_long[:20]))


def build(out, cache, iscc=None):
    out, cache = Path(out).resolve(), Path(cache).resolve()
    out.mkdir(parents=True, exist_ok=True)
    cache.mkdir(parents=True, exist_ok=True)
    app_version = version()
    with tempfile.TemporaryDirectory(prefix='framework-windows-') as folder:
        stage = Path(folder)
        python = stage_runtime(stage / 'runtime', cache)
        stage_app(stage / 'app', app_version)
        make_icon(python, stage / 'framework.ico')
        check_path_lengths(stage, app_version)
        say('compiling the installer')
        subprocess.run([str(inno_compiler(cache, iscc)), '/Q',
                        '/DAppVersion=' + app_version, '/DNumericVersion=' + numeric_version(app_version),
                        '/DRuntimeId=' + RUNTIME_ID, '/DMaxRoot=' + str(MAX_ROOT), '/DStageDir=' + str(stage), '/DOutputDir=' + str(out),
                        str(ROOT / 'tools/windows/framework-pc.iss')], check=True)
    say(f'{out / SETUP} ({(out / SETUP).stat().st_size // (1 << 20)} MB)')
    return out / SETUP


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('out', type=Path, nargs='?', help='where FrameWork-PC-Setup.exe is written')
    parser.add_argument('--cache', type=Path, default=ROOT / '.cache/windows', help='downloads, kept between builds')
    parser.add_argument('--iscc', help='Inno Setup 6 ISCC.exe to use instead of installing one into the cache')
    parser.add_argument('--stage-app', type=Path, metavar='DIR', help='only stage the app folder in DIR')
    args = parser.parse_args(argv)
    if args.stage_app:
        stage_app(args.stage_app)
        return 0
    if not args.out:
        parser.error('give OUT_DIR, or --stage-app DIR')
    if os.name != 'nt':
        parser.error('the installer is built on Windows (the app folder alone: --stage-app DIR)')
    build(args.out, args.cache, args.iscc)
    return 0


if __name__ == '__main__':
    sys.exit(main())

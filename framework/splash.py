"""User-owned SteamOS boot image overrides for Steam Frame."""
import hashlib
import json
import os
import shutil
import struct
import tempfile
from pathlib import Path

DEFAULT_SPLASH_FOLDER = '~/Documents/FrameWork/Splash_Images'
MAX_SPLASH_BYTES = 20 * 1024 * 1024
SLOTS = {'background': 'bg.png', 'logo': 'logo.png'}


def source_dir(folder=DEFAULT_SPLASH_FOLDER, home=None):
    home = Path(home or Path.home()).resolve()
    if not isinstance(folder, str) or not folder.startswith('~/') or len(folder) > 512:
        raise ValueError('Choose a folder under your home folder')
    path = (home / folder[2:]).resolve()
    if path == home or not path.is_relative_to(home):
        raise ValueError('Choose a folder under your home folder')
    return path


def save_folder(folder, home=None):
    path = source_dir(folder, home)
    path.mkdir(parents=True, exist_ok=True, mode=0o700)
    return '~/' + path.relative_to(Path(home or Path.home()).resolve()).as_posix()


def image_info(path):
    """Check the PNG header without decoding untrusted or oversized images."""
    path = Path(path)
    if path.is_symlink() or not path.is_file() or not 0 < path.stat().st_size <= MAX_SPLASH_BYTES:
        raise ValueError('Choose a PNG image up to 20 MB')
    with path.open('rb') as stream:
        header = stream.read(33)
    if (len(header) < 33 or header[:8] != b'\x89PNG\r\n\x1a\n' or
            header[12:16] != b'IHDR'):
        raise ValueError('Choose a valid PNG image')
    width, height, depth, color = struct.unpack('>IIBB', header[16:26])
    if (width, height) != (2048, 2048) or depth != 8 or color not in (2, 6):
        raise ValueError('Use a 2048 × 2048, 8-bit RGB or RGBA PNG')
    return {'width': width, 'height': height, 'bytes': path.stat().st_size}


def image_list(folder=DEFAULT_SPLASH_FOLDER, home=None):
    base = source_dir(folder, home)
    if not base.is_dir():
        return []
    found = []
    for path in base.iterdir():
        if path.suffix.lower() != '.png':
            continue
        try:
            info = image_info(path)
        except (OSError, ValueError):
            continue
        found.append({'path': str(path), 'name': path.stem.replace('_', ' ').replace('-', ' ').title(),
                      'file_url': path.as_uri(), **info})
    return sorted(found, key=lambda item: item['name'].casefold())[:40]


def _paths(home):
    home = Path(home or Path.home()).resolve()
    override = home / '.config/steamos/boot-images'
    state = home / '.config/framework/splash.json'
    if (not override.resolve().is_relative_to(home) or
            not state.parent.resolve().is_relative_to(home)):
        raise ValueError('Splash image folders must remain under your home folder')
    return override, state


def _digest(path):
    digest = hashlib.sha256()
    with Path(path).open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def _load(state):
    try:
        value = json.loads(state.read_text('utf-8'))
        return value if isinstance(value, dict) else {}
    except (OSError, ValueError):
        return {}


def _atomic_copy(source, target):
    target.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    fd, name = tempfile.mkstemp(prefix='.framework-splash-', dir=target.parent)
    try:
        with os.fdopen(fd, 'wb') as output, Path(source).open('rb') as stream:
            shutil.copyfileobj(stream, output)
        os.chmod(name, 0o600)
        os.replace(name, target)
    finally:
        if os.path.exists(name):
            os.unlink(name)


def _save(state, value):
    state.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    fd, name = tempfile.mkstemp(prefix='.splash-', suffix='.json', dir=state.parent)
    try:
        with os.fdopen(fd, 'w', encoding='utf-8') as output:
            json.dump(value, output)
        os.chmod(name, 0o600)
        os.replace(name, state)
    finally:
        if os.path.exists(name):
            os.unlink(name)


def status(folder=DEFAULT_SPLASH_FOLDER, home=None):
    override, state = _paths(home)
    managed = _load(state)
    slots = {}
    for slot, name in SLOTS.items():
        target = override / name
        entry = managed.get(slot, {})
        slots[slot] = {'installed': target.is_file(),
                       'managed': target.is_file() and not target.is_symlink() and
                       isinstance(entry, dict) and entry.get('digest') == _digest(target)}
    return {'folder': folder, 'images': image_list(folder, home), 'slots': slots}


def set_image(slot, source, folder=DEFAULT_SPLASH_FOLDER, home=None):
    if slot not in SLOTS or not isinstance(source, str):
        raise ValueError('Choose a splash image and destination')
    base = source_dir(folder, home)
    path = Path(source)
    if path.is_symlink() or path.parent.resolve() != base or path.suffix.lower() != '.png':
        raise ValueError('Choose an image in the saved folder')
    image_info(path)
    override, state = _paths(home)
    target = override / SLOTS[slot]
    manifest = _load(state)
    entry = manifest.get(slot, {})
    if target.is_symlink() or (target.exists() and entry and entry.get('digest') != _digest(target)):
        raise ValueError('This splash image was changed outside FrameWork; review it before replacing')
    backup = state.parent / ('splash-original-' + SLOTS[slot])
    original = bool(entry.get('original')) if isinstance(entry, dict) and entry else target.is_file()
    if target.is_file() and not entry:
        _atomic_copy(target, backup)
    _atomic_copy(path, target)
    manifest[slot] = {'digest': _digest(target), 'original': original}
    _save(state, manifest)
    return status(folder, home)


def restore_image(slot, folder=DEFAULT_SPLASH_FOLDER, home=None):
    if slot not in SLOTS:
        raise ValueError('Choose a splash image destination')
    override, state = _paths(home)
    target = override / SLOTS[slot]
    manifest = _load(state)
    entry = manifest.get(slot)
    if not isinstance(entry, dict) or not target.is_file() or target.is_symlink() or entry.get('digest') != _digest(target):
        raise ValueError('This image is not managed by FrameWork')
    backup = state.parent / ('splash-original-' + SLOTS[slot])
    if entry.get('original'):
        if not backup.is_file():
            raise ValueError('Original splash image backup is missing')
        _atomic_copy(backup, target)
        backup.unlink()
    else:
        target.unlink()
    del manifest[slot]
    _save(state, manifest)
    return status(folder, home)

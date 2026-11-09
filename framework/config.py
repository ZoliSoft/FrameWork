"""Validated, atomic, versioned persistent FrameWork configuration."""
import copy
import json
import os
import re
import tempfile
from pathlib import Path
from .cooling import DEFAULT_CUSTOM, upgrade_legacy_curve, validate_cooling

ROOT = Path(os.environ.get('XDG_CONFIG_HOME', str(Path.home() / '.config'))) / 'framework'
CONFIG = ROOT / 'layout.json'
ID = re.compile(r'^[a-zA-Z0-9_-]{1,48}$')
MAX_FOLDERS = 16
MAX_MEMBERS = 64


def default():
    return {'schema': 1, 'modules': {'diagnostics': {'enabled': True}, 'tweaks': {'enabled': True},
        'cooling': {'enabled': True, 'profile': 'stock',
        'custom_curve': copy.deepcopy(DEFAULT_CUSTOM)}, 'dock_folders': {
        'enabled': True, 'hide_grouped_icons': False, 'sound_enabled': True,
        'ignored_apps': [],
        'root_members': [],
        'folders': [{'id': 'utilities', 'name': 'Utilities', 'members': []}]
    }}}


ICON_ID = re.compile(r'^[0-9a-f]{20}\.(png|svg|jpg|webp|gif)$')


def valid_member(x):
    return (isinstance(x, dict) and isinstance(x.get('key'), str)
            and 1 <= len(x['key']) <= 512 and isinstance(x.get('label'), str)
            and 1 <= len(x['label']) <= 100
            and ('icon' not in x or (isinstance(x['icon'], str) and ICON_ID.fullmatch(x['icon']))))


def validate(data):
    if not isinstance(data, dict) or data.get('schema') != 1:
        raise ValueError('Unsupported configuration schema')
    mods = data.get('modules')
    if not isinstance(mods, dict):
        raise ValueError('Missing modules')
    dock = mods.get('dock_folders')
    if not isinstance(dock, dict):
        raise ValueError('Missing dock module')
    if (not isinstance(dock.get('enabled'), bool) or
        not isinstance(dock.get('hide_grouped_icons'), bool) or
        not isinstance(dock.get('sound_enabled', True), bool)):
        raise ValueError('Invalid module toggles')
    cooling = mods.get('cooling', {'enabled': True})  # Older layouts predate Cooling.
    validate_cooling(cooling)
    diagnostics = mods.get('diagnostics', {'enabled': True})
    if not isinstance(diagnostics, dict) or not isinstance(diagnostics.get('enabled'), bool):
        raise ValueError('Invalid Diagnostics module toggle')
    tweaks = mods.get('tweaks', {'enabled': True})  # Older layouts predate Tweaks.
    if not isinstance(tweaks, dict) or not isinstance(tweaks.get('enabled'), bool):
        raise ValueError('Invalid Tweaks module toggle')
    folders = dock.get('folders')
    if not isinstance(folders, list) or len(folders) > MAX_FOLDERS:
        raise ValueError('Invalid number of folders')
    root_members = dock.get('root_members', [])
    if not isinstance(root_members, list) or len(root_members) > MAX_MEMBERS:
        raise ValueError('Invalid panel members')
    ignored = dock.get('ignored_apps', [])
    if (not isinstance(ignored, list) or len(ignored) > 128 or
            any(not valid_member(item) for item in ignored) or
            len({item['key'] for item in ignored}) != len(ignored)):
        raise ValueError('Invalid ignored apps')
    seen_ids, seen_keys = set(), set()
    for member in root_members:
        if not valid_member(member) or member['key'] in seen_keys:
            raise ValueError('Invalid or duplicate panel member')
        seen_keys.add(member['key'])
    for folder in folders:
        if not isinstance(folder, dict) or not ID.fullmatch(str(folder.get('id', ''))):
            raise ValueError('Invalid folder ID')
        if folder['id'] in seen_ids:
            raise ValueError('Duplicate folder ID')
        seen_ids.add(folder['id'])
        if not isinstance(folder.get('name'), str) or not (1 <= len(folder['name'].strip()) <= 42):
            raise ValueError('Invalid folder name')
        members = folder.get('members')
        if not isinstance(members, list) or len(members) > MAX_MEMBERS:
            raise ValueError('Invalid members')
        for member in members:
            if not valid_member(member) or member['key'] in seen_keys:
                raise ValueError('Invalid or duplicate member')
            seen_keys.add(member['key'])
    return data


class Store:
    def __init__(self, path=CONFIG):
        self.path = Path(path)
        self.recovered = False
        self.state = self._load()

    def _load(self):
        if not self.path.exists():
            return default()
        for candidate in (self.path, self.path.with_suffix('.json.bak')):
            try:
                value = json.loads(candidate.read_text('utf-8'))
                validate(value)
                value['modules']['dock_folders'].setdefault('root_members', [])
                value['modules']['dock_folders'].setdefault('sound_enabled', True)
                value['modules']['dock_folders'].setdefault('ignored_apps', [])
                value['modules'].setdefault('cooling', {'enabled': True})
                value['modules'].setdefault('diagnostics', {'enabled': True})
                value['modules'].setdefault('tweaks', {'enabled': True})
                value['modules']['cooling'].setdefault('profile', 'stock')
                value['modules']['cooling'].setdefault('custom_curve', copy.deepcopy(DEFAULT_CUSTOM))
                value['modules']['cooling']['custom_curve'] = upgrade_legacy_curve(
                    value['modules']['cooling']['custom_curve'])
                if candidate != self.path:
                    self.recovered = True
                return value
            except (OSError, UnicodeError, ValueError, TypeError):
                continue
        self.recovered = True
        # Don't overwrite an invalid configuration. Preserve evidence for diagnosis.
        return default()

    def snapshot(self):
        return copy.deepcopy(self.state)

    def mutate(self, func):
        value = self.snapshot()
        func(value)
        validate(value)
        self.write(value)
        return self.snapshot()

    def write(self, value):
        validate(value)
        self.path.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
        os.chmod(self.path.parent, 0o700)
        # Backup only a known-valid previous file; never replace a good backup with corrupted data.
        if self.path.exists():
            try:
                validate(json.loads(self.path.read_text('utf-8')))
            except (OSError, ValueError, UnicodeError, TypeError):
                pass
            else:
                backup = self.path.with_suffix('.json.bak')
                tmp_bak = backup.with_suffix(backup.suffix + '.tmp')
                tmp_bak.write_bytes(self.path.read_bytes())
                os.chmod(tmp_bak, 0o600)
                os.replace(tmp_bak, backup)
        fd, name = tempfile.mkstemp(prefix='.layout-', suffix='.json', dir=self.path.parent)
        try:
            with os.fdopen(fd, 'w', encoding='utf-8') as stream:
                json.dump(value, stream, indent=2, ensure_ascii=False)
                stream.write('\n')
                stream.flush()
                os.fsync(stream.fileno())
            os.chmod(name, 0o600)
            os.replace(name, self.path)
            directory_fd = os.open(self.path.parent, os.O_RDONLY)
            try:
                os.fsync(directory_fd)
            finally:
                os.close(directory_fd)
            self.state = copy.deepcopy(value)
            self.recovered = False
        finally:
            if os.path.exists(name):
                os.unlink(name)

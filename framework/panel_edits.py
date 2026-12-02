"""Changes to the Panel's apps and folders: the Frame's own rules (rpc/apps.py), shared with the PC app,
which makes the same changes to its copy of the settings while the Frame is away (pc/pc_gui/offline.py)
and sends them when it answers. Each takes the settings' `modules` and changes them in place, or raises
ValueError and leaves them as they were."""
import re
import uuid

PANEL = '@panel'
MAX_FOLDERS = 16
MAX_MEMBERS = 64
# A folder's ID chosen by the PC app, so its later changes can name a folder the Frame has not made yet.
FOLDER_ID = re.compile(r'^folder_[0-9a-f]{12}$')


def _dock(modules):
    return modules['dock_folders']


def find_folder(modules, folder_id):
    folder = next((f for f in _dock(modules)['folders'] if f['id'] == folder_id), None)
    if folder is None:
        raise ValueError('Unknown folder')
    return folder


def members(modules, folder_id):
    """The Panel's own apps (PANEL) or a folder's."""
    return _dock(modules)['root_members'] if folder_id == PANEL else find_folder(modules, folder_id)['members']


def _folder_name(name):
    name = str(name if name is not None else '').strip()
    if not 1 <= len(name) <= 42:
        raise ValueError('Folder name must be 1–42 characters')
    return name


def create_folder(modules, name, create_id=None):
    """A new folder; `create_id` names it (the PC app's offline create). Made again, it is left as it is."""
    name = _folder_name(name)
    if create_id is not None and (not isinstance(create_id, str) or not FOLDER_ID.fullmatch(create_id)):
        raise ValueError('Invalid folder ID')
    folders = _dock(modules)['folders']
    if create_id and any(f['id'] == create_id for f in folders):
        return create_id
    if len(folders) >= MAX_FOLDERS:
        raise ValueError('Folder limit reached')
    identifier = create_id or 'folder_' + uuid.uuid4().hex[:12]
    folders.append({'id': identifier, 'name': name, 'members': []})
    return identifier


def rename_folder(modules, folder_id, name):
    name = _folder_name(name)
    find_folder(modules, folder_id)['name'] = name


def reorder_folder(modules, folder_id, before_id=None):
    moving = find_folder(modules, folder_id)
    if before_id is not None:
        find_folder(modules, before_id)
    if before_id == folder_id:
        raise ValueError('Invalid folder drop target')
    items = _dock(modules)['folders']
    items.remove(moving)
    index = next((i for i, f in enumerate(items) if f['id'] == before_id), len(items))
    items.insert(index, moving)


def delete_folder(modules, folder_id):
    find_folder(modules, folder_id)
    dock = _dock(modules)
    dock['folders'] = [f for f in dock['folders'] if f['id'] != folder_id]
    dock['open_folders'] = [f for f in dock.get('open_folders', []) if f != folder_id]


def set_folder_open(modules, folder_id, opened):
    find_folder(modules, folder_id)
    if not isinstance(opened, bool):
        raise ValueError('Invalid folder state')
    dock = _dock(modules)
    ids = {f['id'] for f in dock['folders']}
    current = [item for item in dock.get('open_folders', []) if item in ids and item != folder_id]
    dock['open_folders'] = current + [folder_id] if opened else current


def _member(items, key, problem='Invalid key'):
    member = next((m for m in items if m['key'] == key), None) if isinstance(key, str) else None
    if member is None:
        raise ValueError(problem)
    return member


def remove_member(modules, folder_id, key):
    items = members(modules, folder_id)
    _member(items, key)
    items[:] = [m for m in items if m['key'] != key]


def rename_member(modules, folder_id, key, name):
    items = members(modules, folder_id)
    if not isinstance(name, str) or not 1 <= len(name.strip()) <= 100:
        raise ValueError('Invalid member name or key')
    _member(items, key, 'Invalid member name or key')['label'] = name.strip()


def reorder_member(modules, folder_id, key, direction):
    items = members(modules, folder_id)
    if type(direction) is not int or direction not in (-1, 1):
        raise ValueError('Invalid reorder request')
    member = _member(items, key, 'Invalid reorder request')
    index = items.index(member)
    if not 0 <= index + direction < len(items):
        raise ValueError('Item is already at the edge')
    items[index], items[index + direction] = items[index + direction], items[index]


def place_member(modules, folder_id, key, before_key=None):
    """Moves an app already on the Panel (or in a folder) to `folder_id`, before `before_key`."""
    target = members(modules, folder_id)
    dock = _dock(modules)
    locations = [dock['root_members'], *(f['members'] for f in dock['folders'])]
    member = next((m for group in locations for m in group if m['key'] == key), None) if isinstance(key, str) else None
    if member is None:
        raise ValueError('Item is not assigned')
    if before_key is not None and (not isinstance(before_key, str) or before_key == key or
                                   not any(m['key'] == before_key for m in target)):
        raise ValueError('Invalid drop target')
    if member not in target and len(target) >= MAX_MEMBERS:
        raise ValueError('Destination is full')
    for group in locations:
        group[:] = [m for m in group if m['key'] != key]
    index = next((i for i, m in enumerate(target) if m['key'] == before_key), len(target))
    target.insert(index, member)

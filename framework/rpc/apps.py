"""Apps: the panel's app members and folders, launching and capture from the bar."""
import asyncio
import json
import time
import uuid
from ..config import MAX_FOLDERS, MAX_MEMBERS
from ..programs import PREFIX as PROGRAM
from .common import LAUNCH_SECONDS, LOG, PANEL, rpc_action


class AppsActions:
    """FrameWork.rpc actions; see framework/rpc/__init__.py."""
    @rpc_action('get_state', which=None)
    async def _rpc_get_state(self, action, arg, which):
        if which == 'main':
            asyncio.create_task(self.refresh_programs())
        return self.state()

    @rpc_action('report', which=('bar',))
    async def _rpc_report(self, action, arg, which):
        found = arg.get('candidates', [])
        if not isinstance(found, list) or len(found) > 96:
            raise ValueError('Invalid candidate report')
        candidates = []
        seen = set()
        for item in found:
            if (not isinstance(item, dict) or not isinstance(item.get('key'), str)
                or not isinstance(item.get('label'), str)
                or not (1 <= len(item['key']) <= 512)
                or not (1 <= len(item['label']) <= 100)
                or item['key'].startswith(PROGRAM)):
                continue
            if item['key'] not in seen:
                icon = item.get('icon', '')
                if not isinstance(icon, str) or len(icon) > 400 or (icon and
                    (not icon.startswith('/') or icon.startswith('//') or
                     any(ord(c) < 32 or ord(c) == 127 for c in icon))):
                    icon = ''
                candidates.append({'key': item['key'], 'label': item['label'], 'icon': icon})
                seen.add(item['key'])
        if candidates != self.candidates:
            previous = {item['key']: item['label'] for item in self.candidates}
            self.candidates = candidates
            stable = {item['key'] for item in candidates
                      if previous.get(item['key']) == item['label']}
            self.activation_attempts.intersection_update(stable)
            self.verified_keys.intersection_update(stable)
            self.update_aliases()
            asyncio.create_task(self.resolve_window_owners())
            if self.migrate_windows():
                self.verified_keys.intersection_update(self.assigned_keys())
            await self.send_js('main', 'window.FrameWorkUI&&FrameWorkUI.receiveState(' +
                               json.dumps(self.state(), ensure_ascii=False) + ')')
            await self.send_js('bar', self.bar_state_js())
            await self.overlay.send_state(self.state())
        self.reports += 1
        return {'ok': True}

    @rpc_action('activate_member', which=('main',))
    async def _rpc_activate_member(self, action, arg, which):
        folder_id, key = arg.get('folder_id'), arg.get('key')
        if not any(m['key'] == key for m in self._members(folder_id)):
            raise ValueError('Item is not assigned to that location')
        if key.startswith(PROGRAM):
            # Running: bring its window forward like its bar icon. Closed: launch it the
            # way Steam's + menu does.
            windows = self.windows_for(key)
            if not windows and await self.resolve_window_owners(force=True):
                windows = self.windows_for(key)  # open, under a title that doesn't name it
            if windows:
                # Already open: bring its newest window forward; never start another copy.
                window = windows[-1]
                try:
                    await self.programs.frame_action(window.removeprefix('overlay:'))
                except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError) as exc:
                    LOG.debug('Frame focus failed, clicking the bar item: %s', exc)
                    if not await self.send_js('bar', 'Boolean(window.FrameWorkBar&&FrameWorkBar.activate(' +
                                              json.dumps(window) + '))', True):
                        raise ValueError('The open window could not be brought forward')
                return self.state()
            if key in self.launching and time.monotonic() - self.launching[key][0] < LAUNCH_SECONDS:
                return self.state()  # Still starting: a second tap must not open a second copy.
            if not self.programs.get(key):
                await self.programs.refresh(force=True)
            await self.programs.launch(key)
            self.launching[key] = (time.monotonic(), frozenset(c['key'] for c in self.candidates))
            return self.state()
        if not any(c['key'] == key for c in self.candidates):
            raise ValueError('The dashboard item is no longer present')
        ok = await self.send_js('bar', 'Boolean(window.FrameWorkBar&&FrameWorkBar.activate(' + json.dumps(key) + '))', True)
        if not ok:
            raise ValueError('The native dashboard click could not be invoked')
        self.activation_attempts.add(key)
        self.verified_keys.add(key)
        await self.publish()
        return self.state()

    @rpc_action('close_member', which=('main',))
    async def _rpc_close_member(self, action, arg, which):
        folder_id, key = arg.get('folder_id'), arg.get('key')
        if not any(m['key'] == key for m in self._members(folder_id)):
            raise ValueError('Item is not assigned to that location')
        windows = self.windows_for(key)
        if not windows:
            raise ValueError('That app is not open')
        for window in windows:  # Steam's own Close for each of the app's windows.
            await self.programs.frame_action(window.removeprefix('overlay:'), close=True)
        self.launching.pop(key, None)
        return self.state()

    @rpc_action('arm_capture', which=('main',))
    async def _rpc_arm_capture(self, action, arg, which):
        folder_id = arg.get('folder_id')
        self._members(folder_id)
        ok = await self.send_js('bar', 'Boolean(window.FrameWorkBar&&FrameWorkBar.arm(' + json.dumps(folder_id) + '))', True)
        return {'ok': ok}

    @rpc_action('ignore_app', which=('main',))
    async def _rpc_ignore_app(self, action, arg, which):
        key = arg.get('key')
        candidate = next((c for c in [*self.candidates, *self.programs.public()]
                          if c['key'] == key), None)
        if candidate is None:
            raise ValueError('App is not available')
        def ignore(conf):
            ignored = conf['modules']['dock_folders'].setdefault('ignored_apps', [])
            if not any(item['key'] == key for item in ignored):
                ignored.append({'key': key, 'label': candidate['label']})
        self.store.mutate(ignore)
        await self.publish()
        return self.state()

    @rpc_action('restore_app', which=('main',))
    async def _rpc_restore_app(self, action, arg, which):
        key = arg.get('key')
        if not isinstance(key, str) or not any(item['key'] == key for item in
                self.store.state['modules']['dock_folders'].get('ignored_apps', [])):
            raise ValueError('App is not ignored')
        self.store.mutate(lambda conf: conf['modules']['dock_folders'].update(
            ignored_apps=[item for item in conf['modules']['dock_folders'].get('ignored_apps', [])
                          if item['key'] != key]))
        await self.publish()
        return self.state()

    @rpc_action('add_member', 'capture', which=None)
    async def _rpc_capture(self, action, arg, which):
        if action == 'capture' and which != 'bar':
            raise PermissionError('Capture must come from bar')
        if action == 'add_member' and which != 'main':
            raise PermissionError('Add must come from UI')
        folder_id = arg.get('folder_id')
        key = arg.get('key')
        name = arg.get('name') if action == 'add_member' else None
        if name is not None and (not isinstance(name, str) or not (1 <= len(name.strip()) <= 100)):
            raise ValueError('Name must be 1–100 characters')
        self._members(folder_id)
        if isinstance(key, str) and key in self.aliases:
            key = self.aliases[key]  # Save the program, not this launch's window number.
        candidate = next((c for c in [*self.candidates, *self.programs.public()] if c['key'] == key), None)
        dock = self.store.state['modules']['dock_folders']
        assigned = any(m['key'] == key for m in dock['root_members']) or any(
            m['key'] == key for folder in dock['folders'] for m in folder['members'])
        if not candidate and not (action == 'add_member' and assigned):
            raise ValueError('Item is not in current dashboard discovery')
        icon_path = arg.get('icon_path') if action == 'add_member' else None
        if icon_path is not None and not isinstance(icon_path, str):
            raise ValueError('Invalid icon')
        icon = await asyncio.to_thread(self.icons.save, icon_path) if icon_path else None
        if action == 'add_member' and any(item['key'] == key for item in dock.get('ignored_apps', [])):
            raise ValueError('Restore this app in Settings before adding it')
        async with self.lock:
            def mutate(conf):
                dock = conf['modules']['dock_folders']
                folders = dock['folders']
                prior = next((m for m in dock['root_members'] if m['key'] == key), None)
                if prior is None:
                    prior = next((m for f in folders for m in f['members'] if m['key'] == key), None)
                dock['root_members'] = [m for m in dock['root_members'] if m['key'] != key]
                for f in folders:
                    f['members'] = [x for x in f['members'] if x['key'] != key]
                target = (dock['root_members'] if folder_id == PANEL else
                          next(f for f in folders if f['id'] == folder_id)['members'])
                if len(target) >= MAX_MEMBERS:
                    raise ValueError('Destination is full')
                entry = {'key': key, 'label': name.strip() if name is not None else
                         prior['label'] if prior else candidate['label']}
                if icon or (prior and prior.get('icon')):
                    entry['icon'] = icon or prior['icon']
                target.append(entry)
            self.store.mutate(mutate)
        await self.publish()
        return self.state()

    @rpc_action('place_member', which=('main',))
    async def _rpc_place_member(self, action, arg, which):
        folder_id, key, before_key = arg.get('folder_id'), arg.get('key'), arg.get('before_key')
        self._members(folder_id)
        if not isinstance(key, str) or not any(m['key'] == key for m in
            [*self._members(PANEL), *(m for f in self.store.state['modules']['dock_folders']['folders']
                                     for m in f['members'])]):
            raise ValueError('Item is not assigned')
        if before_key is not None and (not isinstance(before_key, str) or before_key == key or
            not any(m['key'] == before_key for m in self._members(folder_id))):
            raise ValueError('Invalid drop target')
        async with self.lock:
            def place(conf):
                dock = conf['modules']['dock_folders']
                locations = [dock['root_members'], *(f['members'] for f in dock['folders'])]
                member = next(m for group in locations for m in group if m['key'] == key)
                for group in locations:
                    group[:] = [m for m in group if m['key'] != key]
                target = (dock['root_members'] if folder_id == PANEL else
                          next(f for f in dock['folders'] if f['id'] == folder_id)['members'])
                if len(target) >= MAX_MEMBERS:
                    raise ValueError('Destination is full')
                index = next((i for i, m in enumerate(target) if m['key'] == before_key), len(target))
                target.insert(index, member)
            self.store.mutate(place)
        await self.publish()
        return self.state()

    @rpc_action('create_folder', which=('main',), locked=True)
    async def _rpc_create_folder(self, action, arg, which):
        name = str(arg.get('name', '')).strip()
        if not (1 <= len(name) <= 42):
            raise ValueError('Folder name must be 1–42 characters')
        identifier = 'folder_' + uuid.uuid4().hex[:12]
        def create(conf):
            folders = conf['modules']['dock_folders']['folders']
            if len(folders) >= MAX_FOLDERS:
                raise ValueError('Folder limit reached')
            folders.append({'id': identifier, 'name': name, 'members': []})
        self.store.mutate(create)

    @rpc_action('rename_folder', which=('main',), locked=True)
    async def _rpc_rename_folder(self, action, arg, which):
        folder_id = arg.get('folder_id')
        name = str(arg.get('name', '')).strip()
        if not (1 <= len(name) <= 42):
            raise ValueError('Invalid folder name')
        self._folder(folder_id)
        self.store.mutate(lambda c: next(f for f in c['modules']['dock_folders']['folders']
                                         if f['id'] == folder_id).update(name=name))

    @rpc_action('reorder_folder', which=('main',), locked=True)
    async def _rpc_reorder_folder(self, action, arg, which):
        folder_id = arg.get('folder_id')
        before_id = arg.get('before_folder_id')
        self._folder(folder_id)
        if before_id is not None:
            self._folder(before_id)
        if before_id == folder_id:
            raise ValueError('Invalid folder drop target')
        def reorder_folder(conf):
            items = conf['modules']['dock_folders']['folders']
            moving = next(f for f in items if f['id'] == folder_id)
            items.remove(moving)
            index = next((i for i, f in enumerate(items) if f['id'] == before_id), len(items))
            items.insert(index, moving)
        self.store.mutate(reorder_folder)

    @rpc_action('delete_folder', which=('main',), locked=True)
    async def _rpc_delete_folder(self, action, arg, which):
        folder_id = arg.get('folder_id')
        self._folder(folder_id)
        self.store.mutate(lambda c: c['modules']['dock_folders'].update(
            folders=[f for f in c['modules']['dock_folders']['folders'] if f['id'] != folder_id],
            open_folders=[f for f in c['modules']['dock_folders'].get('open_folders', []) if f != folder_id]))

    @rpc_action('remove_member', which=('main',), locked=True)
    async def _rpc_remove_member(self, action, arg, which):
        folder_id, key = arg.get('folder_id'), arg.get('key')
        if not isinstance(key, str) or not any(m['key'] == key for m in self._members(folder_id)):
            raise ValueError('Invalid key')
        def remove(conf):
            dock = conf['modules']['dock_folders']
            if folder_id == PANEL:
                dock['root_members'] = [m for m in dock['root_members'] if m['key'] != key]
            else:
                folder = next(f for f in dock['folders'] if f['id'] == folder_id)
                folder['members'] = [m for m in folder['members'] if m['key'] != key]
        self.store.mutate(remove)
        self.icons.prune({m['icon'] for m in self.assigned_members() if m.get('icon')})

    @rpc_action('set_member_icon', which=('main',), locked=True)
    async def _rpc_set_member_icon(self, action, arg, which):
        folder_id, key, path = arg.get('folder_id'), arg.get('key'), arg.get('path')
        if (not isinstance(key, str) or not any(m['key'] == key for m in self._members(folder_id))
                or not isinstance(path, str)):
            raise ValueError('Invalid member icon')
        icon = await asyncio.to_thread(self.icons.save, path) if path else None
        def set_icon(conf):
            dock = conf['modules']['dock_folders']
            items = (dock['root_members'] if folder_id == PANEL else
                     next(f for f in dock['folders'] if f['id'] == folder_id)['members'])
            member = next(m for m in items if m['key'] == key)
            if icon:
                member['icon'] = icon
            else:
                member.pop('icon', None)  # back to the app's own icon
        self.store.mutate(set_icon)
        self.icons.prune({m['icon'] for m in self.assigned_members() if m.get('icon')})

    @rpc_action('rename_member', which=('main',), locked=True)
    async def _rpc_rename_member(self, action, arg, which):
        folder_id, key = arg.get('folder_id'), arg.get('key')
        members = self._members(folder_id)
        name = arg.get('name')
        if (not isinstance(key, str) or not any(m['key'] == key for m in members)
            or not isinstance(name, str) or not (1 <= len(name.strip()) <= 100)):
            raise ValueError('Invalid member name or key')
        def rename(conf):
            dock = conf['modules']['dock_folders']
            items = (dock['root_members'] if folder_id == PANEL else
                     next(f for f in dock['folders'] if f['id'] == folder_id)['members'])
            next(m for m in items if m['key'] == key)['label'] = name.strip()
        self.store.mutate(rename)

    @rpc_action('set_folder_open', which=('main',), locked=True)
    async def _rpc_set_folder_open(self, action, arg, which):
        folder_id, opened = arg.get('folder_id'), arg.get('open')
        self._folder(folder_id)
        if not isinstance(opened, bool):
            raise ValueError('Invalid folder state')
        def open_folder(conf):
            dock = conf['modules']['dock_folders']
            ids = {f['id'] for f in dock['folders']}
            current = [item for item in dock.get('open_folders', []) if item in ids and item != folder_id]
            dock['open_folders'] = current + [folder_id] if opened else current
        self.store.mutate(open_folder)

    @rpc_action('reorder_member', which=('main',), locked=True)
    async def _rpc_reorder_member(self, action, arg, which):
        folder_id, key, direction = arg.get('folder_id'), arg.get('key'), arg.get('direction')
        items = self._members(folder_id)
        if (not isinstance(key, str) or not any(m['key'] == key for m in items)
            or type(direction) is not int or direction not in (-1, 1)):
            raise ValueError('Invalid reorder request')
        index = next(i for i, member in enumerate(items) if member['key'] == key)
        if not (0 <= index + direction < len(items)):
            raise ValueError('Item is already at the edge')
        def reorder(conf):
            dock = conf['modules']['dock_folders']
            target = (dock['root_members'] if folder_id == PANEL else
                      next(f for f in dock['folders'] if f['id'] == folder_id)['members'])
            target[index], target[index + direction] = target[index + direction], target[index]
        self.store.mutate(reorder)

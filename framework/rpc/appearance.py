"""Appearance and Customization: themes, startup movies and splash images."""
import asyncio
import json
import subprocess
from .. import splash, vrsettings
from ..keyboard_theme import change_keyboard
from ..customization import delete_theme, import_movie, movie_catalog, remove_movie, reset_theme, save_movie_folder, save_theme, theme_catalog
from ..steam_movies import SteamMovieSettings
from .common import rpc_action


class AppearanceActions:
    """FrameWork.rpc actions; see framework/rpc/__init__.py."""
    @rpc_action('appearance_status', 'set_appearance', which=('main',))
    async def _rpc_appearance(self, action, arg, which):
        if not self.module_enabled('customization'):
            raise ValueError('Customization is disabled')
        try:
            if action == 'set_appearance':
                changes = arg.get('changes')
                if not isinstance(changes, dict) or not changes or len(changes) > len(vrsettings.APPEARANCE_SETTINGS):
                    raise ValueError('Choose a setting to change')
                # Validate everything before SteamVR sees any of it.
                checked = {name: self.appearance.validate(name, value) for name, value in changes.items()}
                if 'passthrough_hue' in checked and 'passthrough_auto_tint' not in checked:
                    checked['passthrough_auto_tint'] = False  # or SteamVR replaces the hue at once
                if {'passthrough_hue', 'passthrough_auto_tint'} & set(checked) and self.theme_tint() is not None:
                    # A tint of its own replaces the theme's.
                    async with self.lock:
                        self.store.mutate(lambda c: c['modules']['customization'].update(passthrough_theme=False))
                    await self.publish()
                for name in sorted(checked, key=lambda item: item != 'passthrough_auto_tint'):
                    await asyncio.to_thread(self.appearance.write, name, checked[name])
            values = await asyncio.to_thread(self.appearance.read)
            # SteamVR may have been closed when the theme last changed: catch up now.
            return {'values': await self.sync_theme_tint(values)}
        except RuntimeError as exc:
            if action == 'set_appearance':
                raise ValueError(str(exc)) from exc
            return {'values': None, 'reason': str(exc)}

    @rpc_action('customization_status', 'delete_theme', 'download_startup_movie', 'import_startup_movie', 'remove_startup_movie', 'reset_theme', 'restore_splash_image', 'save_theme', 'select_startup_movie', 'set_movie_folder', 'set_splash_folder', 'set_splash_image', 'set_keyboard_theme', 'set_system_theme', 'set_theme', 'set_theme_tint', 'splash_status',
                    which=('main',))
    async def _rpc_customization(self, action, arg, which):
        # Controls → Keyboard's own settings (which keyboard, its layout, its size) need no module.
        keyboard_only = action == 'set_keyboard_theme' and isinstance(arg.get('changes'), dict) and \
            set(arg['changes']) <= {'takeover', 'layout', 'bracer_layout', 'size'}
        if not self.module_enabled('customization') and not keyboard_only:
            raise ValueError('Customization is disabled')
        if action in ('splash_status', 'set_splash_folder', 'set_splash_image', 'restore_splash_image'):
            folder = self.store.state['modules']['customization'].get('splash_folder', splash.DEFAULT_SPLASH_FOLDER)
            if action == 'set_splash_folder':
                folder = await asyncio.to_thread(splash.save_folder, arg.get('path'))
                async with self.lock:
                    self.store.mutate(lambda c: c['modules']['customization'].update(splash_folder=folder))
            elif action == 'set_splash_image':
                return await asyncio.to_thread(splash.set_image, arg.get('slot'), arg.get('path'), folder)
            elif action == 'restore_splash_image':
                return await asyncio.to_thread(splash.restore_image, arg.get('slot'), folder)
            return await asyncio.to_thread(splash.status, folder)
        if action == 'set_theme':
            theme = arg.get('theme')
            conf = self.store.state['modules']['customization']
            if not isinstance(theme, str) or theme not in {item['id'] for item in theme_catalog(conf)}:
                raise ValueError('Unknown theme')
            async with self.lock:
                self.store.mutate(lambda c: c['modules']['customization'].update(theme=theme))
            self.update_system_theme()
            await self.sync_theme_tint()
            await self.publish()
            return self.state()
        if action == 'set_theme_tint':
            enabled = arg.get('enabled')
            if not isinstance(enabled, bool):
                raise ValueError('Invalid Match Tint to Theme setting')
            async with self.lock:
                self.store.mutate(lambda c: c['modules']['customization'].update(passthrough_theme=enabled))
            try:
                await self.sync_theme_tint(strict=True)
            except ValueError:
                async with self.lock:
                    self.store.mutate(lambda c: c['modules']['customization'].update(passthrough_theme=False))
                await self.publish()
                raise
            await self.publish()
            return self.state()
        if action == 'reset_theme':
            async with self.lock:
                self.store.mutate(lambda c: reset_theme(c['modules']['customization'], arg.get('id')))
            self.update_system_theme()
            await self.sync_theme_tint()
            await self.publish()
            return self.state()
        if action == 'set_keyboard_theme':
            changes = arg.get('changes')
            async with self.lock:
                # Checked on a copy first: an invalid change leaves the settings as they were.
                change_keyboard(json.loads(json.dumps(self.store.state['modules']['customization'])), changes)
                self.store.mutate(lambda c: change_keyboard(c['modules']['customization'], changes))
            self.update_system_theme()
            await self.publish()
            return self.state()
        if action == 'set_system_theme':
            enabled = arg.get('enabled')
            if not isinstance(enabled, bool):
                raise ValueError('Invalid System-Wide setting')
            async with self.lock:
                self.store.mutate(lambda c: c['modules']['customization'].update(system_wide=enabled))
            self.update_system_theme()
            await self.publish()
            return self.state()
        if action == 'save_theme':
            async with self.lock:
                self.store.mutate(lambda c: save_theme(c['modules']['customization'],
                                        arg.get('name'), arg.get('colors'), arg.get('id'), arg.get('create_id')))
            self.update_system_theme()
            await self.sync_theme_tint()
            await self.publish()
            return self.state()
        if action == 'delete_theme':
            async with self.lock:
                self.store.mutate(lambda c: delete_theme(c['modules']['customization'], arg.get('id')))
            self.update_system_theme()
            await self.sync_theme_tint()
            await self.publish()
            return self.state()
        if action == 'set_movie_folder':
            folder = save_movie_folder(arg.get('path'))
            async with self.lock:
                self.store.mutate(lambda c: c['modules']['customization'].update(movie_folder=folder))
            return await self.customization_status()
        if action == 'download_startup_movie':
            movie_id = str(arg.get('id', ''))
            if not movie_id.startswith('owned:'):
                raise ValueError('Choose an owned Steam video')
            item_id = movie_id[6:]
            async with self.lock:
                async with SteamMovieSettings() as settings:
                    movie = next((item for item in await settings.owned() if item['item_id'] == item_id), None)
                    if not movie:
                        raise ValueError('You do not own that startup video')
                    if not movie['local']:
                        await settings.download(item_id)
            return await self.customization_status()
        if action == 'import_startup_movie':
            try:
                imported_movie = await asyncio.to_thread(import_movie, arg.get('path'))
            except (OSError, subprocess.SubprocessError, json.JSONDecodeError) as exc:
                raise ValueError('Could not read or validate that WebM video') from exc
        if action == 'select_startup_movie' and str(arg.get('id', '')).startswith('owned:'):
            item_id = arg['id'][6:]
            async with self.lock:
                async with SteamMovieSettings() as settings:
                    movie = next((item for item in await settings.owned() if item['item_id'] == item_id), None)
                    if not movie:
                        raise ValueError('You do not own that startup movie')
                    if not movie['local']:
                        raise ValueError('Download this video before setting it for startup')
                    await settings.select(movie['local'], item_id)
        elif action == 'select_startup_movie':
            movie_id = arg.get('id')
            if movie_id == 'default':
                url = ''
            else:
                movie = next((item for item in movie_catalog()
                              if item['source'] == 'Custom' and item['id'] == movie_id), None)
                if not movie:
                    raise ValueError('Choose an installed custom movie')
                url = movie['steam_url']
            async with self.lock:
                async with SteamMovieSettings() as settings:
                    await settings.select(url)
        if action == 'remove_startup_movie' and str(arg.get('id', '')).startswith('owned:'):
            async with self.lock:
                async with SteamMovieSettings() as settings:
                    await settings.remove_download(arg['id'][6:])
        elif action == 'remove_startup_movie':
            movie = next((item for item in movie_catalog()
                          if item['managed'] and item['id'] == arg.get('id')), None)
            if not movie:
                raise ValueError('Only videos FrameWork imported can be removed here')
            async with self.lock:
                # Never leave Steam pointing at a deleted file: fall back to Steam's default first.
                async with SteamMovieSettings() as settings:
                    if (await settings.read())['path'] == movie['steam_url']:
                        await settings.select('')
                remove_movie(movie['filename'])
        result = await self.customization_status()
        if action == 'import_startup_movie':
            result['imported_movie'] = imported_movie
        return result

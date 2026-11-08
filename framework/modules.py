"""Versioned built-in module registry; external code execution is deliberately disabled."""
import json
import re
from pathlib import Path

ID = re.compile(r'^[a-z0-9_-]{1,40}$')
PERMISSIONS = {
    'steam.dashboard.read_taskbar',
    'steam.dashboard.temporary_ui',
    'steam.dashboard.proxy_activation',
    'framework.layout.read_write',
}


class ModuleRegistry:
    def __init__(self, base):
        self.base = Path(base)
        self.modules = {}
        # Explicit allowlist: do not execute untrusted plugins in a Steam UI context.
        for mod_id in ('dock_folders',):
            directory = self.base / mod_id
            data = json.loads((directory / 'manifest.json').read_text('utf-8'))
            if (data.get('api_version') != 1 or data.get('id') != mod_id
                or not ID.fullmatch(mod_id) or data.get('built_in') is not True):
                raise ValueError('Incompatible or invalid module manifest')
            perms = data.get('permissions')
            if not isinstance(perms, list) or not set(perms).issubset(PERMISSIONS):
                raise ValueError('Disallowed module permissions')
            contexts = data.get('contexts')
            if not isinstance(contexts, dict) or set(contexts) != {'main', 'bar'}:
                raise ValueError('Invalid module contexts')
            source = {}
            for context, filename in contexts.items():
                if filename not in ('main_ui.js', 'bar.js'):
                    raise ValueError('Unsafe UI source path')
                source[context] = (directory / filename).read_text('utf-8')
            self.modules[mod_id] = {'manifest': data, 'source': source}

    def list(self):
        return [{'id': mod_id, 'name': entry['manifest']['name'],
                 'version': entry['manifest']['version'], 'enabled': True}
                for mod_id, entry in self.modules.items()]

    def context(self, mod_id, ctx):
        return self.modules[mod_id]['source'][ctx]

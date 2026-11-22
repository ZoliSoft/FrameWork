"""The Visor's settings (framework/visor.py)."""
import json

from ..visor import change_visor
from .common import rpc_action


class VisorActions:
    """FrameWork.rpc actions; see framework/rpc/__init__.py."""
    @rpc_action('set_visor', which=('main',))
    async def _rpc_visor(self, action, arg, which):
        changes = arg.get('changes')
        async with self.lock:
            # Checked on a copy first: an invalid change leaves the settings as they were.
            change_visor(json.loads(json.dumps(self.store.state['modules'])), changes)
            self.store.mutate(lambda c: change_visor(c['modules'], changes))
        self.update_visor()
        await self.publish()
        return self.state()

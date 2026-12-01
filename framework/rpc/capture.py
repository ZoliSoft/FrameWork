"""Capture: recording what the wearer sees (framework/recorder.py) and its settings."""
from ..recorder import change_recording
from .common import rpc_action


class CaptureActions:
    """FrameWork.rpc actions; see framework/rpc/__init__.py."""
    @rpc_action('capture_status', 'capture_toggle', 'set_recording', which=('main',))
    async def _rpc_recording(self, action, arg, which):
        if action == 'set_recording':
            changes = (arg or {}).get('changes')
            updated = change_recording(self.store.state['modules'].get('capture'), changes)
            self.store.mutate(lambda conf: conf['modules'].update(capture=updated))
            await self.publish()
        elif action == 'capture_toggle':
            await self.recorder.toggle()
        return self.capture_status()

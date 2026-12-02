"""Capture: recording what the wearer sees (framework/recorder.py) and its settings."""
from ..recorder import capture_parts, change_parts, change_recording
from .common import rpc_action


class CaptureActions:
    """FrameWork.rpc actions; see framework/rpc/__init__.py."""
    @rpc_action('capture_status', 'capture_toggle', 'set_recording', 'set_capture_parts', which=('main',))
    async def _rpc_recording(self, action, arg, which):
        if action == 'set_capture_parts':
            # Recording and Screenshots, each with its own switch (the module is on while either is).
            updated = change_parts(self.store.state['modules'].get('capture'), (arg or {}).get('parts'))
            self.store.mutate(lambda conf: conf['modules'].update(capture=updated))
            if not capture_parts(updated)['record'] and self.recorder.recording():
                await self.recorder.stop()
            await self.publish()
        elif action == 'set_recording':
            changes = (arg or {}).get('changes')
            updated = change_recording(self.store.state['modules'].get('capture'), changes)
            self.store.mutate(lambda conf: conf['modules'].update(capture=updated))
            await self.publish()
        elif action == 'capture_toggle':
            await self.recorder.toggle()
            return self.capture_status()
        # A changed setting answers with the whole state, so a switch shows its new place at once
        # (an answer without the settings drew the page with the old ones: on, off, then on again).
        return self.state()

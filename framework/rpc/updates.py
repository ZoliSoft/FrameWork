"""Settings → Updates on the Frame: FrameWork updating itself (framework/frame_updates.py)."""
import asyncio
import subprocess
from .common import rpc_action


class UpdatesActions:
    """FrameWork.rpc actions; see framework/rpc/__init__.py."""
    @rpc_action('frame_update_status', 'frame_update_check', 'frame_update_download', 'frame_update_install',
                'frame_update_key', 'frame_update_channel', which=('main',))
    async def _rpc_frame_updates(self, action, arg, which):
        updates = self.updates
        if action == 'frame_update_check':
            updates.start_check()
        elif action == 'frame_update_download':
            updates.start_download()
        elif action == 'frame_update_install':
            if arg.get('confirm') is not True:
                raise ValueError('Installing restarts FrameWork: it needs confirmation')
            updates.start_install()
        elif action == 'frame_update_key':
            try:
                await asyncio.to_thread(updates.make_key)
            except (OSError, subprocess.SubprocessError) as exc:
                raise ValueError('Could not make the update key: ' + str(exc)[:160]) from exc
        elif action == 'frame_update_channel':
            await asyncio.to_thread(updates.set_channel, arg.get('channel'))
            if arg.get('check') is not False:
                updates.start_check()
        await asyncio.sleep(0)  # a step just started has said what it is doing
        return updates.status()

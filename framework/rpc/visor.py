"""The Visor's settings (framework/visor.py)."""
import json

from ..visor import CALIBRATION_TARGETS, QUICK_CHECK_TARGETS, change_visor, visor_settings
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

    @rpc_action('visor_bind_chord')
    async def _rpc_bind_chord(self, action, arg, which):
        if not self.visor_on or not getattr(self, 'monitor_grip', None):
            raise ValueError('Turn on the Visor and wake the Frame controllers first')
        return await self.monitor_grip.capture_chord()

    @rpc_action('visor_calibrate', which=('main',))
    async def _rpc_visor_calibrate(self, action, arg, which):
        """Starts the eye tracking calibration in the headset (targets to look at in turn; the fit
        is saved as look.calibration through set_visor), or cancels it. `quick`: the quick check
        instead (five targets; how the headset sits now, saved as the calibration's `drift`)."""
        on, quick = arg.get('on'), arg.get('quick', False)
        if not isinstance(on, bool) or not isinstance(quick, bool):
            raise ValueError('Choose to start or cancel the calibration')
        if on and not visor_settings(self.store.state['modules'].get('visor'))['enabled']:
            raise ValueError('Turn the Visor on first')
        if not await self.overlay.send({'type': 'visor_calibrate', 'on': on, 'quick': quick}):
            raise ValueError('The headset overlay is not running')
        if on:
            self.overlay.visor_calibration = {'state': 'running', 'step': 0, 'of': QUICK_CHECK_TARGETS if quick else CALIBRATION_TARGETS,
                                              **({'check': True} if quick else {})}
        await self.publish()
        return self.state()

    @rpc_action('visor_unlock', which=('main',))
    async def _rpc_visor_unlock(self, action, arg, which):
        """Unlocks the Visor in the headset (its modules can be dragged with the laser; interaction
        turns on) or locks it again. Not saved: the headset says when it locks itself."""
        on = arg.get('on')
        if not isinstance(on, bool):
            raise ValueError('Choose to lock or unlock the Visor')
        if on and not visor_settings(self.store.state['modules'].get('visor'))['enabled']:
            raise ValueError('Turn the Visor on first')
        if not await self.overlay.send({'type': 'visor_unlock', 'on': on}):
            raise ValueError('The headset overlay is not running')
        self.overlay.visor_unlocked = on
        await self.publish()
        return self.state()

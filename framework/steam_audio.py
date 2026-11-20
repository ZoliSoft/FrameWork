"""Steam's current VR audio store, with explicit capability detection for older builds."""
import asyncio
import json
import math

FIELDS = {'main': ('m_MainVolume', 'SetMainVolumeSettings'),
          'mirror': ('m_AudioMirrorVolume', 'SetAudioMirrorVolumeSettings'),
          'microphone': ('m_MicrophoneVolume', 'SetMicrophoneVolumeSettings')}
READ = '''(() => {
 const s=window.vrAudioSettingsStore;if(!s)return null;
 const brief=v=>v&&({available:v.available,muted:v.muted,volume:v.volume});
 return {main:brief(s.m_MainVolume),mirror:brief(s.m_AudioMirrorVolume),microphone:brief(s.m_MicrophoneVolume)};
})()'''


def channels(value):
    if not isinstance(value, dict):
        return None
    out = {}
    for name in FIELDS:
        item = value.get(name)
        valid = (isinstance(item, dict) and type(item.get('available')) is bool and
                 type(item.get('muted')) is bool and type(item.get('volume')) in (int, float) and
                 math.isfinite(item['volume']) and 0 <= item['volume'] <= 1)
        out[name] = ({'available': item['available'], 'muted': item['muted'], 'volume': round(item['volume'] * 100)}
                     if valid else {'available': False, 'muted': False, 'volume': None})
    return out


class SteamAudio:
    def __init__(self, evaluate):
        self.evaluate = evaluate
        self.current = False

    async def status(self):
        try:
            value = await asyncio.wait_for(self.evaluate(READ), 2)
            if isinstance(value, str):
                value = json.loads(value)
            result = channels(value)
        except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError):
            result = None
        if result is not None:
            self.current = True
        # Once this build has the store, a transient disconnect must not switch
        # the controls to a different device through the legacy PipeWire path.
        return result if result is not None else channels({}) if self.current else None

    async def change(self, channel, *, volume=None, muted=None):
        if channel not in FIELDS:
            raise ValueError('Unknown audio channel')
        if volume is not None and (type(volume) not in (int, float) or not math.isfinite(volume) or not 0 <= volume <= 100):
            raise ValueError('Choose a volume from 0 to 100')
        if muted is not None and type(muted) is not bool:
            raise ValueError('Invalid mute setting')
        if (volume is None) == (muted is None):
            raise ValueError('Choose one audio change')
        field, method = FIELDS[channel]
        change = {'volume': round(volume) / 100, 'muted': False} if volume is not None else {'muted': muted}
        expression = '''(() => {const s=window.vrAudioSettingsStore;if(!s)return null;
 const v=s[%s];if(!v?.available||typeof s[%s]!=='function')return false;
 s[%s]({...v,...%s});return true;})()''' % tuple(json.dumps(v) for v in (field, method, method, change))
        try:
            result = await asyncio.wait_for(self.evaluate(expression), 3)
        except (OSError, ConnectionError, RuntimeError, TimeoutError) as exc:
            raise ValueError('Steam VR audio is unavailable') from exc
        if result is True:
            self.current = True
            return True
        if result is None and not self.current:
            return False
        raise ValueError('The selected Steam VR audio channel is unavailable')

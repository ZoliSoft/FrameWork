"""Wi-Fi and airplane mode through Steam's own settings (the Quick Access shortcuts).

Steam on the Frame owns both radios: its network store knows whether Wi-Fi is on, its
system store whether airplane mode is on, and SteamClient sets them exactly as the Quick
Access toggles do. FrameWork finds those stores by what their code does, not by
build-specific names (see steam_modules), through the SharedJSContext page like Devices does.
"""
import json
from functools import partial

from . import steam_modules

STEAM = ('network', 'system')
LOCATE = steam_modules.guard(*STEAM) + """
  const radios = fwSteam.network || fwSteam.system ? {network: fwSteam.network, system: fwSteam.system} : null;
"""

STATE = """(() => {
%s
  if (!radios) return JSON.stringify({});
  const out = {};
  if (radios.network) out.wifi = !!radios.network.m_bWifiEnabled;
  if (radios.system) out.airplane = !!(radios.system.AirplaneModeEnabled ? radios.system.AirplaneModeEnabled.Value
    : radios.system.m_bAirplaneMode);
  return JSON.stringify(out);
})()""" % LOCATE

SET = """(() => {
%s
  const on = %%s;
  if (%%s === 'wifi') {
    if (!SteamClient.System.Network || !SteamClient.System.Network.SetWifiEnabled) return 'unavailable';
    SteamClient.System.Network.SetWifiEnabled(on);
  } else {
    if (!SteamClient.System.SetAirplaneMode) return 'unavailable';
    SteamClient.System.SetAirplaneMode(on);
  }
  return 'ok';
})()""" % LOCATE


class Radios:
    def __init__(self, evaluate):
        # async (expression) -> value, in Steam's SharedJSContext; Steam's stores located first.
        self._evaluate = partial(steam_modules.run, evaluate, names=STEAM)

    async def state(self):
        """{'wifi': bool, 'airplane': bool}, each only when Steam reports it."""
        try:
            raw = json.loads(await self._evaluate(STATE))
        except (ValueError, TypeError):
            return {}
        return {key: raw[key] for key in ('wifi', 'airplane') if isinstance(raw, dict) and isinstance(raw.get(key), bool)}

    async def set(self, name, enabled):
        if name not in ('wifi', 'airplane'):
            raise ValueError('Invalid radio')
        if not isinstance(enabled, bool):
            raise ValueError('Invalid radio setting')
        result = await self._evaluate(SET % ('true' if enabled else 'false', json.dumps(name)))
        if result != 'ok':
            raise ValueError('Steam could not change that setting')

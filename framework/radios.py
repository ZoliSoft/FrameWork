"""Wi-Fi and airplane mode through Steam's own settings (the Quick Access shortcuts).

Steam on the Frame owns both radios: its network store knows whether Wi-Fi is on, its
system store whether airplane mode is on, and SteamClient sets them exactly as the Quick
Access toggles do. FrameWork finds those stores by what their code does, not by
build-specific module ids, through the SharedJSContext page like Devices does.
"""
import json

LOCATE = r"""
  const radios = window.__fwRadios || (() => {
    let req = null;
    try { window.webpackChunksteamui.push([[Symbol('framework')], {}, r => { req = r; }]); } catch (e) {}
    if (!req || !req.m) return null;
    const found = {};
    for (const id of Object.keys(req.m)) {
      let src;
      try { src = Function.prototype.toString.call(req.m[id]); } catch (e) { continue; }
      const network = src.includes('SteamClient.System.Network.SetWifiEnabled(');
      const system = src.includes('get AirplaneModeEnabled()');
      if (!network && !system) continue;
      let exports;
      try { exports = req(id); } catch (e) { continue; }
      for (const value of Object.values(exports || {})) {
        try {
          const store = value && typeof value.Get === 'function' ? value.Get() : null;
          if (!store) continue;
          if (network && typeof store.SetWifiEnabled === 'function' && 'm_bWifiEnabled' in store) found.network = store;
          if (system && store.AirplaneModeEnabled && typeof store.SetAirplaneMode === 'function') found.system = store;
        } catch (e) {}
      }
    }
    return found.network || found.system ? (window.__fwRadios = found) : null;
  })();
"""

STATE = """(() => {
%s
  if (!radios) return JSON.stringify({});
  const out = {};
  if (radios.network) out.wifi = !!radios.network.m_bWifiEnabled;
  if (radios.system) out.airplane = !!radios.system.AirplaneModeEnabled.Value;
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
        self._evaluate = evaluate  # async (expression) -> value, in Steam's SharedJSContext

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

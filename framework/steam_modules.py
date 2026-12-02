"""Steam's own stores and services, found in its SharedJSContext.

Until December 2026 Steam's UI was one webpack bundle, and FrameWork found the stores it uses
(Wi-Fi, airplane mode, Bluetooth, controllers, notifications, the SteamVR bridge, startup movies)
through the bundle's module registry. Steam is now built with Vite: plain ES modules with no
registry, and those stores are private to their module. So they are found in the heap instead:
one Runtime.queryObjects lists every live object, stores are matched by their methods and service
calls by the message they send, never by minified names. That costs Steam's UI one garbage
collection (about 2.5 s on the Frame), so it happens once per Steam session, when a feature first
needs it. What is found stays on window.__fwSteam, which goes when Steam restarts. Anything not
found is looked for again at most every ten minutes (some stores load only when Steam shows them).

A feature's script starts with guard(names): until those entries have been looked for, the script
hands back NEED instead of running, and run() locates them and runs the script again.
"""
import asyncio
import json

from .cdp import WebSocket, pages

NEED = '__fw_locate__'
NAMES = ('network', 'system', 'bluetooth', 'input', 'setSetting', 'btStore', 'notifications', 'vr', 'movies', 'cdn')
RETRY_MS = 10 * 60 * 1000
GROUP = 'framework-steam'

# Run on the array of every live object (this). Functions first: classes are recognised by their
# prototype's methods (singletons by their static Get), service calls by the message they send.
# Then objects: instances of the recognised classes, and the community CDN config.
FIND = r'''function (wanted) {
  const S = window.__fwSteam || (window.__fwSteam = {});
  const missed = window.__fwSteamMissed || (window.__fwSteamMissed = {});
  const fn = (o, n) => { try { return !!o && typeof o[n] === 'function'; } catch (e) { return false; } };
  const text = f => { try { return Function.prototype.toString.call(f); } catch (e) { return ''; } };
  const found = {}, kinds = new Map(), calls = {BluetoothManager: {}, SteamInputManager: {}};
  for (const v of this) {
    if (typeof v !== 'function') continue;
    let p = null, length = -1;
    try { p = v.prototype; length = v.length; } catch (e) { continue; }
    if (p && typeof p === 'object') {
      try {
        if (!found.network && fn(p, 'SetWifiEnabled') && fn(v, 'Get')) {
          const store = v.Get(); if (store && 'm_bWifiEnabled' in store) found.network = store;
        } else if (!found.system && fn(p, 'SetAirplaneMode') && fn(v, 'Get')) {
          const store = v.Get(); if (store && 'AirplaneModeEnabled' in store) found.system = store;
        } else if (fn(p, 'RequestDiscovery') && fn(p, 'RequestLoginAdvertise')) kinds.set(p, 'btStore');
        else if (fn(p, 'MarkAllItemsRead') && fn(p, 'MarkItemHidden')) kinds.set(p, 'notifications');
        else if (Object.getOwnPropertyDescriptor(p, 'SteamVR')?.get) kinds.set(p, 'vr');
        else if (['DownloadMovie', 'GetStartupMovies', 'RemoveMovieFromDisk', 'GenerateStartupMovieData']
                 .every(n => fn(p, n))) kinds.set(p, 'movies');
      } catch (e) {}
    }
    if (length !== 2) continue;
    const src = text(v);
    if (src.length > 1200) continue;
    const message = /\.SendMsg\(`(\w+)\.(\w+)#\d+`/.exec(src);
    if (message && calls[message[1]]) (calls[message[1]][message[2]] ||= []).push(v);
    else if (!found.setSetting && src.includes('SteamClient.Settings.SetSetting(') && src.includes('BinaryWriter'))
      found.setSetting = v;
  }
  for (const v of this) {
    if (!v || typeof v !== 'object') continue;
    let p; try { p = Object.getPrototypeOf(v); } catch (e) { continue; }
    const kind = kinds.get(p);
    try {
      if (kind === 'notifications') { if (!found.notifications && Array.isArray(v.m_rgNotificationRollups)) found.notifications = v; }
      else if (kind === 'vr') { if (!found.vr && fn(v.SteamVR, 'DashboardTabClicked')) found.vr = v.SteamVR; }
      else if (kind) found[kind] ||= v;
      else if (p === Object.prototype && !found.cdn) {
        const d = Object.getOwnPropertyDescriptor(v, 'MEDIA_CDN_COMMUNITY_URL');
        if (d && typeof d.value === 'string') found.cdn = d.value;
      }
    } catch (e) {}
  }
  // A service is its calls by method name. A message can be sent from more than one copy of the
  // module; the next copy is tried when one has no transport.
  const service = methods => {
    const out = {};
    for (const [name, list] of Object.entries(methods)) out[name] = (...args) => {
      let i = 0;
      const next = () => Promise.resolve().then(() => list[i++](...args)).catch(e =>
        i < list.length && /Transport Error/.test(String(e)) ? next() : Promise.reject(e));
      return next();
    };
    return out;
  };
  if (calls.BluetoothManager.GetState) found.bluetooth = service(calls.BluetoothManager);
  if (calls.SteamInputManager.GetControllerList) found.input = service(calls.SteamInputManager);
  const now = Date.now();
  for (const name of wanted) {
    if (S[name]) continue;
    S[name] = found[name] || null;
    if (!S[name]) missed[name] = now;
  }
  return JSON.stringify(wanted.filter(n => S[n]));
}'''


def guard(*names):
    """A JS statement to start a script's function body: hands back NEED until the named entries
    have been looked for, then leaves them in `fwSteam` (each the store, or null if not found)."""
    unknown = [name for name in names if name not in NAMES]
    if unknown:
        raise ValueError(f'Unknown Steam entries: {unknown}')
    return ('const fwSteam = window.__fwSteam || {}; '
            f'if ({json.dumps(list(names))}.some(n => fwSteam[n] === undefined || (fwSteam[n] === null && '
            f'Date.now() - ((window.__fwSteamMissed || {{}})[n] || 0) > {RETRY_MS}))) return {json.dumps(NEED)};')


_lock = asyncio.Lock()


async def _socket():
    listed = await pages()
    target = [t for t in listed if isinstance(t, dict) and t.get('type') == 'page'
              and t.get('title') == 'SharedJSContext' and t.get('webSocketDebuggerUrl')
              and str(t.get('url', '')).startswith('https://steamloopback.host/')]
    if len(target) != 1:
        raise ConnectionError('Steam SharedJSContext page not found')
    return await WebSocket.connect_discovered(target[0]['webSocketDebuggerUrl'])


async def locate(names=NAMES):
    """Looks for every entry in Steam's heap, unless the named ones are already known (another
    feature may have just looked). Returns the names found."""
    async with _lock:
        ws = await _socket()
        ident = 0

        async def call(method, params, timeout=30):
            nonlocal ident
            ident += 1
            await ws.send({'id': ident, 'method': method, 'params': params})
            while True:
                reply = await asyncio.wait_for(ws.recv(), timeout)
                if reply is None:
                    raise ConnectionError('CDP connection closed')
                if isinstance(reply, dict) and reply.get('id') == ident:
                    result = reply.get('result') or {}
                    if reply.get('error') or result.get('exceptionDetails'):
                        raise RuntimeError(f'Steam lookup failed at {method}')
                    return result

        try:
            ready = await call('Runtime.evaluate', {'expression': '(() => {' + guard(*names) + ' return "ready"; })()',
                                                    'returnByValue': True})
            if (ready.get('result') or {}).get('value') == 'ready':
                return list(names)
            try:
                root = await call('Runtime.evaluate', {'expression': 'Object.prototype', 'objectGroup': GROUP})
                heap = await call('Runtime.queryObjects', {'prototypeObjectId': root['result']['objectId'],
                                                           'objectGroup': GROUP}, timeout=60)
                found = await call('Runtime.callFunctionOn', {
                    'objectId': heap['objects']['objectId'], 'functionDeclaration': FIND,
                    'arguments': [{'value': list(NAMES)}], 'returnByValue': True})
            finally:
                try:
                    await call('Runtime.releaseObjectGroup', {'objectGroup': GROUP})
                except (OSError, ConnectionError, RuntimeError, asyncio.TimeoutError):
                    pass
            value = (found.get('result') or {}).get('value')
            return json.loads(value) if isinstance(value, str) else []
        finally:
            await ws.close()


async def run(evaluate, expression, names=NAMES):
    """Evaluates a script guarded for `names`, locating Steam's stores first when it asks for them."""
    value = await evaluate(expression)
    if value == NEED:
        await locate(names)
        value = await evaluate(expression)
        if value == NEED:
            raise ConnectionError('Steam stores could not be looked for')
    return value

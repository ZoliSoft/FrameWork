"""Read Steam's live PC streaming status, including each connection path."""
import asyncio
import json
import re

from .cdp import WebSocket, overlay_key, pages

SOURCE = 'SteamVR streaming status'
STORE_EXPRESSION = r'''(() => {
  const status = window.streamingStore?.vrLinkStatus;
  if (!status || !status.bHasInfo || !Array.isArray(status.links)) return null;
  return {bHasInfo: true, links: status.links.slice(0, 8).map(link => ({
    type: link.type, quality: link.quality, p100: link.p100,
    loss_ratio: link.loss_ratio, bActive: link.bActive
  }))};
})()'''
EXPRESSION = r'''(() => {
  const links = [];
  for (const heading of document.querySelectorAll('h1')) {
    const parent = heading.parentElement;
    if (!parent || parent.firstElementChild !== heading) continue;
    const spans = [...parent.children].filter(child => child.tagName === 'SPAN');
    if (spans.length !== 3 || !/^Packet Loss:\s*/.test(spans[1].textContent || '') ||
        !/^Ping:\s*/.test(spans[2].textContent || '')) continue;
    links.push({name: heading.textContent.trim(), quality: spans[0].textContent.trim(),
      loss: spans[1].textContent.trim(), ping: spans[2].textContent.trim()});
    if (links.length === 4) break;
  }
  return links;
})()'''


def _metric(raw, pattern, maximum):
    if not isinstance(raw, str):
        return None
    match = re.fullmatch(pattern, raw)
    if not match:
        return None
    value = float(match.group(1))
    return value if 0 <= value <= maximum else None


def parse_links(raw):
    """Validate the small, source-specific DOM snapshot before displaying values."""
    if not isinstance(raw, list):
        return []
    links = []
    for item in raw[:4]:
        if not isinstance(item, dict):
            continue
        name, quality = item.get('name'), item.get('quality')
        if not isinstance(name, str) or not isinstance(quality, str):
            continue
        name, quality = name.strip(), quality.strip()
        if not (1 <= len(name) <= 40 and 1 <= len(quality) <= 40):
            continue
        links.append({'name': name, 'connected': True, 'quality': quality,
                      'packet_loss_percent': _metric(item.get('loss'),
                          r'Packet Loss:\s*(\d+(?:\.\d+)?)%', 100),
                      'ping_ms': _metric(item.get('ping'),
                          r'Ping:\s*(\d+(?:\.\d+)?)\s*ms', 10000)})
    return links


def parse_store(raw):
    """Decode the same per-link values Steam renders, without opening its popup."""
    if not isinstance(raw, dict) or raw.get('bHasInfo') is not True or \
            not isinstance(raw.get('links'), list):
        return []
    by_type = {item.get('type'): item for item in raw['links'][:8]
               if isinstance(item, dict) and type(item.get('type')) is int}
    links = []
    for name, types in (('Wireless Adapter', (2,)), ('Wi-Fi Connection', (3, 4))):
        item = next((by_type[k] for k in types if k in by_type and
                     by_type[k].get('bActive') is True), None)
        if item is None:
            item = next((by_type[k] for k in types if k in by_type), None)
        active = bool(item and item.get('bActive') is True)
        quality = item.get('quality') if item else None
        quality_label = {1: 'Excellent', 2: 'Good', 3: 'Poor',
                         4: 'Searching', 5: 'Missing'}.get(quality, 'Unavailable')
        ping = item.get('p100') if active else None
        loss = item.get('loss_ratio') if active else None
        links.append({'name': name, 'connected': active,
                      'quality': quality_label if active else 'Unavailable',
                      'packet_loss_percent': round(loss * 100, 1)
                      if type(loss) in (int, float) and 0 <= loss <= 1 else None,
                      'ping_ms': round(ping, 1)
                      if type(ping) in (int, float) and 0 <= ping <= 10000 else None})
    return links


async def _evaluate(tab, expression):
    ws = await WebSocket.connect_discovered(tab['webSocketDebuggerUrl'])
    try:
        await ws.send({'id': 1, 'method': 'Runtime.evaluate',
                       'params': {'expression': expression, 'returnByValue': True}})
        while True:
            reply = await asyncio.wait_for(ws.recv(), 2)
            if reply is None:
                return []
            if reply.get('id') == 1:
                result = reply.get('result') or {}
                if reply.get('error') or result.get('exceptionDetails'):
                    return []
                return (result.get('result') or {}).get('value')
    finally:
        await ws.close()


async def read_indicator():
    """Return current readings whether Steam's details popup is open or closed."""
    tabs = await pages(8080)
    shared = [tab for tab in tabs if isinstance(tab, dict) and
              tab.get('title') == 'SharedJSContext' and tab.get('webSocketDebuggerUrl')]
    for tab in shared[:1]:
        try:
            links = parse_store(await _evaluate(tab, STORE_EXPRESSION))
        except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError):
            links = []
        if links:
            return links
    popups = [tab for tab in tabs if isinstance(tab, dict) and tab.get('type') == 'page'
              and tab.get('webSocketDebuggerUrl') and
              (overlay_key(tab) or '').startswith('valve.steam.gamepadui.barpopup.')]
    for tab in popups[:3]:
        links = parse_links(await _evaluate(tab, EXPRESSION))
        if links:
            return links
    return []


STOP_EXPRESSION = r'''(() => {
  const button = [...document.querySelectorAll('button')].find(b => (b.textContent || '').trim() === 'Stop Streaming');
  if (!button) return false;
  button.click();
  return true;
})()'''


async def press_stop(open_popup):
    """Presses Steam's own Stop Streaming button. It only exists while Steam's streaming
    pop-up is open, so `open_popup` (pressing Steam's streaming button) is awaited once if
    the button is not there yet."""
    for attempt in range(8):
        tabs = await pages(8080)
        for tab in [tab for tab in tabs if isinstance(tab, dict) and tab.get('type') == 'page' and
                    tab.get('webSocketDebuggerUrl') and
                    (overlay_key(tab) or '').startswith('valve.steam.gamepadui.barpopup.')][:3]:
            if await _evaluate(tab, STOP_EXPRESSION) is True:
                return True
        if attempt == 0:
            await open_popup()
        await asyncio.sleep(0.35)
    return False


# Steam's own "Stream VR From <PC>" entry calls SteamClient.Apps.StreamGame(SteamVR, clientId, -1):
# SteamVR starts on that PC and streams its VR home, with no game launched.
STEAMVR_APPID = 250820
HOSTS_EXPRESSION = r'''(() => {
  const store = window.RemotePlayStore_SteamUI;
  const devices = store && Array.isArray(store.devices) ? store.devices : [];
  return devices.slice(0, 8).map(d => ({name: d.clientName, id: d.clientId, status: d.status,
    vr: d.bCanSteamVR === true || (d.bCanStreamVR === true && d.bHasSteamVRInstalled === true)}));
})()'''
CLIENT_ID = re.compile(r'^\d{1,20}$')


def parse_hosts(raw):
    """PCs paired with this Frame that can stream SteamVR; `online` when Steam sees them now."""
    if not isinstance(raw, list):
        return []
    hosts = []
    for item in raw[:8]:
        if not isinstance(item, dict) or item.get('vr') is not True:
            continue
        name, client, status = item.get('name'), item.get('id'), item.get('status')
        if not (isinstance(name, str) and 1 <= len(name.strip()) <= 64 and isinstance(client, str)
                and CLIENT_ID.fullmatch(client) and isinstance(status, str)):
            continue
        hosts.append({'name': name.strip(), 'id': client, 'online': status == 'Connected'})
    return hosts


async def _shared():
    tabs = await pages(8080)
    return next((tab for tab in tabs if isinstance(tab, dict) and tab.get('title') == 'SharedJSContext'
                 and tab.get('webSocketDebuggerUrl')), None)


async def read_hosts():
    tab = await _shared()
    return parse_hosts(await _evaluate(tab, HOSTS_EXPRESSION)) if tab else []


async def start_stream(client_id):
    """Starts SteamVR streaming from a paired PC that Steam currently sees online."""
    if not isinstance(client_id, str) or not CLIENT_ID.fullmatch(client_id):
        raise ValueError('Choose a PC to stream from')
    tab = await _shared()
    hosts = parse_hosts(await _evaluate(tab, HOSTS_EXPRESSION)) if tab else []
    host = next((host for host in hosts if host['id'] == client_id), None)
    if not host:
        raise ValueError('That PC is not paired for VR streaming')
    if not host['online']:
        raise ValueError(f"{host['name']} is not available right now")
    expression = ('(() => { SteamClient.Apps.StreamGame(%d, %s, -1); return true; })()'
                  % (STEAMVR_APPID, json.dumps(client_id)))
    if await _evaluate(tab, expression) is not True:
        raise ValueError('Steam could not start streaming')
    return host

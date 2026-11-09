"""Read Steam's live PC streaming status, including each connection path."""
import asyncio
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

"""Read the values displayed by Steam's expanded PC streaming indicator.

The Steam UI owns these readings. No Wi-Fi bitrate or ICMP value is substituted for them.
"""
import asyncio
import re

from .cdp import WebSocket, overlay_key, pages

SOURCE = 'Steam Dashboard streaming indicator'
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
        links.append({'name': name, 'quality': quality,
                      'packet_loss_percent': _metric(item.get('loss'),
                          r'Packet Loss:\s*(\d+(?:\.\d+)?)%', 100),
                      'ping_ms': _metric(item.get('ping'),
                          r'Ping:\s*(\d+(?:\.\d+)?)\s*ms', 10000)})
    return links


async def _evaluate(tab):
    ws = await WebSocket.connect_discovered(tab['webSocketDebuggerUrl'])
    try:
        await ws.send({'id': 1, 'method': 'Runtime.evaluate',
                       'params': {'expression': EXPRESSION, 'returnByValue': True}})
        while True:
            reply = await asyncio.wait_for(ws.recv(), 2)
            if reply is None:
                return []
            if reply.get('id') == 1:
                result = reply.get('result') or {}
                if reply.get('error') or result.get('exceptionDetails'):
                    return []
                return parse_links((result.get('result') or {}).get('value'))
    finally:
        await ws.close()


async def read_indicator():
    """Return visible per-link readings; an empty list means the details are closed."""
    tabs = await pages(8080)
    popups = [tab for tab in tabs if isinstance(tab, dict) and tab.get('type') == 'page'
              and tab.get('webSocketDebuggerUrl') and
              (overlay_key(tab) or '').startswith('valve.steam.gamepadui.barpopup.')]
    for tab in popups[:3]:
        links = await _evaluate(tab)
        if links:
            return links
    return []

"""Read Valve's measured transport ceiling from its existing settings page.

No OpenVR client, network speed test, encoder patch, or estimate of compressed
Mbps from raw monitor pixels. A Multi-Link session uses the driver's own result;
link PHY rates/counts are never summed.
"""
import asyncio
import json
import math
import time
from pathlib import Path

try:
    import cdp
except ImportError:
    from framework import cdp

CAPACITY_EXPRESSION = r'''(() => {
  const p=(typeof VRHTML!=='undefined'?VRHTML:window.VRHTML)?.VRPathProperties;
  if(!p)return null;
  const path='/driver_vrlink/network_tested_bandwidth';
  for(const name of ['GetFloatPathProperty','GetDoublePathProperty','GetInt32PathProperty']) {
    try { const n=p[name]?.(path); if(typeof n==='number' && Number.isFinite(n) && n>0)return n; } catch(_) {}
  }
  return null;
})()'''


async def read_capacity():
    for tab in (await cdp.pages(cdp.STEAMVR_PORT))[:12]:
        if not tab.get('webSocketDebuggerUrl'):
            continue
        socket = await cdp.WebSocket.connect_discovered(tab['webSocketDebuggerUrl'], port=cdp.STEAMVR_PORT)
        try:
            await socket.send({'id': 1, 'method': 'Runtime.evaluate', 'params': {
                'expression': CAPACITY_EXPRESSION, 'returnByValue': True}})
            while True:
                reply = await asyncio.wait_for(socket.recv(), .5)
                if not reply:
                    break
                if reply.get('id') == 1:
                    value = reply.get('result', {}).get('result', {}).get('value')
                    if type(value) in (int, float) and math.isfinite(value) and 1 <= value <= 10000:
                        return float(value)
                    break
        finally:
            await socket.close()
    return None


def clean_links(value):
    if not isinstance(value, dict) or set(value) != {'links'} or not isinstance(value['links'], list) or len(value['links']) > 4:
        raise ValueError('Invalid streaming link snapshot')
    result = []
    for link in value['links']:
        if not isinstance(link, dict) or set(link) - {'name', 'connected', 'quality', 'packet_loss_percent', 'ping_ms'}:
            raise ValueError('Invalid streaming link')
        if type(link.get('connected')) is not bool or not isinstance(link.get('name'), str) or len(link['name']) > 40:
            raise ValueError('Invalid streaming link identity')
        item = {'connected': link['connected'], 'name': link['name'], 'quality': str(link.get('quality', 'Unavailable'))[:40]}
        for key, high in (('packet_loss_percent', 100), ('ping_ms', 10000)):
            n = link.get(key)
            if n is not None and (type(n) not in (int, float) or not math.isfinite(n) or not 0 <= n <= high):
                raise ValueError('Invalid link metric')
            item[key] = n
        result.append(item)
    return result


def describe(capacity, links, sampled_at, now=None):
    now = time.time() if now is None else now
    fresh = 0 <= now - sampled_at <= 15
    active = [link for link in links if link['connected']] if fresh else []
    # A poor redundant path must not penalize a healthy path. No path's PHY speed
    # is used as an application capacity, and multiple paths confer no multiplier.
    healthy = any(link.get('quality') in ('Excellent', 'Good') and
                  (link.get('packet_loss_percent') or 0) < 1 and (link.get('ping_ms') or 0) < 30 for link in active)
    measured = bool(active and type(capacity) in (int, float) and math.isfinite(capacity) and 1 <= capacity <= 10000)
    return {'measured': measured, 'measured_mbps': capacity if measured else None,
            'usable_mbps': round(capacity * .8, 1) if measured else None,
            'degraded': bool(active and not healthy), 'active_links': len(active),
            'mode': 'multi-link' if len(active) > 1 else 'single-link' if active else 'unavailable',
            'sampled_at': sampled_at if fresh else 0,
            'note': '20% headroom below Steam’s measured transport capacity; link rates are not added.' if measured else
                    'No fresh measured transport capacity. A live stream uses Steam automatic bandwidth and secondary monitors are capped at 15 FPS until measurement is available.'}

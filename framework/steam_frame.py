"""Identify the SteamVR frame selected in the Dashboard's tab strip."""
import asyncio
import re

from .cdp import WebSocket, pages


EXPRESSION = r'''(() => {
  const frame = window.vrFrameStore?.activeFrame;
  if (!frame) return [];
  return Object.values(frame.steamUIVROverlayKeysInPages || {})
    .filter(key => typeof key === 'string').slice(0, 8);
})()'''
KEY = re.compile(r'[A-Za-z0-9._-]{1,200}\Z')


def valid_keys(value):
    if not isinstance(value, list):
        return []
    return list(dict.fromkeys(key for key in value[:8]
                              if isinstance(key, str) and KEY.fullmatch(key)))


async def read_active_frame():
    """Return the active frame's possible OpenVR surfaces, in Steam's order."""
    shared = next((tab for tab in await pages(8080)
                   if isinstance(tab, dict) and tab.get('title') == 'SharedJSContext'
                   and tab.get('webSocketDebuggerUrl')), None)
    if not shared:
        return []
    ws = await WebSocket.connect_discovered(shared['webSocketDebuggerUrl'])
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
                return valid_keys((result.get('result') or {}).get('value'))
    finally:
        await ws.close()

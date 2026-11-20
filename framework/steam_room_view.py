"""Room View's visible state and explicit commands through SteamVR's existing UI."""
import asyncio
import json

from .cdp import pages, WebSocket

STATE = '''(() => {
 const room=window.RoomViewStore;
 if(typeof room?.roomViewShowing!=='boolean'||typeof room?.roomViewEnabled!=='boolean')return null;
 return {showing:room.roomViewShowing,enabled:room.roomViewEnabled};
})()'''


class RoomView:
    async def evaluate(self, expression):
        target = next((page for page in await pages(8087) if isinstance(page, dict) and
                       page.get('title') == 'systemui' and page.get('webSocketDebuggerUrl') and
                       str(page.get('url', '')).startswith('http://127.0.0.1:27062/dashboard/systemui.html')), None)
        if target is None:
            return None
        ws = await WebSocket.connect_discovered(target['webSocketDebuggerUrl'], 8087)
        try:
            await ws.send({'id': 1, 'method': 'Runtime.evaluate', 'params': {
                'expression': expression, 'returnByValue': True, 'awaitPromise': True}})
            while True:
                reply = await asyncio.wait_for(ws.recv(), 3)
                if not isinstance(reply, dict):
                    raise ConnectionError('SteamVR Room View connection closed')
                if reply.get('id') == 1:
                    result = reply.get('result') or {}
                    if reply.get('error') or result.get('exceptionDetails'):
                        raise RuntimeError('SteamVR Room View command failed')
                    return (result.get('result') or {}).get('value')
        finally:
            await ws.close()

    async def state(self):
        value = await self.evaluate(STATE)
        return value if isinstance(value, dict) and all(type(value.get(key)) is bool for key in ('showing', 'enabled')) else None

    async def set(self, enabled):
        if type(enabled) is not bool:
            raise ValueError('Invalid Room View state')
        expression = '''(() => {
 const api=window.VRHTML?.VROverlayInternal,room=window.RoomViewStore;
 if(typeof api?.SetCameraRoomViewEnabled!=='function')return false;
 const enabled=%s;
 // A visible camera with the manual toggle off is forced by Steam. An explicit
 // off gesture grants Steam's session out-of-bounds permission before hiding it.
 // This does not change any persistent boundary or camera configuration.
 if(!enabled&&room?.roomViewShowing===true&&room?.roomViewEnabled===false&&
    typeof VRHTML.VRChaperone?.SetOutOfBoundsPlayAllowed==='function')VRHTML.VRChaperone.SetOutOfBoundsPlayAllowed(true);
 api.SetCameraRoomViewEnabled(enabled);return true;
})()''' % json.dumps(enabled)
        return await self.evaluate(expression) is True

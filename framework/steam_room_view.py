"""Room View's visible state and explicit commands through SteamVR's existing UI."""
import asyncio
import json

from .cdp import pages, WebSocket

STATE = '''(() => {
 const room=window.RoomViewStore;
 if(typeof room?.roomViewShowing!=='boolean'||typeof room?.roomViewEnabled!=='boolean')return null;
 return {showing:room.roomViewShowing,enabled:room.roomViewEnabled};
})()'''


async def systemui():
    """A connection to SteamVR's system UI page (None while it is not there)."""
    target = next((page for page in await pages(8087) if isinstance(page, dict) and
                   page.get('title') == 'systemui' and page.get('webSocketDebuggerUrl') and
                   str(page.get('url', '')).startswith('http://127.0.0.1:27062/dashboard/systemui.html')), None)
    if target is None:
        return None
    return await WebSocket.connect_discovered(target['webSocketDebuggerUrl'], 8087)


async def _evaluate(ws, expression, number=1):
    await ws.send({'id': number, 'method': 'Runtime.evaluate', 'params': {
        'expression': expression, 'returnByValue': True, 'awaitPromise': True}})
    while True:
        reply = await asyncio.wait_for(ws.recv(), 3)
        if not isinstance(reply, dict):
            raise ConnectionError('SteamVR Room View connection closed')
        if reply.get('id') == number:
            result = reply.get('result') or {}
            if reply.get('error') or result.get('exceptionDetails'):
                raise RuntimeError('SteamVR Room View command failed')
            return (result.get('result') or {}).get('value')


class RoomView:
    async def evaluate(self, expression):
        ws = await systemui()
        if ws is None:
            return None
        try:
            return await _evaluate(ws, expression)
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


# While a recording keeps the room out (Block Passthrough): SteamVR's own way of turning Room View on
# (every button and gesture in its UI goes through VROverlayInternal.SetCameraRoomViewEnabled, looked
# up at each call) is wrapped so that "on" does nothing. Each look renews the veto for VETO_MS; if
# FrameWork stops looking (it ended, or crashed), the wrapper lets everything through again by
# itself. Released, SteamVR's own function is put back. Nothing is saved anywhere.
VETO_MS = 3000
GUARD = '''(() => {
 const api=window.VRHTML?.VROverlayInternal,room=window.RoomViewStore;
 if(typeof api?.SetCameraRoomViewEnabled!=='function'||typeof room?.roomViewShowing!=='boolean')return null;
 let guard=window.__frameworkRoomGuard;
 if(!guard||api.SetCameraRoomViewEnabled!==guard.wrapper){
  const original=api.SetCameraRoomViewEnabled;
  guard=window.__frameworkRoomGuard={original,until:0,refused:0};
  guard.wrapper=function(on){
   const now=window.__frameworkRoomGuard;
   if(on&&now&&Date.now()<now.until){now.refused++;return;}
   return original.apply(this,arguments);
  };
  api.SetCameraRoomViewEnabled=guard.wrapper;
 }
 guard.until=Date.now()+%d;
 return {showing:room.roomViewShowing,enabled:room.roomViewEnabled,refused:guard.refused};
})()''' % VETO_MS
RELEASE = '''(() => {
 const api=window.VRHTML?.VROverlayInternal,guard=window.__frameworkRoomGuard;
 if(!guard)return true;
 if(api&&api.SetCameraRoomViewEnabled===guard.wrapper)api.SetCameraRoomViewEnabled=guard.original;
 delete window.__frameworkRoomGuard;
 return true;
})()'''


class RoomGuard:
    """Keeps Room View from being turned on, and says at once whether the room shows: one
    connection held open, looked through every tenth of a second."""

    def __init__(self):
        self.ws = None
        self.number = 0

    async def look(self):
        """{'showing', 'enabled', 'refused'}, or None when SteamVR's UI cannot be reached."""
        try:
            if self.ws is None:
                self.ws = await systemui()
                if self.ws is None:
                    return None
            self.number += 1
            state = await _evaluate(self.ws, GUARD, self.number)
        except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError):
            await self._drop()
            return None
        return state if isinstance(state, dict) and type(state.get('showing')) is bool else None

    async def release(self):
        try:
            ws = self.ws or await systemui()
            if ws is not None:
                self.ws = ws
                self.number += 1
                await _evaluate(ws, RELEASE, self.number)
        except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError):
            pass
        await self._drop()

    async def _drop(self):
        ws, self.ws = self.ws, None
        if ws is not None:
            try:
                await ws.close()
            except (OSError, ConnectionError, RuntimeError):
                pass


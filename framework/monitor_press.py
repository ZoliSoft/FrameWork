"""Presses on the PC's monitors from the Frame's laser, to the PC.

While SteamVR's keyboard shows, SteamVR gives the controllers to no other app: the PC's Monitors helper
hears no trigger and sees no laser on its monitors, which are in the streamed picture, not on the Frame.
So the native overlay puts an invisible surface the shape of each monitor where it shows (native/overlay/
monitor_catch.hpp) for Steam's laser to press, and each press, drag and release comes here as a
`monitor_press` line: {'screen', 'phase' ('down', 'move', 'up', or 'hover' between presses), 'x', 'y'}
(OpenVR's unit mouse scale, from the lower left, as the helper's own monitors read the laser). They go to
the PC in order, one at a time; moves waiting behind a slow answer are only the latest one."""
import asyncio
import logging
import math
import re
from collections import deque

LOG = logging.getLogger('framework')
PHASES = ('down', 'move', 'up', 'hover')
MOVES = ('move', 'hover')   # only the latest of a run counts
MOST = 64   # presses waiting at most (moves go first when there are more)


def valid_press(message):
    """The press in a `monitor_press` line, or None."""
    screen, phase = message.get('screen'), message.get('phase')
    point = [message.get('x'), message.get('y')]
    if not isinstance(screen, str) or not re.fullmatch(r'[a-z0-9_-]{1,48}', screen) or phase not in PHASES:
        return None
    if any(type(n) not in (int, float) or not math.isfinite(n) or not 0 <= n <= 1 for n in point):
        return None
    return {'screen': screen, 'phase': phase, 'x': float(point[0]), 'y': float(point[1])}


class MonitorPresses:
    def __init__(self, call):
        self.call = call   # call(method, path, body): the paired PC, in a thread
        self.waiting = deque()
        self.task = None
        self.failing = ''  # the last failure logged (each new one once)

    def add(self, message):
        press = valid_press(message) if isinstance(message, dict) else None
        if press is None:
            return
        last = self.waiting[-1] if self.waiting else None
        if press['phase'] in MOVES and last and last['phase'] == press['phase'] and last['screen'] == press['screen']:
            self.waiting[-1] = press
        else:
            self.waiting.append(press)
        while len(self.waiting) > MOST:
            moves = [item for item in self.waiting if item['phase'] in MOVES]
            self.waiting.remove(moves[0] if moves else self.waiting[0])
        if self.task is None or self.task.done():
            self.task = asyncio.create_task(self._send())

    async def _send(self):
        while self.waiting:
            press = self.waiting.popleft()
            try:
                await asyncio.to_thread(self.call, 'POST', '/screens/press', press)
                self.failing = ''
            except (ConnectionError, LookupError, OSError, RuntimeError, ValueError) as exc:
                if str(exc) != self.failing:
                    self.failing = str(exc)
                    LOG.warning('Monitor press from the Frame not taken: %s', exc)

"""FrameWork's keyboard for Steam's own text fields, in place of SteamVR's (modules/customization/steam_keyboard.js).

Steam asks SteamVR for its keyboard when one of its fields wants one, and SteamVR then hides the
controllers from every other app (the PC's monitors, moving the Panel and the Bracer's touch stop).
The script on Steam's dashboard page (the `main` session) asks FrameWork instead (the steam_keyboard
rpc): for a field, FrameWork's keyboard panel opens for it (the native `steam_keyboard` message) and
its keys come back as `steam_key` lines, typed into the field by the script; for Steam's keyboard
button (no field), FrameWork's own keyboard opens, typing on the PC or the Frame, and Steam's closes.
When the panel closes, Steam's state follows (dismiss); when it cannot show, Steam's own keyboard
shows after all (fallback). With FrameWork Keyboard off, Steam's method is its own again.
"""
import asyncio
import json
import logging
from pathlib import Path

LOG = logging.getLogger('framework')

SOURCE = Path(__file__).resolve().parents[1] / 'modules' / 'customization' / 'steam_keyboard.js'
PROBE = "typeof window.FrameWorkSteamKeys"
QUEUE = 128


class SteamKeys:
    """`evaluate(expression)` runs on Steam's dashboard page (the main session; None when there is none),
    `send_native` sends the native overlay a message, `open_desktop` opens FrameWork's own keyboard,
    and `wanted()` says whether FrameWork Keyboard is on (its own keyboards on its panel)."""

    def __init__(self, evaluate, send_native, open_desktop, wanted, source=SOURCE):
        self.evaluate, self.send_native, self.open_desktop, self.wanted = evaluate, send_native, open_desktop, wanted
        self.source = Path(source).read_text('utf-8')
        self.installed = None     # the `enabled` the page has (None: not known to have the script)
        self.error = ''
        self.reported = None      # what the journal last said (on or off)
        self.keys = asyncio.Queue(maxsize=QUEUE)
        self.typist = None

    async def sync(self, fresh=False):
        """The page has the script as wanted: after the session (re)connects (`fresh`), and on each check."""
        enabled = self.wanted() is True
        if fresh:
            self.installed = None
        try:
            if self.installed == enabled and await self.evaluate(PROBE) == ('object' if enabled else 'undefined'):
                return
            result = await self.evaluate('(' + self.source + ')(' + json.dumps({'enabled': enabled}) + ')')
        except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError) as exc:
            result = {'error': str(exc)}
        error = str((result or {}).get('error') or '')[:120] if isinstance(result, dict) else 'no answer'
        if error and error != self.error:
            LOG.warning("FrameWork keyboard for Steam's fields: %s", error)
        elif not error and (self.error or self.reported != enabled):
            LOG.info("FrameWork keyboard for Steam's fields: %s", 'on' if enabled else "off (Steam's keyboard)")
            self.reported = enabled
        self.error = error
        self.installed = enabled if not error else None

    def restore_expression(self):
        """What gives Steam its own keyboard method back (FrameWork stopping)."""
        return '(' + self.source + ')(' + json.dumps({'enabled': False}) + ')'

    async def opened(self, arg):
        """Steam asked for its keyboard (`open`) for a field or for its keyboard button, or let it go."""
        if not isinstance(arg, dict) or type(arg.get('open')) is not bool or type(arg.get('field')) is not bool:
            raise ValueError('Invalid keyboard request')
        if not arg['open']:
            await self.send_native({'type': 'steam_keyboard', 'on': False})
            if arg['field']:
                LOG.info("Steam field let go: FrameWork's keyboard closed")
            return None
        if arg['field']:
            if not await self.send_native({'type': 'steam_keyboard', 'on': True}):
                await self.fallback('the keyboard panel is not running')
            else:
                LOG.info("Steam field: FrameWork's keyboard opened for it")
            return None
        # Steam's keyboard button: FrameWork's own keyboard, and Steam's standalone one closes.
        await self.open_desktop()
        await self.evaluate('window.FrameWorkSteamKeys&&FrameWorkSteamKeys.dismiss()')
        LOG.info("Steam's keyboard button: FrameWork's keyboard opened")
        return None

    async def native(self, message):
        """The panel stopped typing into Steam's field (`closed`) or couldn't show (`fallback`)."""
        state = message.get('state')
        if state == 'closed':
            await self.evaluate('window.FrameWorkSteamKeys&&FrameWorkSteamKeys.dismiss()')
            LOG.info("Steam field: FrameWork's keyboard closed, and Steam's field let go")
        elif state == 'fallback':
            await self.fallback('the keyboard panel could not show')

    async def fallback(self, reason):
        LOG.info("Steam field: Steam's keyboard instead (%s)", reason)
        await self.evaluate('window.FrameWorkSteamKeys&&FrameWorkSteamKeys.fallback()')

    def key(self, text):
        """A key from the panel for Steam's field; typed in order."""
        if not isinstance(text, str) or not 0 < len(text) <= 32:
            return
        if self.typist is None or self.typist.done():
            self.typist = asyncio.create_task(self._type())
        try:
            self.keys.put_nowait(text)
        except asyncio.QueueFull:
            LOG.warning('Steam field keyboard queue full')

    async def _type(self):
        while True:
            text = await self.keys.get()
            try:
                typed = await self.evaluate('window.FrameWorkSteamKeys?FrameWorkSteamKeys.key(' + json.dumps(text) + '):false')
            except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError) as exc:
                typed = False
                LOG.info('Steam field keyboard: %s', exc)
            if typed is not True:
                # Its field is gone (closed, or focus moved on): the panel closes rather than type into nothing.
                self.keys = asyncio.Queue(maxsize=QUEUE)
                LOG.info("Steam field keyboard: the field is gone, so it closed")
                await self.send_native({'type': 'steam_keyboard', 'on': False})

    async def stop(self):
        if self.typist:
            self.typist.cancel()
            await asyncio.gather(self.typist, return_exceptions=True)
            self.typist = None

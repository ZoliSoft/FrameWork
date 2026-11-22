"""Apply System-Wide: carry the FrameWork theme into Steam's and SteamVR's own UI pages.

Every headset surface Steam draws (dashboard, taskbar, menus, tooltips, footer, keyboard,
volume, notifications) is a steamwebhelper page, and SteamVR's settings, keyboard and
binding pages are vrwebhelper pages. FrameWork recolors their stylesheets in place with
modules/customization/system_theme.js and can restore Steam's exact colors at any time.
Nothing on disk is changed: a Steam restart always brings back the stock look.
"""
import asyncio
import colorsys
import hashlib
import json
import logging
from pathlib import Path

from .cdp import STEAM_PORT, STEAMVR_PORT, WebSocket, overlay_key, pages
from .customization import CLASSIC_COLORS

LOG = logging.getLogger('framework')
SOURCE = Path(__file__).resolve().parents[1] / 'modules' / 'customization' / 'system_theme.js'
STEAMVR_DASHBOARD = 'http://127.0.0.1:27062/dashboard/'
# A changed script re-applies everywhere, even with the same colors.
SOURCE_DIGEST = hashlib.sha256(SOURCE.read_bytes()).hexdigest()[:12]
REASSERT_SECONDS = 30   # re-check every page now and then, in case one reloaded
ON_INTERVAL, OFF_INTERVAL = 2, 15


def _hsl(color):
    r, g, b = (int(color[i:i + 2], 16) / 255 for i in (1, 3, 5))
    h, l, s = colorsys.rgb_to_hls(r, g, b)
    return [round(h * 360, 2), round(s, 4), round(l, 4)]


def theme_config(colors):
    """The recolor parameters for a theme's colors, or None for Steam's own look (Classic)."""
    if not colors or 'accent' not in colors and 'surface' not in colors:
        return None
    accent = colors.get('accent', CLASSIC_COLORS['accent'])
    surface = colors.get('surface', CLASSIC_COLORS['surface'])
    config = {'accent': _hsl(accent), 'surface': _hsl(surface),
              # The full palette, for the surfaces themed directly (neutral greys and white).
              'colors': {key: colors.get(key, CLASSIC_COLORS[key]) for key in
                         ('accent', 'blue', 'surface', 'surface-raised', 'control-hover', 'selected', 'inactive')}}
    config['hash'] = hashlib.sha256((json.dumps(config, sort_keys=True) + SOURCE_DIGEST).encode()).hexdigest()[:16]
    return config


def ui_pages(tabs, port):
    """Steam/SteamVR UI pages only: never stores, web pages, SharedJSContext or game pages."""
    found = []
    for tab in tabs if isinstance(tabs, list) else []:
        if not isinstance(tab, dict) or tab.get('type') != 'page' or not tab.get('webSocketDebuggerUrl'):
            continue
        if port == STEAM_PORT and str(overlay_key(tab) or '').startswith('valve.steam.gamepadui.'):
            found.append(tab)
        elif port == STEAMVR_PORT and str(tab.get('url', '')).startswith(STEAMVR_DASHBOARD):
            found.append(tab)
    return found


class SystemTheme:
    PORTS = (STEAM_PORT, STEAMVR_PORT)
    NAME = 'System theme'

    def __init__(self, source=SOURCE, list_pages=pages):
        self.source = Path(source).read_text('utf-8')
        self.list_pages = list_pages
        self.applied = {}      # (port, target id) -> theme hash applied there, or None for stock
        self.wanted = None     # theme_config(...) or None
        self.changed = asyncio.Event()
        self.last_checked = 0.0

    def want(self, config):
        if (config or {}).get('hash') != (self.wanted or {}).get('hash'):
            self.wanted = config
            self.changed.set()

    def status(self):
        hashes = list(self.applied.values())
        target = (self.wanted or {}).get('hash')
        return {'active': self.wanted is not None,
                'surfaces': sum(1 for value in hashes if value is not None and value == target)}

    async def evaluate(self, tab, port, config):
        ws = await WebSocket.connect_discovered(tab['webSocketDebuggerUrl'], port)
        try:
            await ws.send({'id': 1, 'method': 'Runtime.evaluate', 'params': {
                'expression': '(' + self.source + ')(' + json.dumps(config) + ')',
                'returnByValue': True}})
            while True:
                reply = await asyncio.wait_for(ws.recv(), timeout=6)
                if reply is None:
                    raise ConnectionError('Steam UI page closed')
                if reply.get('id') == 1:
                    result = reply.get('result') or {}
                    if reply.get('error') or result.get('exceptionDetails'):
                        raise RuntimeError('Steam UI page rejected the theme')
                    return (result.get('result') or {}).get('value')
        finally:
            await ws.close()

    def targets(self, tabs, port):
        """The pages on `port` this theme looks after."""
        return ui_pages(tabs, port)

    async def sync(self, now, force=False):
        """Bring every Steam/SteamVR UI page to the wanted theme (or stock)."""
        config = self.wanted
        target = (config or {}).get('hash')
        # Re-check settled pages only while themed; with the theme off, new pages need one visit.
        reassert = force or config is not None and now - self.last_checked >= REASSERT_SECONDS
        if reassert:
            self.last_checked = now
        seen = set()
        for port in self.PORTS:
            try:
                tabs = self.targets(await self.list_pages(port), port)
            except (OSError, ConnectionError, TimeoutError, ValueError) as exc:
                LOG.debug('%s: port %s unavailable: %s', self.NAME, port, exc)
                # Keep what we know about that port's pages; they may come back unchanged.
                seen.update(key for key in self.applied if key[0] == port)
                continue
            for tab in tabs:
                key = (port, tab.get('id') or tab['webSocketDebuggerUrl'])
                seen.add(key)
                # A page we have never seen is always visited once, even to restore stock:
                # it may still carry a theme from before a FrameWork restart.
                if key in self.applied and self.applied[key] == target and not reassert:
                    continue
                try:
                    await self.evaluate(tab, port, config)
                    self.applied[key] = target
                except (OSError, ConnectionError, TimeoutError, RuntimeError, ValueError) as exc:
                    LOG.debug('%s: %s not updated: %s', self.NAME, key, exc)
                    self.applied.pop(key, None)
        for key in set(self.applied) - seen:
            del self.applied[key]

    async def watch(self, stop):
        loop = asyncio.get_running_loop()
        while not stop.is_set():
            forced = self.changed.is_set()
            self.changed.clear()
            try:
                await self.sync(loop.time(), force=forced)
            except Exception:  # the watcher must never die
                LOG.exception('%s sync failed', self.NAME)
            interval = ON_INTERVAL if self.wanted else OFF_INTERVAL
            waiters = [asyncio.ensure_future(stop.wait()), asyncio.ensure_future(self.changed.wait())]
            try:
                await asyncio.wait(waiters, timeout=interval, return_when=asyncio.FIRST_COMPLETED)
            finally:
                for waiter in waiters:
                    waiter.cancel()

    async def restore(self, timeout=5):
        """Best effort on shutdown: give every themed page Steam's own colors back."""
        if not any(value is not None for value in self.applied.values()):
            return
        self.wanted = None
        try:
            await asyncio.wait_for(self.sync(0, force=True), timeout)
        except (TimeoutError, OSError, ConnectionError) as exc:
            LOG.warning('Could not restore Steam colors on exit: %s', exc)

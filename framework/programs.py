"""Programs from Steam's dashboard "+" menu (LAUNCH PROGRAM), as persistent launchers.

Steam builds that menu in its SharedJSContext page with
`SteamClient.Apps.ScanForInstalledNonSteamApps(true)` and launches an entry with
`SteamClient.Apps.LaunchNonSteamApp(entry.strCmdline)`. FrameWork does the same over the
existing loopback CDP port, evaluating only those two calls. A launch always uses the
command line Steam itself returned for that entry, never text from the panel.

A program is identified by its .desktop file (or its command line when it has none), so a
tile survives the app being closed and reopened, unlike a running window's gamescope ID.
"""
import asyncio
import json
import logging
import re
import time

from .cdp import WebSocket, pages

LOG = logging.getLogger('framework.programs')
PREFIX = 'program:'
MAX_PROGRAMS = 64
MAX_ICON = 60_000
REFRESH_SECONDS = 60
SCAN = """(async () => {
  const apps = await Promise.race([SteamClient.Apps.ScanForInstalledNonSteamApps(true),
    new Promise(resolve => setTimeout(() => resolve(null), 8000))]);
  if (!Array.isArray(apps)) return null;
  return JSON.stringify(apps.slice(0, 200).map(a => ({
    name: a.strAppName, cmdline: a.strCmdline, shortcut: a.strShortcutPath,
    icon: a.strIconDataBase64, format: a.strIconDataFormat})));
})()"""
# Steam's dashboard keeps one "frame" per taskbar item (window.vrFrameStore). Each frame
# carries Steam's own actions: focus_main_panel_action brings it forward, and the
# hover-menu "Close" action (icon enum 31) is what the taskbar's own Close runs. They are
# invoked through the frame's FocusMainPanel(), i.e. Steam's DashboardActionInvoked.
FRAME_ACTION = """(() => {
  const overlay = %s, close = %s;
  const store = window.vrFrameStore;
  // Overlay apps name their overlay in the tab icon; launched program windows may only
  // list it among the frame's overlay keys.
  const frames = (store && store.frames) || [];
  const frame = frames.find(f => f.tab && f.tab.icon && f.tab.icon.overlay === overlay) ||
    frames.find(f => Object.values(f.steamUIVROverlayKeysInPages || {}).includes(overlay));
  if (!frame) return 'missing';
  if (!close) {
    // Select the tab the way Steam's own taskbar does; FocusMainPanel only raises the
    // frame's panel and does not change the selected tab for program windows.
    const steamVR = (() => {
      if (window.__fwSteamVR) return window.__fwSteamVR;
      const chunks = window.webpackChunksteamui;
      if (!chunks || !frame.tab || frame.tab.tab_id === undefined) return null;
      let req = null;
      try { chunks.push([[Symbol('framework')], {}, r => { req = r; }]); } catch (e) { return null; }
      // The module cache is not exposed, so find the VR gamepad UI messenger by its source;
      // the taskbar has already loaded it, so requiring it returns the live instance.
      for (const id of Object.keys((req && req.m) || {})) {
        let exports;
        try {
          if (!Function.prototype.toString.call(req.m[id]).includes('m_SteamVR_ClientMethods')) continue;
          exports = req(id);
        } catch (e) { continue; }
        for (const value of Object.values(exports || {})) {
          try {
            if (value && value.SteamVR && typeof value.SteamVR.DashboardTabClicked === 'function')
              return (window.__fwSteamVR = value.SteamVR);
          } catch (e) {}
        }
      }
      return null;
    })();
    if (steamVR) {
      steamVR.DashboardTabClicked({tab_id: frame.tab.tab_id}).catch(() => frame.FocusMainPanel());
    } else {
      frame.FocusMainPanel();
    }
    return 'ok';
  }
  const hover = new Set(((frame.menu && frame.menu.items_for_tab_hover_menu) || []).map(i => i.action_id));
  const action = (frame.actionDefinitions || []).find(a => a.enabled !== false &&
    a.icon && a.icon.enum === 31 && hover.has(a.action_id));
  if (!action) return 'unsupported';
  frame.FocusMainPanel.call({m_info: {frame_actions: {focus_main_panel_action: action.action_id}}});
  return 'ok';
})()"""
OVERLAY_KEY = re.compile(r'^[A-Za-z0-9._:-]{1,240}$')
BASE64 = re.compile(r'^[A-Za-z0-9+/]+={0,2}$')
TITLE_SEPARATORS = (' - ', ' — ', ' – ', ': ')


def clean_programs(raw):
    """Validates Steam's scan result into [{key,label,icon,cmdline}] sorted like the menu."""
    programs, seen = [], set()
    if not isinstance(raw, list):
        return programs
    for item in raw:
        if not isinstance(item, dict):
            continue
        name, cmdline, shortcut = item.get('name'), item.get('cmdline'), item.get('shortcut')
        if (not isinstance(name, str) or not 1 <= len(name.strip()) <= 100 or
                not isinstance(cmdline, str) or not 1 <= len(cmdline) <= 4096 or
                any(ord(c) < 32 for c in cmdline)):
            continue
        ident = shortcut if isinstance(shortcut, str) and 1 <= len(shortcut) <= 400 and \
            not any(ord(c) < 32 for c in shortcut) else 'cmd:' + cmdline[:400]
        key = PREFIX + ident
        if key in seen:
            continue
        icon, data, fmt = '', item.get('icon'), item.get('format')
        if (isinstance(data, str) and fmt in ('png', 'jpg', 'jpeg') and
                0 < len(data) <= MAX_ICON and BASE64.match(data)):
            icon = 'data:image/%s;base64,%s' % ('png' if fmt == 'png' else 'jpeg', data)
        programs.append({'key': key, 'label': name.strip(), 'icon': icon, 'cmdline': cmdline})
        seen.add(key)
        if len(programs) >= MAX_PROGRAMS:
            break
    programs.sort(key=lambda p: p['label'].lower())
    return programs


def title_matches(title, name):
    """True when a window title belongs to the program called `name` ("New Tab - Chromium")."""
    if not isinstance(title, str) or not isinstance(name, str) or not name.strip():
        return False
    title, name = title.strip().lower(), name.strip().lower()
    if title == name:
        return True
    return any(title.endswith(sep + name) or title.startswith(name + sep) for sep in TITLE_SEPARATORS)


class Programs:
    def __init__(self):
        self.items = []
        self.refreshed = 0.0
        self.lock = asyncio.Lock()

    def public(self):
        return [{k: p[k] for k in ('key', 'label', 'icon')} for p in self.items]

    def get(self, key):
        return next((p for p in self.items if p['key'] == key), None)

    def match_window(self, title):
        """Program key for a running window title, if exactly one program claims it."""
        matches = [p['key'] for p in self.items if title_matches(title, p['label'])]
        return matches[0] if len(matches) == 1 else None

    async def _evaluate(self, expression):
        listed = await pages()
        target = [t for t in listed if isinstance(t, dict) and t.get('type') == 'page'
                  and t.get('title') == 'SharedJSContext' and t.get('webSocketDebuggerUrl')
                  and str(t.get('url', '')).startswith('https://steamloopback.host/')]
        if len(target) != 1:
            raise ConnectionError('Steam SharedJSContext page not found')
        ws = await WebSocket.connect_discovered(target[0]['webSocketDebuggerUrl'])
        try:
            await ws.send({'id': 1, 'method': 'Runtime.evaluate', 'params': {
                'expression': expression, 'returnByValue': True, 'awaitPromise': True}})
            while True:
                reply = await asyncio.wait_for(ws.recv(), 12)
                if reply is None:
                    raise ConnectionError('CDP connection closed')
                if isinstance(reply, dict) and reply.get('id') == 1:
                    result = reply.get('result') or {}
                    if reply.get('error') or result.get('exceptionDetails'):
                        raise RuntimeError('Steam program call failed')
                    return (result.get('result') or {}).get('value')
        finally:
            await ws.close()

    async def refresh(self, force=False):
        """Rescans Steam's program list; returns True when it changed."""
        async with self.lock:
            if not force and time.monotonic() - self.refreshed < REFRESH_SECONDS:
                return False
            try:
                raw = await self._evaluate(SCAN)
                items = clean_programs(json.loads(raw)) if isinstance(raw, str) else None
            except (OSError, ConnectionError, RuntimeError, TimeoutError, ValueError) as exc:
                LOG.debug('Program scan unavailable: %s', exc)
                return False
            self.refreshed = time.monotonic()
            if items is None or items == self.items:
                return False
            self.items = items
            return True

    async def launch(self, key):
        program = self.get(key)
        if not program:
            raise ValueError('Program is no longer in the Steam launch menu')
        await self._evaluate('SteamClient.Apps.LaunchNonSteamApp(' + json.dumps(program['cmdline']) + '),true')
        return True

    async def frame_action(self, overlay, close=False):
        """Focuses or closes a dashboard window through Steam's own frame actions."""
        if not isinstance(overlay, str) or not OVERLAY_KEY.match(overlay):
            raise ValueError('Invalid window')
        result = await self._evaluate(FRAME_ACTION % (json.dumps(overlay), 'true' if close else 'false'))
        if result == 'missing':
            raise ValueError('That window is no longer open')
        if result == 'unsupported':
            raise ValueError('Steam offers no Close action for this item')
        if result != 'ok':
            raise RuntimeError('Steam window action failed')
        return True

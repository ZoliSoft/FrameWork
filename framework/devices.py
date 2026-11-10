"""Bluetooth devices through Steam's own Bluetooth manager (the Quick Access Bluetooth tab).

Steam on the Frame owns Bluetooth (the Frame's own controllers are not Bluetooth devices:
they reach Steam over the headset's link, and Steam Input lists them, so they come from
Steam Input's controller list instead): its BluetoothManager service lists, pairs, connects and
forgets devices and answers pairing prompts, and its store counts discovery requests so a
scan started here never stops one Steam's own page started. FrameWork finds those objects in
Steam's loaded UI modules by what they do, not by build-specific module ids, and talks to
them through the SharedJSContext page like the program launcher does.
"""
import asyncio
import json
import re
import time

ACTIONS = ('pair', 'cancel_pair', 'connect', 'disconnect', 'forget')
METHODS = {'pair': 'Pair', 'cancel_pair': 'CancelPair', 'connect': 'Connect',
           'disconnect': 'Disconnect', 'forget': 'Forget'}
# Steam's EBluetoothDeviceType.
KINDS = {2: 'phone', 3: 'computer', 4: 'headset', 5: 'headphones', 6: 'speaker', 7: 'audio',
         8: 'mouse', 9: 'joystick', 10: 'gamepad', 11: 'keyboard'}
# bHaptics wearables advertise over Bluetooth LE under product names.
HAPTICS = ((re.compile(r'^(tactot|tactsuit)', re.I), 'haptic_vest'),
           (re.compile(r'^tactosy.*?(_|\b)h(\b|_)|^tactosyh', re.I), 'haptic_hands'),
           (re.compile(r'^tactosy.*?(_|\b)f(\b|_)|^tactosyf', re.I), 'haptic_feet'),
           (re.compile(r'^tactosy', re.I), 'haptic_arms'),
           (re.compile(r'^(tactal|tactvisor)', re.I), 'haptic_face'),
           (re.compile(r'^tactglove', re.I), 'haptic_glove'))
SIDE = re.compile(r'(?:[_\s-]|\b)(l|left|r|right)$', re.I)
# Friendly names for SteamVR controller types; anything else uses its model name.
VR_NAMES = {'frame_hmd': 'Steam Frame', 'frame_controller': 'Steam Frame Controller',
            'knuckles': 'Valve Index Controller', 'indexhmd': 'Valve Index',
            'vive_tracker': 'VIVE Tracker', 'vive_controller': 'VIVE Controller', 'vive': 'VIVE',
            'oculus_touch': 'Touch Controller'}
VR_CLASS_NAMES = {'headset': 'Headset', 'controller': 'Controller', 'tracker': 'Tracker',
                  'base_station': 'Base station'}
TRACKED_CACHE = 5          # seconds; the Devices page polls every 2 s
MAC = re.compile(r'^[0-9A-Fa-f]{2}(:[0-9A-Fa-f]{2}){5}$')
MAX_DEVICES = 40
MAX_CONTROLLERS = 8
SCAN_SECONDS = 60

LOCATE = r"""
  const bt = window.__fwDevices || (() => {
    let req = null;
    try { window.webpackChunksteamui.push([[Symbol('framework')], {}, r => { req = r; }]); } catch (e) {}
    if (!req || !req.m) return null;
    const found = {};
    for (const id of Object.keys(req.m)) {
      let src;
      try { src = Function.prototype.toString.call(req.m[id]); } catch (e) { continue; }
      const service = src.includes('BluetoothManager.GetState#1') && src.includes('RegisterForNotifyStateChanged');
      const store = src.includes('RequestDiscovery(){');
      const settings = src.includes('SteamClient.Settings.SetSetting(') && src.includes('clientSettings');
      const input = src.includes('SteamInputManager.GetControllerList#1');
      if (!service && !store && !settings && !input) continue;
      let exports;
      try { exports = req(id); } catch (e) { continue; }
      for (const value of Object.values(exports || {})) {
        try {
          if (service && value && typeof value.GetState === 'function' && typeof value.Pair === 'function')
            found.service = value;
          if (store && value && typeof value.RequestDiscovery === 'function') found.store = value;
          if (input && value && typeof value.GetControllerList === 'function' &&
              typeof value.RegisterForNotifyControllerListChanged === 'function') found.input = value;
          if (settings && typeof value === 'function' &&
              Function.prototype.toString.call(value).includes('SteamClient.Settings.SetSetting('))
            found.setSetting = value;
        } catch (e) {}
      }
    }
    return found.service || found.input ? (window.__fwDevices = found) : null;
  })();
"""

STATE = """(async () => {
%s
  // Controllers first: they are listed whether or not Bluetooth is on or available.
  let controllers = [];
  try {
    const list = bt && bt.input ? await bt.input.GetControllerList({}) : null;
    if (list && list.BSuccess()) controllers = JSON.parse(JSON.stringify(list.Body().toObject().controllers || [],
      (k, v) => typeof v === 'bigint' ? String(v) : v));
  } catch (e) {}
  if (!bt || !bt.service) return JSON.stringify({available: false, controllers});
  const reply = await bt.service.GetState({});
  if (!reply.BSuccess()) return JSON.stringify({available: false, controllers});
  const state = reply.Body().toObject();
  const scanning = !!window.__fwBtScan;
  // Paired devices always; nearby ones only while scanning, minus those Steam itself hides.
  const listed = (state.devices || []).filter(d => d.is_paired || d.is_connected ||
    (state.is_discovering && !d.should_hide_hint)).slice(0, %d);
  const devices = await Promise.all(listed.map(async d => {
    try {
      const details = await bt.service.GetDeviceDetails({id: d.id});
      return details.BSuccess() ? Object.assign({}, d, details.Body().toObject().device) : d;
    } catch (e) { return d; }
  }));
  return JSON.stringify({available: !!state.is_service_available, enabled: !!state.is_enabled,
    discovering: !!state.is_discovering, scanning, devices, controllers});
})()""" % (LOCATE, MAX_DEVICES)

ACT = """(async () => {
%s
  if (!bt || !bt.service) return 'unavailable';
  const reply = await bt.service[%%s]({device: %%d});
  return reply.BSuccess() ? 'ok' : 'failed:' + reply.GetEResult();
})()""" % LOCATE

SCAN = """(() => {
%s
  if (!bt || !bt.store) return 'unavailable';
  const on = %%s;
  clearTimeout(window.__fwBtScanTimer);
  if (window.__fwBtScan) { try { window.__fwBtScan(); } catch (e) {} window.__fwBtScan = null; }
  if (on) {
    window.__fwBtScan = bt.store.RequestDiscovery();
    // A forgotten scan still ends: discovery drains the battery and crowds the radio.
    window.__fwBtScanTimer = setTimeout(() => {
      if (window.__fwBtScan) { try { window.__fwBtScan(); } catch (e) {} window.__fwBtScan = null; }
    }, %d);
  }
  return 'ok';
})()""" % (LOCATE, SCAN_SECONDS * 1000)

ENABLE = """(() => {
%s
  if (!bt || !bt.setSetting) return 'unavailable';
  bt.setSetting('system_bluetooth_enabled', %%s);
  return 'ok';
})()""" % LOCATE


def _int(value, low, high):
    return value if isinstance(value, int) and not isinstance(value, bool) and low <= value <= high else None


def clean_device(raw):
    if not isinstance(raw, dict):
        return None
    device_id = _int(raw.get('id'), 0, 2 ** 32 - 1)
    if device_id is None:
        return None
    mac = raw.get('mac') if isinstance(raw.get('mac'), str) and MAC.match(raw.get('mac')) else ''
    name = raw.get('name') if isinstance(raw.get('name'), str) else ''
    name = ' '.join(name.split())[:64] or mac or 'Unknown device'
    battery = _int(raw.get('battery_percent'), 0, 100)
    strength = _int(raw.get('strength_raw'), -127, 20)
    kind, side = KINDS.get(raw.get('etype'), 'other'), None
    haptic = next((k for pattern, k in HAPTICS if pattern.search(name)), None)
    if haptic:
        kind = haptic
        match = SIDE.search(name)
        side = ('left' if match.group(1).lower().startswith('l') else 'right') if match else None
    return {'id': device_id, 'name': name, 'mac': mac, 'kind': kind, 'side': side,
            'paired': raw.get('is_paired') is True, 'connected': raw.get('is_connected') is True,
            'pairing': raw.get('is_pairing') is True, 'busy': raw.get('operation_in_progress') is True,
            'battery': battery, 'signal': strength if strength not in (None, 0) else None}


def _mac_text(value):
    if isinstance(value, list) and len(value) == 6 and all(_int(b, 0, 255) is not None for b in value):
        return ':'.join('%02X' % b for b in value)
    return value.upper() if isinstance(value, str) and MAC.match(value) else ''


def clean_controller(raw):
    """A Steam Input controller."""
    if not isinstance(raw, dict):
        return None
    index = _int(raw.get('controller_index'), 0, 255)
    if index is None:
        return None
    name = raw.get('name') if isinstance(raw.get('name'), str) else ''
    return {'id': 'input-%d' % index, 'name': ' '.join(name.split())[:64] or 'Controller', 'kind': 'gamepad',
            'side': None, 'source': 'input', 'connected': True, 'battery': _int(raw.get('battery_level'), 0, 100),
            'charging': raw.get('is_charging') is True, 'bluetooth': raw.get('is_bluetooth') is True,
            'mac': _mac_text(raw.get('mac_addr')),
            'frame_virtual': raw.get('serial_number') == 'SteamFrameVirtual'}


def clean_tracked_device(item):
    """A device from vrsettings.clean_tracked (SteamVR on the Frame or the PC) for the list."""
    name = VR_NAMES.get(item['type']) or item['model'] or VR_CLASS_NAMES[item['class']]
    return {'id': 'vr-%s-%s' % (item['source'], item['serial'] or name), 'name': name,
            'kind': 'vr_' + item['class'], 'side': item['side'], 'source': 'pc' if item['source'] == 'pc' else 'frame',
            'connected': item['connected'], 'battery': item['battery'], 'charging': item['charging'],
            'power': item.get('power') if isinstance(item.get('power'), str) else None,
            'serial': item['serial'], 'frame_controller': item['type'] == 'frame_controller'}


def vr_list(tracked, controllers, paired):
    """VR devices and controllers, each once: SteamVR's per-device view first (the Frame's own,
    then devices only the PC sees, such as trackers plugged into it), then Steam Input controllers
    SteamVR and Bluetooth do not already list."""
    seen, out = set(), []
    for item in tracked:
        device = clean_tracked_device(item)
        key = device['serial'] or device['id']
        if key in seen:
            continue
        seen.add(key)
        out.append(device)
    frame_hands = any(d['frame_controller'] for d in out)
    by_mac = {d['mac']: d for d in paired if d['mac']}
    for controller in controllers:
        if controller['frame_virtual'] and frame_hands:
            continue  # Steam Input's combined entry for the two hands SteamVR already lists
        if controller['mac'] in by_mac:
            held = by_mac[controller['mac']]
            if held['battery'] is None:
                held['battery'] = controller['battery']
            continue  # shown once, under My devices, where it can be connected or forgotten
        out.append(controller)
    order = {'vr_headset': 0, 'vr_controller': 1, 'gamepad': 2, 'vr_tracker': 3, 'vr_base_station': 4}
    out.sort(key=lambda d: (order.get(d['kind'], 5), not d['connected'], d['name'].lower(),
                            {'left': 0, 'right': 1}.get(d['side'], 2)))
    for device in out:
        for key in ('serial', 'frame_controller', 'frame_virtual', 'bluetooth', 'mac'):
            device.pop(key, None)
    return out


def _unnamed(device):
    return device['name'] == device['mac'] or device['name'] == 'Unknown device'


def _dedupe(devices):
    """One entry per device. Nearby devices advertise under rotating addresses, so a name
    (with its type) identifies them better than an address; the strongest signal wins."""
    best = {}
    for device in devices:
        key = device['mac'] or device['id'] if _unnamed(device) else (device['name'].lower(), device['kind'])
        held = best.get(key)
        if held is None or (device['signal'] or -127) > (held['signal'] or -127):
            best[key] = device
    return list(best.values())


def clean_state(raw, tracked=()):
    raw = raw if isinstance(raw, dict) else {}
    controllers = [c for c in map(clean_controller, raw.get('controllers') or []) if c][:MAX_CONTROLLERS]
    if not raw.get('available'):
        return {'available': False, 'vr': vr_list(tracked, controllers, [])}
    devices = [d for d in map(clean_device, raw.get('devices') or []) if d][:MAX_DEVICES]
    paired = sorted((d for d in devices if d['paired']), key=lambda d: (not d['connected'], d['name'].lower()))
    # Only devices heard right now: Steam keeps ones no longer in range with no signal reading.
    nearby = sorted(_dedupe(d for d in devices if not d['paired'] and (d['signal'] is not None or d['pairing'])),
                    key=lambda d: (_unnamed(d), -(d['signal'] or -127), d['name'].lower()))
    return {'available': True, 'enabled': raw.get('enabled') is True,
            'scanning': raw.get('scanning') is True and raw.get('discovering') is True,
            'paired': paired, 'nearby': nearby, 'vr': vr_list(tracked, controllers, paired)}


class Devices:
    def __init__(self, evaluate, sources=(), clock=time.monotonic):
        self._evaluate = evaluate  # async (expression) -> value, in Steam's SharedJSContext
        # [(name, blocking () -> clean tracked list)]: SteamVR on the Frame, then on the PC.
        self.sources = list(sources)
        self.clock = clock
        self._tracked = {}

    async def tracked(self):
        out = []
        for name, read in self.sources:
            at, items = self._tracked.get(name, (None, []))
            if at is None or self.clock() - at > TRACKED_CACHE:
                try:
                    items = await asyncio.to_thread(read)
                except Exception:  # an unreachable SteamVR or PC only hides its devices
                    items = []
                self._tracked[name] = (self.clock(), items)
            out.extend(items)
        return out

    async def state(self, tracked=True):
        raw = await self._evaluate(STATE)
        tracked = await self.tracked() if tracked else []
        try:
            return clean_state(json.loads(raw) if isinstance(raw, str) else None, tracked)
        except ValueError:
            return clean_state(None, tracked)

    @staticmethod
    def _check(result):
        if result == 'unavailable':
            raise ValueError('Steam Bluetooth is unavailable')
        if result != 'ok':
            raise ValueError('Steam could not complete that Bluetooth action')

    async def act(self, action, device_id):
        if action not in ACTIONS:
            raise ValueError('Invalid Bluetooth action')
        if _int(device_id, 0, 2 ** 32 - 1) is None:
            raise ValueError('Invalid device')
        self._check(await self._evaluate(ACT % (json.dumps(METHODS[action]), device_id)))

    async def scan(self, enabled):
        if not isinstance(enabled, bool):
            raise ValueError('Invalid scan setting')
        self._check(await self._evaluate(SCAN % ('true' if enabled else 'false')))

    async def set_enabled(self, enabled):
        if not isinstance(enabled, bool):
            raise ValueError('Invalid Bluetooth setting')
        self._check(await self._evaluate(ENABLE % ('true' if enabled else 'false')))

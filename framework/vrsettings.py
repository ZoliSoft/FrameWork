"""SteamVR settings through OpenVR's IVRSettings, in a short-lived child process.

Used for the Frame's own SteamVR settings (eye tracking, foveated sharpening). The same
helper is embedded in pc/framework_pc.py for the PC's VR Link settings, which must stay a
single standalone file. Only settings in an explicit allowlist are ever read or written, and
the running vrserver applies and saves them exactly as SteamVR's own settings pages do.

Standalone: standard library only, no package imports, so it can run as `python3 -I file`.
A fault inside SteamVR's library ends the child process, never the caller.
"""
import ctypes
import glob
import json
import os
import platform
import subprocess
import sys

VR_BACKGROUND = 3          # EVRApplicationType: never starts SteamVR; fails when it is not running
SETTINGS_TABLE = b'FnTable:IVRSettings_003'
# IVRSettings_003 function table: SetBool, SetInt32, SetFloat at 1-3; GetBool, GetInt32, GetFloat at 5-7.
SETTERS = {'bool': (1, ctypes.c_bool), 'int': (2, ctypes.c_int32), 'float': (3, ctypes.c_float)}
GETTERS = {'bool': (5, ctypes.c_bool), 'int': (6, ctypes.c_int32), 'float': (7, ctypes.c_float)}
NOT_SET = 5                # EVRSettingsError_UnsetSettingHasNoDefault
SYSTEM_TABLE = b'FnTable:IVRSystem_022'
# IVRSystem_022 function table entries used to list tracked devices.
ROLE_FN, CLASS_FN, CONNECTED_FN, BOOL_FN, FLOAT_FN, STRING_FN = 18, 19, 20, 21, 22, 27
MAX_TRACKED = 64
# ETrackedDeviceClass -> kind; display redirects (5) are not devices a person handles.
DEVICE_CLASSES = {1: 'headset', 2: 'controller', 3: 'tracker', 4: 'base_station'}
# ETrackedDeviceProperty
PROP_MODEL, PROP_SERIAL, PROP_MAKER, PROP_CONTROLLER_TYPE = 1001, 1002, 1005, 7000
PROP_CHARGING, PROP_BATTERY, PROP_HAS_BATTERY = 1011, 1012, 1026


def library():
    arch = 'linuxarm64' if platform.machine() in ('aarch64', 'arm64') else 'linux64'
    home = os.path.expanduser('~')
    candidates = ['/opt/steamvr/bin/%s/libopenvr_api.so' % arch,
                  home + '/.local/share/Steam/steamapps/common/SteamVR/bin/%s/libopenvr_api.so' % arch,
                  *glob.glob(home + '/.local/share/Steam/ubuntu12_64/libopenvr_api.so')]
    return next((path for path in candidates if os.path.isfile(path)), None)


def _open(table_name, path=None):
    """(lib, function table) for a running SteamVR; the caller shuts the library down."""
    path = path or library()
    if not path:
        raise RuntimeError('SteamVR is not installed')
    lib = ctypes.CDLL(path)
    err = ctypes.c_int(0)
    lib.VR_InitInternal2.restype = ctypes.c_uint32
    lib.VR_InitInternal2.argtypes = [ctypes.POINTER(ctypes.c_int), ctypes.c_int, ctypes.c_char_p]
    lib.VR_InitInternal2(ctypes.byref(err), VR_BACKGROUND, None)
    if err.value:
        raise RuntimeError('SteamVR is not running')
    lib.VR_GetGenericInterface.restype = ctypes.c_void_p
    lib.VR_GetGenericInterface.argtypes = [ctypes.c_char_p, ctypes.POINTER(ctypes.c_int)]
    table = lib.VR_GetGenericInterface(table_name, ctypes.byref(err))
    if not table or err.value:
        lib.VR_ShutdownInternal()
        raise RuntimeError('SteamVR interface is unavailable')
    return lib, ctypes.cast(table, ctypes.POINTER(ctypes.c_void_p))


def direct(ops, path=None):
    """[[section, key, type, value|None], ...] -> [{'value': v} | {'error': msg}], in this process."""
    lib, fns = _open(SETTINGS_TABLE, path)
    try:
        errp = ctypes.POINTER(ctypes.c_int)
        results = []
        for section, key, kind, value in ops:
            status = ctypes.c_int(0)
            sec, name = section.encode(), key.encode()
            if value is not None:
                index, ctype = SETTERS[kind]
                ctypes.CFUNCTYPE(None, ctypes.c_char_p, ctypes.c_char_p, ctype, errp)(fns[index])(
                    sec, name, value, ctypes.byref(status))
                if status.value:
                    results.append({'error': 'SteamVR refused the setting (%d)' % status.value})
                    continue
            index, ctype = GETTERS[kind]
            got = ctypes.CFUNCTYPE(ctype, ctypes.c_char_p, ctypes.c_char_p, errp)(fns[index])(
                sec, name, ctypes.byref(status))
            if status.value == NOT_SET:
                results.append({'value': None})
            elif status.value:
                results.append({'error': 'SteamVR could not read the setting (%d)' % status.value})
            else:
                results.append({'value': round(got, 3) if kind == 'float' else got})
        return results
    finally:
        lib.VR_ShutdownInternal()


def tracked_direct(path=None):
    """SteamVR's tracked devices: headset, controllers, trackers and base stations, in this process."""
    lib, fns = _open(SYSTEM_TABLE, path)
    try:
        errp = ctypes.POINTER(ctypes.c_int)
        u32 = ctypes.c_uint32
        role = ctypes.CFUNCTYPE(ctypes.c_int, u32)(fns[ROLE_FN])
        klass = ctypes.CFUNCTYPE(ctypes.c_int, u32)(fns[CLASS_FN])
        connected = ctypes.CFUNCTYPE(ctypes.c_bool, u32)(fns[CONNECTED_FN])
        get_bool = ctypes.CFUNCTYPE(ctypes.c_bool, u32, ctypes.c_int, errp)(fns[BOOL_FN])
        get_float = ctypes.CFUNCTYPE(ctypes.c_float, u32, ctypes.c_int, errp)(fns[FLOAT_FN])
        get_string = ctypes.CFUNCTYPE(u32, u32, ctypes.c_int, ctypes.c_char_p, u32, errp)(fns[STRING_FN])

        def text(index, prop):
            buf, status = ctypes.create_string_buffer(128), ctypes.c_int(0)
            get_string(index, prop, buf, 128, ctypes.byref(status))
            return '' if status.value else buf.value.decode('utf-8', 'replace')

        def flag(index, prop):
            status = ctypes.c_int(0)
            value = get_bool(index, prop, ctypes.byref(status))
            return None if status.value else bool(value)

        # The table layout is fixed per interface version; the headset is always device 0,
        # so anything else means this is not the layout we expect and nothing is trusted.
        if klass(0) != 1 or not text(0, PROP_MODEL):
            raise RuntimeError('SteamVR device list is unavailable')
        devices = []
        for index in range(MAX_TRACKED):
            kind = DEVICE_CLASSES.get(klass(index))
            if not kind:
                continue
            battery = None
            if flag(index, PROP_HAS_BATTERY):
                status = ctypes.c_int(0)
                level = get_float(index, PROP_BATTERY, ctypes.byref(status))
                battery = None if status.value else round(level * 100)
            devices.append({'index': index, 'class': kind, 'connected': bool(connected(index)),
                            'role': role(index), 'model': text(index, PROP_MODEL),
                            'serial': text(index, PROP_SERIAL), 'maker': text(index, PROP_MAKER),
                            'type': text(index, PROP_CONTROLLER_TYPE),
                            'battery': battery, 'charging': flag(index, PROP_CHARGING) is True})
        return devices
    finally:
        lib.VR_ShutdownInternal()


def _child(args, run, script):
    cmd = [sys.executable, '-I', script or os.path.abspath(__file__), *args]
    try:
        out = run(cmd, capture_output=True, text=True, timeout=15)
        reply = json.loads(out.stdout.strip().splitlines()[-1])
    except (OSError, subprocess.SubprocessError, ValueError, IndexError):
        raise RuntimeError('SteamVR did not answer')
    if isinstance(reply, dict) and 'error' in reply:
        raise RuntimeError(str(reply['error'])[:120])
    if not isinstance(reply, list):
        raise RuntimeError('SteamVR did not answer')
    return reply


def call(ops, run=subprocess.run, script=None):
    """direct() in a child process; raises RuntimeError when SteamVR cannot answer."""
    reply = _child(['--vr-settings', json.dumps(ops)], run, script)
    if len(reply) != len(ops):
        raise RuntimeError('SteamVR did not answer')
    return reply


def tracked(run=subprocess.run, script=None):
    """tracked_direct() in a child process; raises RuntimeError when SteamVR cannot answer."""
    return _child(['--vr-devices'], run, script)


def child_main(argv):
    try:
        print(json.dumps(tracked_direct() if argv[0] == '--vr-devices' else direct(json.loads(argv[1]))))
    except (RuntimeError, OSError, ValueError, KeyError, TypeError, IndexError) as exc:
        print(json.dumps({'error': str(exc)}))


def clean_tracked(raw, source):
    """Tracked devices from SteamVR (on the Frame or the PC), checked and labelled."""
    out = []
    for item in raw if isinstance(raw, list) else []:
        if not isinstance(item, dict) or item.get('class') not in DEVICE_CLASSES.values():
            continue
        string = lambda key: ' '.join(str(item.get(key) or '').split())[:64]
        battery = item.get('battery')
        battery = battery if isinstance(battery, int) and not isinstance(battery, bool) and 0 <= battery <= 100 else None
        role = item.get('role')
        out.append({'class': item['class'], 'connected': item.get('connected') is True,
                    'side': {1: 'left', 2: 'right'}.get(role) if isinstance(role, int) else None,
                    'model': string('model'), 'serial': string('serial'), 'maker': string('maker'),
                    'type': string('type'), 'battery': battery, 'charging': item.get('charging') is True,
                    'source': source})
    return out[:MAX_TRACKED]


# The Frame's own SteamVR settings: eye tracking happens on the headset, and foveated
# sharpening and its debug highlight run in the Frame's compositor.
# name: (section, key, kind, default, low, high)
FRAME_SETTINGS = {
    'foveated_sharpening': ('steamvr', 'sharpening', 'bool', True, None, None),
    'highlight_foveated': ('steamvr', 'highlightFoveatedArea', 'int', 0, 0, 2),
    'eye_tracking': ('steamvr', 'allowEyeTracking', 'bool', True, None, None),
    'dominant_eye': ('steamvr', 'dominantEye', 'int', 1, 0, 1),
    'dominant_eye_only': ('steamvr', 'eyeTrackingDominantEyeOnly', 'bool', False, None, None),
}
# Customization: Room View (passthrough) tint and the Chaperone boundary, as SteamVR's own
# settings pages write them. SteamVR picks the tint itself while the content-aware switch is on.
APPEARANCE_SETTINGS = {
    'passthrough_auto_tint': ('steamvr', 'contentAwareRoomviewMonochromeTint', 'bool', True, None, None),
    'passthrough_hue': ('camera', 'monochromeTintHue', 'float', 0.67, 0.0, 1.0),
    'chaperone_style': ('collisionBounds', 'CollisionBoundsStyle', 'int', 0, 0, 4),
    'chaperone_red': ('collisionBounds', 'CollisionBoundsColorGammaR', 'int', 0, 0, 255),
    'chaperone_green': ('collisionBounds', 'CollisionBoundsColorGammaG', 'int', 255, 0, 255),
    'chaperone_blue': ('collisionBounds', 'CollisionBoundsColorGammaB', 'int', 255, 0, 255),
    'chaperone_opacity': ('collisionBounds', 'CollisionBoundsColorGammaA', 'int', 153, 30, 255),
    'chaperone_floor': ('collisionBounds', 'CollisionBoundsGroundPerimeterOn', 'bool', False, None, None),
    'chaperone_distance': ('collisionBounds', 'CollisionBoundsFadeDistance', 'float', 0.7, 0.2, 2.0),
    'chaperone_height': ('collisionBounds', 'CollisionBoundsWallHeight', 'float', 2.4, 1.0, 4.0),
}
# Settings the PC companion owns (VR Link on the PC); the Frame only forwards these names.
PC_SETTING_NAMES = ('multilink', 'foveated_angle', 'encode_sharpening', 'encode_sharpening_strength',
                    'share_eye_tracking', 'osc', 'osc_face')
# Settings that only act on a PC stream: shown as configured at all times, changeable only while
# streaming. The Frame's own eye-tracking settings (eye_tracking, dominant_eye...) are not here.
STREAMING_SETTINGS = frozenset(('multilink', 'foveated_angle', 'foveated_sharpening', 'encode_sharpening',
                                'encode_sharpening_strength', 'highlight_foveated', 'share_eye_tracking',
                                'osc', 'osc_face'))


class Catalog:
    """An allowlist {name: (section, key, kind, default, low, high)} of settings one side owns."""

    def __init__(self, entries, call=call):
        self.entries = entries
        self.call = call

    def validate(self, name, value):
        if name not in self.entries:
            raise ValueError('Unknown setting')
        _, _, kind, _, low, high = self.entries[name]
        if kind == 'bool':
            if not isinstance(value, bool):
                raise ValueError('Setting must be on or off')
            return value
        if isinstance(value, bool) or not isinstance(value, (int, float)):
            raise ValueError('Setting must be a number')
        if kind == 'int' and value != int(value):
            raise ValueError('Setting must be a whole number')
        if not low <= value <= high:
            raise ValueError('Setting is out of range')
        return int(value) if kind == 'int' else round(float(value), 3)

    def read(self):
        """{name: value}; raises RuntimeError when SteamVR is not running."""
        names = list(self.entries)
        replies = self.call([[*self.entries[n][:3], None] for n in names])
        values = {}
        for name, reply in zip(names, replies):
            value = reply.get('value') if isinstance(reply, dict) else None
            values[name] = self.entries[name][3] if value is None else value
        return values

    def write(self, name, value):
        value = self.validate(name, value)
        reply = self.call([[*self.entries[name][:3], value]])[0]
        if 'error' in reply:
            raise RuntimeError(reply['error'])
        return reply.get('value')


if __name__ == '__main__':
    if (sys.argv[1:2] == ['--vr-settings'] and len(sys.argv) == 3) or sys.argv[1:] == ['--vr-devices']:
        child_main(sys.argv[1:])

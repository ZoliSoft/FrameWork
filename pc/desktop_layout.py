"""Where the PC's displays sit on its desktop, as KDE Plasma's and Windows' display settings arrange them.

The PC app's Systems → Monitors arranges them by dragging (the shared page, 12-monitors.js): which
display is beside which decides where the pointer crosses from one to the next, physical monitors
and FrameWork's virtual ones alike. Linux asks KDE through kscreen-doctor; Windows through
ChangeDisplaySettingsEx. Nothing here needs SteamVR or the Frame.

Standard library only.
"""
import json
import os
import subprocess

import hostos

LIMIT = 1 << 16          # positions stay within this of the desktop's origin
NOT_KDE = ('FrameWork arranges displays through KDE Plasma’s display settings (kscreen-doctor), '
           'which this desktop does not have. Arrange them in your desktop’s own display settings.')


def read():
    """{'available': bool, 'system': 'kde'|'windows', 'note': str, 'displays': [display, …]}.

    A display: {'id', 'name', 'kind': 'physical'|'virtual', 'x', 'y', 'width', 'height' (the desktop's
    units: logical pixels on KDE, pixels on Windows), 'pixels': [w, h], 'primary': bool}.
    """
    system = 'windows' if hostos.WINDOWS else 'kde'
    try:
        displays = _windows_read() if hostos.WINDOWS else _kde_read()
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        return {'available': False, 'system': system, 'note': _reason(exc), 'displays': []}
    return {'available': True, 'system': system, 'note': '', 'displays': displays}


def arrange(change):
    """Moves the displays to `change` ({'displays': [{'id', 'x', 'y'}, …]}, every display once).

    The layout is checked first (no display over another, all of them joined edge to edge) and
    moved to the desktop's origin as the system keeps it; then read() as it is afterwards.
    """
    current = read()
    if not current['available']:
        raise ValueError(current['note'])
    wanted = _positions(change)
    placed = plan(current['displays'], wanted, current['system'])
    moved = {i: p for i, p in placed.items()
             if p != next([d['x'], d['y']] for d in current['displays'] if d['id'] == i)}
    if moved:
        (_windows_move if hostos.WINDOWS else _kde_move)(moved)
    return read()


def _positions(change):
    items = change.get('displays') if isinstance(change, dict) and set(change) == {'displays'} else None
    if not isinstance(items, list) or not 0 < len(items) <= 16:
        raise ValueError('Invalid display arrangement')
    wanted = {}
    for item in items:
        if (not isinstance(item, dict) or set(item) != {'id', 'x', 'y'} or not isinstance(item['id'], str)
                or any(type(item[k]) is not int or abs(item[k]) > LIMIT for k in ('x', 'y')) or item['id'] in wanted):
            raise ValueError('Invalid display arrangement')
        wanted[item['id']] = [item['x'], item['y']]
    return wanted


def plan(displays, wanted, system):
    """`wanted` ({id: [x, y]}) checked against `displays`, and moved to the origin: KDE's desktop
    starts at its top left display, Windows' at its primary display's top left."""
    sizes = {d['id']: (d['width'], d['height']) for d in displays}
    if set(wanted) != set(sizes):
        raise ValueError('The displays changed; arrange them again')
    rects = {i: (x, y, x + sizes[i][0], y + sizes[i][1]) for i, (x, y) in wanted.items()}
    ids = list(rects)
    for n, a in enumerate(ids):
        for b in ids[n + 1:]:
            if _overlap(rects[a], rects[b]):
                raise ValueError('Displays cannot overlap')
    joined, todo = {ids[0]}, [ids[0]]
    while todo:
        a = todo.pop()
        for b in ids:
            if b not in joined and _touch(rects[a], rects[b]):
                joined.add(b)
                todo.append(b)
    if len(joined) != len(ids):
        raise ValueError('Every display has to touch another along an edge')
    primary = next((d['id'] for d in displays if d.get('primary')), None)
    if system == 'windows' and primary in wanted:
        ox, oy = wanted[primary]
    else:
        ox, oy = min(p[0] for p in wanted.values()), min(p[1] for p in wanted.values())
    return {i: [x - ox, y - oy] for i, (x, y) in wanted.items()}


def _overlap(a, b):
    return min(a[2], b[2]) > max(a[0], b[0]) and min(a[3], b[3]) > max(a[1], b[1])


def _touch(a, b):
    """Side by side (or one above the other), sharing some of an edge."""
    beside = (a[2] == b[0] or b[2] == a[0]) and min(a[3], b[3]) > max(a[1], b[1])
    stacked = (a[3] == b[1] or b[3] == a[1]) and min(a[2], b[2]) > max(a[0], b[0])
    return beside or stacked


def _reason(exc):
    if isinstance(exc, FileNotFoundError):
        return NOT_KDE
    if isinstance(exc, subprocess.CalledProcessError):
        detail = (exc.stderr or exc.stdout or '').strip().splitlines()
        return 'KDE’s display settings refused: ' + (detail[-1][:160] if detail else 'no reason given')
    if isinstance(exc, subprocess.TimeoutExpired):
        return 'KDE’s display settings did not answer'
    return str(exc)[:200] or type(exc).__name__


# ---- KDE Plasma: kscreen-doctor ----

def _kde_env():
    """kscreen-doctor is a Qt program that has to talk to KWin: never the platform this one was
    started with (QT_QPA_PLATFORM=offscreen showed it no outputs)."""
    return {k: v for k, v in os.environ.items() if k not in ('QT_QPA_PLATFORM', 'QT_PLUGIN_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH')}


def _kde_read():
    result = subprocess.run(['kscreen-doctor', '-j'], capture_output=True, text=True, timeout=5, check=True, env=_kde_env())
    return kde_displays(json.loads(result.stdout))


def kde_displays(report):
    """kscreen-doctor -j's enabled outputs as displays. Positions are logical (as KWin keeps them);
    sizes the current mode's, over the scale and turned with the output."""
    displays = []
    for out in report.get('outputs', []) if isinstance(report, dict) else []:
        if not isinstance(out, dict) or not out.get('connected') or not out.get('enabled'):
            continue
        pos, size = out.get('pos') or {}, out.get('size') or {}
        if type(out.get('id')) is not int or not all(type(v) is int for v in (pos.get('x'), pos.get('y'))):
            continue
        w, h = size.get('width'), size.get('height')
        if not all(type(v) is int and v > 0 for v in (w, h)):
            continue
        scale = out.get('scale') if isinstance(out.get('scale'), (int, float)) and out.get('scale') > 0 else 1
        if out.get('rotation') in (2, 8):  # a quarter turn either way
            w, h = h, w
        name = str(out.get('name') or out['id'])
        displays.append({'id': str(out['id']), 'name': name,
                         'kind': 'virtual' if name.lower().startswith('virtual') else 'physical',
                         'x': pos['x'], 'y': pos['y'], 'width': round(w / scale), 'height': round(h / scale),
                         'pixels': [w, h], 'primary': out.get('priority') == 1})
    return displays


def _kde_move(moved):
    args = [f'output.{int(i)}.position.{x},{y}' for i, (x, y) in moved.items()]
    subprocess.run(['kscreen-doctor', *args], capture_output=True, text=True, timeout=15, check=True, env=_kde_env())


# ---- Windows: EnumDisplaySettingsEx / ChangeDisplaySettingsEx ----

ATTACHED, PRIMARY = 0x1, 0x4
DM_POSITION, CDS_UPDATEREGISTRY, CDS_NORESET = 0x20, 0x1, 0x10000000
ENUM_CURRENT_SETTINGS = 0xFFFFFFFF
CHANGE_ERRORS = {-1: 'Windows could not change the display', -2: 'the display does not support this',
                 -3: 'Windows could not save the arrangement', -4: 'Windows refused the flags', -5: 'Windows refused the settings',
                 -6: 'Windows refused the arrangement', 1: 'Windows needs a restart for this'}


def _win32():
    import ctypes
    from ctypes import wintypes

    class DisplayDevice(ctypes.Structure):
        _fields_ = [('cb', wintypes.DWORD), ('DeviceName', wintypes.WCHAR * 32), ('DeviceString', wintypes.WCHAR * 128),
                    ('StateFlags', wintypes.DWORD), ('DeviceID', wintypes.WCHAR * 128), ('DeviceKey', wintypes.WCHAR * 128)]

    class DevMode(ctypes.Structure):
        # DEVMODEW with its display part of the union (dmPosition, dmDisplayOrientation, …): 220 bytes.
        _fields_ = [('dmDeviceName', wintypes.WCHAR * 32), ('dmSpecVersion', wintypes.WORD), ('dmDriverVersion', wintypes.WORD),
                    ('dmSize', wintypes.WORD), ('dmDriverExtra', wintypes.WORD), ('dmFields', wintypes.DWORD),
                    ('dmPositionX', wintypes.LONG), ('dmPositionY', wintypes.LONG), ('dmDisplayOrientation', wintypes.DWORD),
                    ('dmDisplayFixedOutput', wintypes.DWORD), ('dmColor', ctypes.c_short), ('dmDuplex', ctypes.c_short),
                    ('dmYResolution', ctypes.c_short), ('dmTTOption', ctypes.c_short), ('dmCollate', ctypes.c_short),
                    ('dmFormName', wintypes.WCHAR * 32), ('dmLogPixels', wintypes.WORD), ('dmBitsPerPel', wintypes.DWORD),
                    ('dmPelsWidth', wintypes.DWORD), ('dmPelsHeight', wintypes.DWORD), ('dmDisplayFlags', wintypes.DWORD),
                    ('dmDisplayFrequency', wintypes.DWORD), ('dmICMMethod', wintypes.DWORD), ('dmICMIntent', wintypes.DWORD),
                    ('dmMediaType', wintypes.DWORD), ('dmDitherType', wintypes.DWORD), ('dmReserved1', wintypes.DWORD),
                    ('dmReserved2', wintypes.DWORD), ('dmPanningWidth', wintypes.DWORD), ('dmPanningHeight', wintypes.DWORD)]

    if ctypes.sizeof(DevMode) != 220:
        raise OSError('Unexpected DEVMODEW size')
    user32 = ctypes.WinDLL('user32', use_last_error=True)
    user32.EnumDisplayDevicesW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, ctypes.POINTER(DisplayDevice), wintypes.DWORD]
    user32.EnumDisplaySettingsExW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, ctypes.POINTER(DevMode), wintypes.DWORD]
    user32.ChangeDisplaySettingsExW.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(DevMode), wintypes.HWND, wintypes.DWORD,
                                                ctypes.c_void_p]
    user32.ChangeDisplaySettingsExW.restype = ctypes.c_long
    return ctypes, user32, DisplayDevice, DevMode


def _windows_read():
    ctypes, user32, DisplayDevice, DevMode = _win32()
    displays, index = [], 0
    while True:
        device = DisplayDevice(cb=ctypes.sizeof(DisplayDevice))
        if not user32.EnumDisplayDevicesW(None, index, ctypes.byref(device), 0):
            break
        index += 1
        if not device.StateFlags & ATTACHED:
            continue
        mode = DevMode(dmSize=ctypes.sizeof(DevMode))
        if not user32.EnumDisplaySettingsExW(device.DeviceName, ENUM_CURRENT_SETTINGS, ctypes.byref(mode), 0):
            continue
        w, h = int(mode.dmPelsWidth), int(mode.dmPelsHeight)
        if w <= 0 or h <= 0:
            continue
        number = device.DeviceName.rsplit('DISPLAY', 1)[-1]
        virtual = 'virtual' in device.DeviceString.lower()   # the Virtual Display Driver's adapter
        displays.append({'id': device.DeviceName, 'name': 'Display ' + number if number.isdigit() else device.DeviceName,
                         'kind': 'virtual' if virtual else 'physical', 'x': int(mode.dmPositionX), 'y': int(mode.dmPositionY),
                         'width': w, 'height': h, 'pixels': [w, h], 'primary': bool(device.StateFlags & PRIMARY)})
    return displays


def _windows_move(moved):
    ctypes, user32, _device, DevMode = _win32()
    for name, (x, y) in moved.items():
        mode = DevMode(dmSize=ctypes.sizeof(DevMode), dmFields=DM_POSITION, dmPositionX=x, dmPositionY=y)
        result = user32.ChangeDisplaySettingsExW(name, ctypes.byref(mode), None, CDS_UPDATEREGISTRY | CDS_NORESET, None)
        if result != 0:
            raise ValueError(CHANGE_ERRORS.get(result, f'Windows refused the arrangement ({result})'))
    result = user32.ChangeDisplaySettingsExW(None, None, None, 0, None)
    if result != 0:
        raise ValueError(CHANGE_ERRORS.get(result, f'Windows refused the arrangement ({result})'))

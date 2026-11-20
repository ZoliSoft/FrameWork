#!/usr/bin/env python3
"""On-demand, read-only M0 preflight for PC multi-monitor overlays.

No OpenVR, capture session, permission request, output change or saved settings.
Keep this separate from companion startup and status polling.
"""
import argparse
from datetime import datetime, timezone
import json
import os
import re
import subprocess


PORTAL = 'org.freedesktop.portal.Desktop'
PORTAL_PATH = '/org/freedesktop/portal/desktop'
SCREENCAST = 'org.freedesktop.portal.ScreenCast'
PACKAGES = ('kwin', 'plasma-workspace', 'xdg-desktop-portal',
            'xdg-desktop-portal-kde', 'pipewire', 'nvidia-utils', 'wayland-utils')
SOURCE_TYPES = {1: 'monitor', 2: 'window', 4: 'virtual'}


def run_command(argv):
    """Bound each query and return only a short failure reason, never stderr."""
    env = os.environ.copy()
    env['LC_ALL'] = 'C'
    env.pop('WAYLAND_DEBUG', None)
    env.pop('G_DBUS_DEBUG', None)
    try:
        result = subprocess.run(argv, capture_output=True, text=True, timeout=4,
                                env=env, check=False)
    except FileNotFoundError:
        return {'output': '', 'error': 'command unavailable'}
    except subprocess.TimeoutExpired:
        return {'output': '', 'error': 'query timed out'}
    except OSError:
        return {'output': '', 'error': 'could not execute query'}
    return {'output': result.stdout,
            'error': None if result.returncode == 0 else f'query exited {result.returncode}'}


def parse_uint(reply):
    """Parse gdbus's single uint32 variant without evaluating GVariant text."""
    match = re.fullmatch(r'\s*\(<uint32\s+(\d+)>[,]?\)\s*', reply)
    if match and int(match[1]) <= 0xffffffff:
        return int(match[1])
    return None


def parse_dmabuf(reply):
    """Keep compositor format/modifier pairs; omit device paths and other globals."""
    version = re.search(r"interface:\s*'zwp_linux_dmabuf_v1',\s*version:\s*(\d+)", reply)
    pairs = set()
    # wayland-utils prints both v3 modifier events and v4 feedback this way.
    for match in re.finditer(r"0x([0-9a-fA-F]{8})\s*=\s*'(.{4})';\s*"
                             r"0x([0-9a-fA-F]{16})\s*=", reply):
        pairs.add((match[1].lower(), match[2], match[3].lower()))
    return {'protocol_version': int(version[1]) if version else None,
            'formats': [{'fourcc': name, 'format': '0x' + code, 'modifier': '0x' + mod}
                        for code, name, mod in sorted(pairs)],
            'scope': 'Wayland compositor advertised formats; PipeWire/Vulkan import untested'}


def collect(run=run_command, environ=None):
    environ = os.environ if environ is None else environ
    failures = {}

    def query(label, argv):
        result = run(argv)
        if result['error']:
            failures[label] = result['error']
        return result

    def dbus(label, dest, path, method, *args):
        return query(label, ['gdbus', 'call', '--session', '--dest', dest,
                             '--object-path', path, '--method', method, *args])

    owners = {}
    for name in ('org.kde.KWin', PORTAL, 'org.freedesktop.impl.portal.desktop.kde'):
        result = dbus(name, 'org.freedesktop.DBus', '/org/freedesktop/DBus',
                      'org.freedesktop.DBus.NameHasOwner', name)
        reply = result['output'].strip()
        owners[name] = (reply == '(true,)') if not result['error'] and reply in (
            '(true,)', '(false,)') else None

    portal = {'running': owners[PORTAL], 'version': None, 'source_mask': None,
              'source_types': [], 'unknown_source_bits': None,
              'cursor_modes': None, 'kde_backend_running':
              owners['org.freedesktop.impl.portal.desktop.kde']}
    # Do not auto-start an absent portal. NameHasOwner is a bus query only.
    if portal['running']:
        result = dbus('portal_owner', 'org.freedesktop.DBus', '/org/freedesktop/DBus',
                      'org.freedesktop.DBus.GetNameOwner', PORTAL)
        owner = re.fullmatch(r"\s*\('(:\d+\.\d+)',\)\s*", result['output'])
        # Address the unique owner so a portal exit between queries cannot auto-start
        # a replacement under its well-known name.
        if owner and not result['error']:
            for prop, key in (('version', 'version'), ('AvailableSourceTypes', 'source_mask'),
                              ('AvailableCursorModes', 'cursor_modes')):
                result = dbus(prop, owner[1], PORTAL_PATH, 'org.freedesktop.DBus.Properties.Get',
                              SCREENCAST, prop)
                if not result['error']:
                    portal[key] = parse_uint(result['output'])
                    if portal[key] is None:
                        failures[prop] = 'unrecognized uint32 property reply'
        elif not result['error']:
            failures['portal_owner'] = 'unrecognized D-Bus owner reply'
        mask = portal['source_mask']
        if mask is not None:
            portal['source_types'] = [name for bit, name in SOURCE_TYPES.items() if mask & bit]
            portal['unknown_source_bits'] = mask & ~7

    packages_result = query('packages', ['pacman', '-Q', *PACKAGES])
    packages = {name: None for name in PACKAGES}
    # pacman may return nonzero while still listing the packages it did find.
    for line in packages_result['output'].splitlines():
        fields = line.split()
        if len(fields) == 2 and fields[0] in packages:
            packages[fields[0]] = fields[1]

    pipewire = query('pipewire', ['pw-cli', 'info', '0'])
    version = re.search(r'^\s*version:\s*"(\d+(?:\.\d+)+)"\s*$',
                        pipewire['output'], re.MULTILINE)
    pipewire_version = version[1] if version and not pipewire['error'] else None

    gpu_result = query('nvidia', ['nvidia-smi', '--query-gpu=name,driver_version',
                                 '--format=csv,noheader,nounits'])
    gpus = []
    if not gpu_result['error']:
        for line in gpu_result['output'].splitlines():
            fields = [field.strip() for field in line.split(',')]
            if len(fields) == 2 and fields[0] and re.fullmatch(r'\d+(?:\.\d+)+', fields[1]):
                gpus.append({'name': fields[0], 'driver_version': fields[1]})

    dmabuf = {'protocol_version': None, 'formats': [],
              'scope': 'Wayland compositor advertised formats; PipeWire/Vulkan import untested'}
    if environ.get('WAYLAND_DISPLAY'):
        result = query('dmabuf', ['wayland-info', '-i', 'zwp_linux_dmabuf_v1'])
        if not result['error']:
            dmabuf = parse_dmabuf(result['output'])
    else:
        failures['dmabuf'] = 'WAYLAND_DISPLAY unavailable; run in the PC desktop session'

    session = {'type': environ.get('XDG_SESSION_TYPE', '').lower(),
               'desktop': environ.get('XDG_CURRENT_DESKTOP', ''),
               'wayland_display_present': bool(environ.get('WAYLAND_DISPLAY')),
               'kwin_running': owners['org.kde.KWin']}
    checks = []

    def check(name, value, detail):
        checks.append({'name': name, 'status': 'unknown' if value is None else (
            'pass' if value else 'blocked'), 'detail': detail})

    check('wayland', session['type'] == 'wayland' if session['type'] else None,
          'The planned capture route needs a Wayland desktop session.')
    desktops = session['desktop'].upper().split(':')
    check('kde', 'KDE' in desktops if session['desktop'] else None,
          'The planned virtual-output route targets KDE Plasma.')
    check('kwin', session['kwin_running'], 'KWin must own its session D-Bus name.')
    check('versions', True if all(packages.values()) else None,
          'Record installed KWin, Plasma, portal, PipeWire, NVIDIA and Wayland tools versions.')
    check('portal', portal['running'], 'The desktop portal must already be running.')
    check('portal_version', portal['version'] >= 4 if portal['version'] is not None else None,
          'ScreenCast version 4 or newer supports the planned persistent permission.')
    for name in ('monitor', 'virtual'):
        check(name, name in portal['source_types'] if portal['source_mask'] is not None else None,
              f'The active ScreenCast portal must advertise {name} sources.')
    check('pipewire', True if pipewire_version else None,
          'A live PipeWire core version must be read; an installed package is insufficient.')
    check('nvidia', True if gpus else None, 'Record the NVIDIA GPU and running driver version.')
    check('dmabuf', True if dmabuf['formats'] else None,
          'List compositor DMA-BUF format/modifier pairs; import remains an M2 test.')
    states = {item['status'] for item in checks}
    gate = 'blocked' if 'blocked' in states else 'incomplete' if 'unknown' in states else 'pass'
    return {'schema_version': 1, 'milestone': 'M0',
            'collected_at': datetime.now(timezone.utc).isoformat(),
            'session': session, 'packages': packages, 'portal': portal,
            'pipewire': {'core_version': pipewire_version}, 'nvidia': gpus,
            'dmabuf': dmabuf, 'checks': checks, 'gate': gate, 'query_failures': failures,
            'acceptance': 'pending user review; this report does not accept M0 or start M1'}


def render(report):
    lines = [f"FrameWork Screens — M0: {report['gate']}",
             'Read-only check; no OpenVR connection or capture session.', '',
             f"Session: {report['session']['type'] or 'unknown'} / "
             f"{report['session']['desktop'] or 'unknown'}", 'Installed packages:']
    lines.extend(f"  {name}: {version or 'unknown'}" for name, version in report['packages'].items())
    lines.extend([f"Portal ScreenCast version: {report['portal']['version']}",
                  'Portal sources: ' + (', '.join(report['portal']['source_types']) or 'unknown'),
                  f"Live PipeWire: {report['pipewire']['core_version'] or 'unknown'}"])
    lines.extend(f"GPU: {gpu['name']} / driver {gpu['driver_version']}" for gpu in report['nvidia'])
    lines.append(f"DMA-BUF format/modifier pairs: {len(report['dmabuf']['formats'])} (full list: --json)")
    lines.extend(f"[{item['status']}] {item['name']}: {item['detail']}" for item in report['checks'])
    lines.extend(f"Query {label}: {reason}" for label, reason in report['query_failures'].items())
    lines.extend(['', report['dmabuf']['scope'], report['acceptance']])
    return '\n'.join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--json', action='store_true', help='print a versioned JSON receipt to stdout')
    args = parser.parse_args(argv)
    report = collect()
    print(json.dumps(report, indent=2) if args.json else render(report))
    return {'pass': 0, 'blocked': 1, 'incomplete': 2}[report['gate']]


if __name__ == '__main__':
    raise SystemExit(main())

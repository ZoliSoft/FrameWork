"""Read-only checks for known FrameWork ownership collisions."""
import subprocess
import time

FAN_UNIT = 'deckard-fan-control.service'
FRAMEWORK_DROPIN = '/etc/systemd/system/deckard-fan-control.service.d/framework-cooling.conf'
STOCK_UNIT = '/usr/lib/systemd/system/deckard-fan-control.service'
KNOWN_UNITS = (
    ('user', 'framey.service', 'Framey', 'dashboard'),
    ('user', 'frame-fan.service', 'Frame Fan', 'fan'),
    ('system', 'frame-fan.service', 'Frame Fan', 'fan'),
)


def _run(args):
    try:
        result = subprocess.run(args, capture_output=True, text=True, timeout=3, check=False)
        return result.stdout.strip() if result.returncode == 0 else ''
    except (OSError, subprocess.TimeoutExpired):
        return ''


def analyze(active_units, fan_properties):
    """Return findings without changing the conflicting service or fan controller."""
    issues = []
    for scope, unit, name, area in KNOWN_UNITS:
        if active_units.get((scope, unit)):
            issues.append({'id': unit.replace('.', '_') + '_' + scope, 'name': name,
                           'area': area, 'severity': 'warning',
                           'detail': name + ' is active; stop it before using overlapping FrameWork controls.'})
    dropins = fan_properties.get('DropInPaths', '').split()
    unknown = [path for path in dropins if path != FRAMEWORK_DROPIN]
    if unknown:
        issues.append({'id': 'fan_override', 'name': 'Other fan override', 'area': 'fan',
                       'severity': 'critical', 'detail': 'Fan service has another drop-in: ' + ', '.join(unknown[:3])})
    fragment = fan_properties.get('FragmentPath', '')
    if fragment and fragment != STOCK_UNIT:
        issues.append({'id': 'fan_unit', 'name': 'Replaced fan service', 'area': 'fan',
                       'severity': 'critical', 'detail': 'Fan service is not using Valve’s stock unit: ' + fragment})
    if not fragment:
        issues.append({'id': 'fan_unknown', 'name': 'Fan ownership unavailable', 'area': 'fan',
                       'severity': 'warning', 'detail': 'Could not verify which service owns fan control.'})
    return {'issues': issues, 'fan_safe': not any(issue['area'] == 'fan' for issue in issues),
            'checked_at': int(time.time())}


def scan(include_user=True):
    active = {}
    for scope, unit, _name, _area in KNOWN_UNITS:
        if scope == 'user' and not include_user:
            continue
        args = ['systemctl'] + (['--user'] if scope == 'user' else []) + ['is-active', unit]
        active[(scope, unit)] = _run(args) == 'active'
    raw = _run(['systemctl', 'show', FAN_UNIT, '-p', 'FragmentPath', '-p', 'DropInPaths'])
    properties = dict(line.split('=', 1) for line in raw.splitlines() if '=' in line)
    return analyze(active, properties)

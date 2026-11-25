"""Read-only Steam Frame fan and thermal sensor discovery.

This module never opens a sysfs file for writing and makes no control decision.
"""
from pathlib import Path


FAN_HWMON = 'slg4ax46073v'
TEMPERATURE_HWMONS = (
    'cpu0_thermal', 'cpu7_middle_thermal',
    'gpuss_0_thermal', 'gpuss_4_thermal',
)


def hottest(temperatures, prefix):
    """The hottest of the sensors (`temperatures_c`) whose name starts with `prefix` ('cpu', 'gpu'), or None."""
    return max((value for name, value in temperatures.items() if name.startswith(prefix) and value is not None), default=None)


def _read_int(path):
    try:
        return int(path.read_text(encoding='ascii').strip())
    except (OSError, UnicodeError, ValueError):
        return None


def _by_name(root, name):
    matches = []
    for directory in root.glob('hwmon*'):
        try:
            if (directory / 'name').read_text(encoding='ascii').strip() == name:
                matches.append(directory)
        except (OSError, UnicodeError):
            continue
    return matches


def sample(root=Path('/sys/class/hwmon')):
    """Return unscaled raw fan values and degrees C, or None when unavailable."""
    root = Path(root)
    fans = _by_name(root, FAN_HWMON)
    fan = fans[0] if len(fans) == 1 else None
    temperatures = {}
    for name in TEMPERATURE_HWMONS:
        matches = _by_name(root, name)
        raw = _read_int(matches[0] / 'temp1_input') if len(matches) == 1 else None
        temperatures[name] = round(raw / 1000, 1) if raw is not None else None
    rpm_raw = _read_int(fan / 'fan1_input') if fan else None
    return {
        'fan_device_count': len(fans),
        'fan_hwmon': str(fan) if fan else None,
        'rpm_raw': rpm_raw,
        'rpm_estimate': round(rpm_raw / 2) if rpm_raw is not None else None,
        'pwm_raw': _read_int(fan / 'pwm1') if fan else None,
        'pwm_enabled': _read_int(fan / 'pwm1_enable') if fan else None,
        'fan_alarm': _read_int(fan / 'fan1_alarm') if fan else None,
        'temperatures_c': temperatures,
    }

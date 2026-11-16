"""Shared Cooling profile rules. The root controller validates again before use."""
import json
import re
from pathlib import Path

MIN_PWM = 30
MAX_PWM = 98
CHARGING_MIN_PWM = 40
HOT_PWM_80C = 78
TEMPERATURE_POINTS = (40, 55, 70, 80, 90)

PROFILES = {
    'quiet': [[40, 30], [55, 32], [70, 48], [80, 78], [90, 98]],
    'balanced': [[40, 32], [55, 40], [70, 58], [80, 80], [90, 98]],
    'performance': [[40, 45], [55, 58], [70, 78], [80, 90], [90, 98]],
    'full': [[temperature, MAX_PWM] for temperature in TEMPERATURE_POINTS],
}
DEFAULT_CUSTOM = [[40, 30], [55, 40], [70, 58], [80, 80], [90, 98]]
PROFILE_NAMES = ('stock', *PROFILES, 'custom')
# Standalone performance profiles (perf_profiles.PROFILES; applied by the root controller).
PERFORMANCE_NAMES = ('stock', 'responsive', 'balanced_battery', 'battery_saver')


def upgrade_legacy_curve(points):
    """Keep older 30–55 curves usable while raising their hot-temperature points."""
    if (isinstance(points, list) and len(points) == len(TEMPERATURE_POINTS)
            and all(isinstance(point, list) and len(point) == 2
                    and type(point[0]) is int and type(point[1]) is int
                    and point[0] == TEMPERATURE_POINTS[index]
                    and MIN_PWM <= point[1] <= 55
                    for index, point in enumerate(points))
            and all(points[index][1] <= points[index + 1][1] for index in range(4))
            and points[3][1] >= 50 and points[4][1] == 55):
        migrated = [point.copy() for point in points]
        migrated[2][1] = max(migrated[2][1], 58)
        migrated[3][1] = max(migrated[3][1], HOT_PWM_80C)
        migrated[4][1] = MAX_PWM
        return migrated
    return points


def validate_curve(points):
    if not isinstance(points, list) or len(points) != len(TEMPERATURE_POINTS):
        raise ValueError('A fan curve needs five points')
    for index, point in enumerate(points):
        if (not isinstance(point, list) or len(point) != 2 or
                type(point[0]) is not int or type(point[1]) is not int or
                point[0] != TEMPERATURE_POINTS[index] or
                not MIN_PWM <= point[1] <= MAX_PWM):
            raise ValueError('Invalid fan curve point')
        if index and point[1] < points[index - 1][1]:
            raise ValueError('Fan speed must rise or stay level as temperature rises')
    if points[3][1] < HOT_PWM_80C or points[4][1] != MAX_PWM:
        raise ValueError('At 80 °C use at least 80% fan output; at 90 °C use 100%')
    return points


MAX_SAVED_PROFILES = 12
PROFILE_ID = re.compile(r'^[a-z0-9]{8,32}$')


def validate_saved_profiles(profiles):
    """Named custom curves. Choosing one copies its curve into `custom_curve`, which is all the
    root controller reads, so the controller needs no knowledge of the names."""
    if not isinstance(profiles, list) or len(profiles) > MAX_SAVED_PROFILES:
        raise ValueError('Too many saved fan profiles')
    seen, names = set(), set()
    for profile in profiles:
        if (not isinstance(profile, dict) or set(profile) != {'id', 'name', 'curve'} or
                not isinstance(profile['id'], str) or not PROFILE_ID.fullmatch(profile['id']) or
                not isinstance(profile['name'], str) or not 1 <= len(profile['name'].strip()) <= 30 or
                profile['name'] != profile['name'].strip()):
            raise ValueError('Invalid saved fan profile')
        validate_curve(profile['curve'])
        if profile['id'] in seen or profile['name'].casefold() in names:
            raise ValueError('Fan profile names must be different')
        seen.add(profile['id']); names.add(profile['name'].casefold())
    return profiles


def validate_cooling(value):
    if not isinstance(value, dict) or not isinstance(value.get('enabled'), bool):
        raise ValueError('Invalid Cooling settings')
    if value.get('profile', 'stock') not in PROFILE_NAMES:
        raise ValueError('Invalid Cooling profile')
    if value.get('performance', 'stock') not in PERFORMANCE_NAMES:
        raise ValueError('Invalid performance profile')
    validate_curve(upgrade_legacy_curve(value.get('custom_curve', DEFAULT_CUSTOM)))
    saved = validate_saved_profiles(value.get('saved_profiles', []))
    active = value.get('active_profile', '')
    if not isinstance(active, str) or (active and active not in {profile['id'] for profile in saved}):
        raise ValueError('Invalid active fan profile')
    return value


def curve_for(value):
    validate_cooling(value)
    profile = value.get('profile', 'stock')
    return upgrade_legacy_curve(value.get('custom_curve', DEFAULT_CUSTOM)) if profile == 'custom' else PROFILES.get(profile)


def target_pwm(points, celsius, charging=False):
    """Linear curve with a hard thermal floor and stock charging minimum."""
    validate_curve(points)
    if not isinstance(celsius, (float, int)) or isinstance(celsius, bool) or not -20 <= celsius <= 125:
        raise ValueError('Invalid temperature')
    if celsius >= 90:
        target = MAX_PWM
    elif celsius <= points[0][0]:
        target = points[0][1]
    else:
        target = MAX_PWM
        for low, high in zip(points, points[1:]):
            if celsius <= high[0]:
                fraction = (celsius - low[0]) / (high[0] - low[0])
                target = round(low[1] + fraction * (high[1] - low[1]))
                break
    if celsius >= 80:
        target = max(target, HOT_PWM_80C)
    return max(target, CHARGING_MIN_PWM if charging else MIN_PWM)


def controller_state(path=Path('/run/framework-cooling/status.json')):
    try:
        state = json.loads(Path(path).read_text('utf-8'))
        return state if isinstance(state, dict) else None
    except (OSError, ValueError):
        return None

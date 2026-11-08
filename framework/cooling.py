"""Shared Cooling profile rules. The root controller validates again before use."""
import json
from pathlib import Path

PROFILES = {
    'quiet': [[40, 30], [55, 30], [70, 38], [80, 50], [90, 55]],
    'balanced': [[40, 30], [55, 35], [70, 43], [80, 52], [90, 55]],
    'performance': [[40, 40], [55, 45], [70, 50], [80, 55], [90, 55]],
}
DEFAULT_CUSTOM = [[40, 30], [55, 35], [70, 43], [80, 52], [90, 55]]
PROFILE_NAMES = ('stock', *PROFILES, 'custom')


def validate_curve(points):
    if not isinstance(points, list) or len(points) != 5:
        raise ValueError('A fan curve needs five points')
    for index, point in enumerate(points):
        if (not isinstance(point, list) or len(point) != 2 or
                type(point[0]) is not int or type(point[1]) is not int or
                point[0] != (40, 55, 70, 80, 90)[index] or
                not 30 <= point[1] <= 55):
            raise ValueError('Invalid fan curve point')
        if index and point[1] < points[index - 1][1]:
            raise ValueError('Fan speed must rise or stay level as temperature rises')
    if points[3][1] < 50 or points[4][1] != 55:
        raise ValueError('At 80 °C use at least 50 PWM; at 90 °C use 55 PWM')
    return points


def validate_cooling(value):
    if not isinstance(value, dict) or not isinstance(value.get('enabled'), bool):
        raise ValueError('Invalid Cooling settings')
    if value.get('profile', 'stock') not in PROFILE_NAMES:
        raise ValueError('Invalid Cooling profile')
    validate_curve(value.get('custom_curve', DEFAULT_CUSTOM))
    return value


def curve_for(value):
    validate_cooling(value)
    profile = value.get('profile', 'stock')
    return value.get('custom_curve', DEFAULT_CUSTOM) if profile == 'custom' else PROFILES.get(profile)


def target_pwm(points, celsius, charging=False):
    """Linear curve with a hard thermal floor and stock charging minimum."""
    validate_curve(points)
    if not isinstance(celsius, (float, int)) or isinstance(celsius, bool) or not -20 <= celsius <= 125:
        raise ValueError('Invalid temperature')
    if celsius >= 90:
        target = 55
    elif celsius <= points[0][0]:
        target = points[0][1]
    else:
        target = 55
        for low, high in zip(points, points[1:]):
            if celsius <= high[0]:
                fraction = (celsius - low[0]) / (high[0] - low[0])
                target = round(low[1] + fraction * (high[1] - low[1]))
                break
    if celsius >= 80:
        target = max(target, 50)
    return max(target, 40 if charging else 30)


def controller_state(path=Path('/run/framework-cooling/status.json')):
    try:
        state = json.loads(Path(path).read_text('utf-8'))
        return state if isinstance(state, dict) else None
    except (OSError, ValueError):
        return None

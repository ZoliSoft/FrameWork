"""Standalone performance profiles: stock-limit CPU and GPU clock ranges (Cooling → Performance).

Each profile only narrows the range the stock governors choose from, using frequencies from the
hardware's own tables: a GPU floor for steadier frame times, or ceilings for battery life.
Nothing goes above the stock maximum, governors are never changed, and the kernel's thermal
limits still apply on top. Applied by the root Cooling controller (tools/cooling_controller.py),
which writes the hardware's own limits back whenever it stops or the profile is Stock. The
values live in sysfs and reset at reboot.
"""
from pathlib import Path

# name -> {'gpu_min': MHz floor, 'gpu_max': MHz ceiling, 'cpu_max': MHz ceiling} (each optional).
PROFILES = {
    'stock': {},
    'responsive': {'gpu_min': 500},
    'balanced_battery': {'gpu_max': 770, 'cpu_max': 2500},
    'battery_saver': {'gpu_max': 629, 'cpu_max': 1950},
}
LABELS = {'stock': 'Stock', 'responsive': 'Responsive', 'balanced_battery': 'Balanced Battery',
          'battery_saver': 'Battery Saver'}
CPU = Path('devices/system/cpu/cpufreq')
DEVFREQ = Path('class/devfreq')


def validate(name):
    if name not in PROFILES:
        raise ValueError('Unknown performance profile')
    return name


def _read_ints(path):
    return [int(item) for item in Path(path).read_text('ascii').split()]


def _gpu(sys_root):
    for device in sorted((Path(sys_root) / DEVFREQ).glob('*')):
        if device.name.endswith('.gpu') and (device / 'available_frequencies').is_file():
            return device
    return None


def _snap_down(table, target):
    """The highest table entry at or below `target` (the lowest entry if none)."""
    below = [value for value in table if value <= target]
    return max(below) if below else min(table)


def _snap_up(table, target):
    above = [value for value in table if value >= target]
    return min(above) if above else max(table)


def plan(name, sys_root='/sys'):
    """[(path, value)] that set profile `name`, every value from the device's own tables.

    Stock gives each limit its hardware value, so the same plan also restores."""
    settings = PROFILES[validate(name)]
    writes = []
    for policy in sorted((Path(sys_root) / CPU).glob('policy*')):
        table = sorted(set(_read_ints(policy / 'scaling_available_frequencies')))
        if not table:
            continue
        hw_min, hw_max = _read_ints(policy / 'cpuinfo_min_freq')[0], _read_ints(policy / 'cpuinfo_max_freq')[0]
        table = [value for value in table if hw_min <= value <= hw_max] or [hw_min, hw_max]
        high = hw_max if 'cpu_max' not in settings else min(hw_max, _snap_down(table, settings['cpu_max'] * 1000))
        writes += [(policy / 'scaling_min_freq', min(table)), (policy / 'scaling_max_freq', high)]
    gpu = _gpu(sys_root)
    if gpu is not None:
        table = sorted(set(_read_ints(gpu / 'available_frequencies')))
        low, high = min(table), max(table)
        if 'gpu_min' in settings:
            low = _snap_up(table, settings['gpu_min'] * 1_000_000)
        if 'gpu_max' in settings:
            high = _snap_down(table, settings['gpu_max'] * 1_000_000)
        low = min(low, high)
        writes += [(gpu / 'min_freq', low), (gpu / 'max_freq', high)]
    return writes


def apply(name, sys_root='/sys'):
    """Writes the plan, ordering each min/max pair so the range is never inverted; what was written."""
    writes = plan(name, sys_root)
    pairs = {}
    for path, value in writes:
        pairs.setdefault(path.parent, {})[path.name] = (path, value)
    done = {}
    for folder, pair in pairs.items():
        (min_path, low), (max_path, high) = [pair[key] for key in sorted(pair, key=lambda k: 'max' in k)]
        current_max = _read_ints(max_path)[0]
        order = [(max_path, high), (min_path, low)] if low > current_max else [(min_path, low), (max_path, high)]
        for path, value in order:
            path.write_text(str(value), encoding='ascii')
            done[str(path)] = value
    return done


def current(sys_root='/sys'):
    """Which profile the device's limits match now, or 'other'."""
    try:
        now = {str(path): _read_ints(path)[0] for path, _ in plan('stock', sys_root)}
        for name in PROFILES:
            if all(now[str(path)] == value for path, value in plan(name, sys_root)):
                return name
    except (OSError, ValueError, IndexError):
        return None
    return 'other'

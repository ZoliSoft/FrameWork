#!/usr/bin/python3
"""Root-owned fan controller wrapper. Exactly one of stock or custom writes PWM.

It also applies the standalone performance profile (perf_profiles.py): stock-limit CPU/GPU clock
ranges, written back to the hardware's own limits whenever it stops or the profile is Stock."""
import json
import os
import pwd
import signal
import stat
import subprocess
import sys
import time
from pathlib import Path

from cooling import MAX_PWM, curve_for, target_pwm
from conflicts import scan as scan_conflicts
try:
    import perf_profiles
except ImportError:  # installed before performance profiles existed
    perf_profiles = None

STOCK = '/usr/share/deckard-fan-control/fancontrol.py'
STATUS = Path('/run/framework-cooling/status.json')
HWMON = Path('/sys/class/hwmon')
IIO = Path('/sys/bus/iio/devices/iio:device0')
THERMALS = (
    'cpu7_middle_thermal', 'cpu0_thermal', 'cpu1_thermal',
    'cpu2_bottom_thermal', 'cpu3_bottom_thermal', 'cpu4_bottom_thermal',
    'cpu5_bottom_thermal', 'cpu6_bottom_thermal',
    'gpuss_0_thermal', 'gpuss_1_thermal', 'gpuss_2_thermal',
    'gpuss_3_thermal', 'gpuss_4_thermal',
)
IIO_THERMALS = (
    '40pin_connector', 'fan_exhaust', 'flash', 'heat_sink_fins', 'wifi',
)
STOP = False


def stop(*_):
    global STOP
    STOP = True


def read_state(config_path, user_id):
    """Read only a regular, private file from the installing user; never execute it."""
    fd = os.open(config_path, os.O_RDONLY | os.O_NOFOLLOW | os.O_CLOEXEC)
    try:
        info = os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or info.st_uid != user_id or info.st_mode & 0o077:
            raise ValueError('Unsafe profile file ownership or permissions')
        if info.st_size > 65536:
            raise ValueError('Profile file too large')
        with os.fdopen(fd, 'r', encoding='utf-8', closefd=False) as source:
            return json.load(source)
    finally:
        os.close(fd)


def read_performance(config_path, user_id):
    """The performance profile chosen in Cooling ('stock' when Cooling is off or it is unset)."""
    cooling = read_state(config_path, user_id)['modules'].get('cooling', {'enabled': True})
    if not cooling.get('enabled', True) or perf_profiles is None:
        return 'stock'
    return perf_profiles.validate(cooling.get('performance', 'stock'))


def read_profile(config_path, user_id):
    state = read_state(config_path, user_id)
    cooling = state['modules'].get('cooling', {'enabled': True})
    if not cooling['enabled']:
        return 'stock', None
    curve = curve_for(cooling)
    return cooling.get('profile', 'stock'), curve


def sensor_paths():
    by_name = {}
    for directory in HWMON.glob('hwmon*'):
        try:
            name = (directory / 'name').read_text('ascii').strip()
        except OSError:
            continue
        if name in (*THERMALS, 'slg4ax46073v'):
            if name in by_name:
                raise RuntimeError('Duplicate thermal or fan sensor: ' + name)
            by_name[name] = directory
    if any(name not in by_name for name in (*THERMALS, 'slg4ax46073v')):
        raise RuntimeError('Missing thermal or fan sensor')
    return by_name


def hottest_c(paths):
    readings = [int((paths[name] / 'temp1_input').read_text('ascii').strip()) / 1000
                for name in THERMALS]
    readings += [int((IIO / ('in_temp_pcba_at_' + name + '_input')).read_text('ascii').strip()) / 1000
                 for name in IIO_THERMALS]
    if any(not -20 <= reading <= 125 for reading in readings):
        raise RuntimeError('Invalid thermal sensor reading')
    return max(readings)


def fan_path(paths):
    fan = paths['slg4ax46073v']
    if int((fan / 'pwm1_enable').read_text('ascii').strip()) != 1:
        raise RuntimeError('Fan PWM control is unavailable')
    return fan


def write_pwm(fan, target):
    (fan / 'pwm1').write_text(str(target), encoding='ascii')
    observed = int((fan / 'pwm1').read_text('ascii').strip())
    if abs(observed - target) > 1:
        raise RuntimeError(f'PWM readback {observed} differs from target {target}')


PERFORMANCE = {'profile': 'stock', 'detail': ''}


def set_performance(name):
    """Applies a performance profile once it differs from the one applied; never raises."""
    if perf_profiles is None or name == PERFORMANCE['profile'] and not PERFORMANCE['detail']:
        return
    try:
        perf_profiles.apply(name)
        PERFORMANCE.update(profile=name, detail='')
    except (OSError, ValueError, IndexError) as error:
        detail = f'{name} not applied: {error}'[:160]
        if detail != PERFORMANCE['detail']:
            print('Performance profile not applied:', error, flush=True)
        PERFORMANCE.update(detail=detail)


def report(mode, profile, detail=''):
    STATUS.parent.mkdir(mode=0o755, parents=True, exist_ok=True)
    state = {'mode': mode, 'profile': profile, 'detail': detail, 'updated_at': time.time(),
             'performance': dict(PERFORMANCE, available=perf_profiles is not None)}
    temporary = STATUS.with_suffix('.tmp')
    temporary.write_text(json.dumps(state), encoding='utf-8')
    os.chmod(temporary, 0o644)
    os.replace(temporary, STATUS)


def launch_stock():
    child = subprocess.Popen([STOCK, '--run'], close_fds=True)
    time.sleep(0.4)
    if child.poll() is not None:
        raise RuntimeError('Stock fan controller exited during startup')
    return child


def end_stock(child):
    if child is None:
        return
    if child.poll() is None:
        child.terminate()
        try:
            child.wait(timeout=4)
        except subprocess.TimeoutExpired:
            child.kill()
            child.wait(timeout=3)


def run(config_path, user_id):
    child = None
    mode = 'stock'
    last_pwm = None
    last_change = 0
    retry_custom_at = 0
    conflict_checked_at = 0
    fan_safe = False
    conflict_detail = ''
    # Whatever an earlier run left behind, the first pass writes the chosen profile's limits.
    PERFORMANCE['profile'] = None
    try:
        child = launch_stock()
        report('stock', 'stock')
        while not STOP:
            if time.monotonic() - conflict_checked_at > 5:
                conflicts = scan_conflicts(include_user=False)
                fan_safe = conflicts['fan_safe']
                conflict_detail = '; '.join(item['name'] for item in conflicts['issues'] if item['area'] == 'fan')
                conflict_checked_at = time.monotonic()
            try:
                profile, curve = read_profile(config_path, user_id)
            except (OSError, ValueError, KeyError, TypeError, UnicodeError, RecursionError) as error:
                profile, curve = 'stock', None
                detail = str(error)[:120]
            else:
                detail = ''
            if not fan_safe:
                profile, curve = 'stock', None
                detail = 'Fan-control conflict: ' + conflict_detail
            try:
                set_performance(read_performance(config_path, user_id))
            except (OSError, ValueError, KeyError, TypeError, UnicodeError, RecursionError):
                set_performance('stock')
            if profile == 'stock' or time.monotonic() < retry_custom_at:
                if mode != 'stock':
                    try:
                        write_pwm(fan_path(sensor_paths()), MAX_PWM)
                    except (OSError, ValueError, RuntimeError):
                        pass
                    child = launch_stock()
                    mode = 'stock'
                elif child.poll() is not None:
                    child = launch_stock()
                report('stock', profile, detail)
            else:
                try:
                    paths = sensor_paths()
                    fan = fan_path(paths)
                    hot = hottest_c(paths)
                    alarm = int((fan / 'fan1_alarm').read_text('ascii').strip())
                    if alarm:
                        raise RuntimeError('Fan alarm')
                    charging = Path('/sys/class/power_supply/pm8550b-charger/status').read_text('ascii').strip() == 'Charging'
                    desired = target_pwm(curve, hot, charging)
                    if child is not None:
                        end_stock(child)
                        child = None
                    # Increase promptly; reduce by at most five PWM units per second.
                    if last_pwm is not None and desired < last_pwm:
                        desired = max(desired, last_pwm - 5)
                    write_pwm(fan, desired)
                    if desired >= 40 and int((fan / 'fan1_input').read_text('ascii').strip()) == 0:
                        if last_change and time.monotonic() - last_change > 8:
                            raise RuntimeError('Fan tachometer stopped')
                    else:
                        last_change = time.monotonic()
                    last_pwm = desired
                    mode = 'custom'
                    report('custom', profile, f'{hot:.1f} °C, PWM {desired}')
                except (OSError, ValueError, RuntimeError) as error:
                    print('Custom Cooling fault; restoring stock:', error, flush=True)
                    try:
                        if child is None:
                            write_pwm(fan_path(sensor_paths()), MAX_PWM)
                    except (OSError, ValueError, RuntimeError):
                        pass
                    child = launch_stock()
                    mode = 'stock'
                    last_pwm = None
                    retry_custom_at = time.monotonic() + 30
                    report('stock', profile, str(error)[:120])
            time.sleep(1)
    finally:
        if PERFORMANCE['profile'] != 'stock' or PERFORMANCE['detail']:
            PERFORMANCE['profile'] = None  # force the write: the hardware's own limits back
            set_performance('stock')
        if child is not None:
            end_stock(child)
        elif mode == 'custom':
            try:
                write_pwm(fan_path(sensor_paths()), MAX_PWM)
            except (OSError, ValueError, RuntimeError):
                pass
        report('stopped', 'stock')


if __name__ == '__main__':
    if os.geteuid() != 0 or len(sys.argv) != 3:
        raise SystemExit('Usage (root): cooling_controller.py CONFIG_PATH USERNAME')
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    run(Path(sys.argv[1]), pwd.getpwnam(sys.argv[2]).pw_uid)

#!/usr/bin/env python3
"""One-shot Deckard fan control smoke test; never installs a boot-time controller.

Run as an ordinary user with --dry-run first. The active run needs sudo on the
Frame. It briefly takes exclusive control from the stock service, tests two PWM
values within the stock configuration, then restarts the stock service.
"""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time


UNIT = 'deckard-fan-control.service'
STOCK_SCRIPT = '/usr/share/deckard-fan-control/fancontrol.py'
STOCK_CONFIG = Path('/usr/share/deckard-fan-control/deckard-config.yaml')
HWMON_ROOT = Path('/sys/class/hwmon')
FAN_NAME = 'slg4ax46073v'
TEMP_NAMES = ('cpu7_middle_thermal', 'cpu0_thermal', 'gpuss_0_thermal', 'gpuss_4_thermal')
MAX_TEST_TEMP_C = 70.0
TEST_PWM = 45
RESTORE_PWM = 55


def command(*args, timeout=20):
    return subprocess.run(args, check=True, capture_output=True, text=True, timeout=timeout).stdout.strip()


def active():
    return subprocess.run(('systemctl', 'is-active', '--quiet', UNIT), check=False,
                          timeout=5).returncode == 0


def named_hwmon(name):
    matches = []
    for directory in HWMON_ROOT.glob('hwmon*'):
        try:
            if (directory / 'name').read_text(encoding='ascii').strip() == name:
                matches.append(directory)
        except OSError:
            continue
    if len(matches) != 1:
        raise RuntimeError(f'expected one {name} hwmon; found {len(matches)}')
    return matches[0]


def read_int(path):
    return int(path.read_text(encoding='ascii').strip())


def sample(fan):
    temperatures = {name: read_int(named_hwmon(name) / 'temp1_input') / 1000
                    for name in TEMP_NAMES}
    data = {
        'pwm': read_int(fan / 'pwm1'),
        'rpm_raw': read_int(fan / 'fan1_input'),
        'fan_alarm': read_int(fan / 'fan1_alarm'),
        'temperatures_c': temperatures,
    }
    if data['rpm_raw'] <= 0 or data['fan_alarm'] != 0:
        raise RuntimeError('fan tachometer or alarm failed')
    if max(temperatures.values()) > MAX_TEST_TEMP_C:
        raise RuntimeError(f'temperature exceeds {MAX_TEST_TEMP_C:g} C test ceiling')
    return data


def preflight():
    if command('systemctl', 'show', '-P', 'FragmentPath', UNIT) != \
            '/usr/lib/systemd/system/deckard-fan-control.service':
        raise RuntimeError('stock unit file is not loaded')
    if command('systemctl', 'show', '-P', 'DropInPaths', UNIT):
        raise RuntimeError('fan service has a drop-in override')
    if STOCK_SCRIPT not in command('systemctl', 'show', '-P', 'ExecStart', UNIT):
        raise RuntimeError('stock fan controller is not configured')
    config = STOCK_CONFIG.read_text(encoding='utf-8')
    limits = {}
    for key in ('fan_min_speed', 'fan_max_speed'):
        match = re.search(rf'(?m)^{key}:\s*(\d+)\b', config)
        if not match:
            raise RuntimeError(f'missing {key} in stock fan configuration')
        limits[key] = int(match.group(1))
    if limits != {'fan_min_speed': 30, 'fan_max_speed': 55}:
        raise RuntimeError(f'stock fan bounds changed: {limits}')
    if not active():
        raise RuntimeError('stock fan service is not active')
    fan = named_hwmon(FAN_NAME)
    if read_int(fan / 'pwm1_enable') != 1:
        raise RuntimeError('unexpected PWM enable mode')
    return fan, sample(fan)


def set_pwm(fan, value):
    if active():
        raise RuntimeError('refusing to write while stock fan service is active')
    if value not in (TEST_PWM, RESTORE_PWM):
        raise ValueError('test PWM is outside the approved values')
    (fan / 'pwm1').write_text(str(value), encoding='ascii')
    # The device may report its current ramped output instead of the new target.
    # Keep both the requested value and immediate readback for diagnosis.
    return read_int(fan / 'pwm1')


def active_test(fan, before):
    timer = f'framework-cooling-restore-{os.getpid()}.timer'
    command('systemd-run', '--unit', timer.removesuffix('.timer'), '--on-active=45s',
            '--timer-property=AccuracySec=1s', '/usr/bin/systemctl', 'start', UNIT)
    if command('systemctl', 'is-active', timer) != 'active':
        raise RuntimeError('stock-service restore timer did not arm')
    print('Timed stock-service restore armed for 45 seconds.', flush=True)
    stopped = False
    try:
        command('systemctl', 'stop', UNIT, timeout=20)
        stopped = True
        if active():
            raise RuntimeError('stock service did not stop')
        immediate_45 = set_pwm(fan, TEST_PWM)
        time.sleep(4)
        if active():
            raise RuntimeError('stock service resumed during the test')
        at_45 = sample(fan)
        immediate_55 = set_pwm(fan, RESTORE_PWM)
        time.sleep(2)
        if active():
            raise RuntimeError('stock service resumed during the test')
        at_55 = sample(fan)
        print(json.dumps({'before': before, 'requested_45': TEST_PWM,
                          'immediate_readback_45': immediate_45, 'after_4s_at_45': at_45,
                          'requested_55': RESTORE_PWM,
                          'immediate_readback_55': immediate_55, 'after_2s_at_55': at_55},
                         indent=2), flush=True)
    finally:
        if stopped:
            try:
                if not active():
                    set_pwm(fan, RESTORE_PWM)
            except Exception as exc:
                print(f'Could not confirm maximum PWM before restart: {exc}', file=sys.stderr)
        try:
            command('systemctl', 'start', UNIT, timeout=20)
            if not active():
                raise RuntimeError('stock service did not become active')
            print('Stock fan service restored and active.', flush=True)
        except Exception as exc:
            print(f'URGENT: stock service restart failed; restore timer remains armed: {exc}',
                  file=sys.stderr)
            raise
        try:
            command('systemctl', 'stop', timer, timeout=5)
        except Exception as exc:
            print(f'Stock service is active; restore timer cleanup was skipped: {exc}',
                  file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dry-run', action='store_true', help='check readiness without changing anything')
    args = parser.parse_args()
    if not args.dry_run and os.geteuid() != 0:
        parser.error('active test requires sudo on the Frame')
    fan, before = preflight()
    print(json.dumps({'fan_hwmon': str(fan), 'before': before}, indent=2), flush=True)
    if args.dry_run:
        print('Preflight passed. Dry run made no changes.')
    else:
        active_test(fan, before)


if __name__ == '__main__':
    try:
        main()
    except Exception as exc:
        sys.exit(f'ERROR: {exc}')

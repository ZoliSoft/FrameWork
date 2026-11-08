"""Safety checks for the one-shot active Cooling test."""
import importlib.util
from pathlib import Path
import unittest
from unittest import mock


SOURCE = Path(__file__).resolve().parents[1] / 'tools' / 'cooling_smoke.py'
SPEC = importlib.util.spec_from_file_location('cooling_smoke', SOURCE)
cooling_smoke = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(cooling_smoke)


class CoolingSmokeTests(unittest.TestCase):
    def test_rejects_any_stock_service_override_before_stopping(self):
        with mock.patch.object(cooling_smoke, 'command', side_effect=[
            '/usr/lib/systemd/system/deckard-fan-control.service',
            '/etc/systemd/system/deckard-fan-control.service.d/custom.conf',
        ]) as command:
            with self.assertRaisesRegex(RuntimeError, 'drop-in override'):
                cooling_smoke.preflight()
            self.assertEqual(command.call_count, 2)

    def test_failure_during_sample_restores_max_pwm_and_stock_service(self):
        calls = []

        def command(*args, **_kwargs):
            calls.append(args)
            if args[:2] == ('systemctl', 'is-active'):
                return 'active'
            return ''

        with mock.patch.object(cooling_smoke, 'command', side_effect=command), \
             mock.patch.object(cooling_smoke, 'active', side_effect=[False, False, False, True]), \
             mock.patch.object(cooling_smoke, 'set_pwm') as set_pwm, \
             mock.patch.object(cooling_smoke, 'sample', side_effect=RuntimeError('sensor lost')), \
             mock.patch.object(cooling_smoke.time, 'sleep'):
            with self.assertRaisesRegex(RuntimeError, 'sensor lost'):
                cooling_smoke.active_test(Path('/fake/hwmon'), {'pwm': 30})
        self.assertEqual([call.args[1] for call in set_pwm.call_args_list], [45, 55])
        self.assertIn(('systemctl', 'start', cooling_smoke.UNIT), calls)

    def test_delayed_readback_is_recorded_and_stock_service_restored(self):
        calls = []

        def command(*args, **_kwargs):
            calls.append(args)
            return 'active' if args[:2] == ('systemctl', 'is-active') else ''

        reading = {'pwm': 55, 'rpm_raw': 8000, 'fan_alarm': 0,
                   'temperatures_c': {'cpu0_thermal': 55}}
        with mock.patch.object(cooling_smoke, 'command', side_effect=command), \
             mock.patch.object(cooling_smoke, 'active',
                               side_effect=[False, False, False, False, True]), \
             mock.patch.object(cooling_smoke, 'set_pwm', return_value=55) as set_pwm, \
             mock.patch.object(cooling_smoke, 'sample', return_value=reading), \
             mock.patch.object(cooling_smoke.time, 'sleep'):
            cooling_smoke.active_test(Path('/fake/hwmon'), {'pwm': 30})
        self.assertEqual([call.args[1] for call in set_pwm.call_args_list], [45, 55, 55])
        self.assertIn(('systemctl', 'start', cooling_smoke.UNIT), calls)

    def test_refuses_pwm_write_while_stock_service_is_active(self):
        with mock.patch.object(cooling_smoke, 'active', return_value=True):
            with self.assertRaisesRegex(RuntimeError, 'stock fan service is active'):
                cooling_smoke.set_pwm(Path('/fake/hwmon'), 45)


if __name__ == '__main__':
    unittest.main()

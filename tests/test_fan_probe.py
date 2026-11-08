"""Read-only Cooling probe behavior with changing hwmon numbers."""
import tempfile
import unittest
from pathlib import Path

from framework.fan_probe import sample


class FanProbeTests(unittest.TestCase):
    def test_discovers_named_sensor_and_reports_missing_values(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            fan = root / 'hwmon42'
            fan.mkdir()
            (fan / 'name').write_text('slg4ax46073v\n')
            (fan / 'fan1_input').write_text('3200\n')
            (fan / 'pwm1').write_text('47\n')
            cpu = root / 'hwmon2'
            cpu.mkdir()
            (cpu / 'name').write_text('cpu0_thermal\n')
            (cpu / 'temp1_input').write_text('51234\n')
            data = sample(root)
            self.assertEqual(data['fan_device_count'], 1)
            self.assertEqual(data['rpm_raw'], 3200)
            self.assertEqual(data['rpm_estimate'], 1600)
            self.assertEqual(data['pwm_raw'], 47)
            self.assertEqual(data['temperatures_c']['cpu0_thermal'], 51.2)
            self.assertIsNone(data['temperatures_c']['gpuss_0_thermal'])

    def test_ambiguous_fan_devices_do_not_claim_a_reading(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for number in (1, 9):
                fan = root / f'hwmon{number}'
                fan.mkdir()
                (fan / 'name').write_text('slg4ax46073v\n')
                (fan / 'fan1_input').write_text('4000\n')
            data = sample(root)
            self.assertEqual(data['fan_device_count'], 2)
            self.assertIsNone(data['rpm_raw'])

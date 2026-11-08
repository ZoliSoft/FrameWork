"""Cooling curve safety and root controller handoff inputs."""
import importlib.util
import os
import sys
import tempfile
import unittest
from pathlib import Path

from framework.config import Store
from framework.cooling import DEFAULT_CUSTOM, target_pwm, validate_curve
from framework.server import FrameWork

TOOLS = Path(__file__).resolve().parents[1] / 'tools'
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'framework'))
spec = importlib.util.spec_from_file_location('cooling_controller', TOOLS / 'cooling_controller.py')
controller = importlib.util.module_from_spec(spec)
spec.loader.exec_module(controller)


class CurveTests(unittest.TestCase):
    def test_curve_interpolation_charging_and_emergency_floor(self):
        points = [[40, 30], [55, 35], [70, 43], [80, 50], [90, 55]]
        self.assertEqual(target_pwm(points, 62.5), 39)
        self.assertEqual(target_pwm(points, 62.5, charging=True), 40)
        self.assertEqual(target_pwm(points, 79.9), 50)
        self.assertEqual(target_pwm(points, 95), 55)

    def test_invalid_curve_rejects_low_hot_speed_and_reversal(self):
        for bad in (
            [[40, 30], [55, 35], [70, 43], [80, 49], [90, 55]],
            [[40, 30], [55, 35], [70, 34], [80, 50], [90, 55]],
            [[40, 30], [55, 35], [70, 43], [80, 50], [90, 54]],
        ):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                validate_curve(bad)

    def test_root_reads_valid_private_configuration_and_rejects_symlink(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'layout.json'
            store = Store(path)
            store.mutate(lambda value: value['modules']['cooling'].update(
                profile='custom', custom_curve=DEFAULT_CUSTOM))
            self.assertEqual(controller.read_profile(path, os.getuid()), ('custom', DEFAULT_CUSTOM))
            path.chmod(0o644)
            with self.assertRaises(ValueError):
                controller.read_profile(path, os.getuid())
            path.chmod(0o600)
            link = Path(tmp) / 'link.json'
            link.symlink_to(path)
            with self.assertRaises(OSError):
                controller.read_profile(link, os.getuid())
            path.write_text('{"modules":{"dock_folders":{}}}', encoding='utf-8')
            self.assertEqual(controller.read_profile(path, os.getuid()), ('stock', None))


class ProfileRpcTests(unittest.IsolatedAsyncioTestCase):
    async def test_profile_and_curve_persist_and_disabling_restores_stock(self):
        with tempfile.TemporaryDirectory() as tmp:
            app = FrameWork(Store(Path(tmp) / 'layout.json'))
            async def no_publish():
                return None
            app.publish = no_publish
            await app.rpc('main', {'action':'set_cooling_profile','arg':{'profile':'quiet'}})
            self.assertEqual(app.store.state['modules']['cooling']['profile'], 'quiet')
            await app.rpc('main', {'action':'set_cooling_curve','arg':{'points':DEFAULT_CUSTOM}})
            self.assertEqual(app.store.state['modules']['cooling']['profile'], 'custom')
            await app.rpc('main', {'action':'set_module_enabled','arg':{'module_id':'cooling','enabled':False}})
            self.assertEqual(app.store.state['modules']['cooling']['profile'], 'stock')
            with self.assertRaises(ValueError):
                await app.rpc('main', {'action':'set_cooling_curve','arg':{'points':[[40,30]]}})

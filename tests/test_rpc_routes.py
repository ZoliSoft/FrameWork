import asyncio
import tempfile
import unittest
from pathlib import Path

from framework.config import Store
from framework.rpc import ROUTES
from framework.server import FrameWork


class RouteTableTests(unittest.TestCase):
    def test_every_action_has_one_method_on_the_service(self):
        self.assertGreater(len(ROUTES), 100)
        for action, route in ROUTES.items():
            self.assertIs(getattr(FrameWork, route.method.__name__), route.method, action)
            self.assertTrue(asyncio.iscoroutinefunction(route.method), action)
            self.assertTrue(route.which is None or set(route.which) <= {'main', 'bar'}, action)

    def test_layout_changes_are_locked_and_main_only(self):
        locked = {action for action, route in ROUTES.items() if route.locked}
        self.assertIn('create_folder', locked)
        self.assertIn('set_module_order', locked)
        self.assertNotIn('get_state', locked)
        for action in locked:
            self.assertEqual(ROUTES[action].which, ('main',), action)


class DispatchTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.app = FrameWork(Store(Path(self.tmp.name) / 'layout.json'))

    async def asyncTearDown(self):
        self.tmp.cleanup()

    async def test_unknown_and_misdirected_actions(self):
        with self.assertRaisesRegex(ValueError, 'Unknown action'):
            await self.app.rpc('main', {'action': 'no_such_action', 'arg': {}})
        with self.assertRaises(PermissionError):
            await self.app.rpc('bar', {'action': 'create_folder', 'arg': {'name': 'x'}})
        # A bar-only action asked for by the panel is not one the panel has.
        with self.assertRaisesRegex(ValueError, 'Unknown action'):
            await self.app.rpc('main', {'action': 'tray', 'arg': {}})
        with self.assertRaisesRegex(ValueError, 'Invalid request'):
            await self.app.rpc('bar', {'action': 'controls_status', 'arg': {}})

    async def test_a_locked_action_publishes_the_new_state(self):
        state = await self.app.rpc('main', {'action': 'create_folder', 'arg': {'name': 'Games'}})
        self.assertEqual([f['name'] for f in state['config']['modules']['dock_folders']['folders']][-1], 'Games')


if __name__ == '__main__':
    unittest.main()

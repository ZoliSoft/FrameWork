"""The SSH desktop bridge reaches the live service through a private local socket."""
import asyncio
import tempfile
import unittest
from pathlib import Path

from framework.desktop_rpc import call, serve


class FakeApp:
    def __init__(self):
        self.requests = []

    async def rpc(self, which, request):
        self.requests.append((which, request))
        if request['action'] == 'set_theme':
            return {'config': {'modules': {'customization': {'theme': request['arg']['theme']}}}}
        return {'ok': True}


class DesktopRpcTests(unittest.IsolatedAsyncioTestCase):
    async def test_validated_request_and_headset_only_action(self):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / 'control.sock'
            stop = asyncio.Event()
            app = FakeApp()
            task = asyncio.create_task(serve(app, stop, path))
            try:
                for _ in range(30):
                    if path.is_socket():
                        break
                    await asyncio.sleep(.01)
                self.assertTrue(path.is_socket())
                self.assertEqual(path.stat().st_mode & 0o777, 0o600)
                reply = await call({'action': 'set_theme', 'arg': {'theme': 'hev'}}, path)
                self.assertTrue(reply['ok'])
                self.assertEqual(reply['value']['config']['modules']['customization']['theme'], 'hev')
                self.assertEqual(app.requests[0][0], 'main')
                rejected = await call({'action': 'exit_framework'}, path)
                self.assertFalse(rejected['ok'])
                self.assertEqual(len(app.requests), 1)
            finally:
                stop.set()
                await task
            self.assertFalse(path.exists())

    async def test_request_limit(self):
        with self.assertRaises(ValueError):
            await call({'action': 'get_state', 'arg': {'padding': 'x' * 65536}}, '/tmp/unused.sock')

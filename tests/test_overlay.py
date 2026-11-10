"""Native panel state bridge tests; OpenVR rendering is checked on hardware."""
import asyncio
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import AsyncMock, patch

from framework.config import Store
from framework.overlay import OverlayWorker
from framework.server import FrameWork


class NativeOverlayTests(unittest.IsolatedAsyncioTestCase):
    async def test_closed_panel_releases_worker_after_idle_timeout(self):
        class App:
            sessions = {}
        worker = OverlayWorker(App())
        worker._stop_process = AsyncMock()
        with patch('framework.overlay.IDLE_STOP_SECONDS', 0.01):
            worker.idle_task = asyncio.create_task(worker._stop_when_idle())
            await asyncio.sleep(0.03)
        worker._stop_process.assert_awaited_once()
        worker.open = True
        with patch('framework.overlay.IDLE_STOP_SECONDS', 0.01):
            worker.idle_task = asyncio.create_task(worker._stop_when_idle())
            await asyncio.sleep(0.03)
        worker._stop_process.assert_awaited_once()

    async def test_native_state_copies_same_origin_thumbnail_without_mutating_main_state(self):
        class Bar:
            async def evaluate(self, expression):
                self_expression = expression
                assert 'local.utility.panel' in self_expression
                return json.dumps({'overlay:local.utility.panel':
                                   'data:image/png;base64,' + 'a' * 120})

        class App:
            sessions = {'bar': Bar()}

        state = {'candidates': [{'key': 'overlay:local.utility.panel',
                                 'label': 'Utility', 'icon': '/overlays/thumbnail?key=local.utility.panel'}]}
        worker = OverlayWorker(App())
        native = await worker.native_state(state)
        self.assertTrue(native['candidates'][0]['icon'].startswith('data:image/png;base64,'))
        self.assertEqual(state['candidates'][0]['icon'],
                         '/overlays/thumbnail?key=local.utility.panel')

    async def test_native_state_bounds_total_icon_size_and_prunes_cache(self):
        class App:
            sessions = {}

        worker = OverlayWorker(App())
        big = 'data:image/png;base64,' + 'b' * 90_000
        keys = ['overlay:app%d' % i for i in range(32)]
        worker.icons = {key: big for key in keys}
        worker.icons['overlay:gone'] = big
        state = {'config': {'x': 1}, 'candidates': [{'key': key, 'label': key, 'icon': ''} for key in keys]}
        native = await worker.native_state(state)
        self.assertNotIn('overlay:gone', worker.icons)
        message = json.dumps({'type': 'state', 'state': native}).encode()
        self.assertLess(len(message), 2 * 1024 * 1024)
        icons = [c['icon'] for c in native['candidates']]
        self.assertTrue(icons[0].startswith('data:image/png'))
        self.assertEqual(icons[-1], '')

    async def test_program_icons_share_the_pipe_budget(self):
        class App:
            sessions = {}

        worker = OverlayWorker(App())
        icon = 'data:image/png;base64,' + 'c' * 60_000
        state = {'candidates': [], 'programs': [{'key': 'program:%d' % i, 'label': str(i), 'icon': icon}
                                                for i in range(64)]}
        native = await worker.native_state(state)
        self.assertLess(len(json.dumps({'type': 'state', 'state': native})), 2 * 1024 * 1024)
        self.assertTrue(native['programs'][0]['icon'])
        self.assertEqual(native['programs'][-1]['icon'], '')
        self.assertEqual(state['programs'][-1]['icon'], icon)

    async def test_panel_placement_is_validated_and_persisted(self):
        with tempfile.TemporaryDirectory() as tmp:
            class App:
                store = Store(Path(tmp) / 'layout.json')
                sessions = {}

            worker = OverlayWorker(App())
            self.assertIsNone(worker.load_placement())
            good = {'width': 0.5, 'right': -0.2, 'up': -0.1, 'ahead': 0.9}
            self.assertTrue(worker.save_placement(good))
            self.assertEqual(worker.load_placement(), good)
            self.assertEqual((Path(tmp) / 'native_panel.json').stat().st_mode & 0o777, 0o600)
            for bad in ({**good, 'width': 9}, {**good, 'ahead': float('nan')}, {**good, 'extra': 1},
                        {**good, 'up': True}, 'x'):
                self.assertFalse(worker.save_placement(bad))
            self.assertEqual(worker.load_placement(), good)
            attached = {**good, 'height': 0.9, 'zoom': 1.2, 'attached': True, 'ratio': 0.6}
            self.assertTrue(worker.save_placement(attached))
            self.assertEqual(worker.load_placement(), attached)
            for bad in ({**attached, 'height': 3}, {**attached, 'attached': 1}, {**attached, 'ratio': 0}):
                self.assertFalse(worker.save_placement(bad))
            (Path(tmp) / 'native_panel.json').write_text('{broken')
            self.assertIsNone(worker.load_placement())

    async def test_press_during_native_start_does_not_open_dashboard_fallback(self):
        with tempfile.TemporaryDirectory() as tmp:
            app = FrameWork(Store(Path(tmp) / 'layout.json'))
            fallback = []

            class Main:
                async def evaluate(self, expression):
                    fallback.append(expression)
                    return True

            app.sessions['main'] = Main()
            started = asyncio.Event()
            release = asyncio.Event()

            async def slow_start():
                async with app.overlay.lock:
                    started.set()
                    await release.wait()
                return False

            app.overlay.start = slow_start
            first = asyncio.create_task(app.rpc('bar', {'action': 'toggle_menu', 'arg': {}}))
            await started.wait()
            second = await app.rpc('bar', {'action': 'toggle_menu', 'arg': {}})
            self.assertEqual(second, {'ok': True, 'open': False})
            self.assertFalse(any('toggleMenu' in e for e in fallback))
            release.set()
            await first  # Native unavailable: only now may the dashboard panel be used.
            self.assertTrue(any('toggleMenu' in e for e in fallback))

    async def test_bar_toggle_prefers_native_panel_when_available(self):
        with tempfile.TemporaryDirectory() as tmp:
            app = FrameWork(Store(Path(tmp) / 'layout.json'))

            async def toggle():
                return True

            app.overlay.toggle = toggle
            result = await app.rpc('bar', {'action': 'toggle_menu', 'arg': {}})
            self.assertEqual(result, {'ok': True, 'open': True})


if __name__ == '__main__':
    unittest.main()

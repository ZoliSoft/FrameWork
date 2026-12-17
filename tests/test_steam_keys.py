import asyncio
import tempfile
import unittest
from pathlib import Path
from unittest.mock import AsyncMock, patch

from framework.config import Store
from framework.server import FrameWork
from framework.steam_keys import SteamKeys


class Page:
    """Steam's dashboard page: what was run there, and what each kind of expression answers."""

    def __init__(self):
        self.ran, self.answers = [], {}

    async def evaluate(self, expression):
        self.ran.append(expression)
        for start, answer in self.answers.items():
            if expression.startswith(start):
                return answer(expression) if callable(answer) else answer
        return None


class SteamKeysTests(unittest.IsolatedAsyncioTestCase):
    def make(self, wanted=True):
        self.page, self.native, self.desktop = Page(), [], AsyncMock()
        self.wanted = wanted

        async def send(message):
            self.native.append(message)
            return self.sent_ok
        self.sent_ok = True
        return SteamKeys(self.page.evaluate, send, self.desktop, lambda: self.wanted)

    async def test_the_page_gets_the_script_as_wanted_and_only_again_when_it_changes(self):
        keys = self.make()
        self.page.answers['(//'] = {'installed': True, 'error': ''}
        self.page.answers['typeof'] = 'object'
        await keys.sync(fresh=True)
        self.assertIn('{"enabled": true}', self.page.ran[-1])
        await keys.sync()
        self.assertEqual(self.page.ran[-1], 'typeof window.FrameWorkSteamKeys', 'still there: only checked')
        self.page.answers['typeof'] = 'undefined'   # the page was replaced
        await keys.sync()
        self.assertIn('{"enabled": true}', self.page.ran[-1])
        self.wanted = False                          # FrameWork Keyboard switched off: Steam's own again
        self.page.answers['(//'] = {'installed': False, 'error': ''}
        await keys.sync()
        self.assertIn('{"enabled": false}', self.page.ran[-1])
        self.assertIn('{"enabled": false}', keys.restore_expression())

    async def test_a_failing_page_never_breaks_the_session(self):
        keys = self.make()

        async def broken(_):
            raise RuntimeError('JavaScript evaluation failed: exception')
        keys.evaluate = broken
        await keys.sync(fresh=True)
        self.assertIn('JavaScript', keys.error)
        self.assertIsNone(keys.installed)

    async def test_a_field_opens_the_panel_and_steams_keyboard_button_opens_frameworks_own(self):
        keys = self.make()
        await keys.opened({'open': True, 'field': True})
        self.assertEqual(self.native, [{'type': 'steam_keyboard', 'on': True}])
        await keys.opened({'open': False, 'field': True})
        self.assertEqual(self.native[-1], {'type': 'steam_keyboard', 'on': False})
        await keys.opened({'open': True, 'field': False})
        self.desktop.assert_awaited_once()
        self.assertIn('FrameWorkSteamKeys.dismiss()', self.page.ran[-1], "Steam's standalone keyboard closes")
        # The panel isn't running: Steam's keyboard after all.
        self.sent_ok = False
        await keys.opened({'open': True, 'field': True})
        self.assertIn('FrameWorkSteamKeys.fallback()', self.page.ran[-1])
        for bad in (None, {'open': 1, 'field': True}, {'open': True}):
            with self.assertRaises(ValueError):
                await keys.opened(bad)

    async def test_the_panel_closing_or_failing_reaches_steam(self):
        keys = self.make()
        await keys.native({'state': 'closed'})
        self.assertIn('dismiss()', self.page.ran[-1])
        await keys.native({'state': 'fallback'})
        self.assertIn('fallback()', self.page.ran[-1])

    async def test_keys_type_in_order_and_a_gone_field_closes_the_panel(self):
        keys = self.make()
        self.page.answers['window.FrameWorkSteamKeys?'] = lambda expression: '"gone"' not in expression
        for text in ('a', 'b', '\b', 'gone'):
            keys.key(text)
        keys.key('')            # nothing
        keys.key('x' * 33)      # too long for one key
        for _ in range(20):
            await asyncio.sleep(0)
        typed = [e for e in self.page.ran if e.startswith('window.FrameWorkSteamKeys?')]
        self.assertEqual([e.split('key(')[1][:-7] for e in typed], ['"a"', '"b"', '"\\b"', '"gone"'])
        self.assertEqual(self.native, [{'type': 'steam_keyboard', 'on': False}])
        await keys.stop()


class SteamKeysAppTests(unittest.IsolatedAsyncioTestCase):
    async def test_steams_page_asks_through_the_main_binding(self):
        with tempfile.TemporaryDirectory() as tmp:
            app = FrameWork(Store(Path(tmp) / 'layout.json'))
            with patch.object(app.steam_keys, 'opened', new=AsyncMock(return_value=None)) as opened:
                await app.rpc('main', {'action': 'steam_keyboard', 'arg': {'open': True, 'field': True}})
            opened.assert_awaited_once_with({'open': True, 'field': True})
            with self.assertRaises(Exception):
                await app.rpc('bar', {'action': 'steam_keyboard', 'arg': {'open': True, 'field': True}})

    async def test_a_press_on_a_monitor_brings_the_keyboard_to_the_pc(self):
        snapshot = {'runtime_session_id': 'pc-session', 'targets': [{'id': 'monitor-0'}]}
        for mode, own_mode, target, expected_target, desktop_sent in (
            ('desktop', 'desktop', 'frame', 'pc', False),   # open, typing on the Frame: on the PC now
            ('text', 'field', 'frame', 'pc', True),         # on a field: leaves it, typing on the PC
            ('desktop', 'desktop', 'pc', 'pc', False),      # already there
            ('text', None, 'frame', 'frame', False),        # closed: stays closed
        ):
            with tempfile.TemporaryDirectory() as tmp:
                app = FrameWork(Store(Path(tmp) / 'layout.json'))
                keyboard = app.framework_keyboard
                keyboard.mode, keyboard.own_mode, keyboard.target = mode, own_mode, target
                app.monitor_presses['pointer_request'] = ('pc-session', 0)
                reply = {'pointer_request': {'id': 1, 'screen': 'monitor-0'}}
                with patch.object(app.overlay, 'send', new=AsyncMock()) as sent:
                    await app._monitor_pointer_pressed(reply, snapshot)
                    await app._monitor_pointer_pressed(reply, snapshot)   # the same press, seen again
                if expected_target == 'pc' and mode != 'desktop':
                    self.assertEqual(keyboard.next_target, 'pc', 'it types on the PC once it opens')
                else:
                    self.assertEqual(keyboard.target, expected_target)
                if desktop_sent:
                    sent.assert_awaited_once_with({'type': 'desktop_keyboard', 'on': True})
                else:
                    sent.assert_not_awaited()


if __name__ == '__main__':
    unittest.main()

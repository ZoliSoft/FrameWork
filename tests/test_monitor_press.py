"""Presses on the PC's monitors from the Frame's laser (framework/monitor_press.py)."""
import asyncio
import threading
import unittest

from framework.monitor_press import MOST, MonitorPresses, valid_press


def press(phase, x=0.5, y=0.5, screen='monitor-0'):
    return {'type': 'monitor_press', 'screen': screen, 'phase': phase, 'x': x, 'y': y}


class MonitorPressTests(unittest.IsolatedAsyncioTestCase):
    async def test_presses_reach_the_pc_in_order_and_a_drag_only_its_latest_move(self):
        sent, answer = [], threading.Event()

        def call(method, path, body):
            self.assertEqual((method, path), ('POST', '/screens/press'))
            answer.wait(5)   # the PC slow to answer the first
            sent.append((body['phase'], body['x']))
        presses = MonitorPresses(call)
        presses.add(press('down', 0.1))
        await asyncio.sleep(0.05)   # the press is on its way
        for x in (0.2, 0.3, 0.4):
            presses.add(press('move', x))
        presses.add(press('up', 0.45))
        answer.set()
        await presses.task
        self.assertEqual(sent, [('down', 0.1), ('move', 0.4), ('up', 0.45)])

    async def test_a_pc_that_refuses_is_logged_once_and_the_rest_still_go(self):
        sent = []

        def call(method, path, body):
            sent.append(body['phase'])
            raise ValueError('Approve desktop control in the sharing dialog')
        presses = MonitorPresses(call)
        with self.assertLogs('framework', 'WARNING') as logs:
            presses.add(press('down'))
            presses.add(press('up'))
            await presses.task
        self.assertEqual((sent, len(logs.output)), (['down', 'up'], 1))

    async def test_hovers_between_presses_go_as_their_latest(self):
        sent, answer = [], threading.Event()

        def call(method, path, body):
            answer.wait(5)
            sent.append((body['phase'], body['x']))
        presses = MonitorPresses(call)
        presses.add(press('hover', 0.1))
        await asyncio.sleep(0.05)
        for x in (0.2, 0.3):
            presses.add(press('hover', x))
        presses.add(press('down', 0.3))
        presses.add(press('up', 0.3))
        answer.set()
        await presses.task
        self.assertEqual(sent, [('hover', 0.1), ('hover', 0.3), ('down', 0.3), ('up', 0.3)])

    async def test_too_many_waiting_drops_moves_first(self):
        hold = threading.Event()
        presses = MonitorPresses(lambda *_: hold.wait(5))
        presses.add(press('down'))
        await asyncio.sleep(0.05)
        for i in range(MOST + 10):
            presses.add(press('move', screen=f'monitor-{i % 2}'))   # two monitors: moves don't merge
        presses.add(press('up'))
        self.assertEqual(len(presses.waiting), MOST)
        self.assertEqual(presses.waiting[-1]['phase'], 'up')
        hold.set()
        await presses.task

    def test_only_valid_presses(self):
        self.assertEqual(valid_press(press('down', 0, 1)), {'screen': 'monitor-0', 'phase': 'down', 'x': 0.0, 'y': 1.0})
        self.assertEqual(valid_press(press('hover'))['phase'], 'hover')
        for bad in (press('click'), press('down', 1.5), press('down', float('nan')), press('down', True),
                    press('down', screen='Monitor 0'), {'phase': 'down', 'x': 0, 'y': 0}):
            self.assertIsNone(valid_press(bad), bad)


if __name__ == '__main__':
    unittest.main()

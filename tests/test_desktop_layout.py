"""The PC's display arrangement (pc/desktop_layout.py): Systems → Monitors → Arrangement."""
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'pc'))
import desktop_layout as layout  # noqa: E402


def output(ident, name, x, y, w, h, **extra):
    return {'id': ident, 'name': name, 'connected': True, 'enabled': True, 'pos': {'x': x, 'y': y},
            'size': {'width': w, 'height': h}, 'scale': 1, 'rotation': 1, 'priority': 2, **extra}


WIDE = {'id': '1', 'width': 3440, 'height': 1440, 'x': 0, 'y': 0, 'primary': True}
SIDE = {'id': '2', 'width': 1920, 'height': 1080, 'x': 3440, 'y': 0, 'primary': False}


class DesktopLayoutTest(unittest.TestCase):
    def test_kde_outputs_become_displays_in_logical_units(self):
        report = {'outputs': [
            output(1, 'DP-3', 0, 0, 3440, 1440, priority=1),
            output(2, 'HDMI-A-1', 3440, 0, 3840, 2160, scale=1.5, rotation=2),   # scaled and turned
            output(3, 'Virtual-FrameWork', -1920, 0, 1920, 1080),
            output(4, 'DP-1', 0, 0, 1920, 1080, enabled=False),                   # off: not on the desktop
            {'id': 5, 'name': 'broken', 'connected': True, 'enabled': True}]}
        displays = {d['name']: d for d in layout.kde_displays(report)}
        self.assertEqual(sorted(displays), ['DP-3', 'HDMI-A-1', 'Virtual-FrameWork'])
        self.assertTrue(displays['DP-3']['primary'])
        self.assertEqual(displays['DP-3']['kind'], 'physical')
        self.assertEqual((displays['HDMI-A-1']['width'], displays['HDMI-A-1']['height']), (1440, 2560))
        self.assertEqual(displays['HDMI-A-1']['pixels'], [2160, 3840])
        self.assertEqual(displays['Virtual-FrameWork']['kind'], 'virtual')
        self.assertEqual(displays['Virtual-FrameWork']['id'], '3')

    def test_a_layout_must_not_overlap_and_must_join_up(self):
        displays = [WIDE, SIDE]
        # Left of the wide monitor, its middle level with the monitor's: moved so the desktop starts at 0, 0.
        self.assertEqual(layout.plan(displays, {'1': [0, 0], '2': [-1920, 180]}, 'kde'),
                         {'1': [1920, 0], '2': [0, 180]})
        # Windows keeps its primary display's corner at 0, 0.
        self.assertEqual(layout.plan(displays, {'1': [0, 0], '2': [-1920, 180]}, 'windows'),
                         {'1': [0, 0], '2': [-1920, 180]})
        self.assertEqual(layout.plan(displays, {'1': [0, 0], '2': [0, 1440]}, 'kde'), {'1': [0, 0], '2': [0, 1440]})
        for wanted, why in (({'1': [0, 0], '2': [3000, 0]}, 'overlap'), ({'1': [0, 0], '2': [3441, 0]}, 'touch'),
                            ({'1': [0, 0], '2': [3440, 1440]}, 'touch'),          # corner to corner only
                            ({'1': [0, 0]}, 'changed'), ({'1': [0, 0], '2': [3440, 0], '3': [0, 2000]}, 'changed')):
            with self.assertRaisesRegex(ValueError, why, msg=wanted):
                layout.plan(displays, wanted, 'kde')

    def test_changes_are_checked_before_anything_moves(self):
        for change in (None, {}, {'displays': []}, {'displays': [{'id': '1', 'x': 0}]},
                       {'displays': [{'id': '1', 'x': 0.5, 'y': 0}]}, {'displays': [{'id': '1', 'x': True, 'y': 0}]},
                       {'displays': [{'id': '1', 'x': 1 << 20, 'y': 0}]}, {'displays': [{'id': 1, 'x': 0, 'y': 0}]},
                       {'displays': [{'id': '1', 'x': 0, 'y': 0}, {'id': '1', 'x': 0, 'y': 0}]},
                       {'displays': [{'id': '1', 'x': 0, 'y': 0}], 'more': 1}):
            with self.assertRaises(ValueError, msg=change):
                layout._positions(change)

    def test_kde_moves_only_what_changed_in_one_call(self):
        report = {'outputs': [output(1, 'DP-3', 0, 0, 3440, 1440, priority=1), output(7, 'Virtual-1', 3440, 0, 1920, 1080)]}
        calls = []

        def run(args, **_kw):
            calls.append(args)
            return subprocess.CompletedProcess(args, 0, stdout=__import__('json').dumps(report), stderr='')
        with patch.object(layout.hostos, 'WINDOWS', False), patch.object(layout.subprocess, 'run', side_effect=run):
            result = layout.arrange({'displays': [{'id': '1', 'x': 0, 'y': 0}, {'id': '7', 'x': -1920, 'y': 180}]})
        self.assertTrue(result['available'])
        moves = [c for c in calls if c[1:] != ['-j']]
        self.assertEqual(moves, [['kscreen-doctor', 'output.1.position.1920,0', 'output.7.position.0,180']])

    def test_without_kde_it_says_why(self):
        with patch.object(layout.hostos, 'WINDOWS', False), \
                patch.object(layout.subprocess, 'run', side_effect=FileNotFoundError('kscreen-doctor')):
            result = layout.read()
            self.assertFalse(result['available'])
            self.assertIn('display settings', result['note'])
            with self.assertRaisesRegex(ValueError, 'kscreen-doctor'):
                layout.arrange({'displays': [{'id': '1', 'x': 0, 'y': 0}]})
        failed = subprocess.CalledProcessError(1, ['kscreen-doctor'], stderr='Output 9 not found\n')
        with patch.object(layout.hostos, 'WINDOWS', False), patch.object(layout.subprocess, 'run', side_effect=failed):
            self.assertIn('Output 9 not found', layout.read()['note'])

    @unittest.skipUnless(sys.platform == 'win32', 'Windows only')
    def test_windows_reads_its_displays(self):
        result = layout.read()
        self.assertTrue(result['available'], result['note'])
        self.assertTrue(result['displays'])
        self.assertEqual(sum(d['primary'] for d in result['displays']), 1)


if __name__ == '__main__':
    unittest.main()

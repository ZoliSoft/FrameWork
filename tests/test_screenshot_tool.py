"""tools/screenshot_pc.py runs the window against a scratch configuration only."""
import json
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import screenshot_pc  # noqa: E402


class ScratchConfigTests(unittest.TestCase):
    def test_only_the_frame_address_and_service_token_are_copied(self):
        with tempfile.TemporaryDirectory() as real:
            state = Path(real) / 'framework-pc'
            state.mkdir()
            (state / 'gui.json').write_text(json.dumps({'frame_host': 'steamos@frame', 'card_order': ['x'],
                                                        'window_geometry': 'abc'}))
            (state / 'token').write_text('t' * 32)
            (state / 'auto_repair.json').write_text('{}')
            with patch.object(screenshot_pc, 'REAL_STATE', state):
                scratch = screenshot_pc.scratch_config()
                bare = screenshot_pc.scratch_config(pairing=False)
            try:
                copy = scratch / 'framework-pc'
                self.assertEqual(json.loads((copy / 'gui.json').read_text()), {'frame_host': 'steamos@frame'})
                self.assertEqual(sorted(p.name for p in copy.iterdir()), ['gui.json', 'token'])
                self.assertEqual(oct((copy / 'token').stat().st_mode & 0o777), '0o600')
                self.assertEqual(sorted(p.name for p in (bare / 'framework-pc').iterdir()), ['gui.json'])
            finally:
                shutil.rmtree(scratch)
                shutil.rmtree(bare)
            self.assertIn('card_order', (state / 'gui.json').read_text(), 'the real settings are untouched')

    def test_missing_real_settings_still_give_a_working_scratch(self):
        with patch.object(screenshot_pc, 'REAL_STATE', Path('/nonexistent/framework-pc')):
            scratch = screenshot_pc.scratch_config()
        try:
            self.assertEqual(json.loads((scratch / 'framework-pc/gui.json').read_text()), {})
            self.assertTrue(str(scratch).startswith(tempfile.gettempdir()))
            self.assertEqual(oct(os.stat(scratch / 'framework-pc').st_mode & 0o777), '0o700')
        finally:
            shutil.rmtree(scratch)


if __name__ == '__main__':
    unittest.main()

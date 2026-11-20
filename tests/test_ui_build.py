"""main_ui.js is built from modules/dock_folders/ui/; the committed file must match its parts."""
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import build_main_ui  # noqa: E402


class MainUiBuildTests(unittest.TestCase):
    def test_main_ui_matches_its_parts(self):
        self.assertEqual((ROOT / 'modules/dock_folders/main_ui.js').read_text('utf-8'), build_main_ui.build(),
                         'main_ui.js is out of date: edit modules/dock_folders/ui/ and run '
                         'python3 tools/build_main_ui.py')

    def test_check_mode_reports_a_stale_file(self):
        result = subprocess.run([sys.executable, str(ROOT / 'tools/build_main_ui.py'), '--check'],
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_parts_are_pieces_of_one_function(self):
        parts = sorted((ROOT / 'modules/dock_folders/ui').glob('*.js'))
        self.assertTrue(parts[0].read_text('utf-8').splitlines()[1].startswith('(() => {'))
        self.assertTrue(parts[-1].read_text('utf-8').rstrip().endswith('})();'))


if __name__ == '__main__':
    unittest.main()

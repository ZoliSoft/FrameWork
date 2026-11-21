"""tools/acceptance.py and the acceptance documents it reads and writes."""
import re
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import acceptance  # noqa: E402


class AcceptanceTests(unittest.TestCase):
    def test_the_checklist_has_unique_numbered_checks_in_lettered_sessions(self):
        sessions = acceptance.checklist()
        self.assertGreaterEqual(len(sessions), 10)
        seen = []
        for letter, (title, checks) in sessions.items():
            self.assertTrue(checks, title + ' has checks')
            numbers = [int(name.split('-')[1]) for name in checks]
            self.assertEqual(numbers, list(range(1, len(numbers) + 1)), title + ' numbers its checks in order')
            self.assertTrue(all(name.startswith(letter + '-') for name in checks))
            seen += checks
        self.assertEqual(len(seen), len(set(seen)))
        # Continuation lines belong to their check.
        self.assertIn('no new network debug port opens', sessions['U'][1]['U-02'])

    def test_every_recorded_result_names_a_real_check(self):
        known = {name for _t, checks in acceptance.checklist().values() for name in checks}
        for row in acceptance.results():
            self.assertIn(row[2], known)

    def test_record_status_and_latest_result(self):
        sessions = {'A': ('Area', {'A-01': 'one', 'A-02': 'two'}), 'B': ('Other', {'B-01': 'three'})}
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / 'results.md'
            acceptance.record('A-01', 'fail', 'broke | badly', '1.0.30-beta.1', '2026-11-20', path, sessions)
            acceptance.record('A-01', 'pass', '', '1.0.30-beta.2', '2026-11-21', path, sessions)
            acceptance.record('B-01', 'skip', 'no PC', '1.0.30-beta.2', '2026-11-21', path, sessions)
            rows = acceptance.results(path)
            self.assertEqual(rows[0], ('2026-11-20', '1.0.30-beta.1', 'A-01', 'fail', 'broke / badly'))
            self.assertEqual(acceptance.latest(rows)['A-01'][3], 'pass')
            self.assertEqual(acceptance.status(sessions, rows), [('A', 'Area', 1, 0, 1), ('B', 'Other', 0, 0, 1)])
            self.assertTrue(path.read_text().startswith('# FrameWork acceptance results'))
            for bad in (('Z-09', 'pass'), ('A-01', 'maybe')):
                with self.assertRaises(ValueError):
                    acceptance.record(*bad, path=path, sessions=sessions, build='x', date='2026-11-21')
            with self.assertRaises(ValueError):
                acceptance.record('A-02', 'pass', build='a|b', date='2026-11-21', path=path, sessions=sessions)
            self.assertEqual(len(acceptance.results(path)), 3)

    def test_the_build_defaults_to_an_installed_or_source_version(self):
        self.assertRegex(acceptance.default_build(), r'^\d+\.\d+\.\d+')
        self.assertTrue(re.match(r'^\| Date \| Build', acceptance.RESULTS_HEADER.splitlines()[-2]))


if __name__ == '__main__':
    unittest.main()

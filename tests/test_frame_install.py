"""OneClick release and remote command validation."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'pc'))
from frame_install import available_updates, install_archive_name, installation_script, newer_release, preflight_script  # noqa: E402


class FrameInstallTests(unittest.TestCase):
    def test_releases_are_strict_semantic_versions(self):
        self.assertTrue(newer_release('v1.0.15'))
        self.assertFalse(newer_release('v1.0.14'))
        self.assertFalse(newer_release('v1.0.13'))
        self.assertFalse(newer_release('v1.0.12'))
        self.assertFalse(newer_release('v1.0.15; echo unsafe'))

    def test_update_targets_are_checked_independently(self):
        cases = (
            ('1.0.12', '1.0.12', {'frame', 'pc'}),
            ('1.0.12', '1.0.13', {'frame'}),
            ('1.0.13', '1.0.12', {'pc'}),
            ('1.0.13', '1.0.13', set()),
            (None, '1.0.12', {'pc'}),
        )
        for frame, pc, expected in cases:
            with self.subTest(frame=frame, pc=pc):
                self.assertEqual(available_updates('v1.0.13', frame, pc), expected)

    def test_remote_archive_is_scoped_and_shell_safe(self):
        archive = install_archive_name('a' * 32)
        self.assertIn('frameworkctl.py', preflight_script(archive))
        self.assertIn('install.sh', installation_script(archive))
        for invalid in ('/tmp/file.tar.gz', archive + '; echo unsafe', '../file.tar.gz'):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                preflight_script(invalid)
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                installation_script(invalid)

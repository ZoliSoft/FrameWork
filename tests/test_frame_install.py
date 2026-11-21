"""OneClick release and remote command validation."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'pc'))
from frame_install import (SOURCE_VERSION, available_updates, install_archive_name, installation_script,
                           latest_release_tag, newer_release, parse_release_manifest,
                           preflight_script)  # noqa: E402


class FrameInstallTests(unittest.TestCase):
    def test_releases_are_strict_semantic_versions(self):
        # Relative to this source's own version, so a version bump needs no edit here.
        major, minor, patch_level = map(int, SOURCE_VERSION.split('.'))
        self.assertTrue(newer_release(f'v{major}.{minor}.{patch_level + 1}'))
        self.assertTrue(newer_release(f'v{major}.{minor + 1}.0'))
        self.assertTrue(newer_release(f'v{major + 1}.0.0'))
        self.assertFalse(newer_release('v' + SOURCE_VERSION))
        for older in range(max(0, patch_level - 6), patch_level):
            self.assertFalse(newer_release(f'v{major}.{minor}.{older}'))
        self.assertFalse(newer_release('v1.0.12'))
        self.assertFalse(newer_release(f'v{major}.{minor}.{patch_level + 1}-dev'))
        self.assertFalse(newer_release('v1.0.18; echo unsafe'))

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

    def test_release_manifest_can_offer_only_the_pc_update(self):
        tag = 'v1.0.20'
        versions = parse_release_manifest(
            b'{"tag":"v1.0.20","frame_version":"1.0.19","pc_version":"1.0.20"}', tag)
        self.assertEqual(versions, {'frame': '1.0.19', 'pc': '1.0.20'})
        self.assertEqual(available_updates(tag, '1.0.19', '1.0.19', versions), {'pc'})
        with self.assertRaises(ValueError):
            parse_release_manifest(b'{"tag":"v1.0.20","frame_version":"1.0.21","pc_version":"1.0.20"}', tag)

    def test_remote_archive_is_scoped_and_shell_safe(self):
        archive = install_archive_name('a' * 32)
        self.assertIn('frameworkctl.py', preflight_script(archive))
        self.assertIn('install.sh', installation_script(archive))
        for invalid in ('/tmp/file.tar.gz', archive + '; echo unsafe', '../file.tar.gz'):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                preflight_script(invalid)
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                installation_script(invalid)

    def test_latest_release_is_selected_from_github_refs(self):
        refs = (b'abc\trefs/tags/v1.0.14\n'
                b'def\trefs/tags/v1.0.15\n'
                b'ghi\trefs/tags/v1.0.15-rc1\n'
                b'jkl\trefs/tags/v1.0.9\n')
        self.assertEqual(latest_release_tag(refs), 'v1.0.15')
        self.assertIsNone(latest_release_tag(b'no release tags'))
        with self.assertRaises(ValueError):
            latest_release_tag(b'x' * (128 * 1024 + 1))

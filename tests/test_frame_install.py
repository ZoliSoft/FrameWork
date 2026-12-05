"""OneClick release and remote command validation."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'pc'))
from frame_install import (SOURCE_VERSION, available_updates, install_archive_name, installation_script,
                           is_prerelease, latest_release_tag, newer_release, parse_release_manifest,
                           release_notes, version_tuple,
                           preflight_script)  # noqa: E402


class FrameInstallTests(unittest.TestCase):
    def test_releases_are_strict_semantic_versions(self):
        # Relative to this source's own version, so a version bump needs no edit here.
        major, minor, patch_level = map(int, SOURCE_VERSION.split('-')[0].split('.'))
        self.assertTrue(newer_release(f'v{major}.{minor}.{patch_level + 1}'))
        self.assertTrue(newer_release(f'v{major}.{minor + 1}.0'))
        self.assertTrue(newer_release(f'v{major + 1}.0.0'))
        self.assertFalse(newer_release('v' + SOURCE_VERSION))
        # A beta of this version is the stable release's predecessor: the stable one is newer.
        self.assertEqual(newer_release(f'v{major}.{minor}.{patch_level}'), SOURCE_VERSION != f'{major}.{minor}.{patch_level}')
        for older in range(max(0, patch_level - 6), patch_level):
            self.assertFalse(newer_release(f'v{major}.{minor}.{older}'))
        self.assertFalse(newer_release('v1.0.12'))
        self.assertFalse(newer_release(f'v{major}.{minor}.{patch_level + 1}-dev'))
        self.assertFalse(newer_release('v1.0.18; echo unsafe'))

    def test_prerelease_order(self):
        order = ['1.0.28', '1.0.29-test.1', '1.0.29-beta.1', '1.0.29-beta.10',
                 '1.0.29-RC.1', '1.0.29-rc.2', '1.0.29-RC.10', '1.0.29', '1.0.30-beta.1', '1.0.30']
        self.assertEqual(sorted(reversed(order), key=version_tuple), order)
        self.assertTrue(is_prerelease('v1.0.29-beta.1'))
        self.assertTrue(is_prerelease('v1.0.29-test.1'), 'the Beta channel\'s first name still reads')
        self.assertTrue(is_prerelease('v1.0.29-RC.1'))
        self.assertFalse(is_prerelease('v1.0.29'))
        self.assertLess(version_tuple('1.0.30-test.1'), version_tuple('1.0.30'))
        for bad in ('v1.0.29-beta', 'v1.0.29-RC', 'v1.0.29-RC.1; rm', 'v1.0.29-beta.1; rm', '1.0'):
            self.assertIsNone(version_tuple(bad))
        # Moving from a beta to its stable release is an update; back to an older stable is not.
        self.assertTrue(newer_release('v1.0.29', '1.0.29-beta.3'))
        self.assertFalse(newer_release('v1.0.28', '1.0.29-beta.3'))
        self.assertFalse(newer_release('v1.0.29-beta.3', '1.0.29'))

    def test_channels_choose_the_newest_tag_they_offer(self):
        refs = b''.join(b'abc\trefs/tags/' + tag + b'\n' for tag in
                        (b'v1.0.28', b'v1.0.29-beta.2', b'v1.0.29-beta.10', b'v1.0.29-test.1', b'v1.0.27', b'not-a-release'))
        self.assertEqual(latest_release_tag(refs), 'v1.0.28', 'Stable never offers a beta')
        self.assertEqual(latest_release_tag(refs, 'stable'), 'v1.0.28')
        self.assertEqual(latest_release_tag(refs, 'beta'), 'v1.0.29-beta.10')
        refs += b'abc\trefs/tags/v1.0.29-RC.1\nabc\trefs/tags/v1.0.29-RC.9^{}\n'
        self.assertEqual(latest_release_tag(refs, 'stable'), 'v1.0.28')
        self.assertEqual(latest_release_tag(refs, 'beta'), 'v1.0.29-RC.1')
        refs += b'abc\trefs/tags/v1.0.29\n'
        self.assertEqual(latest_release_tag(refs, 'beta'), 'v1.0.29', 'the stable release supersedes its betas')
        # Apps before channels read only plain tags (their pattern), so betas stay invisible to them.
        import re
        old = re.findall(rb'refs/tags/(v?\d+\.\d+\.\d+)\s*$', refs, re.MULTILINE)
        self.assertNotIn(b'v1.0.29-beta.10', old)

    def test_release_notes_cover_what_changed_since_the_installed_version(self):
        notes = 'Intro\n\n' + '\n\n'.join(f'# FrameWork v{v} (development) — title {v}\n\nBody {v}.'
                                           for v in ('1.0.30-beta.1', '1.0.29', '1.0.29-beta.2', '1.0.28', '1.0.27'))
        headings = lambda text: [line.split(' (')[0] for line in text.splitlines() if line.startswith('# ')]
        self.assertEqual(headings(release_notes(notes, 'v1.0.29', '1.0.27')),
                         ['# FrameWork v1.0.29', '# FrameWork v1.0.29-beta.2', '# FrameWork v1.0.28'])
        self.assertEqual(headings(release_notes(notes, 'v1.0.29')), ['# FrameWork v1.0.29'])
        self.assertIn('Body 1.0.29.', release_notes(notes, 'v1.0.29'))
        self.assertNotIn('Intro', release_notes(notes, 'v1.0.30-beta.1', '1.0.20'))
        self.assertEqual(len(headings(release_notes(notes, 'v1.0.30-beta.1', '1.0.20', limit=2))), 2)
        self.assertEqual(release_notes(notes, 'v1.0.31'), '')
        self.assertEqual(release_notes(None, 'v1.0.29'), '')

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

    def test_the_frame_password_reaches_install_sh_on_its_stdin_only(self):
        archive = install_archive_name('b' * 32)
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'source'
            source.mkdir()
            (source / 'install.sh').write_bytes(b'#!/bin/bash\r\nset -Eeuo pipefail\r\n'
                                                b'IFS= read -r p || true; printf "%s|%s|" "${FRAMEWORK_SUDO_STDIN:-}" "$p"\r\n'
                                                b'if [[ -t 0 ]]; then echo tty; fi\r\n')
            packed = Path(folder) / 'bundle.tar.gz'
            subprocess.run(['tar', '-czf', str(packed), '-C', str(source), 'install.sh'], check=True)
            for password, expected in (("it's $HOME `x` \\", "1|it's $HOME `x` \\|"), ('', '||')):
                with self.subTest(password=password):
                    script = installation_script(archive, password=password)
                    script = script.replace(archive, str(packed)).replace(f'rm -f -- "{packed}"', 'true')
                    result = subprocess.run(['bash', '-s'], input=script, capture_output=True, text=True, check=True)
                    self.assertEqual(result.stdout, expected)
        with self.assertRaises(ValueError):
            installation_script(archive, password='one\ntwo')

    def test_readiness_uses_password_stdin_only_after_authorization(self):
        archive = install_archive_name('c' * 32)
        self.assertNotIn('close-debugger-forwards', preflight_script(archive))
        password = "literal $HOME ' password"
        script = preflight_script(archive, password=password)
        self.assertIn('close-debugger-forwards <<\'FRAMEWORK_PASSWORD_', script)
        self.assertIn('\n' + password + '\n', script)
        self.assertLess(script.index('close-debugger-forwards'), script.index('frameworkctl.py" preflight'))
        subprocess.run(['bash', '-n'], input=script, text=True, check=True)
        with self.assertRaises(ValueError):
            preflight_script(archive, password='two\nlines')

    def test_latest_release_is_selected_from_github_refs(self):
        refs = (b'abc\trefs/tags/v1.0.14\n'
                b'def\trefs/tags/v1.0.15\n'
                b'ghi\trefs/tags/v1.0.15-rc1\n'
                b'jkl\trefs/tags/v1.0.9\n')
        self.assertEqual(latest_release_tag(refs), 'v1.0.15')
        self.assertIsNone(latest_release_tag(b'no release tags'))
        with self.assertRaises(ValueError):
            latest_release_tag(b'x' * (128 * 1024 + 1))

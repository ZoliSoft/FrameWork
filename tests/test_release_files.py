"""Releases from GitHub's release files: choosing, checking, downloading, and what updates from them."""
import asyncio
import email.message
import hashlib
import io
import json
import os
import subprocess
import sys
import tarfile
import tempfile
import unittest
import urllib.error
import urllib.request
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
for folder in (ROOT, ROOT / 'framework', ROOT / 'pc', ROOT / 'tools'):
    sys.path.insert(0, str(folder))
import build_release  # noqa: E402
import frame_install  # noqa: E402
import release_files  # noqa: E402
from framework import frame_updates  # noqa: E402
from release_files import NotPublic, Releases, frame_package, pc_package, unpack  # noqa: E402


class GitHub:
    """Serves releases as GitHub does; `private` answers 404 to everything."""
    def __init__(self):
        self.releases, self.files, self.private, self.asked = [], {}, False, []

    def add(self, tag, files, **more):
        files = dict(files)
        files.setdefault('release.json', json.dumps({'tag': tag, 'frame_version': tag[1:], 'pc_version': tag[1:]}).encode())
        files.setdefault('RELEASE_NOTES.md', f'# FrameWork {tag}: x\n\nNews of {tag}.\n'.encode())
        files.setdefault('SHA256SUMS', ''.join(f'{hashlib.sha256(data).hexdigest()}  {name}\n'
                                               for name, data in files.items()).encode())
        self.releases.append({'tag_name': tag, 'draft': False, 'assets': [{'name': name} for name in files], **more})
        self.files.update({(tag, name): data for name, data in files.items()})

    def open(self, request, timeout):
        address = request.full_url
        self.asked.append(address)
        data = None
        if not self.private and address.startswith('https://api.github.com/repos/ZoliSoft/FrameWork/releases?'):
            data = json.dumps(self.releases).encode()
        elif not self.private and '/releases/download/' in address:
            data = self.files.get(tuple(address.split('/')[-2:]))
        if data is None:
            raise urllib.error.HTTPError(address, 404, 'Not Found', email.message.Message(), io.BytesIO())
        reply = io.BytesIO(data)
        reply.headers = {'Content-Length': str(len(data))}
        return reply


def packed(files):
    out = io.BytesIO()
    with tarfile.open(fileobj=out, mode='w:gz') as package:
        for name, data in files.items():
            info = tarfile.TarInfo(name)
            info.size = len(data)
            package.addfile(info, io.BytesIO(data))
    return out.getvalue()


class ReleaseFilesTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.work, self.github = Path(work.name), GitHub()
        self.releases = Releases(open=self.github.open)

    def test_the_newest_on_each_channel(self):
        for tag in ('v1.2.0', 'v1.3.0-beta.2', 'v1.3.0-RC.1', 'v1.1.9'):
            self.github.add(tag, {})
        self.github.add('v1.4.0', {}, draft=True)
        self.github.releases.append({'tag_name': 'v1.5.0', 'draft': False, 'assets': []})   # no files: not one of these
        self.github.releases.append({'tag_name': 'nightly', 'draft': False, 'assets': [{'name': 'SHA256SUMS'}]})
        self.assertEqual(self.releases.latest('stable'), 'v1.2.0')
        self.assertEqual(self.releases.latest('beta'), 'v1.3.0-RC.1')
        manifest, notes = self.releases.details('v1.3.0-RC.1')
        self.assertEqual(release_files.parse_release_manifest(manifest, 'v1.3.0-RC.1'),
                         {'frame': '1.3.0-RC.1', 'pc': '1.3.0-RC.1'})
        self.assertIn('News of v1.3.0-RC.1', release_files.release_notes(notes, 'v1.3.0-RC.1'))
        manifest, notes = self.releases.details('v1.2.0')
        self.assertEqual(release_files.parse_release_manifest(manifest, 'v1.2.0'), {'frame': '1.2.0', 'pc': '1.2.0'})
        self.assertIn('News of v1.2.0', notes)

    def test_private_or_empty_is_not_public(self):
        self.assertRaises(NotPublic, self.releases.latest)
        self.github.private = True
        self.assertRaises(NotPublic, self.releases.latest)
        self.assertRaises(NotPublic, self.releases.details, 'v1.2.0')

    def test_a_private_repository_is_read_through_the_api_with_a_token(self):
        """With the github-token file's token: the releases and their files through GitHub's API,
        the token sent to api.github.com alone (and an asset is the file itself, not its details)."""
        self.github.add('v1.3.0-beta.2', {'FrameWork-PC.AppImage': b'appimage'})
        self.github.private = True
        token, sent = 'github_pat_' + 'A1b2' * 10, []
        assets = {}

        def api(request, timeout):
            address = request.full_url
            authorised = request.unredirected_hdrs.get('Authorization') == 'Bearer ' + token
            sent.append((address, 'Authorization' in request.unredirected_hdrs or 'Authorization' in request.headers))
            if not authorised:
                raise urllib.error.HTTPError(address, 404, 'Not Found', email.message.Message(), io.BytesIO())
            if address.endswith('/releases?per_page=50'):
                data = json.dumps(self.github.releases).encode()
            elif '/releases/tags/' in address:
                tag = address.rsplit('/', 1)[1]
                listed = [{'name': name, 'url': f'https://api.github.com/repos/ZoliSoft/FrameWork/releases/assets/{index}'}
                          for index, (owner, name) in enumerate(self.github.files) if owner == tag]
                assets.update({item['url']: (tag, item['name']) for item in listed})
                data = json.dumps({'tag_name': tag, 'assets': listed + [{'name': 'evil', 'url': 'https://evil.example/x'}]}).encode()
            else:
                self.assertEqual(request.headers.get('Accept'), 'application/octet-stream')
                data = self.github.files[assets[address]]
            reply = io.BytesIO(data)
            reply.headers = {'Content-Length': str(len(data))}
            return reply
        private = Releases(open=api, token=token)
        self.assertEqual(private.latest('beta'), 'v1.3.0-beta.2')
        self.assertIn('News of', private.details('v1.3.0-beta.2')[1])
        self.assertEqual(private.download('v1.3.0-beta.2', 'FrameWork-PC.AppImage', self.work).read_bytes(), b'appimage')
        self.assertTrue(all(address.startswith('https://api.github.com/') and carried for address, carried in sent))
        with self.assertRaises(NotPublic):
            private._file('v1.3.0-beta.2', 'evil')   # only the repository's own asset addresses
        # No token: still private. A token GitHub refuses says so.
        self.assertRaises(NotPublic, Releases(open=api).latest)
        refused = lambda request, timeout: (_ for _ in ()).throw(
            urllib.error.HTTPError(request.full_url, 401, 'Bad credentials', email.message.Message(), io.BytesIO()))
        with self.assertRaisesRegex(RuntimeError, 'did not accept the token in github-token'):
            Releases(open=refused, token=token).latest()
        with self.assertRaises(ValueError):
            Releases(token='not a token')
        # A redirect (the file's signed address) never carries it.
        request = urllib.request.Request('https://api.github.com/repos/ZoliSoft/FrameWork/releases/assets/1')
        request.add_unredirected_header('Authorization', 'Bearer ' + token)
        moved = release_files.Redirects().redirect_request(request, None, 302, 'Found', {},
                                                           'https://release-assets.githubusercontent.com/f')
        self.assertNotIn('Authorization', {**moved.headers, **moved.unredirected_hdrs})

    def test_the_token_file_is_read_only_when_private_to_the_user(self):
        path = self.work / 'github-token'
        self.assertIsNone(frame_install.github_token(path))
        path.write_text('  ghp_' + 'x' * 36 + '\n')
        path.chmod(0o600)
        self.assertEqual(frame_install.github_token(path), 'ghp_' + 'x' * 36)
        if os.name != 'nt':
            path.chmod(0o644)
            with self.assertRaisesRegex(RuntimeError, 'chmod 600'):
                frame_install.github_token(path)
            path.chmod(0o600)
        path.write_text('password=hunter2')
        with self.assertRaisesRegex(RuntimeError, 'does not hold a GitHub token'):
            frame_install.github_token(path)
        self.assertEqual(frame_install.TOKEN_FILE.parts[-2:], ('framework-pc', 'github-token'))

    def test_only_a_whole_file_with_the_right_checksum_arrives(self):
        data = os.urandom(700_000)
        self.github.add('v1.2.0', {'a.bin': data})
        seen = []
        path = self.releases.download('v1.2.0', 'a.bin', self.work, lambda *now: seen.append(now))
        self.assertEqual(path.read_bytes(), data)
        self.assertEqual(seen[-1], (len(data), len(data)))
        path.unlink()
        for wrong in (data[:-1], data + b'x', os.urandom(700_000)):
            self.github.files['v1.2.0', 'a.bin'] = wrong
            with self.assertRaisesRegex(ValueError, 'checksum'):
                self.releases.download('v1.2.0', 'a.bin', self.work)
        self.github.files['v1.2.0', 'release.json'] += b' '
        with self.assertRaisesRegex(ValueError, 'checksums'):
            self.releases.details('v1.2.0')
        self.assertRaises(NotPublic, self.releases.download, 'v1.2.0', 'b.bin', self.work)
        self.assertEqual(list(self.work.iterdir()), [])

    def test_only_github_over_https(self):
        for address, ok in (('https://github.com/x', True), ('https://release-assets.githubusercontent.com/x', True),
                            ('http://github.com/x', False), ('https://github.com.evil.example/x', False),
                            ('https://evilgithubusercontent.com/x', False), ('file:///etc/passwd', False)):
            self.assertEqual(release_files.allowed(address), ok, address)
        redirect = release_files.Redirects()
        with self.assertRaises(urllib.error.URLError):
            redirect.redirect_request(None, None, 302, 'Found', {}, 'https://example.com/x')
        for tag in ('../x', 'v1', 'v1.2.0/../x'):
            self.assertRaises(ValueError, self.releases.details, tag)
        with self.assertRaisesRegex(RuntimeError, 'Could not reach GitHub'):
            Releases(open=lambda *_a, **_k: (_ for _ in ()).throw(urllib.error.URLError('no route'))).latest()

    def test_a_package_unpacks_only_into_its_folder(self):
        package = self.work / 'x.tar.gz'
        package.write_bytes(packed({'../out': b'x'}))
        (self.work / 'in').mkdir()
        self.assertRaises(RuntimeError, unpack, package, self.work / 'in')
        self.assertFalse((self.work / 'out').exists())
        package.write_bytes(b'not a package')
        self.assertRaises(RuntimeError, unpack, package, self.work / 'in')

    def test_the_pc_takes_what_it_updates(self):
        frame, pc = packed({'install.sh': b'f'}), packed({'pc/install-pc.sh': b'p'})
        self.github.add('v1.2.0', {frame_package('v1.2.0'): frame, pc_package('v1.2.0'): pc})
        self.assertEqual(frame_install.latest_release('stable', self.releases)['tag'], 'v1.2.0')
        said = []
        frame_install.download_release('v1.2.0', self.work, ['frame', 'pc'], self.releases, said.append)
        self.assertEqual((self.work / 'frame-install.tar.gz').read_bytes(), frame)
        self.assertEqual((self.work / 'source/pc/install-pc.sh').read_bytes(), b'p')
        self.assertEqual(sorted(path.name for path in self.work.iterdir()), ['frame-install.tar.gz', 'source'])
        self.assertIn('Downloading FrameWork v1.2.0 · 100%', said)
        for what in ([], ['windows']):
            self.assertRaises(ValueError, frame_install.download_release, 'v1.2.0', self.work, what, self.releases)

    def test_an_installed_windows_pc_updates_from_its_setup_program(self):
        frame, setup = packed({'install.sh': b'f'}), b'MZ setup'
        self.github.add('v1.2.0', {frame_package('v1.2.0'): frame, release_files.PC_WINDOWS_SETUP: setup,
                                   pc_package('v1.2.0'): packed({'pc/install-pc.sh': b'p'})})
        with patch('frame_install.hostos.windows_install', return_value={'version': '1.1.0'}):
            frame_install.download_release('v1.2.0', self.work, ['frame', 'pc'], self.releases)
            self.assertEqual((self.work / release_files.PC_WINDOWS_SETUP).read_bytes(), setup)
            self.assertFalse((self.work / 'source').exists(), 'no source tree: the setup program installs it')
            self.github.private = True
            with self.assertRaisesRegex(RuntimeError, 'Download FrameWork-PC-Setup.exe from the GitHub release page'):
                frame_install.download_release('v1.2.0', self.work, ['pc'], self.releases)

    def test_a_private_repository_is_read_through_git(self):
        self.github.private = True
        calls = []

        def git(*arguments, **_options):
            calls.append(arguments)
            if 'ls-remote' in arguments:
                return b'1\trefs/tags/v1.1.0\n2\trefs/tags/v1.2.0-beta.1\n'
            if arguments[0] == 'clone':
                source = Path(arguments[-1])
                for name in frame_install.FRAME_SOURCES:
                    (source / name).parent.mkdir(parents=True, exist_ok=True)
                    (source / name).write_text(name)
            if arguments[-1].endswith('release.json'):
                return b'{"tag":"v1.1.0","frame_version":"1.1.0","pc_version":"1.1.0"}'
            return b'notes'
        with patch('frame_install.git', git):
            found = frame_install.latest_release('stable', self.releases)
            self.assertEqual((found['tag'], found['notes']), ('v1.1.0', 'notes'))
            frame_install.download_release('v1.1.0', self.work, ['frame'], self.releases)
        with tarfile.open(self.work / 'frame-install.tar.gz') as package:
            self.assertEqual(sorted(package.getnames()), sorted(frame_install.FRAME_SOURCES))
        # And without git (a Windows PC has none): said plainly.
        with patch('frame_install.subprocess.run', side_effect=FileNotFoundError):
            with self.assertRaisesRegex(RuntimeError, 'Git is unavailable'):
                frame_install.latest_release('stable', self.releases)

    def test_the_frame_updates_itself_without_git_or_a_key(self):
        def run(args, **_options):
            calls.append(args)
            return SimpleNamespace(returncode=0, stdout=b'', stderr=b'')
        calls = []
        manifest = b'{"tag":"v9.0.0","frame_version":"9.0.0","pc_version":"9.0.0"}'
        self.github.add('v9.0.0', {'release.json': manifest, frame_package('v9.0.0'): packed(
            {'install.sh': b'#!/bin/bash\n', 'release.json': manifest, 'frameworkctl.py': b''})})
        updates = frame_updates.FrameUpdates(self.work / 'config', self.work / 'cache', run=run, releases=self.releases)

        async def update():
            updates.start_check()
            await updates.task
            self.assertEqual((updates.check['latest'], updates.check['access']), ('v9.0.0', 'public'), updates.error)
            updates.start_download()
            await updates.task
        asyncio.run(update())
        self.assertEqual(updates.error, '')
        stage = Path(updates.prepared['stage'])
        self.assertTrue((stage / 'install.sh').is_file())
        self.assertEqual([call[0] for call in calls], ['python3'], 'the preflight, and no git')
        self.assertEqual(list((self.work / 'cache').iterdir()), [stage])

    def test_a_built_release_holds_what_updates_need(self):
        if subprocess.run(['git', 'rev-parse'], cwd=ROOT, capture_output=True, check=False).returncode:
            self.skipTest('not a git checkout')
        tag = build_release.build(self.work)
        with tarfile.open(self.work / frame_package(tag)) as package:
            frame = set(package.getnames())
        with tarfile.open(self.work / pc_package(tag)) as package:
            pc = set(package.getnames())
        for name in ('install.sh', 'release.json', 'frameworkctl.py', 'framework/server.py', 'LICENSE', 'docs/THIRD_PARTY_NOTICES.md',
                     'modules/dock_folders/main_ui.js', 'native/frame_overlay.cpp', 'tools/cooling_controller.py'):
            self.assertIn(name, frame)
        self.assertNotIn('pc', frame)
        self.assertTrue(frame < pc)
        self.assertTrue({'pc/install-pc.sh', 'pc/pc_gui/common.py', 'pc/native/openvr/openvr.h'} <= pc)
        sums = (self.work / 'SHA256SUMS').read_text()
        for name in ('release.json', 'RELEASE_NOTES.md', 'uninstall.sh', frame_package(tag), pc_package(tag),
                     build_release.FRAME_INSTALLER):
            self.assertIn(f'{hashlib.sha256((self.work / name).read_bytes()).hexdigest()}  {name}\n', sums)
        self.assertEqual((self.work / 'uninstall.sh').read_bytes(), (ROOT / 'uninstall.sh').read_bytes())
        self.assertNotIn('release-page', sums)
        installer = self.work / build_release.FRAME_INSTALLER
        checked = subprocess.run(['bash', str(installer), '--check'], capture_output=True, text=True, timeout=15)
        self.assertEqual(checked.returncode, 0, checked.stderr)
        self.assertIn(tag, checked.stdout)
        # What the app asks of the source when it packs one itself is what the package holds.
        self.assertTrue(set(frame_install.FRAME_SOURCES) <= set(build_release.FRAME))

    def test_every_bundle_sent_to_the_frame_holds_what_its_installer_copies(self):
        # v1.1.1-beta.11's install.sh copied LICENSE and the notices, but the bundles the PC app
        # sends left them out, so installs from the PC failed.
        import re
        import build_windows
        root = Path(__file__).resolve().parents[1]
        copied = set(re.findall(r'"\$SOURCE_DIR/([^"$*]+?)"', (root / 'install.sh').read_text()))
        copied |= {'LICENSE', 'docs/THIRD_PARTY_NOTICES.md'}   # copied in a loop
        script = (root / 'pc/install-pc.sh').read_text().replace('\\\n', ' ')
        tar = re.search(r'tar -czf "\$dest/frame-install\.tar\.gz" -C "\$here/\.\." (.+)', script).group(1).split()
        for sources in (frame_install.FRAME_SOURCES, build_windows.FRAME_SOURCES, tar, build_release.FRAME):
            for name in copied:
                self.assertTrue(any(name == source or name.startswith(source.rstrip('/') + '/') for source in sources),
                                (name, sources))

    def test_standalone_frame_installer_verifies_runs_and_cleans_up_its_archive(self):
        archive = self.work / 'payload.tar.gz'
        archive.write_bytes(packed({
            'install.sh': b'#!/bin/bash\ntest -f frameworkctl.py || exit 8\nprintf "%s" "$PWD"\nexit 2\n',
            'frameworkctl.py': b'',
        }))
        installer = self.work / 'FrameWork Frame.run'
        build_release.build_frame_installer(installer, archive, 'v1.2.0')
        self.assertTrue(os.access(installer, os.X_OK))

        def run(*arguments):
            return subprocess.run(['bash', str(installer), *arguments], cwd=self.work,
                                  env={**os.environ, 'TMPDIR': str(self.work)},
                                  capture_output=True, text=True, timeout=15)

        self.assertEqual(run('--version').stdout.strip(), 'v1.2.0')
        self.assertEqual(run('--check').returncode, 0)
        self.assertIn('Usage:', run('--unexpected').stderr)
        result = run()
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertTrue(result.stdout.startswith(str(self.work / 'framework-frame-install-')), result.stdout)
        self.assertFalse(Path(result.stdout).exists())
        with installer.open('ab') as file:
            file.write(b'broken download')
        corrupted = run()
        self.assertEqual(corrupted.returncode, 1)
        self.assertIn('failed its SHA-256 check', corrupted.stderr)
        self.assertEqual(corrupted.stdout, '')


if __name__ == '__main__':
    unittest.main()

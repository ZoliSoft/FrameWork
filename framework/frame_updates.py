"""Updates FrameWork on the Frame by itself, without the PC companion (Settings → Updates).

The Frame checks GitHub for the newest release on its update channel (Stable: vX.Y.Z tags; Beta:
vX.Y.Z-beta.N too), reads that tag's release.json and release notes, and on request downloads the
tag, runs its read-only preflight and then its own install.sh in a transient systemd unit of its
own: install.sh restarts framework.service at its end (and puts the previous release back if the
new one does not start), which ends this process, so the unit outlives it and leaves its result in
`update_install.json` for the next start to report.

While the repository is private, GitHub needs a key to let the Frame read it: the Frame makes a
read-only deploy key (`update_key`, ed25519, kept in the settings folder, readable by this user
only) whose public half is added to the repository's Deploy keys once. Without one, the public
https address is tried. GitHub's host key is pinned (update_known_hosts).

The release rules here are the PC app's (pc/frame_install.py); tests/test_frame_updates.py checks
both agree."""
import asyncio
import json
import os
import re
import shutil
import socket
import subprocess
import tempfile
import time
import uuid
from pathlib import Path

from . import __version__ as VERSION
from .config import ROOT

HTTPS_REPO = 'https://github.com/ZoliSoft/FrameWork.git'
SSH_REPO = 'git@github.com:ZoliSoft/FrameWork.git'
DEPLOY_KEYS_PAGE = 'github.com/ZoliSoft/FrameWork/settings/keys'
# GitHub's published SSH host key (docs.github.com, "GitHub's SSH key fingerprints").
GITHUB_HOST_KEY = 'github.com ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl'
CHANNELS = ('stable', 'beta')
PRERELEASE = r'(?:-(beta|test)\.(\d+))?'
TAG = re.compile(r'^v?(\d+)\.(\d+)\.(\d+)' + PRERELEASE + '$')
NOTE_HEADING = re.compile(r'^# FrameWork v([^\s:]+)', re.MULTILINE)
MAX_NOTES = 512 * 1024
CACHE = Path(os.environ.get('XDG_CACHE_HOME', str(Path.home() / '.cache'))) / 'framework'


def version_tuple(value):
    """A comparable key, or None; a beta sorts before its stable release (as pc/frame_install.py)."""
    match = TAG.fullmatch(value) if isinstance(value, str) else None
    if not match:
        return None
    major, minor, patch, kind, number = match.groups()
    return (int(major), int(minor), int(patch), 0 if kind else 1, int(number or 0), 1 if kind == 'beta' else 0)


def is_prerelease(value):
    match = TAG.fullmatch(value) if isinstance(value, str) else None
    return bool(match and match.group(4))


def latest_release_tag(raw, channel='stable'):
    if not isinstance(raw, bytes) or len(raw) > 128 * 1024:
        raise ValueError('Tag list is too large')
    tags = [item.decode('ascii') for item in
            re.findall(rb'refs/tags/(v?\d+\.\d+\.\d+(?:-(?:beta|test)\.\d+)?)\s*$', raw, re.MULTILINE)]
    if channel != 'beta':
        tags = [tag for tag in tags if not is_prerelease(tag)]
    return max(tags, key=version_tuple, default=None)


def parse_release_manifest(raw, tag):
    if not isinstance(raw, bytes) or len(raw) > 4096:
        raise ValueError('Invalid release manifest')
    try:
        value = json.loads(raw)
    except (ValueError, UnicodeDecodeError) as exc:
        raise ValueError('Invalid release manifest') from exc
    if not isinstance(value, dict) or set(value) != {'tag', 'frame_version', 'pc_version'} or value['tag'] != tag:
        raise ValueError('Release manifest does not match the tag')
    versions = {target: value[target + '_version'] for target in ('frame', 'pc')}
    if any(not version_tuple(number) or version_tuple(number) > version_tuple(tag) for number in versions.values()):
        raise ValueError('Invalid application version in release manifest')
    return versions


def release_notes(markdown, newest, installed=None, limit=6, size=16000):
    """The notes sections newer than `installed`, up to `newest`, newest first."""
    if not isinstance(markdown, str) or not version_tuple(newest):
        return ''
    top, floor = version_tuple(newest), version_tuple(installed) if installed else None
    starts = list(NOTE_HEADING.finditer(markdown))
    sections = []
    for index, heading in enumerate(starts):
        version = version_tuple(heading.group(1))
        if not version or version > top or (floor and version <= floor) or (not floor and version != top):
            continue
        end = starts[index + 1].start() if index + 1 < len(starts) else len(markdown)
        sections.append((version, markdown[heading.start():end].strip()))
    sections.sort(key=lambda item: item[0], reverse=True)
    text = ''
    for _version, section in sections[:limit]:
        if text and len(text) + len(section) > size:
            break
        text += ('\n\n' if text else '') + section[:size]
    return text


class AccessDenied(RuntimeError):
    """GitHub would not let the Frame read the repository (private, and no key it accepts)."""


class FrameUpdates:
    def __init__(self, root=ROOT, cache=CACHE, run=subprocess.run, systemd_run=None):
        self.root = Path(root)
        self.cache = Path(cache)
        self.run = run
        self.key = self.root / 'update_key'
        self.known_hosts = self.root / 'update_known_hosts'
        self.settings_path = self.root / 'updates.json'
        self.result_path = self.root / 'update_install.json'
        self.bare = self.cache / 'update.git'
        self.channel = self._load_channel()
        self.check = {'state': 'idle'}
        self.prepared = None  # {'tag', 'stage'} after a download that passed preflight
        self.task = None
        self.step = ''
        self.error = ''
        self.busy = ''  # 'checking', 'downloading' or 'installing'

    # ---- settings -----------------------------------------------------------------------------
    def _load_channel(self):
        try:
            channel = json.loads(self.settings_path.read_text('utf-8')).get('channel')
        except (OSError, ValueError, AttributeError):
            channel = None
        return channel if channel in CHANNELS else 'stable'

    def set_channel(self, channel):
        if channel not in CHANNELS:
            raise ValueError('Choose Stable or Beta')
        if channel != self.channel:
            self.channel = channel
            self.root.mkdir(mode=0o700, parents=True, exist_ok=True)
            temp = self.settings_path.with_name(self.settings_path.name + '.tmp')
            temp.write_text(json.dumps({'channel': channel}) + '\n', encoding='utf-8')
            os.replace(temp, self.settings_path)
            self.check = {'state': 'idle'}
            self.prepared = None

    # ---- the deploy key ---------------------------------------------------------------------
    def public_key(self):
        try:
            text = (self.key.with_suffix('.pub')).read_text('utf-8').strip()
        except OSError:
            return None
        return text if text.startswith('ssh-ed25519 ') and len(text) < 300 else None

    def make_key(self):
        """Makes the Frame's read-only update key (once); returns its public half."""
        if self.public_key() and self.key.is_file():
            return self.public_key()
        self.root.mkdir(mode=0o700, parents=True, exist_ok=True)
        for path in (self.key, self.key.with_suffix('.pub')):
            path.unlink(missing_ok=True)
        name = 'FrameWork updates on ' + (socket.gethostname()[:40] or 'the Frame')
        self.run(['ssh-keygen', '-q', '-t', 'ed25519', '-N', '', '-C', name, '-f', str(self.key)],
                 check=True, capture_output=True, timeout=20)
        os.chmod(self.key, 0o600)
        return self.public_key()

    def _git_env(self, ssh):
        env = os.environ.copy()
        env['GIT_TERMINAL_PROMPT'] = '0'
        env['GIT_ASKPASS'] = '/bin/false'
        if ssh:
            self.root.mkdir(mode=0o700, parents=True, exist_ok=True)
            self.known_hosts.write_text(GITHUB_HOST_KEY + '\n', encoding='utf-8')
            env['GIT_SSH_COMMAND'] = ('ssh -i ' + str(self.key) + ' -o IdentitiesOnly=yes -o BatchMode=yes '
                                      '-o StrictHostKeyChecking=yes -o UserKnownHostsFile=' + str(self.known_hosts) +
                                      ' -o ConnectTimeout=10')
        return env

    def _git(self, args, ssh, timeout=60):
        result = self.run(['git', *args], capture_output=True, timeout=timeout, env=self._git_env(ssh), check=False)
        if result.returncode:
            text = (result.stderr or b'').decode('utf-8', 'replace').strip()
            if re.search(r'could not read Username|Authentication failed|Permission denied|Repository not found|'
                         r'terminal prompts disabled|access rights', text):
                raise AccessDenied(text[-200:])
            raise RuntimeError(text[-200:] or 'git failed')
        return result.stdout

    def _remote(self):
        """(address, uses the key): the public address first; the key's when GitHub wants one."""
        try:
            self._git(['ls-remote', '--heads', HTTPS_REPO, 'refs/heads/main'], ssh=False, timeout=20)
            return HTTPS_REPO, False
        except AccessDenied:
            if not self.public_key():
                raise
            return SSH_REPO, True

    # ---- checking -----------------------------------------------------------------------------
    def _check(self):
        remote, ssh = self._remote()
        tags = self._git(['ls-remote', '--tags', '--refs', remote], ssh, timeout=30)
        tag = latest_release_tag(tags, self.channel)
        if not tag:
            return {'state': 'done', 'latest': None, 'available': False, 'access': 'key' if ssh else 'public'}
        self._fetch(remote, ssh, tag)
        manifest = self._git(['--git-dir=' + str(self.bare), 'show', 'FETCH_HEAD:release.json'], ssh, timeout=10)
        versions = parse_release_manifest(manifest, tag)
        try:
            notes = self._git(['--git-dir=' + str(self.bare), 'show', 'FETCH_HEAD:docs/RELEASE_NOTES.md'], ssh,
                              timeout=10)[:MAX_NOTES].decode('utf-8', 'replace')
        except RuntimeError:
            notes = ''
        newer = bool(version_tuple(versions['frame']) and version_tuple(VERSION) and
                     version_tuple(versions['frame']) > version_tuple(VERSION))
        return {'state': 'done', 'latest': tag, 'frame_version': versions['frame'], 'available': newer,
                'notes': release_notes(notes, tag, VERSION) if newer else '', 'access': 'key' if ssh else 'public'}

    def _fetch(self, remote, ssh, tag):
        if not (self.bare / 'HEAD').is_file():
            shutil.rmtree(self.bare, ignore_errors=True)
            self.bare.parent.mkdir(parents=True, exist_ok=True)
            self._git(['init', '--bare', '--quiet', str(self.bare)], ssh=False, timeout=10)
        self._git(['--git-dir=' + str(self.bare), 'fetch', '--quiet', '--depth=1', '--no-tags', remote,
                   'refs/tags/' + tag], ssh, timeout=180)

    # ---- downloading and installing ------------------------------------------------------------
    def _prepare(self, tag):
        """The release, unpacked and through its own preflight: ready to install."""
        remote, ssh = self._remote()
        self.step = 'Downloading ' + tag
        self._fetch(remote, ssh, tag)
        self.step = 'Unpacking ' + tag
        for old in self.cache.glob('update-stage-*'):
            shutil.rmtree(old, ignore_errors=True)
        stage = Path(tempfile.mkdtemp(prefix='update-stage-', dir=self.cache))
        archive = self._git(['--git-dir=' + str(self.bare), 'archive', '--format=tar', 'FETCH_HEAD'], ssh, timeout=60)
        result = self.run(['tar', '-x', '-C', str(stage)], input=archive, capture_output=True, timeout=60, check=False)
        if result.returncode or not (stage / 'install.sh').is_file():
            raise RuntimeError('The release could not be unpacked')
        parse_release_manifest((stage / 'release.json').read_bytes(), tag)
        self.step = 'Checking the Frame (preflight)'
        result = self.run(['python3', str(stage / 'frameworkctl.py'), 'preflight'], capture_output=True,
                          timeout=90, check=False, cwd=str(stage))
        if result.returncode:
            text = (result.stderr or result.stdout or b'').decode('utf-8', 'replace').strip()
            raise RuntimeError('The preflight check failed: ' + text[-240:])
        return {'tag': tag, 'stage': str(stage)}

    def _install(self):
        """Starts install.sh in a unit of its own; it restarts FrameWork when it has finished."""
        prepared = self.prepared
        stage = Path(prepared['stage'])
        unit = 'framework-self-update-' + uuid.uuid4().hex[:10]
        log = self.cache / 'update-install.log'
        record = {'tag': prepared['tag'], 'from': VERSION, 'unit': unit, 'log': str(log), 'started': time.time()}
        self.root.mkdir(mode=0o700, parents=True, exist_ok=True)
        self.result_path.write_text(json.dumps(record) + '\n', encoding='utf-8')
        status = self.cache / 'update-install.status'
        status.unlink(missing_ok=True)
        script = ('bash "$1/install.sh" >"$2" 2>&1; code=$?; echo "$code" >"$3"; '
                  'if [ "$code" = 0 ]; then rm -rf -- "$1"; fi')
        self.run(['systemd-run', '--user', '--collect', '--quiet', '--unit=' + unit,
                  '--description=FrameWork update to ' + prepared['tag'],
                  '/bin/bash', '-c', script, 'framework-update', str(stage), str(log), str(status)],
                 check=True, capture_output=True, timeout=15)

    def last_install(self):
        """The last install started from here: running, installed or failed (with its log's end)."""
        try:
            record = json.loads(self.result_path.read_text('utf-8'))
        except (OSError, ValueError):
            return None
        if not isinstance(record, dict) or not version_tuple(record.get('tag')):
            return None
        status = self.cache / 'update-install.status'
        try:
            code = int(status.read_text().strip())
        except (OSError, ValueError):
            code = None
        tail = ''
        try:
            tail = Path(record.get('log', '')).read_text('utf-8', 'replace')[-600:]
        except OSError:
            pass
        if code is None:
            state = 'running' if time.time() - float(record.get('started', 0)) < 900 else 'failed'
        else:
            state = 'installed' if code == 0 and version_tuple(VERSION) == version_tuple(record['tag']) else (
                'installed_pending' if code == 0 else 'failed')
        return {'tag': record['tag'], 'from': record.get('from'), 'state': state, 'log': tail if state == 'failed' else ''}

    def status(self):
        return {'version': VERSION, 'channel': self.channel, 'key': self.public_key(),
                'deploy_keys_page': DEPLOY_KEYS_PAGE, 'check': self.check, 'busy': self.busy, 'step': self.step,
                'error': self.error, 'prepared': (self.prepared or {}).get('tag'), 'last_install': self.last_install()}

    def _start(self, busy, work):
        if self.task and not self.task.done():
            raise ValueError('An update step is already running')
        self.busy, self.error, self.step = busy, '', ''

        async def go():
            try:
                await asyncio.to_thread(work)
            except AccessDenied:
                self.error = ('GitHub would not let the Frame read FrameWork\'s releases. Make an update key '
                              'below and add it to the repository\'s Deploy keys.' if not self.public_key() else
                              'GitHub refused the Frame\'s update key. Add it to the repository\'s Deploy keys '
                              '(read access is enough), then check again.')
                if busy == 'checking':
                    self.check = {'state': 'failed', 'needs_key': True}
            except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as exc:
                self.error = str(exc)[:300] or type(exc).__name__
                if busy == 'checking':
                    self.check = {'state': 'failed'}
            finally:
                self.busy, self.step = '', ''
        self.task = asyncio.get_running_loop().create_task(go())

    def start_check(self):
        def work():
            self.check = {'state': 'checking'}
            self.check = self._check()
        self.prepared = None
        self._start('checking', work)

    def start_download(self):
        tag = self.check.get('latest') if self.check.get('available') else None
        if not tag:
            raise ValueError('Check for updates first')

        def work():
            self.prepared = self._prepare(tag)
        self._start('downloading', work)

    def start_install(self):
        if not self.prepared:
            raise ValueError('Download the update first')
        self._start('installing', self._install)

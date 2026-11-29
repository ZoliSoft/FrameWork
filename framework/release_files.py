"""FrameWork's releases: the rules for reading them, and their files on GitHub over HTTPS.

Shared by the Frame's own updater (frame_updates.py) and the PC app (pc/frame_install.py; installed
beside it on the PC), with nothing but Python's standard library.

A release is vX.Y.Z (stable, from `main`) or vX.Y.Z-beta.N (from `dev`, offered only on the Beta
channel; `-test.N` is the same kind under its first name). Its files on GitHub: release.json, the
release notes, the packages for the Frame and the PC, and SHA256SUMS naming every one of them
(tools/build_release.py makes them). While the repository is private, GitHub answers 404 to all of
it: `NotPublic`, and the callers then read the release through git as before.

With a GitHub token (the PC app's `github-token` file: frame_install.py), the same files come through
GitHub's API instead, which a private repository answers too. The token goes to api.github.com alone:
never to github.com, and never along a redirect (the downloads' own signed addresses)."""
import hashlib
import json
import os
import re
import ssl
import tarfile
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

REPO = 'ZoliSoft/FrameWork'
CHANNELS = ('stable', 'beta')
PRERELEASE = r'(?:-(beta|test)\.(\d+))?'
TAG = re.compile(r'^v?(\d+)\.(\d+)\.(\d+)' + PRERELEASE + '$')
# A section's heading: `# FrameWork v1.0.30-beta.1 (beta): title`. A colon straight after the version
# is not part of it.
NOTE_HEADING = re.compile(r'^# FrameWork v([^\s:]+)', re.MULTILINE)
MAX_NOTES = 512 * 1024
MAX_PACKAGE = 1024 * 1024 * 1024
PC_APPIMAGE = 'FrameWork-PC.AppImage'
PC_WINDOWS_SETUP = 'FrameWork-PC-Setup.exe'
MANIFEST, NOTES, SUMS = 'release.json', 'RELEASE_NOTES.md', 'SHA256SUMS'
# A GitHub token as GitHub issues them (classic `ghp_…`, fine-grained `github_pat_…`).
TOKEN = re.compile(r'[A-Za-z0-9_]{20,255}')


# ---- the rules ------------------------------------------------------------------------------------
def version_tuple(value):
    """A comparable key, or None. A beta sorts before its stable release:
    2.4.7-beta.1 < 2.4.7-beta.2 < 2.4.7 < 2.4.8-beta.1."""
    match = TAG.fullmatch(value) if isinstance(value, str) else None
    if not match:
        return None
    major, minor, patch, kind, number = match.groups()
    return (int(major), int(minor), int(patch), 0 if kind else 1, int(number or 0), 1 if kind == 'beta' else 0)


def is_prerelease(value):
    match = TAG.fullmatch(value) if isinstance(value, str) else None
    return bool(match and match.group(4))


def newest(tags, channel='stable'):
    """The newest of `tags`: stable releases only, or on the Beta channel beta releases too
    (whichever is newer)."""
    tags = [tag for tag in tags if version_tuple(tag) and (channel == 'beta' or not is_prerelease(tag))]
    return max(tags, key=version_tuple, default=None)


def latest_release_tag(raw, channel='stable'):
    """The newest release tag in `git ls-remote --tags` output."""
    if not isinstance(raw, bytes) or len(raw) > 128 * 1024:
        raise ValueError('Tag list is too large')
    return newest([item.decode('ascii') for item in
                   re.findall(rb'refs/tags/(v?\d+\.\d+\.\d+(?:-(?:beta|test)\.\d+)?)\s*$', raw, re.MULTILINE)],
                  channel)


def parse_release_manifest(raw, tag):
    """{'frame': version, 'pc': version} from a release's release.json."""
    if not isinstance(raw, bytes) or len(raw) > 4096:
        raise ValueError('Invalid release manifest')
    try:
        value = json.loads(raw)
    except (ValueError, UnicodeDecodeError) as exc:
        raise ValueError('Invalid release manifest') from exc
    if not isinstance(value, dict) or set(value) != {'tag', 'frame_version', 'pc_version'} or value['tag'] != tag:
        raise ValueError('Release manifest does not match the tag')
    versions = {target: value[target + '_version'] for target in ('frame', 'pc')}
    if any(not version_tuple(number) or version_tuple(number) > version_tuple(tag)
           for number in versions.values()):
        raise ValueError('Invalid application version in release manifest')
    return versions


def release_notes(markdown, top_version, installed=None, limit=6, size=16000):
    """The release notes sections newer than `installed`, up to `top_version`, newest first (at most
    `limit` sections and about `size` characters). `installed` None: just `top_version`'s section."""
    if not isinstance(markdown, str) or not version_tuple(top_version):
        return ''
    top, floor = version_tuple(top_version), version_tuple(installed) if installed else None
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


def frame_package(tag):
    """What the Frame installs: install.sh and everything it needs."""
    return f'FrameWork-Frame-{tag}.tar.gz'


def pc_package(tag):
    """What a Linux PC updates from: pc/install-pc.sh and everything it needs."""
    return f'FrameWork-PC-{tag}.tar.gz'


# ---- GitHub ---------------------------------------------------------------------------------------
class NotPublic(RuntimeError):
    """GitHub offers no release files here: the repository is private, or this release has none."""


def allowed(address):
    parts = urllib.parse.urlsplit(address)
    host = parts.hostname or ''
    return parts.scheme == 'https' and (host in ('github.com', 'api.github.com') or
                                        host.endswith('.githubusercontent.com'))


class Redirects(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if not allowed(newurl):
            raise urllib.error.URLError('GitHub sent the download elsewhere')
        return super().redirect_request(req, fp, code, msg, headers, newurl)


# Where distributions keep their certificates: a Python brought along by an installer may look elsewhere.
CA_FILES = ('/etc/ssl/certs/ca-certificates.crt', '/etc/pki/tls/certs/ca-bundle.crt', '/etc/ssl/ca-bundle.pem',
            '/etc/ssl/cert.pem')


def https_opener():
    context = ssl.create_default_context()
    if not context.cert_store_stats()['x509_ca']:
        for path in CA_FILES:
            if os.path.isfile(path):
                context.load_verify_locations(path)
                break
    return urllib.request.build_opener(urllib.request.HTTPSHandler(context=context), Redirects())


class Releases:
    """`open(request, timeout=…)` is urllib's; the tests bring their own. `token`: a GitHub token, for
    a private repository's releases."""
    def __init__(self, open=None, repo=REPO, timeout=20, token=None):
        self.open, self.repo, self.timeout = open, repo, timeout
        if token is not None and not TOKEN.fullmatch(token):
            raise ValueError('The GitHub token is not one GitHub issues')
        self.token = token
        self._assets = {}

    def _open(self, address):
        if not allowed(address):
            raise ValueError('Not a GitHub address')
        self.open = self.open or https_opener().open
        parts = urllib.parse.urlsplit(address)
        headers = {'User-Agent': 'FrameWork-updater'}
        if parts.hostname == 'api.github.com':
            headers['X-GitHub-Api-Version'] = '2022-11-28'
            # A release file through the API: the file itself, not its description.
            headers['Accept'] = ('application/octet-stream' if '/releases/assets/' in parts.path
                                 else 'application/vnd.github+json')
        request = urllib.request.Request(address, headers=headers)
        if self.token and parts.hostname == 'api.github.com':
            # Unredirected: urllib leaves it off the request a redirect makes.
            request.add_unredirected_header('Authorization', 'Bearer ' + self.token)
        try:
            return self.open(request, timeout=self.timeout)
        except urllib.error.HTTPError as exc:
            exc.close()
            if exc.code == 401 and self.token:
                raise RuntimeError('GitHub did not accept the token in github-token: replace it, or remove the '
                                   'file') from None
            if exc.code == 404:
                raise NotPublic('GitHub has no FrameWork release files here') from None
            if exc.code in (403, 429):
                raise RuntimeError('GitHub asks to wait: too many checks from this network. Try again later.') from None
            raise RuntimeError(f'GitHub answered {exc.code}') from None
        except (urllib.error.URLError, OSError) as exc:
            reason = getattr(exc, 'reason', exc)
            raise RuntimeError('Could not reach GitHub: ' + str(reason)[:150]) from None

    def _read(self, address, limit):
        with self._open(address) as reply:
            data = reply.read(limit + 1)
        if len(data) > limit:
            raise ValueError('GitHub sent more than expected')
        return data

    def _file(self, tag, name):
        if not version_tuple(tag):
            raise ValueError('Invalid release tag')
        if self.token:
            return self._asset(tag, name)
        return f'https://github.com/{self.repo}/releases/download/{tag}/{urllib.parse.quote(name)}'

    def _asset(self, tag, name):
        """A release file's API address (with a token: the public address needs none, and takes none)."""
        if tag not in self._assets:
            found = json.loads(self._read(f'https://api.github.com/repos/{self.repo}/releases/tags/'
                                          + urllib.parse.quote(tag), 1 << 20))
            prefix = f'https://api.github.com/repos/{self.repo}/releases/assets/'
            assets = found.get('assets') if isinstance(found, dict) else None
            self._assets[tag] = {asset['name']: asset['url'] for asset in (assets if isinstance(assets, list) else ())
                                 if isinstance(asset, dict) and
                                 isinstance(asset.get('name'), str) and isinstance(asset.get('url'), str) and
                                 re.fullmatch(re.escape(prefix) + r'\d+', asset['url'])}
        address = self._assets[tag].get(name)
        if not address:
            raise NotPublic('This release has no ' + name)
        return address

    def latest(self, channel='stable'):
        """The newest release on `channel`, or None."""
        found = json.loads(self._read(f'https://api.github.com/repos/{self.repo}/releases?per_page=50', 8 << 20))
        if not isinstance(found, list):
            raise ValueError('Unexpected answer from GitHub')
        tags = [item['tag_name'] for item in found if isinstance(item, dict) and not item.get('draft') and
                version_tuple(item.get('tag_name')) and
                any(isinstance(asset, dict) and asset.get('name') == SUMS for asset in item.get('assets') or ())]
        if not tags:
            raise NotPublic('GitHub has no FrameWork release files yet')
        return newest(tags, channel)

    def details(self, tag):
        """(release.json's bytes, the release notes), both checked against SHA256SUMS."""
        sums = self._sums(tag)
        manifest = self._read(self._file(tag, MANIFEST), 4096)
        if hashlib.sha256(manifest).hexdigest() != sums.get(MANIFEST):
            raise ValueError('The release’s checksums do not match')
        parse_release_manifest(manifest, tag)
        notes = b''
        if NOTES in sums:
            notes = self._read(self._file(tag, NOTES), 8 << 20)
            if hashlib.sha256(notes).hexdigest() != sums[NOTES]:
                raise ValueError('The release’s checksums do not match')
        return manifest, notes[:MAX_NOTES].decode('utf-8', 'replace')

    def _sums(self, tag):
        text = self._read(self._file(tag, SUMS), 64 * 1024).decode('ascii', 'replace')
        return {name: digest for digest, name in re.findall(r'^([0-9a-f]{64}) [ *]([^\s/]+)$', text, re.MULTILINE)}

    def download(self, tag, name, folder, progress=None):
        """One of the release's files in `folder`, whole and with the right SHA-256.
        `progress(done, size)` is told as it arrives (size 0: not known)."""
        expected = self._sums(tag).get(name)
        if not expected:
            raise NotPublic('This release has no ' + name)
        target, part = Path(folder) / name, Path(folder) / (name + '.part')
        digest, done = hashlib.sha256(), 0
        try:
            with self._open(self._file(tag, name)) as reply, open(part, 'wb') as out:
                size = int(reply.headers.get('Content-Length') or 0)
                while data := reply.read(256 * 1024):
                    out.write(data)
                    digest.update(data)
                    done += len(data)
                    if done > MAX_PACKAGE:
                        raise ValueError('The download is too large')
                    if progress:
                        progress(done, size)
            if digest.hexdigest() != expected:
                raise ValueError('The download does not match its checksum. Try again.')
            os.replace(part, target)
        except OSError as exc:
            raise RuntimeError('The download stopped: ' + str(exc)[:150]) from None
        finally:
            part.unlink(missing_ok=True)
        return target


def unpack(archive, folder):
    """A release package's files in `folder` (nothing outside it: tarfile's 'data' filter)."""
    try:
        with tarfile.open(archive, 'r:*') as package:
            package.extractall(folder, filter='data')
    except (tarfile.TarError, EOFError) as exc:
        raise RuntimeError('The release could not be unpacked: ' + str(exc)[:120]) from None

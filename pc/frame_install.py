"""Small, testable pieces of the desktop-to-Frame installer."""
import json
import os
import re
import subprocess
import sys
import tempfile

GITHUB_REPO = 'https://github.com/ZoliSoft/FrameWork.git'
SOURCE_VERSION = '1.0.30-beta.12'
# Releases: vX.Y.Z is a stable release (from `main`); vX.Y.Z-beta.N is a beta release (from
# `dev`), offered only on the Beta channel. `-test.N` is the same kind of release under its first
# name (v1.0.29 knew only that one). Apps from before update channels read plain tags only, so
# they never see beta releases.
PRERELEASE = r'(?:-(beta|test)\.(\d+))?'
TAG = re.compile(r'^v?(\d+)\.(\d+)\.(\d+)' + PRERELEASE + '$')
CHANNELS = ('stable', 'beta')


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


def newer_release(tag, current=SOURCE_VERSION):
    version = version_tuple(tag)
    installed = version_tuple(current)
    return bool(version and installed and version > installed)


MAX_NOTES = 512 * 1024


def fetch_release(tag):
    """Read one tag's manifest and release notes through Git (one fetch, private repositories
    too). Returns (manifest bytes, release notes text, empty if the tag has none)."""
    if not version_tuple(tag):
        raise ValueError('Invalid release tag')
    environment = os.environ.copy()
    environment['GIT_TERMINAL_PROMPT'] = '0'
    with tempfile.TemporaryDirectory(prefix='framework-release-') as root:
        subprocess.run(['git', 'init', '--bare', '--quiet', root],
                       check=True, capture_output=True, timeout=10, env=environment)
        subprocess.run(['git', '--git-dir=' + root, 'fetch', '--quiet', '--depth=1',
                        GITHUB_REPO, 'refs/tags/' + tag],
                       check=True, capture_output=True, timeout=30, env=environment)
        result = subprocess.run(['git', '--git-dir=' + root, 'show', 'FETCH_HEAD:release.json'],
                                check=True, capture_output=True, timeout=5, env=environment)
        notes = subprocess.run(['git', '--git-dir=' + root, 'show', 'FETCH_HEAD:docs/RELEASE_NOTES.md'],
                               capture_output=True, timeout=5, env=environment, check=False)
    parse_release_manifest(result.stdout, tag)
    text = notes.stdout[:MAX_NOTES].decode('utf-8', 'replace') if notes.returncode == 0 else ''
    return result.stdout, text


def fetch_release_manifest(tag):
    """Read one tagged manifest through Git, including private repositories."""
    return fetch_release(tag)[0]


# A section's heading: `# FrameWork v1.0.30-beta.1 (beta): title`. A colon straight after the version
# is not part of it.
NOTE_HEADING = re.compile(r'^# FrameWork v([^\s:]+)', re.MULTILINE)


def release_notes(markdown, newest, installed=None, limit=6, size=16000):
    """The release notes sections newer than `installed`, up to `newest`, newest first (at most
    `limit` sections and about `size` characters). `installed` None: just `newest`'s section."""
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
    if any(not version_tuple(number) or version_tuple(number) > version_tuple(tag)
           for number in versions.values()):
        raise ValueError('Invalid application version in release manifest')
    return versions


def available_updates(tag, frame_version, pc_version, release_versions=None):
    """Return installations older than their own version in this release."""
    targets = release_versions or {'frame': tag, 'pc': tag}
    return frozenset(name for name, version in (('frame', frame_version), ('pc', pc_version))
                     if newer_release(targets[name], version))


def latest_release_tag(raw, channel='stable'):
    """Choose the newest release tag from GitHub's refs response: stable releases only, or on the
    Beta channel beta releases too (whichever is newer)."""
    if not isinstance(raw, bytes) or len(raw) > 128 * 1024:
        raise ValueError('Tag list is too large')
    tags = [item.decode('ascii') for item in
            re.findall(rb'refs/tags/(v?\d+\.\d+\.\d+(?:-(?:beta|test)\.\d+)?)\s*$', raw, re.MULTILINE)]
    if channel != 'beta':
        tags = [tag for tag in tags if not is_prerelease(tag)]
    return max(tags, key=version_tuple, default=None)


def install_archive_name(token):
    if not re.fullmatch(r'[0-9a-f]{32}', token):
        raise ValueError('Invalid installation token')
    return '/home/steamos/Downloads/framework-oneclick-' + token + '.tar.gz'


def preflight_script(archive):
    """Run the package's own read-only checks before enabling Install."""
    if not re.fullmatch(r'/home/steamos/Downloads/framework-oneclick-[0-9a-f]{32}\.tar\.gz', archive):
        raise ValueError('Invalid archive path')
    return f'''set -euo pipefail
test "$(id -un)" = steamos || {{ echo 'Use the steamos account on the Frame.'; exit 2; }}
test -S "/run/user/$(id -u)/bus" || {{ echo 'Log into the Frame desktop first; the user session is unavailable.'; exit 2; }}
command -v python3 >/dev/null && command -v systemctl >/dev/null && command -v ss >/dev/null || {{ echo 'Frame system tools are missing.'; exit 2; }}
command -v g++ >/dev/null && command -v pkg-config >/dev/null && pkg-config --exists Qt6Gui || {{ echo 'Frame clipboard build tools or Qt GUI files are missing.'; exit 2; }}
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
tar -xzf {archive} -C "$stage"
python3 "$stage/frameworkctl.py" preflight
echo 'Ready to install FrameWork.'
'''


def installation_script(archive):
    if not re.fullmatch(r'/home/steamos/Downloads/framework-oneclick-[0-9a-f]{32}\.tar\.gz', archive):
        raise ValueError('Invalid archive path')
    return f'''set -euo pipefail
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"; rm -f -- "{archive}"' EXIT
tar -xzf {archive} -C "$stage"
bash "$stage/install.sh"
'''


if __name__ == '__main__':
    try:
        if len(sys.argv) != 3 or sys.argv[1] not in ('--manifest', '--release'):
            raise ValueError('Usage: frame_install.py --manifest|--release vX.Y.Z')
        if sys.argv[1] == '--manifest':
            sys.stdout.buffer.write(fetch_release_manifest(sys.argv[2]))
        else:
            # The manifest and the release notes, for the PC app's update offer.
            manifest, notes = fetch_release(sys.argv[2])
            sys.stdout.write(json.dumps({'manifest': manifest.decode('utf-8'), 'notes': notes}))
    except (OSError, ValueError, subprocess.CalledProcessError,
            subprocess.TimeoutExpired) as exc:
        print('Could not verify release manifest: ' + str(exc)[:160], file=sys.stderr)
        raise SystemExit(1)

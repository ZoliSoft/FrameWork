"""Small, testable pieces of the desktop-to-Frame installer."""
import json
import os
import re
import subprocess
import sys
import tempfile

GITHUB_REPO = 'https://github.com/ZoliSoft/FrameWork.git'
SOURCE_VERSION = '1.0.24'
TAG = re.compile(r'^v?(\d+)\.(\d+)\.(\d+)$')


def version_tuple(value):
    match = TAG.fullmatch(value) if isinstance(value, str) else None
    return tuple(map(int, match.groups())) if match else None


def newer_release(tag, current=SOURCE_VERSION):
    version = version_tuple(tag)
    installed = version_tuple(current)
    return bool(version and installed and version > installed)


def fetch_release_manifest(tag):
    """Read one tagged manifest through Git, including private repositories."""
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
    parse_release_manifest(result.stdout, tag)
    return result.stdout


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


def latest_release_tag(raw):
    """Choose the newest numbered release tag from GitHub's refs response."""
    if not isinstance(raw, bytes) or len(raw) > 128 * 1024:
        raise ValueError('Tag list is too large')
    tags = re.findall(rb'refs/tags/(v?\d+\.\d+\.\d+)\s*$', raw, re.MULTILINE)
    return max((item.decode('ascii') for item in tags), key=version_tuple, default=None)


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
        if len(sys.argv) != 3 or sys.argv[1] != '--manifest':
            raise ValueError('Usage: frame_install.py --manifest vX.Y.Z')
        sys.stdout.buffer.write(fetch_release_manifest(sys.argv[2]))
    except (OSError, ValueError, subprocess.CalledProcessError,
            subprocess.TimeoutExpired) as exc:
        print('Could not verify release manifest: ' + str(exc)[:160], file=sys.stderr)
        raise SystemExit(1)

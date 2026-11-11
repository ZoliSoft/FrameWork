"""Small, testable pieces of the desktop-to-Frame installer."""
import re

GITHUB_REPO = 'https://github.com/ZoliSoft/FrameWork.git'
SOURCE_VERSION = '1.0.16'
TAG = re.compile(r'^v?(\d+)\.(\d+)\.(\d+)$')


def version_tuple(value):
    match = TAG.fullmatch(value) if isinstance(value, str) else None
    return tuple(map(int, match.groups())) if match else None


def newer_release(tag, current=SOURCE_VERSION):
    version = version_tuple(tag)
    installed = version_tuple(current)
    return bool(version and installed and version > installed)


def available_updates(tag, frame_version, pc_version):
    """Return only installations older than a validated release tag."""
    return frozenset(name for name, version in (('frame', frame_version), ('pc', pc_version))
                     if newer_release(tag, version))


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
command -v g++ >/dev/null && command -v pkg-config >/dev/null || {{ echo 'Frame native build tools are missing.'; exit 2; }}
test -r /opt/steamvr/tools/hellovr_vulkan_linux/src/openvr/headers/openvr.h && test -r /usr/lib/libopenvr_api.so && pkg-config --exists Qt6WebEngineWidgets Qt6Gui vulkan || {{ echo 'Frame OpenVR, Qt WebEngine or Vulkan development files are missing.'; exit 2; }}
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

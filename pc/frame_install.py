"""Finding and fetching FrameWork releases for the PC app, and the scripts that install one on the Frame.

Run by the app as a program of its own, so a slow network never holds the window:
    frame_install.py --latest CHANNEL              the newest release: {tag, manifest, notes}
    frame_install.py --download TAG FOLDER WHAT…   `frame`: FOLDER/frame-install.tar.gz, `pc`: FOLDER/source
Releases are GitHub's release files (release_files.py); while the repository is private, the same
through git with the user's own credentials."""
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

_HERE = Path(__file__).resolve().parent
if not (_HERE / 'release_files.py').exists() and str(_HERE.parent / 'framework') not in sys.path:
    sys.path.insert(1, str(_HERE.parent / 'framework'))
import hostos  # noqa: E402
from release_files import (CHANNELS, MAX_NOTES, PC_APPIMAGE, PC_WINDOWS_SETUP, NotPublic, Releases, frame_package, is_prerelease,  # noqa: E402,F401
                           latest_release_tag, parse_release_manifest, pc_package, release_notes, unpack,
                           version_tuple)

GITHUB_REPO = 'https://github.com/ZoliSoft/FrameWork.git'
SOURCE_VERSION = '1.1.1-beta.14'

def newer_release(tag, current=SOURCE_VERSION):
    version = version_tuple(tag)
    installed = version_tuple(current)
    return bool(version and installed and version > installed)


# What the Frame's install needs from the source (as tools/build_release.py packages it).
FRAME_SOURCES = ('framework', 'modules', 'native', 'tools', 'frameworkd.py', 'frameworkctl.py', 'install.sh',
                 'LICENSE', 'docs/THIRD_PARTY_NOTICES.md')


def git(*arguments, timeout, check=True):
    try:
        result = subprocess.run(['git', *arguments], capture_output=True, timeout=timeout, check=False,
                                env=dict(os.environ, GIT_TERMINAL_PROMPT='0'), **hostos.NO_WINDOW)
    except FileNotFoundError:
        raise RuntimeError('GitHub offers no FrameWork release here yet') from None
    if check and result.returncode:
        raise RuntimeError(result.stderr.decode('utf-8', 'replace').strip()[-180:] or 'GitHub is unavailable')
    return result.stdout if not result.returncode else None


def git_details(tag):
    """One tag's manifest and release notes through one fetch."""
    with tempfile.TemporaryDirectory(prefix='framework-release-') as root:
        git('init', '--bare', '--quiet', root, timeout=10)
        git('--git-dir=' + root, 'fetch', '--quiet', '--depth=1', GITHUB_REPO, 'refs/tags/' + tag, timeout=30)
        manifest = git('--git-dir=' + root, 'show', 'FETCH_HEAD:release.json', timeout=5)
        notes = git('--git-dir=' + root, 'show', 'FETCH_HEAD:docs/RELEASE_NOTES.md', timeout=5, check=False)
    parse_release_manifest(manifest, tag)
    return manifest, (notes or b'')[:MAX_NOTES].decode('utf-8', 'replace')


def latest_release(channel, releases=None):
    """{'tag', 'manifest', 'notes'} of the newest release on `channel` (tag None: there is none)."""
    if channel not in CHANNELS:
        raise ValueError('Choose Stable or Beta')
    releases = releases or Releases()
    try:
        tag = releases.latest(channel)
        manifest, notes = releases.details(tag) if tag else (b'', '')
    except NotPublic:
        tag = latest_release_tag(git('ls-remote', '--tags', '--refs', GITHUB_REPO, timeout=15), channel)
        manifest, notes = git_details(tag) if tag else (b'', '')
    return {'tag': tag, 'manifest': manifest.decode('utf-8'), 'notes': notes}


def download_release(tag, folder, what, releases=None, say=lambda text: None):
    """Stage the Frame archive and the PC's installer: the Windows setup program, the Linux AppImage
    or (a source install) the PC source tree."""
    if not version_tuple(tag):
        raise ValueError('Invalid release tag')
    folder, what = Path(folder), set(what)
    if not what or not what <= {'frame', 'pc'}:
        raise ValueError('Choose what to download')
    releases = releases or Releases()
    shown = [-1]

    def progress(done, size):
        percent = 100 * done // size if size else 0
        if percent // 10 != shown[0]:
            shown[0] = percent // 10
            say(f'Downloading FrameWork {tag} · {percent}%')
    source, bundle = folder / 'source', folder / 'frame-install.tar.gz'
    appimage = 'pc' in what and (_HERE / 'appimage-runtime').is_file()
    setup = 'pc' in what and hostos.windows_install(_HERE) is not None
    try:
        if 'frame' in what:
            os.replace(releases.download(tag, frame_package(tag), folder, progress), bundle)
        if setup:
            releases.download(tag, PC_WINDOWS_SETUP, folder, progress)
        elif appimage:
            releases.download(tag, PC_APPIMAGE, folder, progress).chmod(0o700)
        elif 'pc' in what:
            package = releases.download(tag, pc_package(tag), folder, progress)
            unpack(package, source)
            package.unlink()
    except NotPublic:
        if setup:
            raise RuntimeError(f'Download {PC_WINDOWS_SETUP} from the GitHub release page and run it to update.') from None
        if appimage:
            raise RuntimeError('Download the AppImage from the GitHub release page and run it to update.') from None
        shutil.rmtree(source, ignore_errors=True)
        say(f'Downloading FrameWork {tag} with git')
        git('clone', '--quiet', '--depth', '1', '--branch', tag, '--single-branch', GITHUB_REPO, str(source), timeout=120)
        if 'frame' in what:
            with tarfile.open(bundle, 'w:gz') as package:
                for name in FRAME_SOURCES:
                    package.add(source / name, name)


def available_updates(tag, frame_version, pc_version, release_versions=None):
    """Return installations older than their own version in this release."""
    targets = release_versions or {'frame': tag, 'pc': tag}
    return frozenset(name for name, version in (('frame', frame_version), ('pc', pc_version))
                     if newer_release(targets[name], version))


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


def main(arguments):
    try:
        if len(arguments) == 2 and arguments[0] == '--latest':
            sys.stdout.write(json.dumps(latest_release(arguments[1])))
        elif len(arguments) >= 4 and arguments[0] == '--download':
            download_release(arguments[1], arguments[2], arguments[3:],
                             say=lambda text: print('FrameWork install: ' + text, flush=True))
        else:
            raise ValueError('Usage: frame_install.py --latest CHANNEL | --download TAG FOLDER frame|pc…')
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as exc:
        print(str(exc)[:300], file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv[1:]))

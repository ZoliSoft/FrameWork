#!/usr/bin/env python3
"""Makes a release's files in a folder, from the commit checked out: what updates download.

    python3 tools/build_release.py OUT_FOLDER

The packages come from `git archive`, so they hold exactly the tagged commit's files. SHA256SUMS
names every file, and GitHub's release page gets the version's own section of the release notes
(release-page.md, not uploaded as a file)."""
import argparse
import gzip
import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'framework'))
from release_files import (MANIFEST, NOTES, SUMS, frame_package, parse_release_manifest, pc_package,  # noqa: E402
                           release_notes)

FRAME = ('framework', 'modules', 'native', 'tools', 'frameworkd.py', 'frameworkctl.py', 'install.sh', 'release.json',
         'LICENSE', 'docs/THIRD_PARTY_NOTICES.md')
PC = (*FRAME, 'pc')
FRAME_INSTALLER = 'FrameWork-Frame.run'


def package(target, names):
    tar = subprocess.run(['git', 'archive', '--format=tar', 'HEAD', *names], cwd=ROOT, check=True,
                         capture_output=True).stdout
    with open(target, 'wb') as out, gzip.GzipFile(filename='', mode='wb', fileobj=out, mtime=0) as packed:
        packed.write(tar)


def file_sha256(path):
    with path.open('rb') as file:
        return hashlib.file_digest(file, 'sha256').hexdigest()


def build_frame_installer(target, archive, tag):
    template = (ROOT / 'tools/frame-installer.sh').read_text('utf-8')
    header = template.replace('@VERSION@', tag).replace('@PAYLOAD_SHA256@', file_sha256(archive))
    with target.open('wb') as out, archive.open('rb') as payload:
        out.write(header.encode('utf-8'))
        shutil.copyfileobj(payload, out)
    target.chmod(0o755)


def build(folder):
    folder = Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    manifest = (ROOT / MANIFEST).read_bytes()
    tag = json.loads(manifest)['tag']
    parse_release_manifest(manifest, tag)
    notes = (ROOT / 'docs' / NOTES).read_text('utf-8')
    page = release_notes(notes, tag)
    if not page:
        raise SystemExit('The release notes have no section for ' + tag)
    frame = folder / frame_package(tag)
    package(frame, FRAME)
    build_frame_installer(folder / FRAME_INSTALLER, frame, tag)
    package(folder / pc_package(tag), PC)
    shutil.copyfile(ROOT / MANIFEST, folder / MANIFEST)
    shutil.copyfile(ROOT / 'docs' / NOTES, folder / NOTES)
    shutil.copyfile(ROOT / 'uninstall.sh', folder / 'uninstall.sh')
    (folder / 'release-page.md').write_text(page.split('\n', 1)[-1].strip() + '\n', 'utf-8')
    write_sums(folder)
    return tag


def write_sums(folder):
    """SHA256SUMS for everything in `folder` that is uploaded (run again after adding installers)."""
    names = sorted(path.name for path in Path(folder).iterdir() if path.name not in (SUMS, 'release-page.md'))
    (Path(folder) / SUMS).write_text(''.join(
        file_sha256(Path(folder) / name) + '  ' + name + '\n' for name in names), 'ascii')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--sums', action='store_true', help='only write SHA256SUMS for what is in the folder')
    options = parser.parse_args()
    if options.sums:
        write_sums(options.folder)
    else:
        print(build(options.folder))

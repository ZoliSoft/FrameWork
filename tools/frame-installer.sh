#!/bin/bash
set -eu

usage() {
  printf '%s\n' 'Usage: bash FrameWork-Frame.run [--check|--version|--help]'
}

if (( $# > 1 )); then
  usage >&2
  exit 2
fi

case "${1-}" in
  --help|-h)
    printf '%s\n' 'FrameWork @VERSION@ for Steam Frame' \
      'Run bash FrameWork-Frame.run as the steamos user in Desktop Mode.' \
      'Use --check to verify the bundled archive or --version to print the version.'
    exit 0
    ;;
  --version)
    printf '%s\n' '@VERSION@'
    exit 0
    ;;
  ''|--check) ;;
  *)
    usage >&2
    exit 2
    ;;
esac

exec python3 - "$0" "${1-}" <<'PY'
import hashlib
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path


def main(installer, check):
    with open(installer, 'rb') as source, tempfile.TemporaryFile() as payload:
        for line in source:
            if line == b'__FRAMEWORK_ARCHIVE_BELOW__\n':
                break
        else:
            raise ValueError('The installer has no bundled archive.')
        shutil.copyfileobj(source, payload)
        payload.seek(0)
        if hashlib.file_digest(payload, 'sha256').hexdigest() != '@PAYLOAD_SHA256@':
            raise ValueError('The bundled archive failed its SHA-256 check. Download the installer again.')
        payload.seek(0)
        with tarfile.open(fileobj=payload, mode='r:gz') as archive:
            if not archive.getmember('install.sh').isfile():
                raise ValueError('The bundled archive has no regular install.sh.')
            if check:
                print('FrameWork @VERSION@ archive verified.')
                return 0
            with tempfile.TemporaryDirectory(prefix='framework-frame-install-') as folder:
                archive.extractall(folder, filter='data')
                result = subprocess.run(['bash', str(Path(folder) / 'install.sh')], cwd=folder, check=False)
                return result.returncode if result.returncode >= 0 else 128 - result.returncode


try:
    sys.exit(main(sys.argv[1], sys.argv[2] == '--check'))
except (OSError, ValueError, KeyError, EOFError, tarfile.TarError) as exc:
    sys.exit(f'FrameWork installer: {exc}')
PY
__FRAMEWORK_ARCHIVE_BELOW__

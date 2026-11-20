#!/usr/bin/env python3
"""Reversible, exact-build workaround for SteamVR 2.19.3's exhausted pool.

The five edits match SteamVR-for-Linux #1067. This does not launch SteamVR,
register an application, or open OpenVR. Steam file verification restores Valve's
binary; this tool also supports an explicit restore from its verified backup.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import stat
import tempfile

ORIGINAL_SHA256 = 'b3747b541c86f683286f13fcce9ed7761e0258ecef3827c5ce915167226947fe'
PATCHED_SHA256 = 'e16e01eefa44ed709a00aaf1617538f595def0d1805d9674349c9c380dd1e813'
EDITS = (
    (0x4365B9, bytes.fromhex('be40060000'), bytes.fromhex('be80380100')),
    (0x4365C8, bytes.fromhex('be20030000'), bytes.fromhex('be409c0000')),
    (0x4365DF, bytes.fromhex('be800c0000'), bytes.fromhex('be00710200')),
    (0x4365F2, bytes.fromhex('be800c0000'), bytes.fromhex('be00710200')),
    (0x436613, bytes.fromhex('b9c8000000'), bytes.fromhex('b910270000')),
)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def patched(data):
    if digest(data) != ORIGINAL_SHA256:
        raise ValueError('Unsupported compositor hash; no bytes changed')
    result = bytearray(data)
    for offset, before, after in EDITS:
        if result[offset:offset + len(before)] != before:
            raise ValueError('Unexpected instruction; no bytes changed')
        result[offset:offset + len(before)] = after
    result = bytes(result)
    if digest(result) != PATCHED_SHA256:
        raise ValueError('Patched hash mismatch; no bytes changed')
    return result


def runtime_running(proc=Path('/proc')):
    found = []
    for entry in proc.iterdir():
        if not entry.name.isdigit():
            continue
        try:
            name = (entry / 'comm').read_text().strip()
        except (FileNotFoundError, ProcessLookupError):
            continue
        except PermissionError:
            raise ValueError('Cannot verify that SteamVR is stopped') from None
        if name in ('vrserver', 'vrcompositor', 'framework_scree', 'framework_screens'):
            found.append(entry.name + ':' + name)
    return found


def require_stopped():
    running = runtime_running()
    if running:
        raise ValueError('Quit SteamVR normally before changing its binary: ' + ', '.join(running))


def read_regular(path):
    if not stat.S_ISREG(path.lstat().st_mode):
        raise ValueError('Expected a regular file, not a link: ' + str(path))
    return path.read_bytes()


def change(binary, action):
    original = read_regular(binary)
    current_hash = digest(original)
    backup = binary.with_name(binary.name + '.framework-descriptors.original')
    if current_hash not in (ORIGINAL_SHA256, PATCHED_SHA256):
        raise ValueError('Unsupported compositor hash; no files changed')
    report = {'binary': str(binary), 'sha256': current_hash,
              'state': 'patched' if current_hash == PATCHED_SHA256 else 'original',
              'descriptor_capacity': 10000 if current_hash == PATCHED_SHA256 else 200,
              'backup': str(backup), 'changed': False}
    if action == 'check':
        if current_hash == ORIGINAL_SHA256:
            patched(original)  # Check instructions and expected output without writing.
        return report
    require_stopped()
    wanted_hash = PATCHED_SHA256 if action == 'apply' else ORIGINAL_SHA256
    if current_hash == wanted_hash:
        return report
    if action == 'apply':
        replacement = patched(original)
        if backup.exists() or backup.is_symlink():
            if digest(read_regular(backup)) != ORIGINAL_SHA256:
                raise ValueError('Original backup does not match; no binary changed')
        else:
            # An exclusive create preserves the first original and rejects links.
            fd = os.open(backup, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
            with os.fdopen(fd, 'wb') as saved:
                saved.write(original)
                saved.flush()
                os.fsync(saved.fileno())
    else:
        replacement = read_regular(backup)
        if digest(replacement) != ORIGINAL_SHA256:
            raise ValueError('Original backup does not match; no binary changed')
    fd, temporary = tempfile.mkstemp(prefix=binary.name + '.framework-', dir=binary.parent)
    try:
        with os.fdopen(fd, 'wb') as staged:
            staged.write(replacement)
            os.fchmod(staged.fileno(), stat.S_IMODE(binary.stat().st_mode))
            staged.flush()
            os.fsync(staged.fileno())
        require_stopped()
        if read_regular(binary) != original:
            raise ValueError('Compositor changed while preparing the update; no binary changed')
        os.replace(temporary, binary)
    finally:
        Path(temporary).unlink(missing_ok=True)
    report.update(sha256=wanted_hash, state='patched' if action == 'apply' else 'original',
                  descriptor_capacity=10000 if action == 'apply' else 200, changed=True)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('check', 'apply', 'restore'))
    parser.add_argument('--binary', type=Path, default=Path.home() /
                        '.local/share/Steam/steamapps/common/SteamVR/bin/linux64/vrcompositor')
    args = parser.parse_args()
    try:
        print(json.dumps(change(args.binary, args.action), indent=2))
    except (OSError, ValueError) as error:
        parser.exit(2, str(error) + '\n')


if __name__ == '__main__':
    main()

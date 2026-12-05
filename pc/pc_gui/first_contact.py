"""Connecting to a Frame for the first time, step by step (the dialog is connect.py). Every function
here blocks; they run in a thread.

The app has a key of its own. In Developer Mode, SteamOS itself offers to take one: its devkit service
(port 32000, announced on the network) receives the key while Settings → Developer → Pair New Host is
open on the Frame, asks the person wearing it, installs the key and turns SSH on. That service takes
RSA keys only. Without it, the Frame's password installs the key, once.

The Frame's host key is shown to be confirmed, then kept in the user's known_hosts: every later
connection of the app insists on it (StrictHostKeyChecking=yes)."""
import base64
import binascii
import hashlib
import json
import os
import re
import socket
import struct
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path
import hostos
from . import common
from .common import HOST, SSH_SHARED

DEVKIT_PORT = 32000
DEVKIT_SERVICE = '_steamos-devkit._tcp.local'
MDNS = ('224.0.0.251', 5353)
PAIRING_SECONDS = 45      # the Frame gives the person wearing it 30 to answer
FRAME_INSTALL = '/home/steamos/.local/share/framework/current/frameworkctl.py'


class ContactError(Exception):
    """What went wrong, in words for the user. `kind`: what could be done about it."""
    def __init__(self, text, kind=''):
        super().__init__(text)
        self.kind = kind


# ---- finding it -----------------------------------------------------------------------------------
def _name(packet, at):
    """A DNS name and where it ends, with its compression pointers followed."""
    labels, end, hops = [], None, 0
    while True:
        length = packet[at]
        if length & 0xc0 == 0xc0:
            end = at + 2 if end is None else end
            at = (length & 0x3f) << 8 | packet[at + 1]
            hops += 1
            if hops > 20:
                raise ValueError('looping name')
        elif length:
            labels.append(packet[at + 1:at + 1 + length].decode('utf-8', 'replace'))
            at += 1 + length
        else:
            return labels, at + 1 if end is None else end


def announced(packet):
    """The names in a reply to our question: ['frame'] for frame._steamos-devkit._tcp.local."""
    found = []
    try:
        _id, flags, questions, answers, _authority, _more = struct.unpack_from('>6H', packet)
        if not flags & 0x8000:
            return []
        at = 12
        for _ in range(questions):
            at = _name(packet, at)[1] + 4
        for _ in range(answers):
            owner, at = _name(packet, at)
            kind, _cls, _ttl, size = struct.unpack_from('>HHIH', packet, at)
            at += 10
            if kind == 12 and '.'.join(owner).lower() == DEVKIT_SERVICE:
                name = _name(packet, at)[0][0]
                if re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9-]{0,62}', name):
                    found.append(name)
            at += size
    except (IndexError, struct.error, ValueError):
        pass
    return found


def find(addresses, seconds=2.0):
    """The SteamOS devices in Developer Mode on this PC's networks: [(name, IP address)].
    `addresses`: this PC's own, one for each network to ask on."""
    question = (struct.pack('>6H', 0, 0, 1, 0, 0, 0) +
                b''.join(bytes([len(part)]) + part.encode() for part in DEVKIT_SERVICE.split('.')) +
                b'\0' + struct.pack('>2H', 12, 1))
    found = {}
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as asked:
        for address in addresses:
            try:
                asked.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton(address))
                asked.sendto(question, MDNS)
            except OSError:
                continue  # (a network without multicast)
        until = time.monotonic() + seconds
        while (left := until - time.monotonic()) > 0:
            asked.settimeout(left)
            try:
                packet, sender = asked.recvfrom(9000)
            except OSError:
                continue
            for name in announced(packet):
                found.setdefault(name, sender[0])
    return sorted(found.items())


def answers(name, port, timeout=3):
    try:
        with socket.create_connection((name, port), timeout):
            return True
    except (OSError, UnicodeError):
        return False


def best_address(host, found=()):
    """`host` as it can be reached: some networks know the Frame only as NAME.local, or only by its
    IP address. Unchanged when SSH's own configuration or name lookup knows it."""
    if not HOST.fullmatch(host):
        raise ContactError('Enter an address such as steamos@frame.')
    user, _, name = host.partition('@')
    here = target(host)
    tries = [(host, here['hostname'])]
    if '.' not in name:
        tries.append((f'{user}@{name}.local', name + '.local'))
    tries += [(f'{user}@{address}', address) for known, address in found if known.lower() == name.lower()]
    for candidate, address in tries:
        if answers(address, DEVKIT_PORT) or answers(address, here['port']):
            return candidate
    raise ContactError('No Frame answers at ' + name + '. Check that it is on, awake, on the same network as this PC '
                       'and in Developer Mode.', 'away')


# ---- this app's key ---------------------------------------------------------------------------------
def _run(arguments, timeout=15, **options):
    try:
        return subprocess.run(arguments, capture_output=True, timeout=timeout, check=False, **hostos.NO_WINDOW, **options)
    except FileNotFoundError:
        raise ContactError(arguments[0] + ' is not installed on this PC' +
                           (': add OpenSSH Client in Windows’ optional features.' if hostos.WINDOWS else '.')) from None
    except (OSError, subprocess.SubprocessError) as exc:
        raise ContactError(arguments[0] + ': ' + str(exc)[:120]) from None


def own_key():
    """The app's public key, made the first time: 'ssh-rsa … FrameWork@this-pc'."""
    key = common.SSH_KEY_FILE
    public = key.with_name(key.name + '.pub')
    if not (key.is_file() and public.is_file()):
        key.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        for old in (key, public):
            old.unlink(missing_ok=True)
        name = re.sub(r'[^A-Za-z0-9_.-]', '-', socket.gethostname())[:40] or 'PC'
        made = _run(['ssh-keygen', '-q', '-t', 'rsa', '-b', '3072', '-N', '', '-C', 'FrameWork@' + name, '-f', str(key)],
                    timeout=60)
        if made.returncode or not public.is_file():
            raise ContactError('This PC could not make a key: ' + made.stderr.decode('utf-8', 'replace').strip()[-120:])
    text = public.read_text('ascii', 'replace').strip()
    if not re.fullmatch(r'ssh-rsa [A-Za-z0-9+/=]+ [A-Za-z0-9_.@-]+', text):
        raise ContactError('This PC’s key is damaged. Delete ' + str(key.parent) + ' and try again.')
    return text


def use_own_key():
    common.use_ssh_key()


# ---- SteamOS's pairing --------------------------------------------------------------------------------
def pair(name, public, port=DEVKIT_PORT, timeout=PAIRING_SECONDS):
    """Gives the Frame this key; returns once it was approved in the headset."""
    request = urllib.request.Request(f'http://{name}:{port}/register', data=public.encode('ascii'), method='POST')
    # (Never through a proxy: it is a device on this network.)
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    try:
        with opener.open(request, timeout=timeout) as reply:
            reply.read(4096)
        return
    except urllib.error.HTTPError as exc:
        with exc:
            reason = _reason(exc.read(4096))
        if 'timeout' in reason.lower():
            raise ContactError('The request was not answered on the Frame. Try again and approve it in the headset.',
                               'pairing') from None
        raise ContactError('The Frame did not accept the request' + (' (' + reason + ')' if reason else '') + '. Keep '
                           'Settings → Developer → Pair New Host open on the Frame while pairing.', 'pairing') from None
    except (urllib.error.URLError, OSError, UnicodeError) as exc:
        if isinstance(exc, TimeoutError):
            raise ContactError('The request was not answered on the Frame. Try again and approve it in the headset.',
                               'pairing') from None
        raise ContactError('The Frame’s pairing service does not answer. Turn on Developer Mode on the Frame: '
                           'Settings → System → Developer Mode.', 'pairing') from None


def _reason(body):
    """The Frame's reply is the JSON line its approval ended with, after anything that printed before."""
    for line in reversed(body.decode('utf-8', 'replace').splitlines()):
        try:
            value = json.loads(line)
        except ValueError:
            continue
        if isinstance(value, dict):
            return str(value.get('error', ''))[:100]
    return ''


# ---- the Frame's host key -----------------------------------------------------------------------------
def target(host):
    """What SSH makes of `host` with the user's configuration: where it connects, and the name and
    files it keeps the host key under."""
    values = {}
    for line in _run(['ssh', '-G', host]).stdout.decode('utf-8', 'replace').splitlines():
        key, _, value = line.partition(' ')
        values.setdefault(key, value)
    hostname, port = values.get('hostname') or host.partition('@')[2], int(values.get('port') or 22)
    name = values.get('hostkeyalias') or hostname
    files = [Path(os.path.expanduser(path)) for path in (values.get('userknownhostsfile') or '').split()
             if path not in ('none', '/dev/null')]
    return {'hostname': hostname, 'port': port, 'lookup': name if port == 22 or values.get('hostkeyalias') else f'[{name}]:{port}',
            'known_hosts': files or [Path.home() / '.ssh/known_hosts']}


def _windows_host_key(host):
    # Some versions of Win32 ssh-keyscan offer an unsupported key exchange. Use ssh itself,
    # with a disposable trust file and no credentials. Only Trust This Frame saves the key.
    with tempfile.TemporaryDirectory(prefix='framework-host-key-') as folder:
        key_file = Path(folder) / 'known_hosts'
        result = _run(['ssh', '-nT', '-o', 'ConnectTimeout=5', '-o', 'ControlPath=none',
                       '-o', 'BatchMode=yes', '-o', 'PreferredAuthentications=none',
                       '-o', 'StrictHostKeyChecking=accept-new', '-o', 'UserKnownHostsFile=known_hosts',
                       '-o', 'GlobalKnownHostsFile=none', '-o', 'HostKeyAlgorithms=ssh-ed25519',
                       '-o', 'VerifyHostKeyDNS=no', '-o', 'CheckHostIP=no', '-o', 'UpdateHostKeys=no',
                       '-o', 'ClearAllForwardings=yes', '-o', 'PermitLocalCommand=no',
                       '-o', 'RemoteCommand=none', host, 'exit'],
                      cwd=folder, timeout=15)
        # SSH saves the host key before authentication, so a login failure is expected.
        return key_file.read_bytes() if key_file.is_file() else b'', result.stderr


def host_key(host, where):
    """Read the Frame's Ed25519 key for the identity confirmation."""
    if hostos.WINDOWS:
        keys, errors = _windows_host_key(host)
    else:
        scan = _run(['ssh-keyscan', '-T', '5', '-t', 'ed25519', '-p', str(where['port']), where['hostname']], timeout=20)
        keys, errors = scan.stdout, scan.stderr
    for line in keys.decode('ascii', 'replace').splitlines():
        match = re.fullmatch(r'[^#\s]\S*[ \t]+ssh-ed25519[ \t]+([A-Za-z0-9+/=]+)[ \t]*', line)
        if match:
            return match.group(1)
    details = [line.strip() for line in errors.decode('utf-8', 'replace').splitlines()
               if line.strip() and not line.startswith('#')]
    detail = details[-1][:160] if details else f'No Ed25519 host key received from {where["hostname"]}:{where["port"]}.'
    raise ContactError('Could not read the Frame’s SSH identity. ' + detail, 'away')


def fingerprint(key):
    try:
        digest = hashlib.sha256(base64.b64decode(key, validate=True)).digest()
    except binascii.Error:
        raise ContactError('The Frame sent a damaged key. Try again.') from None
    return 'SHA256:' + base64.b64encode(digest).decode().rstrip('=')


def known(where, key):
    """'same' (trusted before), 'changed' (another key was trusted under this name) or 'new'."""
    state = 'new'
    for path in where['known_hosts']:
        if path.is_file():
            listed = _run(['ssh-keygen', '-F', where['lookup'], '-f', str(path)]).stdout.decode('utf-8', 'replace')
            for found in re.findall(r'^[^#\s]\S* ssh-ed25519 (\S+)', listed, re.MULTILINE):
                if found == key:
                    return 'same'
                state = 'changed'
    return state


def trust(where, key):
    """Keeps the Frame's key, in place of any other under its name."""
    for path in where['known_hosts']:
        if path.is_file() and known({**where, 'known_hosts': [path]}, key) == 'changed':
            _run(['ssh-keygen', '-R', where['lookup'], '-f', str(path)])
    path = where['known_hosts'][0]
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    before = path.read_bytes() if path.is_file() else b''
    with open(path, 'ab') as out:
        out.write((b'\n' if before and not before.endswith(b'\n') else b'') +
                  f'{where["lookup"]} ssh-ed25519 {key}\n'.encode('ascii'))


# ---- logging in ------------------------------------------------------------------------------------------
# A key the pairing service appends has no newline after it.
TIDY = 'f=~/.ssh/authorized_keys; [ ! -s "$f" ] || [ -z "$(tail -c1 "$f")" ] || echo >> "$f"; '


def check(host):
    """Whether this PC gets in with a key: {'installed': FrameWork is there, 'paired': the Frame's
    pairing, if any}. Raises ContactError with kind 'login' when it does not."""
    script = TIDY + f'test -x {FRAME_INSTALL} && echo installed; echo; cat ~/.config/framework/pc_companion.json 2>/dev/null; true'
    result = _run(['ssh', *SSH_SHARED, '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes', '-o', 'ConnectTimeout=5',
                   host, script], timeout=25)
    if result.returncode:
        raise ContactError('The Frame does not accept this PC yet: ' +
                           (result.stderr.decode('utf-8', 'replace').strip().splitlines() or ['no answer'])[-1][:150], 'login')
    installed, _, pairing = result.stdout.decode('utf-8', 'replace').partition('\n' if result.stdout.startswith(b'\n') else '\n\n')
    try:
        pairing = json.loads(pairing)
    except ValueError:
        pairing = None
    return {'installed': installed.strip() == 'installed', 'paired': pairing if isinstance(pairing, dict) else None}


def askpass(folder):
    """A program that hands SSH the password from its environment (never a file or a command line)."""
    if hostos.WINDOWS:
        python = Path(sys.executable).with_name('python.exe')
        path = Path(folder) / 'askpass.cmd'
        path.write_text(f'@"{python}" -I -c "import os,sys;sys.stdout.write(os.environ[\'FRAMEWORK_ASKPASS\'])"\r\n', 'utf-8')
    else:
        path = Path(folder) / 'askpass'
        path.write_text('#!/bin/sh\nprintf \'%s\\n\' "$FRAMEWORK_ASKPASS"\n', 'utf-8')
        path.chmod(0o700)
    return path


def install_key(host, password, public):
    """Logs in with the Frame's password, once, and leaves this PC's key there."""
    blob = public.split()[1]
    script = ('umask 077; mkdir -p ~/.ssh; touch ~/.ssh/authorized_keys; ' + TIDY +
              f'grep -qF {blob} "$f" || echo "{public}" >> "$f"')
    with tempfile.TemporaryDirectory(prefix='framework-') as folder:
        environment = dict(os.environ, SSH_ASKPASS=str(askpass(folder)), SSH_ASKPASS_REQUIRE='force',
                           FRAMEWORK_ASKPASS=password)
        environment.setdefault('DISPLAY', ':0')  # (an SSH older than SSH_ASKPASS_REQUIRE asks for it)
        result = _run(['ssh', '-T', '-o', 'ControlPath=none', '-o', 'StrictHostKeyChecking=yes', '-o', 'ConnectTimeout=5',
                       '-o', 'PubkeyAuthentication=no', '-o', 'PreferredAuthentications=password,keyboard-interactive',
                       '-o', 'NumberOfPasswordPrompts=1', host, script],
                      timeout=40, env=environment, stdin=subprocess.DEVNULL, start_new_session=True)
    if result.returncode:
        said = result.stderr.decode('utf-8', 'replace').strip()
        if 'Permission denied' in said:
            raise ContactError('The Frame did not accept that password.', 'password')
        raise ContactError('Could not log in to the Frame: ' + (said.splitlines() or ['no answer'])[-1][:150], 'password')

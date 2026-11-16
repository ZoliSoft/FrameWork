"""Client for the FrameWork PC companion (pc/framework_pc.py) running on the streaming PC.

The PC is found from the Frame's open Steam streaming connection (TCP 27036 or 27037), so no
address needs configuring; pairing stores the companion's token and its certificate's SHA-256
fingerprint. With a fingerprint, requests go over TLS to a PC presenting exactly that
certificate, and the token is sent only after it matched; never in the clear. Pairings from
before v1.0.22 have no fingerprint and use plain HTTP until the PC pairs the Frame again.
"""
import hashlib
import http.client
import json
import re
import socket
import ssl
from pathlib import Path

from .config import ROOT

PAIRING = ROOT / 'pc_companion.json'
STEAM_PORTS = (27036, 27037)  # Steam's streaming ports; newer clients connect on 27037
TIMEOUT = 2.5


def load_pairing(path=PAIRING):
    try:
        data = json.loads(Path(path).read_text('utf-8'))
    except (OSError, ValueError):
        return None
    token, port = data.get('token'), data.get('port', 47621)
    if not isinstance(token, str) or not 20 <= len(token) <= 200 or not isinstance(port, int):
        return None
    hosts = [h for h in data.get('hosts', []) if isinstance(h, str) and len(h) <= 64][:4]
    pin = data.get('fingerprint')
    if pin is not None and not (isinstance(pin, str) and re.fullmatch(r'[0-9a-f]{64}', pin)):
        return None
    return {'token': token, 'port': port, 'hosts': hosts, 'fingerprint': pin}


class PinMismatch(OSError):
    """The PC presented a certificate other than the paired one."""


def _connect(host, pairing):
    """An HTTP connection to the companion: TLS pinned to the paired certificate when there is one."""
    if not pairing.get('fingerprint'):
        return http.client.HTTPConnection(host, pairing['port'], timeout=TIMEOUT)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    # The certificate is self-signed; it is checked by its pinned fingerprint instead of a CA.
    context.check_hostname = False
    context.verify_mode = ssl.CERT_NONE
    connection = http.client.HTTPSConnection(host, pairing['port'], timeout=TIMEOUT, context=context)
    connection.connect()
    der = connection.sock.getpeercert(binary_form=True)
    if not der or hashlib.sha256(der).hexdigest() != pairing['fingerprint']:
        connection.close()
        raise PinMismatch('the PC presented a different certificate than the one paired')
    return connection


def _ipv4(hex_addr):
    return socket.inet_ntoa(bytes.fromhex(hex_addr)[::-1])


def streaming_peers(tcp_table='/proc/net/tcp'):
    """IPv4 addresses of hosts the Frame has an established Steam streaming connection to."""
    peers = []
    try:
        rows = Path(tcp_table).read_text().splitlines()[1:]
    except OSError:
        return peers
    for row in rows:
        fields = row.split()
        if len(fields) < 4 or fields[3] != '01':  # 01 = ESTABLISHED
            continue
        address, port = fields[2].split(':')
        if int(port, 16) in STEAM_PORTS:
            ip = _ipv4(address)
            if ip not in peers:
                peers.append(ip)
    return peers


class Companion:
    def __init__(self, pairing_path=PAIRING, tcp_table='/proc/net/tcp'):
        self.pairing_path = pairing_path
        self.tcp_table = tcp_table
        self.host = None  # last host that answered

    def paired(self):
        return load_pairing(self.pairing_path) is not None

    def _candidates(self, pairing):
        ordered = [self.host] if self.host else []
        for host in [*streaming_peers(self.tcp_table), *pairing['hosts']]:
            if host not in ordered:
                ordered.append(host)
        return ordered

    def call(self, method, path, body=None):
        """Blocking request to the companion; raises ConnectionError when unreachable."""
        pairing = load_pairing(self.pairing_path)
        if not pairing:
            raise LookupError('PC companion is not paired')
        last = 'No streaming PC is connected'
        for host in self._candidates(pairing):
            data = json.dumps(body or {}).encode() if method == 'POST' else None
            headers = {'Authorization': 'Bearer ' + pairing['token'], 'Content-Type': 'application/json'}
            connection = None
            try:
                connection = _connect(host, pairing)
                connection.request(method, path, body=data, headers=headers)
                reply = connection.getresponse()
                raw = reply.read(65536)
                status = reply.status
            except (OSError, http.client.HTTPException) as exc:
                last = str(exc) or type(exc).__name__
                continue
            finally:
                if connection is not None:
                    connection.close()
            if status >= 400:
                try:
                    message = json.loads(raw).get('error')
                except (ValueError, AttributeError):
                    message = None
                raise ValueError(message or 'PC companion refused the request (%d)' % status)
            try:
                value = json.loads(raw)
            except ValueError as exc:
                last = str(exc)
                continue
            self.host = host
            return value
        self.host = None
        raise ConnectionError('PC companion unreachable: ' + last[:160])

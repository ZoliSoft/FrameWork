"""Client for the FrameWork PC companion (pc/framework_pc.py) running on the streaming PC.

The PC is found from the Frame's open Steam streaming connection (TCP 27036), so no
address needs configuring; pairing only stores the companion's token.
"""
import json
import os
import socket
import urllib.error
import urllib.request
from pathlib import Path

from .config import ROOT

PAIRING = ROOT / 'pc_companion.json'
STEAM_PORT = 27036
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
    return {'token': token, 'port': port, 'hosts': hosts}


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
        if int(port, 16) == STEAM_PORT:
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
            url = 'http://%s:%d%s' % (host, pairing['port'], path)
            data = json.dumps(body or {}).encode() if method == 'POST' else None
            request = urllib.request.Request(url, data=data, method=method, headers={
                'Authorization': 'Bearer ' + pairing['token'], 'Content-Type': 'application/json'})
            try:
                with urllib.request.urlopen(request, timeout=TIMEOUT) as reply:
                    self.host = host
                    return json.loads(reply.read(65536))
            except urllib.error.HTTPError as exc:
                try:
                    message = json.loads(exc.read(4096)).get('error')
                except (ValueError, OSError, AttributeError):
                    message = None
                finally:
                    exc.close()
                raise ValueError(message or 'PC companion refused the request (%d)' % exc.code)
            except (OSError, ValueError) as exc:
                last = str(exc)
        self.host = None
        raise ConnectionError('PC companion unreachable: ' + last[:160])

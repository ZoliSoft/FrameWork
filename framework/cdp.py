"""Small restricted CDP transport; stdlib only, all connections loopback-only.

Not a generic websocket server: supports limited text CDP messages, ping/pong,
proper client masking, frame size limits, and disconnects on malformed payloads.
"""
import asyncio
import base64
import hashlib
import json
import os
import struct
import urllib.parse

MAX_FRAME = 2 * 1024 * 1024
STEAM_PORT = 8080    # steamwebhelper: Steam's own UI, including every headset dashboard surface
STEAMVR_PORT = 8087  # vrwebhelper: SteamVR's settings, keyboard and binding pages
PORTS = (STEAM_PORT, STEAMVR_PORT)


def overlay_key(page):
    """Return one decoded vrOverlayKey from a CDP page URL, if present."""
    if not isinstance(page, dict):
        return None
    values = urllib.parse.parse_qs(
        urllib.parse.urlsplit(str(page.get('url', ''))).query).get('vrOverlayKey', [])
    return values[0] if len(values) == 1 else None


def overlay_pages(tabs, key):
    """Select only the exact Steam overlay, excluding similarly named popups."""
    return [page for page in tabs if isinstance(page, dict) and page.get('type') == 'page'
            and page.get('webSocketDebuggerUrl') and overlay_key(page) == key]


def local_discovery_url(advertised, port=STEAM_PORT):
    """Use a target path discovered on local CDP without trusting its advertised host."""
    if port not in PORTS:
        raise ValueError('Unexpected CDP port')
    if not isinstance(advertised, str) or any(c in advertised for c in '\r\n\t'):
        raise ValueError('Invalid discovered CDP socket URL')
    parsed = urllib.parse.urlsplit(advertised)
    if parsed.scheme != 'ws' or not parsed.path.startswith('/devtools/') or parsed.fragment:
        raise ValueError('Invalid discovered CDP socket URL')
    return urllib.parse.urlunsplit(('ws', f'127.0.0.1:{port}', parsed.path, parsed.query, ''))


async def pages(port=STEAM_PORT):
    if port not in PORTS:
        raise ValueError('Unexpected CDP port')
    reader, writer = await asyncio.wait_for(asyncio.open_connection('127.0.0.1', port), 3)
    try:
        writer.write((f'GET /json/list HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\n'
                      'Connection: close\r\n\r\n').encode('ascii'))
        await writer.drain()
        header = await asyncio.wait_for(reader.readuntil(b'\r\n\r\n'), 3)
        if len(header) > 32768 or b' 200 ' not in header.split(b'\r\n', 1)[0]:
            raise ConnectionError('Invalid CDP discovery response')
        length = None
        for line in header.split(b'\r\n'):
            if line.lower().startswith(b'content-length:'):
                length = int(line.split(b':', 1)[1].strip())
        if length is None or not (0 <= length <= MAX_FRAME):
            raise ConnectionError('Unexpected CDP discovery payload size')
        data = await asyncio.wait_for(reader.readexactly(length), 3)
        result = json.loads(data)
        if not isinstance(result, list):
            raise ValueError('Invalid CDP page response')
        return result
    finally:
        writer.close()
        await writer.wait_closed()


class WebSocket:
    def __init__(self, reader, writer):
        self.reader, self.writer = reader, writer
        self._lock = asyncio.Lock()
        self.closed = False

    @classmethod
    async def connect_discovered(cls, advertised, port=STEAM_PORT):
        return await cls.connect(local_discovery_url(advertised, port))

    @classmethod
    async def connect(cls, url):
        u = urllib.parse.urlsplit(url)
        if u.scheme != 'ws' or u.hostname not in ('127.0.0.1', 'localhost') or u.port not in PORTS:
            raise ValueError('Refusing non-loopback or unexpected CDP socket')
        if not u.path.startswith('/devtools/'):
            raise ValueError('Invalid CDP socket path')
        reader, writer = await asyncio.wait_for(asyncio.open_connection('127.0.0.1', u.port), 3)
        key = base64.b64encode(os.urandom(16)).decode('ascii')
        request = (f'GET {u.path}{"?" + u.query if u.query else ""} HTTP/1.1\r\n'
                   f'Host: 127.0.0.1:{u.port}\r\nUpgrade: websocket\r\n'
                   f'Connection: Upgrade\r\nSec-WebSocket-Key: {key}\r\n'
                   f'Sec-WebSocket-Version: 13\r\n\r\n')
        try:
            writer.write(request.encode('ascii'))
            await writer.drain()
            response = await asyncio.wait_for(reader.readuntil(b'\r\n\r\n'), 3)
            if len(response) > 32768 or b' 101 ' not in response.split(b'\r\n', 1)[0]:
                raise ConnectionError('CDP WebSocket handshake rejected')
            expected = base64.b64encode(hashlib.sha1((key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode('ascii')).digest())
            values = [line.split(b':', 1)[1].strip() for line in response.split(b'\r\n')
                      if line.lower().startswith(b'sec-websocket-accept:')]
            if not values or values[0] != expected:
                raise ConnectionError('Invalid CDP WebSocket handshake signature')
            return cls(reader, writer)
        except BaseException:
            writer.close()
            await writer.wait_closed()
            raise

    async def send(self, obj):
        await self._frame(1, json.dumps(obj, separators=(',', ':')).encode('utf-8'))

    async def _frame(self, opcode, data=b''):
        if len(data) > MAX_FRAME:
            raise ValueError('Oversized outgoing websocket frame')
        mask = os.urandom(4)
        n = len(data)
        hdr = bytes([0x80 | opcode])
        if n < 126:
            hdr += bytes([0x80 | n])
        elif n < 65536:
            hdr += bytes([0x80 | 126]) + struct.pack('!H', n)
        else:
            hdr += bytes([0x80 | 127]) + struct.pack('!Q', n)
        payload = bytes(x ^ mask[i % 4] for i, x in enumerate(data))
        async with self._lock:
            self.writer.write(hdr + mask + payload)
            await self.writer.drain()

    async def recv(self):
        fragments = []
        total = 0
        while True:
            header = await self.reader.readexactly(2)
            fin, opcode = bool(header[0] & 0x80), header[0] & 0x0f
            if header[1] & 0x80:
                raise ValueError('Server frames must not be masked')
            length = header[1] & 0x7f
            if length == 126:
                length = struct.unpack('!H', await self.reader.readexactly(2))[0]
            elif length == 127:
                length = struct.unpack('!Q', await self.reader.readexactly(8))[0]
            if length > MAX_FRAME or total + length > MAX_FRAME:
                raise ValueError('Incoming websocket message too large')
            data = await self.reader.readexactly(length)
            if opcode == 8:
                return None
            if opcode == 9:
                await self._frame(10, data)
                continue
            if opcode == 10:
                continue
            if opcode not in (0, 1):
                raise ValueError('Unexpected CDP WebSocket frame type')
            fragments.append(data)
            total += length
            if fin:
                return json.loads(b''.join(fragments).decode('utf-8'))

    async def close(self):
        if self.closed:
            return
        self.closed = True
        try:
            await asyncio.wait_for(self._frame(8), 1)
        except (OSError, TimeoutError, RuntimeError):
            pass
        self.writer.close()
        try:
            await self.writer.wait_closed()
        except OSError:
            pass

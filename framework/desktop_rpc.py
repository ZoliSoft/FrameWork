"""User-only Unix socket for the paired desktop's SSH command transport.

The socket never listens on the network. SSH authenticates the workstation, and the
socket accepts only the same Unix user that owns the running FrameWork service.
"""
import asyncio
import json
import os
import socket
import stat
import struct
from pathlib import Path

MAX_REQUEST = 65536
MAX_RESPONSE = 4 * 1024 * 1024


def socket_path():
    runtime = Path(os.environ.get('XDG_RUNTIME_DIR', f'/run/user/{os.getuid()}'))
    return runtime / 'framework-control.sock'


async def serve(app, stop, path=None):
    path = Path(path or socket_path())
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    if path.is_symlink():
        raise RuntimeError('FrameWork control path is a symlink')
    if path.exists():
        if not stat.S_ISSOCK(path.stat().st_mode):
            raise RuntimeError('FrameWork control path is not a socket')
        path.unlink()  # stale socket from a previous service instance
    server = await asyncio.start_unix_server(lambda r, w: _handle(app, r, w), str(path), limit=MAX_REQUEST + 2)
    os.chmod(path, 0o600)
    try:
        async with server:
            await stop.wait()
    finally:
        if path.is_socket():
            path.unlink()


async def _handle(app, reader, writer):
    try:
        peer = writer.get_extra_info('socket')
        credentials = peer.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, struct.calcsize('3i'))
        _pid, uid, _gid = struct.unpack('3i', credentials)
        if uid != os.getuid():
            raise PermissionError('FrameWork control requires the service user')
        raw = await asyncio.wait_for(reader.readline(), 15)
        if not raw.endswith(b'\n') or len(raw) > MAX_REQUEST:
            raise ValueError('Invalid FrameWork control request')
        request = json.loads(raw)
        if not isinstance(request, dict):
            raise ValueError('Invalid FrameWork control request')
        if request.get('action') in ('exit_framework', 'menu_state', 'tray', 'report', 'capture'):
            raise ValueError('This action is only available in the headset')
        value = await app.rpc('main', request)
        if isinstance(value, dict) and 'candidates' in value and getattr(app, 'overlay', None):
            # Running-overlay thumbnails are Steam-relative URLs that only resolve in the headset;
            # carry the same bounded image data the headset's own panel receives.
            value = await app.overlay.native_state(value)
        result = {'ok': True, 'value': value}
    except Exception as exc:  # client gets the same bounded action error as the headset UI
        result = {'ok': False, 'error': str(exc)[:300]}
    try:
        encoded = (json.dumps(result, ensure_ascii=False) + '\n').encode('utf-8')
        if len(encoded) > MAX_RESPONSE:
            encoded = b'{"ok":false,"error":"FrameWork response is too large"}\n'
        writer.write(encoded)
        await writer.drain()
    finally:
        writer.close()
        await writer.wait_closed()


async def call(request, path=None):
    raw = (json.dumps(request, ensure_ascii=False) + '\n').encode('utf-8')
    if len(raw) > MAX_REQUEST:
        raise ValueError('FrameWork control request is too large')
    reader, writer = await asyncio.open_unix_connection(str(path or socket_path()), limit=MAX_RESPONSE + 2)
    try:
        writer.write(raw)
        await writer.drain()
        response = await asyncio.wait_for(reader.readline(), 180)
        if not response.endswith(b'\n') or len(response) > MAX_RESPONSE:
            raise RuntimeError('Invalid FrameWork control response')
        return json.loads(response)
    finally:
        writer.close()
        await writer.wait_closed()

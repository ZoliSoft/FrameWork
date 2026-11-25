"""The SSH desktop bridge reaches the live service through a private local socket."""
import asyncio
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

from framework.desktop_rpc import call, serve, stream


class FakeApp:
    def __init__(self):
        self.requests = []

    async def rpc(self, which, request):
        self.requests.append((which, request))
        if request['action'] == 'set_theme':
            return {'config': {'modules': {'customization': {'theme': request['arg']['theme']}}}}
        return {'ok': True}


class DesktopRpcTests(unittest.IsolatedAsyncioTestCase):
    async def test_validated_request_and_headset_only_action(self):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / 'control.sock'
            stop = asyncio.Event()
            app = FakeApp()
            task = asyncio.create_task(serve(app, stop, path))
            try:
                for _ in range(30):
                    if path.is_socket():
                        break
                    await asyncio.sleep(.01)
                self.assertTrue(path.is_socket())
                self.assertEqual(path.stat().st_mode & 0o777, 0o600)
                reply = await call({'action': 'set_theme', 'arg': {'theme': 'hev'}}, path)
                self.assertTrue(reply['ok'])
                self.assertEqual(reply['value']['config']['modules']['customization']['theme'], 'hev')
                self.assertEqual(app.requests[0][0], 'main')
                rejected = await call({'action': 'exit_framework'}, path)
                self.assertFalse(rejected['ok'])
                self.assertEqual(len(app.requests), 1)
            finally:
                stop.set()
                await task
            self.assertFalse(path.exists())

    async def test_request_limit(self):
        with self.assertRaises(ValueError):
            await call({'action': 'get_state', 'arg': {'padding': 'x' * 65536}}, '/tmp/unused.sock')

    async def run_stream(self, requests, answer, idle=5, close=True):
        reader, sent = asyncio.StreamReader(), []
        for request in requests:
            reader.feed_data(json.dumps(request).encode() + b'\n')
        task = asyncio.create_task(stream(reader, lambda raw: sent.append(json.loads(raw)), answer, idle))
        for _ in range(200):
            if len(sent) > len(requests) or task.done():
                break
            await asyncio.sleep(.005)
        if close:
            reader.feed_eof()
        await asyncio.wait_for(task, 5)
        return sent

    async def test_a_stream_answers_each_request_as_it_finishes(self):
        async def answer(request):
            await asyncio.sleep(request['wait'])
            if request.get('fail'):
                raise ConnectionError('no service')
            return {'ok': True, 'value': request['wait']}
        sent = await self.run_stream([{'seq': 1, 'request': {'wait': .1}}, {'seq': 2, 'request': {'wait': 0}},
                                      {'seq': 3, 'request': {'wait': .05, 'fail': True}}], answer)
        self.assertEqual(sent, [{'ready': 1}, {'seq': 2, 'reply': {'ok': True, 'value': 0}},
                                {'seq': 3, 'error': 'no service'}, {'seq': 1, 'reply': {'ok': True, 'value': .1}}])

    async def test_a_stream_ends_when_idle_but_not_while_working(self):
        async def answer(request):
            await asyncio.sleep(.2)
            return {'ok': True}
        sent = await self.run_stream([{'seq': 1, 'request': {}}], answer, idle=.05, close=False)
        self.assertEqual(sent[1:], [{'seq': 1, 'reply': {'ok': True}}])
        with self.assertRaises(ValueError):
            await self.run_stream([{'seq': 'x', 'request': {}}], answer)

    async def test_the_command_streams_over_the_one_socket_sshd_gives_it(self):
        with tempfile.TemporaryDirectory() as root:
            stop, app = asyncio.Event(), FakeApp()
            big = 'x' * 1500000
            async def rpc(which, request):
                return {'ok': True, 'big': big}
            app.rpc = rpc
            path = Path(root) / 'framework-control.sock'
            task = asyncio.create_task(serve(app, stop, path))
            ours, theirs = socket.socketpair()
            process = subprocess.Popen([sys.executable, str(Path(__file__).resolve().parents[1] / 'frameworkctl.py'),
                                        'rpc', '--stream'], stdin=theirs, stdout=theirs,
                                       env={**os.environ, 'XDG_RUNTIME_DIR': root})
            theirs.close()
            try:
                ours.sendall(b''.join(json.dumps({'seq': n, 'request': {'action': 'get_state'}}).encode() + b'\n'
                                      for n in (1, 2)))
                def read():
                    file = ours.makefile('rb')
                    first = json.loads(file.readline())
                    time.sleep(.3)  # (slow to read)
                    return [first] + [json.loads(file.readline()) for _ in range(2)]
                ready, *replies = await asyncio.to_thread(read)
                self.assertEqual(ready, {'ready': 1})
                self.assertEqual([len(r['reply']['value']['big']) for r in replies], [len(big)] * 2)
                ours.shutdown(socket.SHUT_WR)
                self.assertEqual(await asyncio.to_thread(process.wait, 5), 0)
            finally:
                process.kill()
                ours.close()
                stop.set()
                await task

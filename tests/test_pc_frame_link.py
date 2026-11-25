"""One connection to the Frame carries every request: matched answers, loss, idle and older Frames."""
import json
import os
import sys
import tempfile
import time
import unittest
from pathlib import Path

os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')
ROOT = Path(__file__).resolve().parents[1]
for folder in (ROOT, ROOT / 'pc'):
    sys.path.insert(0, str(folder))

from PySide6.QtCore import QEvent  # noqa: E402
from PySide6.QtWidgets import QApplication  # noqa: E402
from pc_gui.frame_link import FAILED, SSH_FAILED, FrameLink  # noqa: E402

HOST = 'steamos@frame'
# A stand-in for ssh: `log` records what it was asked to run. The stream answers "slow" last.
FAKE = r'''#!/usr/bin/env python3
import json, sys, time
mode, log = open(%(mode)r).read(), open(%(log)r, 'a')
command = sys.argv[-1]
print(command.split()[-1], file=log, flush=True)
if mode == 'away':
    sys.exit(255)
def reply(request):
    return {'ok': True, 'value': request['arg']}
if not command.endswith('--stream'):
    print(json.dumps(reply(json.loads(sys.stdin.readline()))))
elif mode == 'old':
    sys.exit(2)
else:
    if mode == 'chatty':
        print('Welcome to SteamOS')
    print(json.dumps({'ready': 1}), flush=True)
    held = []
    for line in sys.stdin:
        message = json.loads(line)
        action = message['request']['action']
        if action == 'die':
            sys.exit(0)
        if action == 'never':
            continue
        if action == 'fails':
            print(json.dumps({'seq': message['seq'], 'error': 'no service'}), flush=True)
            continue
        answer = json.dumps({'seq': message['seq'], 'reply': reply(message['request'])})
        if action == 'slow':
            held.append(answer)
            continue
        for each in [answer, *held]:
            print(each, flush=True)
        held = []
'''


class FrameLinkTests(unittest.TestCase):
    def setUp(self):
        self.app = QApplication.instance() or QApplication([])
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.mode, self.log, fake = (Path(folder.name) / name for name in ('mode', 'log', 'ssh'))
        fake.write_text(FAKE % {'mode': str(self.mode), 'log': str(self.log)})
        fake.chmod(0o700)
        self.mode.write_text('')
        self.link = FrameLink()
        self.link.PROGRAM = str(fake)
        self.addCleanup(self.close)
        self.answers = []

    def close(self):
        self.link.stop()
        # (Deletions still queued would reach objects that go with the link.)
        self.app.sendPostedEvents(None, QEvent.Type.DeferredDelete.value)

    def ask(self, action, arg=None, timeout=10000, host=HOST):
        return self.link.call(host, {'id': 1, 'action': action, 'arg': arg},
                              lambda code, reply: self.answers.append((action, code, reply and reply['value'])), timeout)

    def wait(self, count=1, seconds=10):
        until = time.monotonic() + seconds
        while len(self.answers) < count and time.monotonic() < until:
            self.app.processEvents()
            time.sleep(.005)
        answers, self.answers[:] = list(self.answers), []
        return answers

    def commands(self):
        return self.log.read_text().split()

    def test_every_request_uses_one_connection_and_gets_its_own_answer(self):
        self.ask('slow', 1)
        self.ask('a', 2)
        self.assertEqual(self.answers, [], 'answers come later, never within call()')
        self.assertEqual(self.wait(2), [('a', 0, 2), ('slow', 0, 1)])
        self.ask('b', 'é' * 5000)
        self.assertEqual(self.wait(), [('b', 0, 'é' * 5000)])
        self.assertEqual(self.commands(), ['--stream'])

    def test_text_around_the_stream_is_ignored(self):
        self.mode.write_text('chatty')
        self.ask('a', 2)
        self.assertEqual(self.wait(), [('a', 0, 2)])

    def test_unreachable_lost_and_unanswered(self):
        self.mode.write_text('away')
        self.ask('a')
        self.ask('b')
        self.assertEqual(self.wait(2), [('a', SSH_FAILED, None), ('b', SSH_FAILED, None)])
        self.mode.write_text('')
        self.ask('fails')
        self.assertEqual(self.wait(), [('fails', 1, None)])
        # One without an answer in time fails alone; the connection stays.
        self.ask('never', timeout=150)
        self.assertEqual(self.wait(), [('never', FAILED, None)])
        self.ask('a', 3)
        self.assertEqual(self.wait(), [('a', 0, 3)])
        # A lost connection fails what waited on it, and the next request makes a new one.
        self.ask('slow')
        self.ask('die')
        self.assertEqual(self.wait(2), [('slow', SSH_FAILED, None), ('die', SSH_FAILED, None)])
        self.ask('a', 4)
        self.assertEqual(self.wait(), [('a', 0, 4)])
        self.assertEqual(self.commands(), ['--stream'] * 3)

    def test_ssh_that_cannot_be_started(self):
        self.link.PROGRAM = '/nonexistent/ssh'
        self.ask('a')
        self.assertEqual(self.wait(), [('a', FAILED, None)])

    def test_an_older_frame_is_asked_one_request_at_a_time(self):
        self.mode.write_text('old')
        self.ask('a', 1)
        self.ask('b', 2)
        self.assertEqual(sorted(self.wait(2)), [('a', 0, 1), ('b', 0, 2)])
        self.ask('c', 3)
        self.assertEqual(self.wait(), [('c', 0, 3)])
        self.assertEqual(self.commands(), ['--stream', 'rpc', 'rpc', 'rpc'])
        # Updated: the stream from then on.
        self.mode.write_text('')
        self.link.updated(HOST)
        self.ask('d', 4)
        self.assertEqual(self.wait(), [('d', 0, 4)])
        self.assertEqual(self.commands()[-1], '--stream')

    def test_cancelled_requests_never_answer_and_another_frame_takes_over(self):
        number = self.ask('slow')
        self.ask('a', 1)
        self.link.cancel(number)
        self.assertEqual(self.wait(), [('a', 0, 1)])
        self.ask('never')
        self.ask('b', 2, host='steamos@other')
        self.assertEqual(self.wait(2), [('never', FAILED, None), ('b', 0, 2)])
        self.assertEqual(self.commands(), ['--stream', '--stream'])

    def test_the_connection_closes_when_idle(self):
        self.link.IDLE_MS = 50
        self.ask('a', 1)
        self.wait()
        until = time.monotonic() + 5
        while self.link.process is not None and time.monotonic() < until:
            self.app.processEvents()
        self.assertIsNone(self.link.process)
        self.ask('b', 2)
        self.assertEqual(self.wait(), [('b', 0, 2)])


if __name__ == '__main__':
    unittest.main()

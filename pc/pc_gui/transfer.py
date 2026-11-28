"""One file to or from the Frame, over one SSH connection and nothing but Python on its other end.

The copy arrives in PARTIAL_DIR beside its destination and takes its place only once both ends have the
same SHA-256, so a broken copy never replaces a good file and an interrupted one goes on where it stopped.
A partial copy's name holds the size and time of what it is a copy of: a changed file starts over.
"""
import base64
import hashlib
import json
import os
import shlex
import subprocess
import threading
import time
from pathlib import Path
from PySide6.QtCore import QObject, Signal
import hostos
from .common import PARTIAL_DIR, SSH_SHARED

CHUNK = 256 * 1024
# What runs on the Frame: `put FOLDER NAME SIGNATURE SIZE` or `get PATH RATE`.
REMOTE = r'''
import hashlib, json, os, sys, time
src, out = sys.stdin.buffer, sys.stdout.buffer
def say(**value):
    out.write(json.dumps(value).encode() + b'\n')
    out.flush()
def hashed(path, size):
    digest, left = hashlib.sha256(), size
    with open(path, 'rb') as f:
        while left and (data := f.read(min(left, 1 << 20))):
            digest.update(data)
            left -= len(data)
    return digest
def put(folder, name, signature, size):
    size, hidden = int(size), os.path.join(folder, PARTIAL)
    os.makedirs(hidden, mode=0o700, exist_ok=True)
    for old in os.scandir(hidden):
        if old.is_file(follow_symlinks=False) and time.time() - old.stat().st_mtime > 7 * 86400:
            os.unlink(old.path)
    part = os.path.join(hidden, signature)
    flags = os.O_WRONLY | os.O_CREAT | os.O_APPEND | os.O_NOFOLLOW
    with os.fdopen(os.open(part, flags, 0o644), 'ab') as f:
        have = f.tell()
        if have > size:
            f.truncate(0)
            have = 0
        say(have=have)
        digest = hashed(part, have)
        while have < size and (data := src.read1(min(size - have, 1 << 18))):
            f.write(data)
            digest.update(data)
            have += len(data)
    if have < size:
        return
    say(sha256=digest.hexdigest())
    decision = src.readline()
    if decision == b'keep\n':
        os.replace(part, os.path.join(folder, name))
    elif decision == b'drop\n':
        os.unlink(part)
    try:  # before answering: the PC ends the connection once it hears done
        os.rmdir(hidden)
    except OSError:
        pass
    if decision == b'keep\n':
        say(done=True)
def get(path, rate):
    with open(path, 'rb') as f:
        info, rate = os.fstat(f.fileno()), int(rate)
        say(size=info.st_size, modified=info.st_mtime_ns)
        have = int(src.readline())
        digest = hashed(path, have)
        f.seek(have)
        left, start, sent = info.st_size - have, time.monotonic(), 0
        while left and (data := f.read(min(left, 1 << 18))):
            digest.update(data)
            out.write(data)
            left -= len(data)
            sent += len(data)
            if rate:
                time.sleep(max(0, sent / rate - (time.monotonic() - start)))
        if not left:
            say(sha256=digest.hexdigest())
try:
    {'put': put, 'get': get}[sys.argv[1]](*sys.argv[2:])
except OSError as e:
    say(error=e.strerror or str(e))
'''


def remote_command(*arguments):
    script = base64.b64encode(REMOTE.replace('PARTIAL)', repr(PARTIAL_DIR) + ')').encode()).decode()
    return ('/usr/bin/python3 -c \'exec(__import__("base64").b64decode("' + script + '"))\' ' +
            ' '.join(shlex.quote(str(argument)) for argument in arguments))


def signature(name, size, modified):
    return hashlib.sha256(f'{name}|{size}|{modified}'.encode()).hexdigest()[:24] + '.part'


class TransferError(Exception):
    pass


class Transfer:
    """One copy; `run` blocks until it is in place (call it from a thread) and raises TransferError.
    `progress(done, size, bytes per second)` is told now and then, `stop()` ends it from outside."""
    PROGRAM = ('ssh',)
    REPORT = .2

    def __init__(self, host, to_frame, local, remote, rate=0, progress=None, *, max_size=1 << 40):
        self.host, self.to_frame, self.local, self.remote = host, to_frame, Path(local), remote
        self.rate, self.progress = rate, progress or (lambda *_: None)
        self.max_size = max_size
        self.process, self.stopped, self.lock = None, '', threading.Lock()

    def stop(self, reason='cancelled'):
        with self.lock:
            self.stopped = self.stopped or reason
            if self.process is not None:
                self.process.kill()

    def run(self):
        folder, _, name = self.remote.rpartition('/')
        try:
            if self.to_frame:
                info = self.local.stat()
                if info.st_size > self.max_size:
                    raise TransferError('the PC file exceeds the upload size limit')
                self._start('put', folder, name, signature(name, info.st_size, info.st_mtime_ns), info.st_size)
                self._put(info.st_size)
            else:
                self._start('get', self.remote, self.rate)
                self._get()
        except (OSError, ValueError, KeyError) as exc:
            raise TransferError(self.stopped or self._why() or getattr(exc, 'strerror', None) or str(exc) or
                                'the connection ended') from None
        except TransferError as exc:
            raise TransferError(self.stopped or str(exc)) from None
        finally:
            self._end()

    def _start(self, *arguments):
        with self.lock:
            if self.stopped:
                raise TransferError(self.stopped)
            self.process = subprocess.Popen(
                [*self.PROGRAM, *SSH_SHARED, '-T', '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
                 '-o', 'ConnectTimeout=5', self.host, remote_command(*arguments)],
                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, **hostos.NO_WINDOW)

    def _why(self):
        """ssh's own last words, when the connection ended without an answer."""
        process = self.process
        if process is None:
            return ''
        process.kill()
        lines = process.stderr.read().decode('utf-8', 'replace').strip().splitlines()
        return lines[-1][:200] if lines else ''

    def _end(self):
        process = self.process
        if process is None:
            return
        process.kill()
        process.wait()
        for pipe in (process.stdin, process.stdout, process.stderr):
            try:
                pipe.close()
            except OSError:
                pass

    def _hear(self):
        line = self.process.stdout.readline(4096)
        if not line.endswith(b'\n'):
            raise ValueError('')
        value = json.loads(line)
        if value.get('error'):
            raise TransferError('the Frame: ' + str(value['error'])[:150])
        return value

    def _report(self, done, size, began, at):
        if self.stopped:
            raise TransferError(self.stopped)
        now = time.monotonic()
        if now - self._reported >= self.REPORT or done == size:
            self._reported = now
            self.progress(done, size, (done - at) / max(now - began, .001))

    def _put(self, size):
        at = done = self._hear()['have']
        if type(at) is not int or not 0 <= at <= size:
            raise ValueError('unexpected answer')
        self._reported = began = time.monotonic()
        with open(self.local, 'rb') as file:
            digest = _hash(file, at)
            while done < size:
                data = file.read(min(CHUNK, size - done))
                if not data:
                    raise TransferError('the file changed while it was sent')
                self.process.stdin.write(data)
                self.process.stdin.flush()
                digest.update(data)
                done += len(data)
                self._report(done, size, began, at)
                if self.rate:
                    self._pace(done - at, began)
        same = self._hear()['sha256'] == digest.hexdigest()
        self.process.stdin.write(b'keep\n' if same else b'drop\n')
        self.process.stdin.flush()
        if not same:
            self.process.wait(10)
            raise TransferError('the copies differ')
        if self._hear().get('done') is not True:
            raise ValueError('unexpected answer')

    def _pace(self, sent, began):
        time.sleep(max(0, sent / self.rate - (time.monotonic() - began)))

    def _get(self):
        source = self._hear()
        size = source['size']
        if type(size) is not int or size < 0:
            raise ValueError('unexpected file size from the Frame')
        if size > self.max_size:
            raise TransferError('the Frame file exceeds the download size limit')
        hidden = self.local.parent / PARTIAL_DIR
        hidden.mkdir(mode=0o700, parents=True, exist_ok=True)
        part = hidden / signature((self.local.name, self.host, self.remote), size, source['modified'])
        with open(part, 'ab') as file:
            at = file.tell()
            if at > size:
                file.truncate(0)
                at = 0
            with open(part, 'rb') as kept:
                digest = _hash(kept, at)
            self.process.stdin.write(b'%d\n' % at)
            self.process.stdin.flush()
            self._reported, began, done = time.monotonic(), time.monotonic(), at
            while done < size:
                data = self.process.stdout.read1(min(CHUNK, size - done))
                if not data:
                    raise ValueError('')
                file.write(data)
                digest.update(data)
                done += len(data)
                self._report(done, size, began, at)
        if self._hear()['sha256'] != digest.hexdigest():
            part.unlink(missing_ok=True)
            raise TransferError('the copies differ')
        os.replace(part, self.local)
        try:
            hidden.rmdir()
        except OSError:
            pass


def _hash(file, size):
    """The SHA-256 so far, with the first `size` bytes of `file` read."""
    digest = hashlib.sha256()
    while size:
        data = file.read(min(size, 1 << 20))
        if not data:
            raise TransferError('the file changed while it was copied')
        digest.update(data)
        size -= len(data)
    return digest


class TransferTask(QObject):
    """A Transfer in a thread of its own, told of in the window's thread."""
    progressed = Signal(object, object, float)  # done and size: more than 32 bits
    ended = Signal(str)           # '' when the copy is in place, or why it is not

    def __init__(self, transfer, parent=None):
        super().__init__(parent)
        self.transfer = transfer
        transfer.progress = self._progress
        self.worker = threading.Thread(target=self._run, daemon=True)

    def start(self):
        self.worker.start()

    def stop(self, reason='cancelled'):
        self.transfer.stop(reason)

    def _progress(self, done, size, rate):
        try:
            self.progressed.emit(done, size, rate)
        except RuntimeError:
            pass  # the window has closed

    def _run(self):
        problem = ''
        try:
            self.transfer.run()
        except TransferError as exc:
            problem = str(exc) or 'failed'
        try:
            self.ended.emit(problem)
        except RuntimeError:
            pass

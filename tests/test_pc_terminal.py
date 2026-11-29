"""Open Terminal: the PC's own terminal, signed in to the Frame with the app's key."""
import shlex
import subprocess
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'pc'))
from pc_gui import terminal  # noqa: E402

KEY = ['-i', '/home/me/.local/state/framework/ssh/framework_rsa']


class OpenTerminalTests(unittest.TestCase):
    def launched(self, **kw):
        calls = []
        name = terminal.launch(kw.pop('host', 'steamos@frame.local'), KEY,
                               popen=lambda *args, **options: calls.append((args, options)), **kw)
        return name, calls[0]

    def test_the_desktop_terminal_runs_ssh_with_the_app_key_and_host_check(self):
        tools = {'konsole': '/usr/bin/konsole', 'xterm': '/usr/bin/xterm'}
        name, (args, options) = self.launched(windows=False, which=tools.get,
                                              environ={'XDG_CURRENT_DESKTOP': 'KDE', 'QTWEBENGINE_CHROMIUM_FLAGS': '--x'})
        self.assertEqual(name, 'konsole')
        argv = args[0]
        self.assertEqual(argv[:4], ['/usr/bin/konsole', '-e', 'sh', '-c'])
        script = argv[4]
        self.assertTrue(script.startswith(shlex.join(['ssh', '-t', *KEY, '-o', 'StrictHostKeyChecking=yes',
                                                      'steamos@frame.local']) + ';'))
        # A failed connection waits, so its error can be read; a finished shell just closes.
        self.assertIn('[ "$s" -eq 255 ]', script)
        self.assertNotIn('QTWEBENGINE_CHROMIUM_FLAGS', options['env'])
        self.assertTrue(options['start_new_session'])
        # The script is valid sh.
        subprocess.run(['sh', '-n', '-c', script], check=True)

    def test_each_desktop_prefers_its_own_terminal(self):
        tools = {name: '/usr/bin/' + name for name in ('konsole', 'gnome-terminal', 'kgx', 'xterm')}
        pick = lambda desktop: terminal.linux_terminal({'XDG_CURRENT_DESKTOP': desktop}, tools.get)
        self.assertEqual(pick('KDE'), ('/usr/bin/konsole', ('-e',)))
        self.assertEqual(pick('ubuntu:GNOME'), ('/usr/bin/kgx', ('--',)))
        self.assertEqual(pick(''), ('/usr/bin/konsole', ('-e',)))
        self.assertEqual(terminal.linux_terminal({}, {'xterm': '/usr/bin/xterm'}.get), ('/usr/bin/xterm', ('-e',)))

    def test_no_terminal_says_how_to_connect(self):
        with self.assertRaisesRegex(RuntimeError, 'ssh steamos@frame.local'):
            self.launched(windows=False, which=lambda name: None, environ={})

    def test_windows_opens_a_console_that_waits_on_failure(self):
        key = ['-i', r'C:\Users\A User\AppData\Local\FrameWork\ssh\framework_rsa']
        calls = []
        name = terminal.launch('steamos@frame.local', key, windows=True, environ={},
                               popen=lambda *args, **options: calls.append((args, options)))
        (line,), options = calls[0]
        self.assertEqual(name, 'Windows console')
        self.assertEqual(options['creationflags'], terminal.CREATE_NEW_CONSOLE)
        self.assertTrue(line.startswith('cmd.exe /d /s /c "ssh -t -i "C:\\Users\\A User\\'), line)
        self.assertIn('& if errorlevel 255 (', line)
        self.assertTrue(line.endswith(')"'))

    def test_an_address_cannot_become_an_option(self):
        for host in ('', '-oProxyCommand=x', 'frame local', 'a\nb'):
            with self.assertRaises(ValueError):
                terminal.ssh_command(host, KEY)


if __name__ == '__main__':
    unittest.main()

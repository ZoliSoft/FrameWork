"""Open Terminal: the PC's own terminal app, signed in to the Frame over SSH.

The terminal is the user's (Konsole, GNOME Terminal, Windows Terminal...), so FrameWork carries no
terminal of its own. ssh gets the same key and host-key check as every request the app makes, so it
reaches only the paired Frame. When ssh cannot connect (status 255), the window waits for Enter
instead of closing before the error can be read.
"""
import os
import shlex
import shutil
import subprocess

import hostos

# Terminal apps and the arguments that come before the command they run, in the order tried.
TERMINALS = (
    ('konsole', ('-e',)),
    ('ptyxis', ('--',)),
    ('kgx', ('--',)),
    ('gnome-terminal', ('--',)),
    ('xfce4-terminal', ('-x',)),
    ('mate-terminal', ('-x',)),
    ('alacritty', ('-e',)),
    ('kitty', ()),
    ('foot', ()),
    ('wezterm', ('start', '--')),
    ('x-terminal-emulator', ('-e',)),
    ('xterm', ('-e',)),
)
# Each desktop's own terminal first.
DESKTOP_TERMINALS = {'KDE': ('konsole',), 'GNOME': ('ptyxis', 'kgx', 'gnome-terminal'),
                     'XFCE': ('xfce4-terminal',), 'MATE': ('mate-terminal',)}
HOLD = 'The connection to the Frame failed. Press Enter to close.'
WINDOWS_HOLD = 'The connection to the Frame failed. Press any key to close.'
CREATE_NEW_CONSOLE = 0x00000010


def ssh_command(host, options):
    """ssh to the Frame as the app's own requests do, with a terminal for the shell."""
    if not host or host.startswith('-') or any(c.isspace() for c in host):
        raise ValueError('The Frame address is not valid')
    return ['ssh', '-t', *options, '-o', 'StrictHostKeyChecking=yes', host]


def linux_terminal(environ=None, which=shutil.which):
    """The terminal app to open, as (path, its arguments before the command), or None."""
    environ = os.environ if environ is None else environ
    desktops = environ.get('XDG_CURRENT_DESKTOP', '').upper().split(':')
    preferred = [name for desktop in desktops for name in DESKTOP_TERMINALS.get(desktop, ())]
    known = dict(TERMINALS)
    for name in [*preferred, *(name for name, _ in TERMINALS if name not in preferred)]:
        path = which(name)
        if path:
            return path, known[name]
    return None


def launch(host, options, *, windows=None, environ=None, which=shutil.which, popen=subprocess.Popen):
    """Opens the terminal. Returns its name; raises RuntimeError when there is none to open."""
    windows = hostos.WINDOWS if windows is None else windows
    command = ssh_command(host, options)
    env = dict(os.environ if environ is None else environ)
    env.pop('QTWEBENGINE_CHROMIUM_FLAGS', None)  # the app's own, nothing for a terminal
    if windows:
        # A new console window (Windows Terminal, when it is the default terminal), through cmd for
        # the wait: /s keeps the quoted command exactly as written.
        line = subprocess.list2cmdline(command) + f' & if errorlevel 255 (echo {WINDOWS_HOLD}& pause >nul)'
        popen(f'cmd.exe /d /s /c "{line}"', creationflags=CREATE_NEW_CONSOLE, env=env, close_fds=True)
        return 'Windows console'
    found = linux_terminal(env, which)
    if not found:
        raise RuntimeError('No terminal app found. Install Konsole, GNOME Terminal or xterm, or connect with: '
                           + shlex.join(['ssh', host]))
    path, before = found
    script = shlex.join(command) + f'; s=$?; [ "$s" -eq 255 ] && {{ printf "\\n%s\\n" {shlex.quote(HOLD)}; read _; }}'
    popen([path, *before, 'sh', '-c', script], env=env, start_new_session=True, close_fds=True,
          stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return os.path.basename(path)

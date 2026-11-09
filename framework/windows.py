"""Which launch-menu program owns a running gamescope window, from its process tree.

A window's title often does not name its program ("KDE Wayland Compositor - …" for the
Desktop entry), so title matching alone cannot tell FrameWork that the program is already
open. gamescope's X server records each window's _NET_WM_PID; walking up from that process
to the nearest ancestor that runs a program's command identifies the program, and stops
at Steam's own launcher processes so nothing is attributed to Steam itself.
"""
import os
import re
import shlex
import subprocess
from pathlib import Path

DISPLAY = os.environ.get('FRAMEWORK_GAMESCOPE_DISPLAY', ':0')
INTERPRETERS = {'sh', 'bash', 'dash', 'zsh', 'python', 'python3', 'perl', 'env'}
# Launchers above every program: reaching one means no program matched.
STOP = {'steam', 'reaper', 'steamwebhelper', 'gamescope', 'systemd', 'srt-bwrap', 'pressure-vessel-wrap'}
FLATPAK_ID = re.compile(r'^[A-Za-z][\w-]*(\.[\w-]+){2,}$')
PID = re.compile(r'_NET_WM_PID\(CARDINAL\) = (\d+)')
NAME = re.compile(r'(?:_NET_WM_NAME|WM_NAME)\([^)]*\) = "(.*)"')
WINDOW = re.compile(r'^\s+(0x[0-9a-f]+)\s', re.M)


def signature(cmdline):
    """("flatpak", app id) or ("exe", basename) identifying a program's process."""
    try:
        argv = shlex.split(cmdline)
    except ValueError:
        argv = cmdline.split()
    if not argv:
        return None
    if Path(argv[0]).name == 'flatpak':
        for arg in argv[1:]:
            if not arg.startswith('-') and FLATPAK_ID.match(arg):
                return ('flatpak', arg)
        return None
    return ('exe', Path(argv[0]).name)


def _read(path):
    try:
        return Path(path).read_bytes()
    except OSError:
        return b''


def process_names(pid, proc='/proc'):
    argv = [a.decode(errors='replace') for a in _read(f'{proc}/{pid}/cmdline').split(b'\0') if a]
    names = []
    if argv:
        names.append(Path(argv[0]).name)
        if names[0] in INTERPRETERS and len(argv) > 1:
            names.append(Path(next((a for a in argv[1:] if not a.startswith('-')), argv[1])).name)
    return names, ' '.join(argv)


def parent(pid, proc='/proc'):
    stat = _read(f'{proc}/{pid}/stat').decode(errors='replace')
    # The command name is parenthesised and may itself contain spaces or ")".
    try:
        return int(stat.rsplit(')', 1)[1].split()[1])
    except (IndexError, ValueError):
        return 0


def program_for_pid(pid, programs, proc='/proc'):
    """Key of the nearest program above `pid`, or None."""
    signatures = [(p['key'], signature(p.get('cmdline', ''))) for p in programs]
    signatures = [(key, sig) for key, sig in signatures if sig and not (sig[0] == 'exe' and sig[1] in STOP)]
    for _ in range(16):
        if pid <= 1:
            return None
        names, cmdline = process_names(pid, proc)
        if not names:
            return None
        cgroup = _read(f'{proc}/{pid}/cgroup').decode(errors='replace')
        hits = []
        for key, (kind, value) in signatures:
            if kind == 'exe' and value in names:
                hits.append(key)
            elif kind == 'flatpak' and ('app-flatpak-%s-' % value in cgroup or value in cmdline.split()):
                hits.append(key)
        if hits:
            return hits[0] if len(set(hits)) == 1 else None
        if names[0] in STOP:
            return None
        pid = parent(pid, proc)
    return None


def window_pids(display=DISPLAY, run=subprocess.run):
    """{title: {pid, ...}} for top-level windows on gamescope's X display."""
    env = dict(os.environ, DISPLAY=display, LC_ALL='C')
    try:
        tree = run(['xwininfo', '-root', '-children'], env=env, capture_output=True, text=True, timeout=3).stdout
    except (OSError, subprocess.SubprocessError):
        return {}
    titles = {}
    for window in WINDOW.findall(tree)[:200]:
        try:
            props = run(['xprop', '-id', window, '_NET_WM_PID', '_NET_WM_NAME', 'WM_NAME'], env=env,
                        capture_output=True, text=True, timeout=2).stdout
        except (OSError, subprocess.SubprocessError):
            continue
        pid = PID.search(props)
        if not pid:
            continue
        for name in NAME.findall(props):
            titles.setdefault(name.encode('latin-1', 'backslashreplace').decode('unicode_escape', 'replace')
                              .encode('latin-1', 'replace').decode('utf-8', 'replace'), set()).add(int(pid.group(1)))
    return titles


def owners(windows, programs, display=DISPLAY, run=subprocess.run, proc='/proc'):
    """{window key: program key} for [{key, label}] gamescope windows, where known."""
    if not windows or not programs:
        return {}
    titles = window_pids(display, run)
    found = {}
    for window in windows:
        matches = {program_for_pid(pid, programs, proc) for pid in titles.get(window['label'], ())}
        matches.discard(None)
        if len(matches) == 1:
            found[window['key']] = matches.pop()
    return found

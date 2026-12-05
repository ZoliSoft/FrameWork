"""Steam and SteamVR on Windows: the counterparts of framework_pc.py's /proc and systemd functions,
with the same names and results (the `proc` arguments are unused)."""
import json
import os
import re
import subprocess
import threading
import time
from pathlib import Path
import hostos
import winproc

STEAM_ROOT = hostos.steam_root()
STEAMVR_APP = 250820


def _inside(path, folder):
    path, folder = os.path.normcase(os.path.normpath(path)), os.path.normcase(os.path.normpath(str(folder)))
    return path.startswith(folder + os.sep)


def _under(folder):
    """[(pid, full path)] of the processes whose program is in `folder`."""
    found = []
    for pid, _name in winproc.processes():
        path = winproc.image(pid)
        if path and _inside(path, folder):
            found.append((pid, path))
    return found


def steam_pids(proc=None):
    return [pid for pid, name in winproc.processes() if name.lower() == 'steam.exe' and
            _inside(winproc.image(pid), STEAM_ROOT)]


def steamvr_up(proc=None):
    return any(name.casefold() in ('vrserver.exe', 'vrcompositor.exe') for _pid, name in winproc.processes())


def steam_up(proc=None, home=None):
    """Steam's main process is running and a user is signed in."""
    key = r'Software\Valve\Steam\ActiveProcess'
    pid = winproc.registry(key, 'pid')
    return bool(pid) and winproc.alive(pid) and bool(winproc.registry(key, 'ActiveUser'))


def steam_related(proc=None):
    """Every process of Steam and SteamVR; the games in its library are left alone."""
    runtime, apps = hostos.steamvr_runtime(STEAM_ROOT), STEAM_ROOT / 'steamapps'
    pids = [pid for pid, path in _under(STEAM_ROOT) if not _inside(path, apps)]
    pids += [pid for pid, _path in _under(runtime) if pid not in pids]
    return pids, []


def steam_args(proc=None, remembered=None):
    """The flags Steam was started with."""
    for pid in steam_pids():
        argv = winproc.command(pid)
        if not argv:
            continue
        args = [a for a in argv[1:] if a.startswith('-') and len(a) < 100][:20]
        try:
            Path(remembered).parent.mkdir(parents=True, exist_ok=True)
            Path(remembered).write_text(json.dumps(args), 'utf-8')
        except (OSError, TypeError):
            pass
        return args
    try:
        args = json.loads(Path(remembered).read_text('utf-8'))
        if isinstance(args, list) and all(isinstance(a, str) and a.startswith('-') for a in args):
            return args[:20]
    except (OSError, ValueError, TypeError):
        pass
    return []


def steam_command():
    return [str(STEAM_ROOT / 'steam.exe')]


def launch(args):
    subprocess.Popen([*steam_command(), *args], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                     stderr=subprocess.DEVNULL, close_fds=True, creationflags=0x00000008 | 0x00000200)


def _manifest(app_id):
    """(name, folder) of an installed Steam app, or None."""
    for library in hostos.steam_libraries(STEAM_ROOT):
        try:
            text = (library / 'steamapps' / f'appmanifest_{app_id}.acf').read_text('utf-8', 'replace')
        except OSError:
            continue
        name = re.search(r'"name"\s+"([^"\r\n]{1,100})"', text, re.I)
        folder = re.search(r'"installdir"\s+"([^"\r\n]{1,200})"', text, re.I)
        if folder and not re.search(r'[\\/:]|^\.+$', folder.group(1)):
            return name.group(1) if name else f'Steam app {app_id}', library / 'steamapps/common' / folder.group(1)
    return None


def _game_pids(app_id):
    found = _manifest(app_id)
    return [pid for pid, _path in _under(found[1])] if found else []


def running_games(proc=None, steam=None):
    """The Steam games that run, from Steam's own list and their processes. `scope` has the form Linux
    uses for a game's cgroup scope; here its number is the game's first process."""
    games = []
    for key in winproc.registry_keys(r'Software\Valve\Steam\Apps'):
        if not key.isdigit() or int(key) == STEAMVR_APP or \
                winproc.registry('Software\\Valve\\Steam\\Apps\\' + key, 'Running') != 1:
            continue
        found, pids = _manifest(int(key)), _game_pids(int(key))
        if found and pids:
            games.append({'app_id': int(key), 'scope': f'app-steam-app{key}-{min(pids)}.scope', 'name': found[0]})
    return sorted(games, key=lambda game: (game['name'].lower(), game['scope']))


def stop_game(app_id, sleep=time.sleep):
    """Asks the game to close, and ends it when it has not after a few seconds."""
    pids = _game_pids(app_id)
    winproc.close_windows(pids)

    def finish():
        for _ in range(10):
            sleep(.5)
            if not any(winproc.alive(pid) for pid in pids):
                return
        for pid in _game_pids(app_id):
            try:
                os.kill(pid, 15)
            except OSError:
                pass
    threading.Thread(target=finish, daemon=True).start()

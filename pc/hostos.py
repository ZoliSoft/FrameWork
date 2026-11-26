"""What differs between the PCs FrameWork runs on: folders, Steam's place, processes and services.

Standard library only: the companion service, screensctl.py and the window all use it.
"""
import json
import os
import re
import subprocess
import sys
from pathlib import Path

WINDOWS = os.name == 'nt'
PC_GUI_UNIT = 'framework-pc-gui.service'
# Child processes of a windowless program would each flash a console on Windows.
NO_WINDOW = {'creationflags': 0x08000000} if WINDOWS else {}


def _local_app_data():
    return Path(os.environ.get('LOCALAPPDATA') or Path.home() / 'AppData/Local')


def config_home():
    """XDG_CONFIG_HOME wins on Windows too: the tests and the screenshot tool point it elsewhere."""
    if os.environ.get('XDG_CONFIG_HOME'):
        return Path(os.environ['XDG_CONFIG_HOME'])
    return _local_app_data() if WINDOWS else Path.home() / '.config'


def cache_dir():
    if WINDOWS:
        return _local_app_data() / 'framework-pc/cache'
    return Path.home() / '.cache/framework-pc'


def documents():
    """The user's Documents folder (Windows may keep it in OneDrive)."""
    if WINDOWS:
        import winproc
        found = winproc.documents()
        if found:
            return Path(found)
    return Path.home() / 'Documents'


def user_tag():
    """Names this user in machine-wide names (local sockets)."""
    if hasattr(os, 'getuid'):
        return str(os.getuid())
    return re.sub(r'[^A-Za-z0-9_-]', '_', os.environ.get('USERNAME') or 'user')


# ---- Steam ---------------------------------------------------------------------------------

def _steam_roots(home):
    """Where Steam keeps its files: the packages of the distributions differ."""
    yield home / '.local/share/Steam'
    for link in ('.steam/root', '.steam/steam', '.steam/debian-installation'):
        yield home / link
    yield home / '.var/app/com.valvesoftware.Steam/.local/share/Steam'
    yield home / 'snap/steam/common/.local/share/Steam'


def steam_root(home=None):
    home = Path(home or Path.home())
    if os.environ.get('FRAMEWORK_PC_STEAM'):
        return Path(os.environ['FRAMEWORK_PC_STEAM'])
    if WINDOWS:
        import winproc
        found = winproc.registry(r'Software\Valve\Steam', 'SteamPath')
        return Path(found) if found else Path(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)')) / 'Steam'
    for root in _steam_roots(home):
        if (root / 'steamapps').is_dir():
            # (Processes are compared by their real path.)
            return root.resolve() if root.is_symlink() else root
    return home / '.local/share/Steam'


def openvr_paths():
    """SteamVR's own record of where it is: {'runtime': [...], 'config': [...]}, or {}."""
    path = (_local_app_data() if WINDOWS else config_home()) / 'openvr/openvrpaths.vrpath'
    try:
        if path.stat().st_size > 65536:
            return {}
        value = json.loads(path.read_text('utf-8'))
    except (OSError, ValueError):
        return {}
    if not isinstance(value, dict):
        return {}
    return {key: [entry for entry in value[key] if isinstance(entry, str) and entry]
            for key in ('runtime', 'config') if isinstance(value.get(key), list)}


def steam_libraries(steam):
    """Steam's library folders (the games may be on another drive)."""
    found = [Path(steam)]
    try:
        text = (Path(steam) / 'steamapps/libraryfolders.vdf').read_text('utf-8', 'replace')
    except OSError:
        return found
    for path in re.findall(r'"path"\s+"((?:[^"\\]|\\.)+)"', text):
        path = Path(path.replace('\\\\', '\\'))
        if path not in found:
            found.append(path)
    return found


def steamvr_runtime(steam):
    """SteamVR's folder, in whichever library it is."""
    for library in steam_libraries(steam):
        runtime = library / 'steamapps/common/SteamVR'
        if runtime.is_dir():
            return runtime
    return Path(steam) / 'steamapps/common/SteamVR'


# ---- FrameWork's own companion service -------------------------------------------------------

def pc_gui_installed():
    return not WINDOWS and (config_home() / 'systemd/user' / PC_GUI_UNIT).is_file()


def pc_gui_login_enabled():
    if not pc_gui_installed():
        return None
    try:
        status = subprocess.run(['systemctl', '--user', 'is-enabled', PC_GUI_UNIT],
                                capture_output=True, text=True, timeout=3, check=False)
    except (OSError, subprocess.SubprocessError):
        return None
    state = status.stdout.strip()
    return state == 'enabled' if state in ('enabled', 'disabled', 'enabled-runtime') else None


def restart_companion():
    """Runs the companion service afresh (a new pairing token); raises when it cannot."""
    if not WINDOWS:
        subprocess.run(['systemctl', '--user', 'restart', 'framework-pc.service'],
                       check=True, capture_output=True, timeout=15)
        return
    import winproc
    script = Path(__file__).resolve().parent / 'framework_pc.py'
    winproc.stop_python(script.name)
    start_companion(script)


def start_companion(script):
    """Windows: the service as a program of its own, without a window."""
    subprocess.Popen([sys.executable, '-I', str(script)], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                     stderr=subprocess.DEVNULL, close_fds=True, cwd=str(Path(script).parent),
                     creationflags=0x08000000 | 0x00000200)  # no window, its own process group

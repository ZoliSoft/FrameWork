"""Where the window opens. Each window is a new process (pc_gui/tray.py), and on Wayland an app
cannot place its own window, so on KDE a KWin rule remembers its position and size (KWin records
them when the window closes and applies them when it opens). Elsewhere Qt's saved geometry
restores the size and maximized state, and on X11 the position too."""
import configparser
import os
import shutil
import subprocess
from pathlib import Path

WINDOW_RULE = 'framework-pc-window'
WINDOW_RULE_KEYS = {
    'Description': 'FrameWork PC: open the window where it was last closed',
    'wmclass': 'org.framework.PCCompanion', 'wmclassmatch': '1',  # the app ID, exactly
    'types': '1',  # normal windows only: dialogs still open over the window
    'positionrule': '4', 'sizerule': '4',  # 4: Remember
}


def kwin_rules_path():
    return Path(os.environ.get('XDG_CONFIG_HOME') or Path.home() / '.config') / 'kwinrulesrc'


def ensure_window_rule(path=None, run=subprocess.run, desktop=None):
    """Adds the remember rule to KWin once. True when it is in place; False off KDE."""
    desktop = os.environ.get('XDG_CURRENT_DESKTOP', '') if desktop is None else desktop
    if 'KDE' not in desktop.split(':') or not shutil.which('kwriteconfig6'):
        return False
    path = Path(path or kwin_rules_path())
    parser = configparser.ConfigParser(interpolation=None, strict=False)
    parser.optionxform = str
    try:
        parser.read(path, encoding='utf-8')
    except (OSError, configparser.Error):
        return False
    order = [name for name in parser.get('General', 'Order', fallback='').split(',') if name]
    if (WINDOW_RULE in order and parser.has_section(WINDOW_RULE) and
            all(parser.get(WINDOW_RULE, key, fallback=None) == value for key, value in WINDOW_RULE_KEYS.items())):
        return True
    try:
        # Only these keys: KWin's remembered position and size stay as they are.
        for key, value in WINDOW_RULE_KEYS.items():
            run(['kwriteconfig6', '--file', str(path), '--group', WINDOW_RULE, '--key', key, value],
                check=True, timeout=10)
        if WINDOW_RULE not in order:
            run(['kwriteconfig6', '--file', str(path), '--group', 'General', '--key', 'Order',
                 ','.join([*order, WINDOW_RULE])], check=True, timeout=10)
        if shutil.which('qdbus6'):
            run(['qdbus6', 'org.kde.KWin', '/KWin', 'reconfigure'], check=False, timeout=10,
                capture_output=True)
    except (OSError, subprocess.SubprocessError):
        return False
    return True

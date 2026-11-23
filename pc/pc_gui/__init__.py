"""The PC app's parts. framework_gui.py is the entry point; Window is assembled there from the
mixins here. The Frame's shared modules (customization, desktop_utilities, app_icon) sit beside
framework_gui.py when installed and in ../framework in the source tree."""
import sys
from pathlib import Path

_HERE = Path(__file__).resolve().parent.parent
_SHARED = _HERE if (_HERE / 'customization.py').exists() else _HERE.parent / 'framework'
for _path in (str(_HERE), str(_SHARED)):
    if _path not in sys.path:
        sys.path.insert(0, _path)

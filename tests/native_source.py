"""native/frame_overlay.cpp as the compiler sees it: its parts in native/overlay/ expanded in place."""
import os
import re
import shutil
import subprocess
from pathlib import Path

NATIVE = Path(__file__).resolve().parent.parent / 'native'
PART = re.compile(r'^#include "(overlay/[a-z_]+\.hpp)"\n', re.M)


def overlay_source():
    return PART.sub(lambda match: (NATIVE / match.group(1)).read_text(), (NATIVE / 'frame_overlay.cpp').read_text())


def native_build_ready():
    """Whether this machine can build and run the overlay against OpenVR: g++, Qt's and Vulkan's
    development files, and SteamVR's own library (GitHub's runners have neither of the last two)."""
    library = os.environ.get('FRAMEWORK_OPENVR_LIB',
                             Path.home() / '.local/share/Steam/steamapps/common/SteamVR/bin/linux64')
    return bool(shutil.which('g++') and shutil.which('pkg-config') and Path(library, 'libopenvr_api.so').is_file() and
                subprocess.run(['pkg-config', '--exists', 'Qt6WebEngineWidgets', 'Qt6Svg', 'vulkan'],
                               check=False).returncode == 0)

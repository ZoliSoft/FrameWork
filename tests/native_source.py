"""native/frame_overlay.cpp as the compiler sees it: its parts in native/overlay/ expanded in place."""
import re
from pathlib import Path

NATIVE = Path(__file__).resolve().parent.parent / 'native'
PART = re.compile(r'^#include "(overlay/[a-z_]+\.hpp)"\n', re.M)


def overlay_source():
    return PART.sub(lambda match: (NATIVE / match.group(1)).read_text(), (NATIVE / 'frame_overlay.cpp').read_text())

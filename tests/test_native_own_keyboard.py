"""FrameWork's keyboard panel (native/overlay/own_keyboard.hpp): where it opens, how it is kept level while
held, its saved place, and SteamVR's keyboard when the panel can't show."""
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests'))
from test_native_visor import LIB, slot  # noqa: E402

HEADERS = Path(os.environ.get('FRAMEWORK_OPENVR_HEADERS', ROOT / 'pc/native/openvr'))
FIXTURE = r'''
#define main framework_overlay_main
#include "frame_overlay.cpp"
#undef main
#include <cassert>

using namespace vr;
static uintptr_t noop() { return 0; }
static int created;
static EVROverlayError create(void*, const char *key, const char*, VROverlayHandle_t *out) {
  assert(std::string(key) == "framework.keyboard"); ++created; *out = 40; return VROverlayError_None;
}
static bool near(float a, float b) { return std::abs(a - b) < 1e-4f; }
static bool near(V3 a, V3 b) { return length(a - b) < 1e-4f; }
static HmdMatrix34_t headAt(float yawDegrees, V3 at) {
  const float y = yawDegrees * kPi / 180;
  return fromAxes({std::cos(y), 0, -std::sin(y)}, {0, 1, 0}, {std::sin(y), 0, std::cos(y)}, at);
}
int main() {
  void *table[256]; for (auto &p : table) p = reinterpret_cast<void*>(noop);
  BINDINGS
  struct Fake { void **table; } fake{table};
  // First place: half a metre ahead, a third below the eyes, facing up at them.
  const HmdMatrix34_t head = headAt(0, {0, 1.6f, 0});
  const HmdMatrix34_t first = KeyboardRoom{}.pose(head);
  assert(near(column(first, 3), {0, 1.28f, -.5f}));
  assert(near(column(first, 0), {1, 0, 0}));
  const V3 eyes = unit(column(head, 3) - column(first, 3));
  assert(std::acos(dot(eyes, column(first, 2))) * 180 / kPi < 1.0f);   // tilted 33°: square on to the eyes
  // Moved, it opens there relative to the head, whichever way the head turns.
  KeyboardRoom room; room.ahead = .7f; room.right = -.2f; room.up = -.1f; room.tilt = 10; room.turn = 20;
  for (const float yaw : {0.f, 70.f, -150.f}) {
    const HmdMatrix34_t turned = headAt(yaw, {.3f, 1.5f, -.4f});
    const KeyboardRoom back = KeyboardRoom::from(room.pose(turned), turned);
    assert(back.set && near(back.ahead, .7f) && near(back.right, -.2f) && near(back.up, -.1f));
    assert(near(back.tilt, 10) && near(back.turn, 20));
  }
  const KeyboardRoom clamped = KeyboardRoom::from(fromAxes({1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {3, -2, -9}), head);
  assert(near(clamped.ahead, 1.5f) && near(clamped.right, 1) && near(clamped.up, -1.2f));
  // Held, it follows the controller but stays level: its right edge horizontal, facing where it faced.
  const float roll = .5f;
  const HmdMatrix34_t rolled = fromAxes({std::cos(roll), std::sin(roll), 0}, {-std::sin(roll), std::cos(roll), 0}, {0, 0, 1}, {1, 2, 3});
  const HmdMatrix34_t level = OwnKeyboard::level(rolled);
  assert(near(column(level, 0).y, 0) && near(column(level, 2), {0, 0, 1}) && near(column(level, 3), {1, 2, 3}));
  const HmdMatrix34_t identity = OwnKeyboard::compose(OwnKeyboard::rigidInverse(first), first);
  for (int r = 0; r < 3; ++r) for (int c = 0; c < 4; ++c) assert(near(identity.m[r][c], r == c ? 1 : 0));
  // Saved with the keyboard's values only once moved; a save missing any of them is not a place.
  KeyboardPlaces places; places.steamWidth = 1;
  assert(!places.json().contains("ahead"));
  places.room = room;
  places.room.set = true;
  KeyboardPlaces loaded; loaded.load(places.json());
  assert(loaded.room.set && near(loaded.room.turn, 20) && near(loaded.room.ahead, .7f) && near(loaded.steamWidth, 1));
  KeyboardPlaces partial; partial.load(QJsonObject{{"ahead", .9}, {"right", 0}});
  assert(!partial.room.set && near(partial.room.ahead, .5f));
  // No script from the service (the switch is off): SteamVR's keyboard, for what it was opened for.
  OwnKeyboard keyboard(reinterpret_cast<IVROverlay*>(&fake), places, "/nowhere/keyboard.html");
  assert(created == 1 && !keyboard.available());
  QString fell;
  keyboard.fellBack = [&](const QString &mode) { fell = mode; };
  keyboard.show("field");
  assert(fell == "field" && keyboard.showing().isEmpty());
  std::vector<LaserGate::Surface> surfaces; keyboard.laserSurfaces(surfaces);
  assert(surfaces.empty() && keyboard.visibleSurface() == k_ulOverlayHandleInvalid);
  keyboard.setScript("(x=>x)(1)");
  assert(keyboard.available());
  keyboard.setScript("");
  assert(!keyboard.available());
  // A key is 4.2 cm at 100%; Size scales it.
  keyboard.setScale(1.5f);
  assert(near(keyboard.widthMeters(), 18.05f * .042f * 1.5f));
}
'''


class NativeOwnKeyboardTests(unittest.TestCase):
    def test_placing_and_falling_back(self):
        if not (shutil.which('g++') and shutil.which('pkg-config') and (HEADERS / 'openvr.h').is_file() and
                (LIB / 'libopenvr_api.so').exists() and
                subprocess.run(['pkg-config', '--exists', 'Qt6WebEngineWidgets', 'Qt6Svg', 'vulkan']).returncode == 0):
            self.skipTest('native overlay build dependencies unavailable')
        header = (HEADERS / 'openvr.h').read_text()
        bindings = f'table[{slot(header, "IVROverlay", "CreateOverlay")}] = reinterpret_cast<void*>(create);'
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / 'test.cpp', Path(tmp) / 'test'
            src.write_text(FIXTURE.replace('BINDINGS', bindings))
            flags = shlex.split(subprocess.check_output(
                ['pkg-config', '--cflags', '--libs', 'Qt6WebEngineWidgets', 'Qt6Svg', 'vulkan'], text=True))
            subprocess.run(['g++', '-std=c++17', '-O0', '-fPIC', '-Wno-subobject-linkage', '-I' + str(HEADERS),
                            '-I' + str(ROOT / 'native'), str(src), *flags, '-L' + str(LIB), '-lopenvr_api',
                            '-Wl,-rpath,' + str(LIB), '-o', str(exe)], check=True)
            run = subprocess.run([exe], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr[-2000:])


class SteamFieldWiringTests(unittest.TestCase):
    """One of Steam's fields on the panel (framework/steam_keys.py): its keys go to the service, and
    whatever ends it there (Hide, Enter, the Bracer, another keyboard) tells Steam."""

    def test_steam_field_keys_and_endings_reach_the_service(self):
        from native_source import overlay_source
        source = overlay_source()
        flat = ' '.join(source.split())
        # Steam asked: the panel opens for its field, SteamVR's keyboard (if up) going first.
        self.assertIn('steamField=true; ownKeyboard.show("field","a Steam field");', flat)
        self.assertIn('if(!ownKeyboard.available()){sendLine(QJsonObject{{"type","steam_keyboard"},{"state","fallback"}});}', flat)
        # Its keys are Steam's, not a FrameWork field's or the desktop's; Enter ends it.
        self.assertIn('if(ownKeyboard.showing()=="field" && steamField){ sendLine(QJsonObject{{"type","steam_key"},{"text",text}});', flat)
        # However it stopped being the Steam field's keyboard, Steam hears, once.
        self.assertIn('if(steamField && ownKeyboard.showing()!="field"){steamField=false;'
                      'sendLine(QJsonObject{{"type","steam_keyboard"},{"state","closed"}});}', flat)
        self.assertEqual(flat.count('releaseSteamField();'), 2, "a FrameWork field's or the desktop keyboard takes over")
        # It never closes for want of a FrameWork owner surface, and the Bracer button closes it.
        self.assertIn('ownKeyboard.showing()=="field" && !steamField && !surfaceUp(ownField.owner)', flat)
        self.assertIn('ownKeyboard.showing()=="desktop" || steamField){', flat)


if __name__ == '__main__':
    unittest.main()

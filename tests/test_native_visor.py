"""The native Visor (native/overlay/visor.hpp) against a stand-in for SteamVR: where its surfaces
stand under hard and soft follow, that it takes the laser only while interaction is on, and that
the Panel folds back into its button when interaction turns off."""
import os
import re
import shlex
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests'))
from native_source import overlay_source  # noqa: E402

HEADERS = Path(os.environ.get('FRAMEWORK_OPENVR_HEADERS', '/tmp/framework-openvr-sdk'))
LIB = Path(os.environ.get('FRAMEWORK_OPENVR_LIB',
                          str(Path.home() / '.local/share/Steam/steamapps/common/SteamVR/bin/linux64')))

FIXTURE = r'''
#define main framework_unused_main
#include "overlay_fixture.cpp"
#undef main
#include <cassert>
#include <cstdio>
#include <QThread>
static std::map<vr::VROverlayHandle_t, std::string> keys;
static std::map<std::string, bool> visible;
static std::map<std::string, vr::HmdMatrix34_t> relative, absolute;
static std::map<std::string, int> relativeSets;
static vr::HmdMatrix34_t head;
static uintptr_t noop() { return 0; }
static vr::EVROverlayError create(void*, const char *key, const char*, vr::VROverlayHandle_t *out) {
  static uint64_t next = 0; *out = ++next; keys[*out] = key; return vr::VROverlayError_None; }
static vr::EVROverlayError show(void*, vr::VROverlayHandle_t h) { visible[keys[h]] = true; return vr::VROverlayError_None; }
static vr::EVROverlayError hide(void*, vr::VROverlayHandle_t h) { visible[keys[h]] = false; return vr::VROverlayError_None; }
static vr::EVROverlayError rel(void*, vr::VROverlayHandle_t h, vr::TrackedDeviceIndex_t, const vr::HmdMatrix34_t *m) {
  relative[keys[h]] = *m; ++relativeSets[keys[h]]; return vr::VROverlayError_None; }
static vr::EVROverlayError abs_(void*, vr::VROverlayHandle_t h, vr::ETrackingUniverseOrigin, const vr::HmdMatrix34_t *m) {
  absolute[keys[h]] = *m; return vr::VROverlayError_None; }
static bool poll(void*, vr::VROverlayHandle_t, vr::VREvent_t*, uint32_t) { return false; }
static void poses(void*, vr::ETrackingUniverseOrigin, float, vr::TrackedDevicePose_t *out, uint32_t count) {
  for (uint32_t i = 0; i < count; ++i) { out[i] = {}; }
  if (count) { out[0].bPoseIsValid = true; out[0].mDeviceToAbsoluteTracking = head; } }
// The headset at eye height, turned `yaw` degrees to the left.
static void look(float yaw) {
  const float a = yaw * 3.14159265f / 180;
  head = fromAxes({std::cos(a), 0, -std::sin(a)}, {0, 1, 0}, {std::sin(a), 0, std::cos(a)}, {0, 1.6f, 0});
}
static V3 at(const vr::HmdMatrix34_t &m) { return column(m, 3); }
static float yawOf(V3 p) { return std::atan2(-(p.x), -(p.z - 0.0f)) * 180 / 3.14159265f; }
int main(int argc, char **argv) {
  QGuiApplication app(argc, argv);
  void *table[256]; for (auto &p : table) p = reinterpret_cast<void*>(noop);
  table[CREATE] = reinterpret_cast<void*>(create); table[SHOW] = reinterpret_cast<void*>(show);
  table[HIDE] = reinterpret_cast<void*>(hide); table[REL] = reinterpret_cast<void*>(rel);
  table[ABS] = reinterpret_cast<void*>(abs_); table[POLL] = reinterpret_cast<void*>(poll);
  struct Fake { void **table; } fake{table};
  auto *overlay = reinterpret_cast<vr::IVROverlay*>(&fake);
  void *systemTable[256]; for (auto &p : systemTable) p = reinterpret_cast<void*>(noop);
  systemTable[POSES] = reinterpret_cast<void*>(poses);
  Fake fakeSystem{systemTable};
  auto *system = reinterpret_cast<vr::IVRSystem*>(&fakeSystem);
  look(0);

  Visor visor(overlay, "ICON");
  int opened = 0, closed = 0; QStringList cues;
  visor.showPanel = [&](bool on) { (on ? opened : closed)++; return true; };
  visor.cue = [&](const QString &kind) { cues << kind; };
  std::vector<LaserGate::Surface> surfaces;

  // Off: nothing shown, the chord does nothing.
  visor.update(system);
  assert(!visible["com.framework.visor.clock"] && !visible["com.framework.visor.panel"]);
  visor.chord(); assert(!visor.armed);

  // Hard follow: placed once, relative to the headset. (No Command Bar picture yet: cards.)
  visor.load(QJsonObject{{"enabled", true}, {"follow", "hard"}, {"idle_seconds", 0}});
  visor.setStatus(QJsonObject{{"battery", 57}, {"charging", false}, {"hour24", true}});
  visor.update(system); visor.update(system);
  assert(visible["com.framework.visor.clock"] && visible["com.framework.visor.battery"] && visible["com.framework.visor.panel"]);
  const V3 clock = at(relative["com.framework.visor.clock"]), button = at(relative["com.framework.visor.panel"]);
  assert(clock.x > 0.1f && clock.y > 0.2f && std::abs(clock.z + 1) < 1e-4f);  // top right, a metre out
  assert(button.x > 0.3f && std::abs(button.y) < 1e-4f);                      // right
  const int sets = relativeSets["com.framework.visor.clock"];
  look(40); visor.update(system);
  assert(relativeSets["com.framework.visor.clock"] == sets);                  // SteamVR keeps it in view
  // Clock and battery share the top right: side by side, not overlapping.
  const V3 battery = at(relative["com.framework.visor.battery"]);
  assert(std::abs(battery.y - clock.y) < 1e-4f && std::abs(battery.x - clock.x) > 0.1f);

  // The laser only while interaction is on.
  surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.empty());
  visor.chord(); assert(visor.armed && cues.back() == "tab");
  surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.size() == 1);
  // Off again with the Panel open: it folds back into its button.
  visor.panelOpen = true;
  visor.chord(); assert(!visor.armed && closed == 1 && cues.back() == "close");
  visor.panelOpen = false;
  surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.empty());

  // "Interacting" items show only while interaction is on.
  visor.load(QJsonObject{{"enabled", true}, {"follow", "hard"}, {"idle_seconds", 0},
                         {"items", QJsonObject{{"clock", QJsonObject{{"show", "armed"}}}}}});
  visor.update(system); assert(!visible["com.framework.visor.clock"]);
  visor.chord(); visor.update(system); assert(visible["com.framework.visor.clock"]);
  visor.chord(); visor.update(system); assert(!visible["com.framework.visor.clock"]);

  // Soft follow: still within the dead zone, then catches up.
  look(0);
  visor.load(QJsonObject{{"enabled", true}, {"follow", "soft"}, {"idle_seconds", 0}});
  visor.update(system); visor.update(system);
  const V3 still = at(absolute["com.framework.visor.panel"]);
  look(6); visor.update(system);
  assert(length(at(absolute["com.framework.visor.panel"]) - still) < 1e-4f);  // a small turn: it stays put
  look(40);
  for (int i = 0; i < 200; ++i) { QThread::msleep(5); visor.update(system); }
  // Caught up: where hard follow would put it, give or take the settle margin.
  const V3 now = at(absolute["com.framework.visor.panel"]);
  const V3 expected = apply(head, button);  // (the bar has no picture: the button stands alone)
  assert(length(now - expected) < 0.06f);

  // The hold's ring shows while the chord is held, and goes when it is let go.
  visor.setProgress(0.4f); visor.update(system); assert(visible["com.framework.visor.hold"]);
  visor.setProgress(0); visor.update(system); assert(!visible["com.framework.visor.hold"]);

  // The Command Bar at the top slot: held by its top edge, so it grows downward as cards open,
  // and the clock and battery cards give way to its own.
  look(0);
  visor.load(QJsonObject{{"enabled", true}, {"follow", "hard"}, {"idle_seconds", 0}});
  assert(visor.barMounted());
  visor.setBarSize(0.6f, 0.05f); visor.update(system); visor.update(system);
  assert(visible["com.framework.visor.bar"] && !visible["com.framework.visor.clock"] && !visible["com.framework.visor.battery"]);
  const vr::HmdMatrix34_t barShort = relative["com.framework.visor.bar"];
  const float top = at(barShort).y + 0.025f;
  visor.setBarSize(0.6f, 0.20f); visor.update(system);
  const V3 tall = at(relative["com.framework.visor.bar"]);
  assert(std::abs(tall.y + 0.10f - top) < 1e-4f && tall.y < at(barShort).y);   // same top, grew down
  assert(std::abs(tall.x) < 1e-4f && top > 0.25f);
  // At the bottom slot: held by its bottom edge, so it grows upward.
  visor.load(QJsonObject{{"enabled", true}, {"follow", "hard"}, {"idle_seconds", 0},
                         {"items", QJsonObject{{"bar", QJsonObject{{"place", "bottom"}}}}}});
  visor.setBarSize(0.6f, 0.05f); visor.update(system);
  const float bottom = at(relative["com.framework.visor.bar"]).y - 0.025f;
  visor.setBarSize(0.6f, 0.20f); visor.update(system);
  assert(std::abs(at(relative["com.framework.visor.bar"]).y - 0.10f - bottom) < 1e-4f && bottom < -0.25f);
  // Its laser only while interaction is on.
  surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.empty());
  visor.chord(); surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.size() == 2);
  visor.chord();
  // The Panel: at the right it opens leftward from its slot, at the left rightward.
  vr::HmdMatrix34_t panelAt{};
  assert(visor.panelPose(true, 0.6f, panelAt));
  const float rightEdge = at(panelAt).x + 0.3f;
  assert(rightEdge > 0.35f && at(panelAt).x < rightEdge - 0.29f);
  visor.load(QJsonObject{{"enabled", true}, {"follow", "hard"}, {"items", QJsonObject{{"panel", QJsonObject{{"place", "left"}}}}}});
  assert(visor.panelPose(true, 0.6f, panelAt) && std::abs(at(panelAt).x - 0.3f + rightEdge) < 1e-4f);
  visor.setBarSize(0, 0); visor.update(system);
  assert(!visible["com.framework.visor.bar"] && visible["com.framework.visor.clock"]);   // no bar picture: cards

  // Switched off: everything hidden, interaction off.
  visor.chord(); assert(visor.armed);
  visor.load(QJsonObject{{"enabled", false}});
  visor.update(system);
  assert(!visor.armed && !visible["com.framework.visor.panel"] && !visible["com.framework.visor.battery"]);
  std::puts("visor ok");
  return 0;
}
'''


def slot(header, cls, name):
    start = header.index(f'class {cls}\n')
    end = header.index('\n};', start)
    names = [re.search(r'(\w+)\s*\(', m).group(1) for m in re.findall(r'virtual\s+(.+?)=\s*0;', header[start:end], re.S)]
    return names.index(name)


@unittest.skipUnless((HEADERS / 'openvr.h').is_file(), 'OpenVR headers not found')
class NativeVisorTest(unittest.TestCase):
    def test_visor(self):
        header = (HEADERS / 'openvr.h').read_text()
        fixture = FIXTURE
        for key, cls, name in (('CREATE', 'IVROverlay', 'CreateOverlay'), ('SHOW', 'IVROverlay', 'ShowOverlay'),
                               ('HIDE', 'IVROverlay', 'HideOverlay'),
                               ('REL', 'IVROverlay', 'SetOverlayTransformTrackedDeviceRelative'),
                               ('ABS', 'IVROverlay', 'SetOverlayTransformAbsolute'),
                               ('POLL', 'IVROverlay', 'PollNextOverlayEvent'),
                               ('POSES', 'IVRSystem', 'GetDeviceToAbsoluteTrackingPose')):
            fixture = fixture.replace(f'[{key}]', f'[{slot(header, cls, name)}]')
        with tempfile.TemporaryDirectory(prefix='framework-visor-native-') as work:
            dest = Path(work)
            (dest / 'overlay_fixture.cpp').write_text(overlay_source())
            (dest / 'main.cpp').write_text(fixture)
            flags = shlex.split(subprocess.check_output(
                ['pkg-config', '--cflags', '--libs', 'Qt6WebEngineWidgets', 'Qt6Svg', 'vulkan'], text=True))
            subprocess.run(['g++', '-std=c++17', '-O0', '-Wno-subobject-linkage', '-fPIC', '-pthread', '-I' + str(HEADERS),
                            '-I' + str(ROOT / 'native'), str(dest / 'main.cpp'), *flags, '-L' + str(LIB), '-lopenvr_api',
                            '-Wl,-rpath,' + str(LIB), '-o', str(dest / 'test')], check=True)
            result = subprocess.run([str(dest / 'test'), '-platform', 'offscreen'], capture_output=True, text=True,
                                    env={**os.environ, 'QT_QPA_PLATFORM': 'offscreen'}, timeout=60)
            self.assertEqual(result.returncode, 0, result.stderr[-3000:])
            self.assertIn('visor ok', result.stdout)


if __name__ == '__main__':
    unittest.main()

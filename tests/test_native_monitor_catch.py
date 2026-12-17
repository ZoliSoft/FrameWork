"""The PC's monitors pressable while SteamVR's keyboard shows (native/overlay/monitor_catch.hpp)."""
import json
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
#include <deque>
#include <map>
#include <thread>

using namespace vr;
static std::map<VROverlayHandle_t, float> widths, aspects, curves;
static std::map<VROverlayHandle_t, HmdMatrix34_t> poses;
static std::map<VROverlayHandle_t, bool> shown;
static std::map<VROverlayHandle_t, std::deque<VREvent_t>> events;
static VROverlayHandle_t next = 100;
static uintptr_t noop() { return 0; }
static EVROverlayError create(void*, const char*, const char*, VROverlayHandle_t *out) { *out = next++; return VROverlayError_None; }
static EVROverlayError width(void*, VROverlayHandle_t h, float w) { widths[h] = w; return VROverlayError_None; }
static EVROverlayError aspect(void*, VROverlayHandle_t h, float a) { aspects[h] = a; return VROverlayError_None; }
static EVROverlayError curve(void*, VROverlayHandle_t h, float c) { curves[h] = c; return VROverlayError_None; }
static EVROverlayError transform(void*, VROverlayHandle_t h, ETrackingUniverseOrigin, const HmdMatrix34_t *m) { poses[h] = *m; return VROverlayError_None; }
static EVROverlayError show(void*, VROverlayHandle_t h) { shown[h] = true; return VROverlayError_None; }
static EVROverlayError hide(void*, VROverlayHandle_t h) { shown[h] = false; return VROverlayError_None; }
static bool poll(void*, VROverlayHandle_t h, VREvent_t *out, uint32_t) {
  auto &q = events[h]; if (q.empty()) return false; *out = q.front(); q.pop_front(); return true;
}
// The room: monitor-0's press surface (handle 100) 1.6 x 0.9 m at (0, 1.5, -2) facing the head at
// (0, 1.5, 0); Steam's keyboard (999), 1 x 0.4 m at z = -3, behind it. Masks read as the mouse (y up from
// the bottom); intersections give their UVs from the top, as the self-test must find out.
static std::map<VROverlayHandle_t, std::vector<VROverlayIntersectionMaskPrimitive_t>> masks;
static bool keyboardShown = true;
static bool masked(VROverlayHandle_t h, float x, float y) {
  const auto &list = masks[h]; if (list.empty()) return true;
  for (const auto &p : list) { const auto &r = p.m_Primitive.m_Rectangle;
    if (x >= r.m_flTopLeftX && x <= r.m_flTopLeftX + r.m_flWidth && y >= r.m_flTopLeftY && y <= r.m_flTopLeftY + r.m_flHeight) return true; }
  return false;
}
static EVROverlayError setMask(void*, VROverlayHandle_t h, VROverlayIntersectionMaskPrimitive_t *p, uint32_t n, uint32_t) {
  masks[h].assign(p, p + n); return VROverlayError_None;
}
static bool visible(void*, VROverlayHandle_t h) { return h == 999 ? keyboardShown : shown[h]; }
static EVROverlayError mouseScale(void*, VROverlayHandle_t h, HmdVector2_t *out) {
  if (h != 999) return VROverlayError_InvalidHandle; out->v[0] = 1; out->v[1] = .4f; return VROverlayError_None;
}
static EVROverlayError coordinates(void*, VROverlayHandle_t h, ETrackingUniverseOrigin, HmdVector2_t at, HmdMatrix34_t *out) {
  *out = {};
  if (h == 999) { out->m[0][3] = -.5f + at.v[0]; out->m[1][3] = 1.3f + at.v[1]; out->m[2][3] = -3; return VROverlayError_None; }
  if (h != 100) return VROverlayError_InvalidHandle;
  out->m[0][3] = -.8f + 1.6f * at.v[0]; out->m[1][3] = 1.05f + .9f * at.v[1]; out->m[2][3] = -2; return VROverlayError_None;
}
static bool intersect(void*, VROverlayHandle_t h, VROverlayIntersectionParams_t *ray, VROverlayIntersectionResults_t *out) {
  if (h != 100 || !shown[h] || ray->vDirection.v[2] == 0) return false;
  const float t = (-2 - ray->vSource.v[2]) / ray->vDirection.v[2];
  const float x = (ray->vSource.v[0] + ray->vDirection.v[0] * t + .8f) / 1.6f, y = (ray->vSource.v[1] + ray->vDirection.v[1] * t - 1.05f) / .9f;
  if (!(t > 0) || x < 0 || x > 1 || y < 0 || y > 1 || !masked(h, x, y)) return false;
  *out = {}; out->fDistance = t; out->vUVs.v[0] = x; out->vUVs.v[1] = 1 - y; return true;
}
static void mouse(VROverlayHandle_t h, EVREventType type, float x, float y) {
  VREvent_t e{}; e.eventType = type; e.data.mouse = {x, y, VRMouseButton_Left}; events[h].push_back(e);
}
static QJsonArray target(const char *id, double x, bool visible = true) {
  return {QJsonObject{{"id", id}, {"visible", visible}, {"width_m", 1.6}, {"height_m", 0.9}, {"curvature", 0.1},
                      {"pose", QJsonArray{QJsonArray{1, 0, 0, x}, QJsonArray{0, 1, 0, 1.5}, QJsonArray{0, 0, 1, -2}}}}};
}
int main() {
  void *table[256]; for (auto &p : table) p = reinterpret_cast<void*>(noop);
  BINDINGS
  struct Fake { void **table; } fake{table};
  MonitorCatch catcher(reinterpret_cast<IVROverlay*>(&fake));
  QJsonArray both = target("monitor-0", 0); both.append(target("monitor-1", 2, false)[0]);
  catcher.update(true);
  assert(shown.empty());                                     // no targets yet: nothing
  catcher.setTargets(both, false); catcher.update(true);
  assert(shown.empty());                                     // a helper that takes no presses: nothing
  catcher.setTargets(both, true); catcher.update(true);
  const VROverlayHandle_t h = 100;
  assert(shown.size() == 1 && shown[h]);                     // the hidden monitor gets none
  assert(widths[h] == 1.6f && std::abs(aspects[h] - 1.6f / 0.9f) < 1e-5f && curves[h] == 0.1f);
  assert(poses[h].m[0][3] == 0 && poses[h].m[1][3] == 1.5f && poses[h].m[2][3] == -2);
  std::vector<LaserGate::Surface> surfaces; catcher.laserSurfaces(surfaces);
  assert(surfaces.size() == 1 && surfaces[0].handle == h);
  mouse(h, VREvent_MouseMove, .1f, .1f);                     // hovering: the pointer goes there
  mouse(h, VREvent_MouseMove, .12f, .1f);                     // too soon after: not sent
  mouse(h, VREvent_MouseButtonDown, .25f, .75f);
  mouse(h, VREvent_MouseMove, .3f, .7f);                      // too soon after the press: not sent
  catcher.update(true);
  std::this_thread::sleep_for(std::chrono::milliseconds(40));
  mouse(h, VREvent_MouseMove, .5f, .5f); catcher.update(true);
  mouse(h, VREvent_MouseButtonUp, .5f, .25f); catcher.update(true);
  // Steam's keyboard behind the monitor, seen from the head: a hole in the press surface there (and a
  // margin), the rest pressable. Never hidden for it: SteamVR's keyboard may belong to it.
  HmdMatrix34_t head{}; head.m[0][0] = head.m[1][1] = head.m[2][2] = 1; head.m[1][3] = 1.5f;
  const std::vector<VROverlayHandle_t> above{999};
  catcher.update(true, above, &head);
  assert(shown[h] && !masks[h].empty());
  assert(!masked(h, .5f, .5f) && !masked(h, .3f, .4f) && !masked(h, .74f, .7f));   // behind the keyboard
  assert(masked(h, .1f, .1f) && masked(h, .9f, .5f) && masked(h, .5f, .95f) && masked(h, .5f, .05f));
  catcher.update(true, above, &head); assert(!masks[h].empty());   // measured again only after a while
  keyboardShown = false;
  std::this_thread::sleep_for(std::chrono::milliseconds(110));
  catcher.update(true, above, &head); assert(masks[h].empty() && shown[h]);   // nothing above: no holes
  // SteamVR's keyboard handed to the press surface: its events go to FrameWork's keyboard.
  assert(catcher.owns(h) && !catcher.owns(999) && !catcher.owns(k_ulOverlayHandleInvalid));
  std::vector<uint32_t> typed; catcher.keyboardEvents = [&](const VREvent_t &e) { typed.push_back(e.eventType); };
  VREvent_t key{}; key.eventType = VREvent_KeyboardCharInput; events[h].push_back(key);
  catcher.update(true); assert(typed == std::vector<uint32_t>{VREvent_KeyboardCharInput});
  // Held when the keyboard goes: let go there.
  mouse(h, VREvent_MouseButtonDown, .6f, .6f); catcher.update(true);
  catcher.update(false);
  assert(!shown[h]);
  surfaces.clear(); catcher.laserSurfaces(surfaces); assert(surfaces.empty());
  catcher.forget(); catcher.update(true); assert(!shown[h]);
}
'''


class NativeMonitorCatchTests(unittest.TestCase):
    def test_monitors_take_the_frames_laser_while_the_keyboard_shows(self):
        if not (shutil.which('g++') and shutil.which('pkg-config') and (HEADERS / 'openvr.h').is_file() and
                (LIB / 'libopenvr_api.so').exists() and
                subprocess.run(['pkg-config', '--exists', 'Qt6WebEngineWidgets', 'Qt6Svg', 'vulkan']).returncode == 0):
            self.skipTest('native overlay build dependencies unavailable')
        methods = {'CreateOverlay': 'create', 'SetOverlayWidthInMeters': 'width', 'SetOverlayTexelAspect': 'aspect',
                   'SetOverlayCurvature': 'curve', 'SetOverlayTransformAbsolute': 'transform', 'ShowOverlay': 'show',
                   'HideOverlay': 'hide', 'PollNextOverlayEvent': 'poll', 'IsOverlayVisible': 'visible',
                   'ComputeOverlayIntersection': 'intersect', 'SetOverlayIntersectionMask': 'setMask',
                   'GetOverlayMouseScale': 'mouseScale', 'GetTransformForOverlayCoordinates': 'coordinates'}
        header = (HEADERS / 'openvr.h').read_text()
        bindings = '\n'.join(f'table[{slot(header, "IVROverlay", name)}] = reinterpret_cast<void*>({fn});'
                             for name, fn in methods.items())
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
        presses = [(m['screen'], m['phase'], round(m['x'], 3), round(m['y'], 3))
                   for m in map(json.loads, run.stdout.splitlines()) if m.get('type') == 'monitor_press']
        self.assertEqual(presses, [('monitor-0', 'hover', 0.1, 0.1), ('monitor-0', 'down', 0.25, 0.75),
                                   ('monitor-0', 'move', 0.5, 0.5), ('monitor-0', 'up', 0.5, 0.25),
                                   ('monitor-0', 'down', 0.6, 0.6), ('monitor-0', 'up', 0.6, 0.6)])
        self.assertIn('masks read as the mouse', run.stdout)


if __name__ == '__main__':
    unittest.main()

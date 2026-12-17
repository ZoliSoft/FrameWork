"""Exercise keyboard hit geometry and queued mouse events against the native resize grip."""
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

using namespace vr;
constexpr VROverlayHandle_t keyboard = 17, visual = 21, pointer = 22;
static HmdMatrix34_t poses[23];
static IntersectionMaskRectangle_t mask;
static int widths, scales, textures, saves;
static float lastSize;
static std::vector<float> writes;
static std::deque<VREvent_t> events;
static uintptr_t noop() { return 0; }
static EVROverlayError create(void*, const char *key, const char*, VROverlayHandle_t *out) {
  *out = std::string(key) == "framework.keyboard.grip" ? visual : pointer; return VROverlayError_None;
}
static EVROverlayError width(void*, VROverlayHandle_t h, float w) {
  if (h == pointer) { ++widths; assert(w == 2); } return VROverlayError_None;
}
static EVROverlayError scale(void*, VROverlayHandle_t h, const HmdVector2_t *s) {
  if (h == pointer) { ++scales; assert(s->v[0] == 2000 && s->v[1] == 2000); } return VROverlayError_None;
}
static EVROverlayError texture(void*, VROverlayHandle_t h, void*, uint32_t, uint32_t, uint32_t) {
  if (h == pointer) ++textures; return VROverlayError_None;
}
static EVROverlayError transform(void*, VROverlayHandle_t h, ETrackingUniverseOrigin, const HmdMatrix34_t *m) {
  poses[h] = *m; return VROverlayError_None;
}
static EVROverlayError setMask(void*, VROverlayHandle_t h, VROverlayIntersectionMaskPrimitive_t *m, uint32_t n, uint32_t) {
  assert(h == pointer && n == 1); mask = m->m_Primitive.m_Rectangle; return VROverlayError_None;
}
static bool visible(void*, VROverlayHandle_t h) { return h == keyboard; }
static EVROverlayError sizeOfKeyboard(void*, VROverlayHandle_t, float *w) { *w = lastSize; return VROverlayError_None; }
static EVROverlayError coord(void*, VROverlayHandle_t, ETrackingUniverseOrigin, HmdVector2_t uv, HmdMatrix34_t *m) {
  *m = fromAxes({1,0,0}, {0,1,0}, {0,0,1}, {(uv.v[0]-.5f)*lastSize, (uv.v[1]-.5f)*lastSize*.32f, -1});
  return VROverlayError_None;
}
static bool poll(void*, VROverlayHandle_t h, VREvent_t *out, uint32_t) {
  assert(h == pointer); if (events.empty()) return false; *out = events.front(); events.pop_front(); return true;
}
static void mouse(EVREventType type, float x, float y) {
  VREvent_t e{}; e.eventType=type; e.trackedDeviceIndex=k_unTrackedDeviceIndexInvalid;
  e.data.mouse={x,y,VRMouseButton_Left}; events.push_back(e);
}
static bool hits(V3 point) {
  const auto &pose = poses[pointer];
  const V3 direction{.4f,-.2f,-1};
  const V3 normal = column(pose,2);
  const float distance = dot(column(pose,3)-point, normal) / dot(direction, normal);
  const V3 local = applyInverse(pose, point + direction * distance);
  const float x=1000*(1+local.x), y=1000*(1+local.y);
  return x>=mask.m_flTopLeftX && x<=mask.m_flTopLeftX+mask.m_flWidth &&
         y>=mask.m_flTopLeftY && y<=mask.m_flTopLeftY+mask.m_flHeight;
}
int main() {
  void *table[256]; for (auto &p:table) p=reinterpret_cast<void*>(noop);
  BINDINGS
  struct Fake { void **table; } fake{table};
  KeyboardDock dock(reinterpret_cast<IVROverlay*>(&fake));
  auto *sys=reinterpret_cast<IVRSystem*>(&fake); // Events have no device and need no haptic call.
  // Measured on the Frame's 854 x 280 keyboard page with its 1800 layout.
  constexpr float cx=.91755785f, cy=.13409143f;
  dock.places.steamWidth=1; dock.setCorner({cx,cy});
  dock.resizeTo=[](float w){writes.push_back(w); lastSize=w;};
  dock.resizeDone=[](int){++saves;};
  for (float size:{.5f,1.f,2.f}) {
    lastSize=dock.scale=size;
    dock.update(sys,keyboard);
    const V3 corner{(cx-.5f)*size,(cy-.5f)*.32f*size,-1};
    const float g=std::clamp(size*.065f,.035f,.065f);
    assert(length(column(poses[visual],3) - (corner + V3{-.22f*g,.22f*g,.005f})) < .00001f);
    assert(apply(poses[pointer],{-.01f,0,0}).z < corner.z);
    assert(apply(poses[pointer],{.01f,0,0}).z > corner.z);
    // Include all four edges of the actual double-height keypad Enter rectangle.
    for (int x=0;x<=10;++x) for(int y=0;y<=20;++y) {
      const float u=.87060890f+(.91059231f-.87060890f)*x/10;
      const float v=.15535709f+(.40985859f-.15535709f)*y/20;
      assert(!hits({(u-.5f)*size,(v-.5f)*.32f*size,-1}));
    }
    assert(hits(corner + V3{.10f*g,-.10f*g,0}));
  }
  dock.scale=lastSize=1; dock.update(sys,keyboard);
  mouse(VREvent_MouseButtonDown,1004,1000);
  mouse(VREvent_MouseMove,1004,1000); mouse(VREvent_MouseMove,1004.6f,1000);
  mouse(VREvent_MouseButtonUp,1004,1000); dock.update(sys,keyboard);
  assert(writes.empty() && saves==0 && !dock.busy() && mask.m_flWidth<100);
  mouse(VREvent_MouseButtonDown,1004,1000); dock.update(sys,keyboard);
  assert(dock.busy() && mask.m_flWidth==2000);
  const auto frozen=poses[pointer];
  for(float x:{1030.f,1060.f,980.f}){
    mouse(VREvent_MouseMove,x,1000); dock.update(sys,keyboard);
    assert(std::memcmp(&frozen,&poses[pointer],sizeof frozen)==0);
  }
  mouse(VREvent_MouseButtonUp,980,1000); mouse(VREvent_MouseButtonDown,500,500);
  dock.update(sys,keyboard);
  assert(writes.size()==3 && writes[0]>1 && writes[1]>writes[0] && writes[2]<1);
  assert(saves==1 && !dock.busy() && mask.m_flWidth<100);
  assert(widths==1 && scales==1 && textures==1);

}
'''


class NativeKeyboardDockTests(unittest.TestCase):
    def test_keys_click_and_drag(self):
        if not (shutil.which('g++') and shutil.which('pkg-config') and (HEADERS / 'openvr.h').is_file() and
                (LIB / 'libopenvr_api.so').exists() and
                subprocess.run(['pkg-config', '--exists', 'Qt6WebEngineWidgets', 'Qt6Svg', 'vulkan']).returncode == 0):
            self.skipTest('native overlay build dependencies unavailable')
        methods = {'CreateOverlay': 'create', 'SetOverlayWidthInMeters': 'width', 'SetOverlayMouseScale': 'scale',
                   'SetOverlayRaw': 'texture', 'SetOverlayTransformAbsolute': 'transform',
                   'SetOverlayIntersectionMask': 'setMask', 'IsOverlayVisible': 'visible',
                   'GetOverlayWidthInMeters': 'sizeOfKeyboard', 'GetTransformForOverlayCoordinates': 'coord',
                   'PollNextOverlayEvent': 'poll'}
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
            subprocess.run([exe], check=True)


if __name__ == '__main__':
    unittest.main()

"""The native Visor (native/overlay/visor.hpp) against a stand-in for SteamVR: where its surfaces
stand under hard and soft follow, that it takes the laser only while interaction is on, and that
the Panel folds back into its button when interaction turns off, that every surface's outer
edge is on the wearer's edges, which a frame shows for a few seconds after they change, and that
modules placed freely stand where they were put and can be dragged there with the laser."""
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
sys.path.insert(0, str(ROOT))
from framework.visor import change_visor  # noqa: E402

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
static std::map<std::string, float> widths;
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
static vr::EVROverlayError width(void*, vr::VROverlayHandle_t h, float w) { widths[keys[h]] = w; return vr::VROverlayError_None; }
static bool poll(void*, vr::VROverlayHandle_t, vr::VREvent_t*, uint32_t) { return false; }
static vr::HmdMatrix34_t wand;          // a controller (device 1), and whether its trigger is down
static bool trigger = false;
static void poses(void*, vr::ETrackingUniverseOrigin, float, vr::TrackedDevicePose_t *out, uint32_t count) {
  for (uint32_t i = 0; i < count; ++i) { out[i] = {}; }
  if (count) { out[0].bPoseIsValid = true; out[0].mDeviceToAbsoluteTracking = head; }
  if (count > 1) { out[1].bPoseIsValid = true; out[1].mDeviceToAbsoluteTracking = wand; } }
static vr::ETrackedDeviceClass deviceClass(void*, vr::TrackedDeviceIndex_t d) {
  return d == 1 ? vr::TrackedDeviceClass_Controller : vr::TrackedDeviceClass_Invalid; }
static bool controllerState(void*, vr::TrackedDeviceIndex_t d, vr::VRControllerState_t *s, uint32_t) {
  if (d != 1) return false;
  *s = {}; if (trigger) s->ulButtonPressed = vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger); return true; }
// The controller beside the eyes, its laser `yaw` degrees right and `pitch` up of straight ahead.
static void aim(float yaw, float pitch) {
  const float a = yaw * 3.14159265f / 180, b = pitch * 3.14159265f / 180;
  const V3 dir{std::sin(a) * std::cos(b), std::sin(b), -std::cos(a) * std::cos(b)};
  const V3 z = dir * -1.0f, x = unit(cross(V3{0, 1, 0}, z)), y = cross(z, x);
  wand = fromAxes(x, y, z, V3{0.1f, 1.5f, 0});
}
static float degrees(float metres) { return std::atan(metres) * 180 / 3.14159265f; }
// The headset at eye height, turned `yaw` degrees to the left.
static void look(float yaw) {
  const float a = yaw * 3.14159265f / 180;
  head = fromAxes({std::cos(a), 0, -std::sin(a)}, {0, 1, 0}, {std::sin(a), 0, std::cos(a)}, {0, 1.6f, 0});
}
static V3 at(const vr::HmdMatrix34_t &m) { return column(m, 3); }
// The direction (degrees from the middle of the view, a metre out) of the outer edge of a surface
// `size` across whose centre is `c` (x or y) from the middle: it faces the eyes.
static float outer(float c, float size) {
  const float t = std::atan(std::abs(c));
  return (t + std::atan(size / 2 * std::cos(t))) * 180 / 3.14159265f;
}
static bool near(float a, float b, float within = 0.05f) { return std::abs(a - b) < within; }
// What the eye sees of a surface w x h centred at `c` and turned to face the eye, on the plane a
// metre out (where the edges' frame is), in degrees from the middle: left, right, bottom, top.
struct Seen { float left, right, bottom, top; };
static Seen seen(V3 c, float w, float h) {
  const V3 z = unit(c * -1.0f), ax = unit(cross(V3{0, 1, 0}, z)), ay = cross(z, ax);
  float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
  for (float i : {-0.5f, 0.5f}) for (float j : {-0.5f, 0.5f}) {
    const V3 k = c + ax * (w * i) + ay * (h * j);
    x0 = std::min(x0, k.x / -k.z); x1 = std::max(x1, k.x / -k.z); y0 = std::min(y0, k.y / -k.z); y1 = std::max(y1, k.y / -k.z);
  }
  const auto d = [](float v) { return std::atan(v) * 180 / 3.14159265f; };
  return {d(x0), d(x1), d(y0), d(y1)};
}
int main(int argc, char **argv) {
  QGuiApplication app(argc, argv);
  void *table[256]; for (auto &p : table) p = reinterpret_cast<void*>(noop);
  table[CREATE] = reinterpret_cast<void*>(create); table[SHOW] = reinterpret_cast<void*>(show);
  table[HIDE] = reinterpret_cast<void*>(hide); table[REL] = reinterpret_cast<void*>(rel);
  table[ABS] = reinterpret_cast<void*>(abs_); table[POLL] = reinterpret_cast<void*>(poll);
  table[WIDTH] = reinterpret_cast<void*>(width);
  struct Fake { void **table; } fake{table};
  auto *overlay = reinterpret_cast<vr::IVROverlay*>(&fake);
  void *systemTable[256]; for (auto &p : systemTable) p = reinterpret_cast<void*>(noop);
  systemTable[POSES] = reinterpret_cast<void*>(poses);
  systemTable[CLASS] = reinterpret_cast<void*>(deviceClass);
  systemTable[STATE] = reinterpret_cast<void*>(controllerState);
  Fake fakeSystem{systemTable};
  auto *system = reinterpret_cast<vr::IVRSystem*>(&fakeSystem);
  look(0);

  Visor visor(overlay, "ICON");
  QStringList cues;
  visor.cue = [&](const QString &kind) { cues << kind; };
  std::vector<LaserGate::Surface> surfaces;

  // Off: nothing shown, the chord does nothing.
  visor.update(system);
  assert(!visible["com.framework.visor.clock"] && !visible["com.framework.visor.panel"]);
  visor.chord(); assert(!visor.armed);

  // Hard follow, the default: placed once, relative to the headset. (No Command Bar picture yet: cards.)
  visor.load(QJsonObject{{"enabled", true}, {"idle_seconds", 0}});
  assert(visor.hard);
  visor.setStatus(QJsonObject{{"battery", 57}, {"charging", false}, {"hour24", true}});
  visor.update(system); visor.update(system);
  assert(visible["com.framework.visor.clock"] && visible["com.framework.visor.battery"] && visible["com.framework.visor.panel"]);
  assert(!visible["com.framework.visor.edges"]);                              // switching on is no change of edges
  const V3 clock = at(relative["com.framework.visor.clock"]), button = at(relative["com.framework.visor.panel"]);
  assert(std::abs(clock.z + 1) < 1e-4f);                                      // a metre out
  // The default edges: 30 degrees to the sides, 20 up and down. As the eye sees them (each turned
  // to face it): the button's outer edge on the right one; the clock's top on the top one, the
  // battery (outermost of the top right) on the right.
  assert(near(seen(button, 0.07f, 0.07f).right, 30, 0.01f) && std::abs(button.y) < 1e-4f);
  assert(clock.x > 0.1f && near(seen(clock, 0.12f, 0.048f).top, 20, 0.01f));
  const int sets = relativeSets["com.framework.visor.clock"];
  look(40); visor.update(system);
  assert(relativeSets["com.framework.visor.clock"] == sets);                  // SteamVR keeps it in view
  // Clock and battery share the top right: side by side, not overlapping.
  const V3 battery = at(relative["com.framework.visor.battery"]);
  assert(std::abs(battery.y - clock.y) < 0.01f && std::abs(battery.x - clock.x) > 0.1f);
  assert(battery.x > clock.x && near(seen(battery, 0.10f, 0.048f).right, 30, 0.01f) && near(seen(battery, 0.10f, 0.048f).top, 20, 0.01f));

  // The laser only while interaction is on.
  surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.empty());
  visor.chord(); assert(visor.armed && cues.back() == "tab");
  surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.size() == 1);
  // Off again with the Panel open: it folds back into its button.
  assert(visor.openPanel(true) && visor.panelOpen);
  visor.chord(); assert(!visor.armed && !visor.panelOpen && cues.back() == "close");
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
  const V3 barShort = at(relative["com.framework.visor.bar"]);
  assert(barShort.y > 0 && near(seen(barShort, 0.6f, 0.05f).top, 20, 0.01f));   // its corners too, not just its middle
  visor.setBarSize(0.6f, 0.20f); visor.update(system);
  const V3 tall = at(relative["com.framework.visor.bar"]);
  assert(near(seen(tall, 0.6f, 0.20f).top, 20, 0.01f) && tall.y < barShort.y - 0.06f);    // the same top edge: it grew down
  assert(std::abs(tall.x) < 1e-4f);
  // At the bottom slot: held by its bottom edge, so it grows upward.
  visor.load(QJsonObject{{"enabled", true}, {"follow", "hard"}, {"idle_seconds", 0},
                         {"items", QJsonObject{{"bar", QJsonObject{{"place", "bottom"}}}}}});
  visor.setBarSize(0.6f, 0.05f); visor.update(system);
  const V3 lowShort = at(relative["com.framework.visor.bar"]);
  visor.setBarSize(0.6f, 0.20f); visor.update(system);
  const V3 lowTall = at(relative["com.framework.visor.bar"]);
  assert(lowShort.y < 0 && near(seen(lowShort, 0.6f, 0.05f).bottom, -20, 0.01f) && near(seen(lowTall, 0.6f, 0.20f).bottom, -20, 0.01f));
  assert(lowTall.y > lowShort.y + 0.06f);
  // Its laser only while interaction is on.
  surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.empty());
  visor.chord(); surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.size() == 2);
  visor.chord();
  // The Visor's own Panel: its button opens it beside the button, toward the middle, its top
  // level with the button's and its rail toward it; the button stays to close it again.
  assert(visor.openPanel(true) && visor.panelOpen);
  visor.update(system); visor.update(system);
  assert(!visible["com.framework.visor.panelview"]);                          // no picture yet
  visor.setPanelSize(0.5f, 0.3f); visor.update(system); visor.update(system);
  assert(visible["com.framework.visor.panelview"] && visible["com.framework.visor.panel"]);
  {
    const V3 button = at(relative["com.framework.visor.panel"]), view = at(relative["com.framework.visor.panelview"]);
    const float w = widths["com.framework.visor.panelview"];
    assert(visor.panelSide() == "right" && near(w, 0.5f, 0.001f));
    assert(std::abs(view.x + w / 2 - (button.x - 0.035f - 0.012f)) < 0.005f);   // its rail edge by the button
    assert(std::abs(view.y + 0.15f - (button.y + 0.035f)) < 0.005f);          // tops level
    surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.empty());  // the laser only while interaction is on
    visor.chord(); surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.size() == 3);
    visor.chord(); assert(!visor.panelOpen);                                  // interaction off closes it
    visor.update(system); assert(!visible["com.framework.visor.panelview"]);
  }
  // At the left it opens rightward, its rail on the left.
  visor.load(QJsonObject{{"enabled", true}, {"follow", "hard"}, {"items", QJsonObject{{"panel", QJsonObject{{"place", "left"}}}}}});
  visor.openPanel(true); visor.setPanelSize(0.5f, 0.3f); visor.update(system); visor.update(system);
  {
    const V3 button = at(relative["com.framework.visor.panel"]), view = at(relative["com.framework.visor.panelview"]);
    assert(visor.panelSide() == "left" && view.x > button.x && visible["com.framework.visor.panelview"]);
    // Too wide for the room beside the button: made smaller, still inside the edges.
    visor.setPanelSize(3.0f, 0.3f); visor.update(system); visor.update(system);
    const V3 big = at(relative["com.framework.visor.panelview"]);
    const float w = widths["com.framework.visor.panelview"];
    assert(w < 1.2f && seen(big, w, 0.3f * w / 3.0f).right <= 30.01f);
    // The Panel module off: it closes.
    visor.load(QJsonObject{{"enabled", true}, {"follow", "hard"}, {"items", QJsonObject{{"panel", QJsonObject{{"on", false}}}}}});
    assert(!visor.panelOpen && !visor.openPanel(true));
    visor.update(system); assert(!visible["com.framework.visor.panelview"]);
  }
  visor.load(QJsonObject{{"enabled", true}, {"follow", "hard"}, {"items", QJsonObject{{"panel", QJsonObject{{"place", "left"}}}}}});
  visor.setBarSize(0, 0); visor.update(system);
  assert(!visible["com.framework.visor.bar"] && visible["com.framework.visor.clock"]);   // no bar picture: cards

  // The wearer's own edges, out to where they see: everything moves out to them, and the frame
  // shows where they are (flat across the view) for a few seconds.
  visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"panel", QJsonObject{{"place", "left"}}}}},
                         {"edges", QJsonObject{{"side", 50}, {"top", 35}, {"bottom", 40}}}});
  visor.update(system); visor.update(system);
  const V3 wide = at(relative["com.framework.visor.panel"]), card = at(relative["com.framework.visor.clock"]);
  assert(wide.x < 0 && near(seen(wide, 0.07f, 0.07f).left, -50, 0.01f));
  assert(near(seen(card, 0.12f, 0.048f).top, 35, 0.01f));
  // Far out, cards facing the eye look wider: still side by side as seen, the battery on the edge.
  const V3 wideBattery = at(relative["com.framework.visor.battery"]);
  assert(seen(wideBattery, 0.10f, 0.048f).left > seen(card, 0.12f, 0.048f).right + 0.5f);
  assert(near(seen(wideBattery, 0.10f, 0.048f).right, 50, 0.01f));
  assert(visible["com.framework.visor.edges"]);
  const V3 frame = at(relative["com.framework.visor.edges"]);
  const float tan50 = std::tan(50 * 3.14159265f / 180), tan35 = std::tan(35 * 3.14159265f / 180),
              tan40 = std::tan(40 * 3.14159265f / 180);
  assert(std::abs(widths["com.framework.visor.edges"] - 2 * tan50) < 1e-3f);
  assert(std::abs(frame.y - (tan35 - tan40) / 2) < 1e-3f && std::abs(frame.z + 1) < 1e-4f);
  // Out of range: held to the limits.
  visor.load(QJsonObject{{"enabled", true}, {"edges", QJsonObject{{"side", 90}}}});
  visor.update(system);
  assert(std::abs(widths["com.framework.visor.edges"] - 2 * std::tan(60 * 3.14159265f / 180)) < 1e-3f);
  QThread::msleep(4100); visor.update(system);
  assert(!visible["com.framework.visor.edges"]);                             // gone again

  // On a look: the clock (top right) shows once looked toward (past 60% of the way to the right
  // and top edges, 30 and 20 degrees), and goes again after looking away. (A ring of 0 and no
  // smoothing: the gaze's own point, as read; the ring and the smoothing are tested after.)
  look(0);
  visor.gazeSmoothing(0);
  const QJsonObject lookItems{{"clock", QJsonObject{{"show", "look"}}}, {"battery", QJsonObject{{"on", false}}},
                              {"bar", QJsonObject{{"on", false}}}};
  visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"bar", QJsonObject{{"on", false}}}}}});
  assert(!visor.gazeWanted());                                              // nothing on a look: no helper
  visor.load(QJsonObject{{"enabled", true}, {"items", lookItems}, {"look", QJsonObject{{"dwell_ms", 0}, {"linger_ms", 0}, {"ring", 0}}}});
  assert(visor.gazeWanted());
  visor.update(system); visor.update(system);
  assert(!visible["com.framework.visor.clock"]);
  visor.setGaze(true, 25, 15); visor.update(system); visor.update(system);
  assert(visible["com.framework.visor.clock"]);
  visor.setGaze(true, 25, 0); visor.update(system); visor.update(system);
  assert(!visible["com.framework.visor.clock"]);                            // right, but not up
  // A look must last the dwell; the module stays for the linger after looking away.
  visor.load(QJsonObject{{"enabled", true}, {"items", lookItems}, {"look", QJsonObject{{"dwell_ms", 300}, {"linger_ms", 300}, {"ring", 0}}}});
  visor.setGaze(true, 25, 15); visor.update(system); visor.update(system);
  assert(!visible["com.framework.visor.clock"]);                            // a glance is not enough
  QThread::msleep(350); visor.update(system); visor.update(system);
  assert(visible["com.framework.visor.clock"]);
  visor.setGaze(true, 0, 0); visor.update(system); visor.update(system);
  assert(visible["com.framework.visor.clock"]);                             // lingers
  QThread::msleep(350); visor.update(system); visor.update(system);
  assert(!visible["com.framework.visor.clock"]);
  // Eyes not tracked: not shown; interaction on shows it all the same.
  visor.setGaze(false); visor.update(system);
  visor.chord(); visor.update(system); assert(visible["com.framework.visor.clock"]);
  visor.chord(); visor.update(system); assert(!visible["com.framework.visor.clock"]);
  // Soft follow: the gaze counts from the eased view, not the head. Turned 6 degrees left (inside
  // the dead zone), 22 degrees right of the head is only 16 right of the view: short of 18.
  visor.load(QJsonObject{{"enabled", true}, {"follow", "soft"}, {"items", lookItems},
                         {"look", QJsonObject{{"dwell_ms", 0}, {"linger_ms", 0}, {"ring", 0}}}});
  visor.update(system); look(6); visor.update(system);
  visor.setGaze(true, 22, 15); visor.update(system); visor.update(system);
  assert(!visible["com.framework.visor.clock"]);
  visor.setGaze(true, 26, 15); visor.update(system); visor.update(system);
  assert(visible["com.framework.visor.clock"]);
  look(0);

  // A zone is the module grown by its degrees, within the edges: the clock alone at the top right
  // reaches the right and top edges, and 6 degrees in from its own left and bottom.
  {
    visor.load(QJsonObject{{"enabled", true}, {"items", lookItems}, {"look", QJsonObject{{"dwell_ms", 0}, {"linger_ms", 0}, {"ring", 0}}}});
    visor.update(system);
    float x0, x1, y0, y1;
    assert(visor.lookZone(visor.clock, x0, x1, y0, y1));
    const float tan30 = std::tan(30 * 3.14159265f / 180), tan20 = std::tan(20 * 3.14159265f / 180);
    assert(std::abs(x1 - tan30) < 1e-5f && std::abs(y1 - tan20) < 1e-5f);   // held in at the edges
    const float left = degrees(x0), bottom = degrees(y0);
    // Its own left edge, 6 degrees further: just inside the zone shows it, just outside does not.
    visor.setGaze(true, left + 0.5f, bottom + 1); visor.update(system); visor.update(system);
    assert(visible["com.framework.visor.clock"]);
    // (Shown, it keeps a few degrees more round it: look away first.)
    visor.setGaze(true, 0, 0); visor.update(system); visor.update(system);
    visor.setGaze(true, left - 0.7f, bottom + 1); visor.update(system); visor.update(system);
    assert(!visible["com.framework.visor.clock"]);
    // Grown on its left: the same look is in it now. The frame shows the zone a few seconds.
    visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"clock", QJsonObject{{"show", "look"},
      {"zone", QJsonObject{{"left", 12}}}}}, {"battery", QJsonObject{{"on", false}}}, {"bar", QJsonObject{{"on", false}}}}},
      {"look", QJsonObject{{"dwell_ms", 0}, {"linger_ms", 0}, {"ring", 0}}}});
    visor.update(system); visor.update(system);
    assert(visible["com.framework.visor.clock"] && visible["com.framework.visor.edges"]);
    float wider = 0;
    assert(visor.lookZone(visor.clock, wider, x1, y0, y1) && near(degrees(x0) - degrees(wider), 6, 0.01f));
    visor.setGaze(false);
  }
  // The gaze ring is the look: with a ring of 3 degrees, a look 2 degrees outside the zone shows the
  // clock and 4 outside does not; once shown, it keeps 4 degrees more (7 in all) until the eyes leave.
  {
    visor.load(QJsonObject{{"enabled", true}, {"items", lookItems}, {"look", QJsonObject{{"dwell_ms", 0}, {"linger_ms", 0}, {"ring", 3}}}});
    visor.update(system);
    float x0, x1, y0, y1;
    assert(visor.lookZone(visor.clock, x0, x1, y0, y1));
    const float left = degrees(x0), bottom = degrees(y0);
    visor.setGaze(true, left - 4, bottom + 1); visor.update(system); visor.update(system);
    assert(!visible["com.framework.visor.clock"]);
    visor.setGaze(true, left - 2, bottom + 1); visor.update(system); visor.update(system);
    assert(visible["com.framework.visor.clock"]);
    visor.setGaze(true, left - 5.5f, bottom + 1); visor.update(system); visor.update(system);
    assert(visible["com.framework.visor.clock"]);                           // kept: looking near it
    visor.setGaze(true, left - 8.5f, bottom + 1); visor.update(system); visor.update(system);
    assert(!visible["com.framework.visor.clock"]);
    visor.setGaze(true, left - 5.5f, bottom + 1); visor.update(system); visor.update(system);
    assert(!visible["com.framework.visor.clock"]);                          // not shown, so not kept
    // The ring shows always (or only while unlocked, or never): as wide as it is, where the eyes are.
    assert(!visible["com.framework.visor.gaze"]);
    visor.load(QJsonObject{{"enabled", true}, {"items", lookItems}, {"look", QJsonObject{{"dwell_ms", 0}, {"linger_ms", 0},
      {"ring", 3}, {"ring_show", "always"}}}});
    visor.setGaze(true, 10, 5); visor.update(system);
    assert(visible["com.framework.visor.gaze"]);
    assert(near(widths["com.framework.visor.gaze"], 2 * std::tan(3 * 3.14159265f / 180), 1e-4f));
    assert(near(std::atan2(at(relative["com.framework.visor.gaze"]).x, 1) * 180 / 3.14159265f, 10, 0.05f));
    // Smoothed: a small move eases over a moment, a jump is taken at once.
    visor.gazeSmoothing(70);
    visor.setGaze(true, 11, 5); visor.update(system);
    const auto gazeYaw = [&] { const V3 g = at(relative["com.framework.visor.gaze"]); return std::atan2(g.x, -g.z) * 180 / 3.14159265f; };
    assert(gazeYaw() < 10.9f);
    for (int i = 0; i < 30; ++i) { QThread::msleep(10); visor.update(system); }
    assert(near(gazeYaw(), 11, 0.05f));
    visor.setGaze(true, 20, 5); visor.update(system);
    assert(near(gazeYaw(), 20, 0.05f));
    visor.gazeSmoothing(0);
    visor.load(QJsonObject{{"enabled", true}, {"items", lookItems}, {"look", QJsonObject{{"dwell_ms", 0}, {"linger_ms", 0},
      {"ring", 3}, {"ring_show", "never"}}}});
    visor.update(system);
    assert(!visible["com.framework.visor.gaze"]);
    visor.setGaze(false);
  }

  // Placed freely: `at` is the centre, degrees from the middle of the view.
  look(0);
  visor.load(QJsonObject{{"enabled", true}, {"idle_seconds", 0}, {"items", QJsonObject{
    {"bar", QJsonObject{{"on", false}}}, {"clock", QJsonObject{{"place", "free"}, {"at", QJsonObject{{"x", -10}, {"y", 5}}}}}}}});
  visor.update(system); visor.update(system);
  V3 freeClock = at(relative["com.framework.visor.clock"]);
  assert(near(degrees(freeClock.x), -10, 0.01f) && near(degrees(freeClock.y), 5, 0.01f));
  // Kept inside the edges for its size.
  visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{
    {"bar", QJsonObject{{"on", false}}}, {"clock", QJsonObject{{"place", "free"}, {"at", QJsonObject{{"x", -60}, {"y", 0}}}}}}}});
  visor.update(system);
  freeClock = at(relative["com.framework.visor.clock"]);
  assert(seen(freeClock, 0.12f, 0.048f).left >= -30.001f && seen(freeClock, 0.12f, 0.048f).left < -29.5f);
  // The Panel placed freely left of the middle opens rightward from its button.
  visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"bar", QJsonObject{{"on", false}}},
    {"panel", QJsonObject{{"place", "free"}, {"at", QJsonObject{{"x", -15}, {"y", 4}}}}}}}});
  visor.update(system);
  const V3 freeButton = at(relative["com.framework.visor.panel"]);
  assert(near(degrees(freeButton.x), -15, 0.01f) && near(degrees(freeButton.y), 4, 0.01f));
  visor.openPanel(true); visor.setPanelSize(0.5f, 0.3f); visor.update(system); visor.update(system);
  assert(visor.panelSide() == "left" && at(relative["com.framework.visor.panelview"]).x > freeButton.x);
  // Above the middle it opens down (its top level with the button's); below, up; or as set.
  {
    const auto panelY = [&] { return at(relative["com.framework.visor.panelview"]).y; };
    assert(panelY() < freeButton.y);
    visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"bar", QJsonObject{{"on", false}}},
      {"panel", QJsonObject{{"place", "free"}, {"at", QJsonObject{{"x", -15}, {"y", -12}}}}}}}});
    visor.update(system); visor.update(system);
    const V3 low = at(relative["com.framework.visor.panel"]);
    assert(panelY() > low.y);                                                // up from a low button
    visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"bar", QJsonObject{{"on", false}}},
      {"panel", QJsonObject{{"place", "free"}, {"at", QJsonObject{{"x", -15}, {"y", -12}}},
        {"expand", QJsonObject{{"x", "left"}, {"y", "down"}}}}}}}});
    visor.update(system); visor.update(system);
    assert(panelY() < low.y && visor.panelSide() == "right" && at(relative["com.framework.visor.panelview"]).x < low.x);
    visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"bar", QJsonObject{{"on", false}}},
      {"panel", QJsonObject{{"place", "free"}, {"at", QJsonObject{{"x", -15}, {"y", 4}}}, {"expand", QJsonObject{{"y", "up"}}}}}}}});
    visor.update(system); visor.update(system);
    assert(panelY() > freeButton.y && visor.panelSide() == "left");
    visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"bar", QJsonObject{{"on", false}}},
      {"panel", QJsonObject{{"place", "free"}, {"at", QJsonObject{{"x", -15}, {"y", 4}}}}}}}});
    visor.update(system); visor.update(system);
  }
  // Its own grip moves it with its button, locked or not: the button goes where the laser does.
  aim(-15, 4); trigger = true;
  visor.beginDrag(visor.panel, 1, true); assert(visor.draggingNow());
  aim(-5, 0); visor.update(system);
  trigger = false; visor.update(system);
  assert(!visor.draggingNow() && near(visor.panel.atX, -5, 2.5f) && visor.panelOpen);
  visor.openPanel(false);
  // The service saves the drop and sends it back; then the button goes back to its slot.
  visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"panel", QJsonObject{{"place", "free"},
    {"at", QJsonObject{{"x", double(visor.panel.atX)}, {"y", double(visor.panel.atY)}}}}}}}});
  visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"panel", QJsonObject{{"place", "right"}}}}}});
  assert(!visor.panel.free);
  // The Command Bar placed freely is held by its top edge above the middle (it grows down).
  visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"bar", QJsonObject{{"place", "free"},
    {"at", QJsonObject{{"x", 5}, {"y", 10}}}}}}}});
  visor.setBarSize(0.6f, 0.05f); visor.update(system);
  const V3 freeBar = at(relative["com.framework.visor.bar"]);
  assert(std::abs(freeBar.y + 0.025f - std::tan(10 * 3.14159265f / 180)) < 1e-4f && near(degrees(freeBar.x), 5, 0.01f));
  visor.setBarSize(0, 0);
  // On a look, a free module shows when looked at (within a few degrees of it), not toward an edge.
  visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"bar", QJsonObject{{"on", false}}}, {"battery", QJsonObject{{"on", false}}},
    {"clock", QJsonObject{{"place", "free"}, {"show", "look"}, {"at", QJsonObject{{"x", -10}, {"y", 5}}}}}}},
    {"look", QJsonObject{{"dwell_ms", 0}, {"linger_ms", 0}, {"ring", 0}}}});
  visor.setGaze(true, -12, 7); visor.update(system); visor.update(system);
  assert(visible["com.framework.visor.clock"]);
  visor.setGaze(true, 25, 15); visor.update(system); visor.update(system);
  assert(!visible["com.framework.visor.clock"]);

  // Unlocked: interaction on, everything shown, the edges' frame up, the cards take the laser.
  visor.load(QJsonObject{{"enabled", true}, {"idle_seconds", 0}, {"items", QJsonObject{{"bar", QJsonObject{{"on", false}}}}}});
  visor.update(system);
  visor.setUnlocked(true); visor.update(system); visor.update(system);
  assert(visor.unlocked && visor.armed && visible["com.framework.visor.edges"] && visible["com.framework.visor.clock"]);
  surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.size() == 3);   // button, clock, battery
  // A press that does not move is a click: the button opens the Panel and stays in its slot.
  {
    assert(!visor.panelOpen);
    aim(28, 0); trigger = true;
    visor.beginDrag(visor.panel, 1); assert(visor.draggingNow());
    aim(28.5f, 0.3f); visor.update(system);
    trigger = false; visor.update(system);
    assert(!visor.draggingNow() && !visor.panel.free && visor.panel.place == "right" && visor.panelOpen);
    // Clicked again, it closes.
    aim(28, 0); trigger = true;
    visor.beginDrag(visor.panel, 1); trigger = false; visor.update(system);
    assert(!visor.panelOpen);
    // Pressed on a card, nothing moves either.
    aim(0, 0); trigger = true;
    visor.beginDrag(visor.clock, 1); trigger = false; visor.update(system);
    assert(!visor.clock.free);
  }
  // While unlocked, a dot shows where the Visor sees the wearer look.
  visor.setGaze(true, 10, 5); visor.update(system);
  assert(visible["com.framework.visor.gaze"]);
  {
    const V3 dot = at(relative["com.framework.visor.gaze"]);
    assert(near(std::atan2(dot.x, -dot.z) * 180 / 3.14159265f, 10, 0.05f));
  }
  visor.setGaze(false); visor.update(system);
  assert(!visible["com.framework.visor.gaze"]);
  // The laser takes the clock and drags it: it moves as far as the laser does, then stays when let go.
  const V3 slotClock = at(relative["com.framework.visor.clock"]);
  aim(10, 5); trigger = true;
  visor.beginDrag(visor.clock, 1); assert(visor.draggingNow());
  aim(-20, -10); visor.update(system);
  const V3 dragged = at(relative["com.framework.visor.clock"]);
  // (The laser starts beside the eyes, so its angle on the plane is near, not equal, to its aim.)
  assert(near(degrees(dragged.x) - degrees(slotClock.x), -30, 2.5f) && near(degrees(dragged.y) - degrees(slotClock.y), -15, 2.5f));
  trigger = false; visor.update(system);
  assert(!visor.draggingNow() && visor.clock.free);
  const float dropX = visor.clock.atX, dropY = visor.clock.atY;
  // Until the service's state has it, an older state does not move it back...
  visor.load(QJsonObject{{"enabled", true}, {"idle_seconds", 1}, {"items", QJsonObject{{"bar", QJsonObject{{"on", false}}}}}});
  assert(visor.clock.free && visor.clock.atX == dropX);
  // ...and once it has, a later change of place does.
  visor.load(QJsonObject{{"enabled", true}, {"idle_seconds", 0}, {"items", QJsonObject{{"bar", QJsonObject{{"on", false}}},
    {"clock", QJsonObject{{"place", "free"}, {"at", QJsonObject{{"x", dropX}, {"y", dropY}}}}}}}});
  visor.load(QJsonObject{{"enabled", true}, {"items", QJsonObject{{"bar", QJsonObject{{"on", false}}}, {"clock", QJsonObject{{"place", "top-left"}}}}}});
  assert(!visor.clock.free && visor.clock.place == "top-left");
  // A refused save puts it back as the service has it.
  visor.replied(QJsonObject{{"ok", false}, {"error", "no"}});
  assert(!visor.clock.free);
  // Interaction off locks it again.
  visor.chord(); assert(!visor.armed && !visor.unlocked);
  surfaces.clear(); visor.laserSurfaces(surfaces); assert(surfaces.empty());

  // Calibration: a target at 25 places in turn; an eye tracker that reads 80% of the way, 4
  // degrees to the left, is corrected (straight: a spline would gain nothing).
  {
    visor.load(QJsonObject{{"enabled", true}, {"items", lookItems}, {"edges", QJsonObject{{"side", 34}, {"top", 25}, {"bottom", 30}}},
                           {"look", QJsonObject{{"dwell_ms", 0}, {"linger_ms", 0}, {"ring", 0}}}});
    visor.update(system);
    visor.calibrationTiming(0, 40, 0);
    visor.calibrate(true);
    assert(visor.calibrating() && visor.gazeWanted());
    std::vector<std::pair<float, float>> seenTargets;
    for (int frame = 0; frame < 4000 && visor.calibrating(); ++frame) {
      visor.update(system);
      float yaw = 0, pitch = 0;
      if (!visor.calibrationTarget(yaw, pitch)) break;
      if (seenTargets.empty() || std::abs(seenTargets.back().first - yaw) > 0.1f || std::abs(seenTargets.back().second - pitch) > 0.1f)
        seenTargets.push_back({yaw, pitch});
      assert(visible["com.framework.visor.target"] && visible["com.framework.visor.edges"]);   // the target, in the frame
      visor.setGaze(true, 0.8f * yaw - 4, 0.8f * pitch);
      QThread::msleep(2);
    }
    assert(!visor.calibrating() && seenTargets.size() == 25);
    // The middle first, then a 5 x 5 grid row by row from the top right, out to 92% of each edge
    // (34, 25 and 30 degrees): the corners too. (Up and down as the eye turns: a corner's pitch,
    // out to the side, is less than the top edge's angle straight ahead.)
    assert(std::abs(seenTargets[0].first) < 0.01f && seenTargets[1].first > 30 && seenTargets[1].second > 19);
    assert(seenTargets[3].first < 0.01f && seenTargets[3].second > 22.5f);                 // top middle
    assert(seenTargets[5].first < -30 && seenTargets[5].second > 19);                       // top left
    assert(seenTargets[6].first < -30 && seenTargets[6].second > 10 && seenTargets[6].second < 14);
    assert(seenTargets[22].second < -27 && seenTargets[24].first < -30 && seenTargets[24].second < -23);
    // Then the dot shows where the Visor sees the wearer look, for a while (not unlocked).
    assert(!visor.unlocked);
    visor.setGaze(true, -4, 0); visor.update(system); visor.update(system);
    assert(visible["com.framework.visor.gaze"]);
    // Corrected: a look read short at the clock's place shows it.
    float x0, x1, y0, y1;
    assert(visor.lookZone(visor.clock, x0, x1, y0, y1));
    // (The edges' frame went with the calibration.)
    const float cx = degrees((x0 + x1) / 2), cy = std::atan((y0 + y1) / 2 / std::sqrt(1 + (x0 + x1) * (x0 + x1) / 4)) * 180 / 3.14159265f;
    visor.update(system);
    visor.setGaze(true, 0.8f * cx - 4, 0.8f * cy); visor.update(system); visor.update(system);
    assert(visible["com.framework.visor.clock"]);
    assert(!visible["com.framework.visor.target"]);
    // A tracker whose error curves (up reads higher in the middle than at the sides, as worn
    // headsets do): a spline, and a look at the top right corner lands there.
    visor.calibrate(true);
    for (int frame = 0; frame < 4000 && visor.calibrating(); ++frame) {
      visor.update(system);
      float yaw = 0, pitch = 0;
      if (!visor.calibrationTarget(yaw, pitch)) break;
      visor.setGaze(true, 0.8f * yaw - 4, 0.8f * pitch - 0.004f * yaw * yaw + 1);
      QThread::msleep(2);
    }
    assert(!visor.calibrating());
    {
      // The clock, alone at the top right: looking away hides it, a look into its corner shows it.
      visor.setGaze(true, -4, -20); visor.update(system); visor.update(system); visor.update(system);
      assert(!visible["com.framework.visor.clock"]);
      float x0, x1, y0, y1;
      assert(visor.lookZone(visor.clock, x0, x1, y0, y1));
      const float bx = degrees((x0 + x1) / 2), by = std::atan((y0 + y1) / 2 / std::sqrt(1 + (x0 + x1) * (x0 + x1) / 4)) * 180 / 3.14159265f;
      assert(bx > 20 && by > 15);
      visor.setGaze(true, 0.8f * bx - 4, 0.8f * by - 0.004f * bx * bx + 1); visor.update(system); visor.update(system);
      assert(visible["com.framework.visor.clock"]);
    }
    // A tracker that reads short in the middle and long toward the corners (as through a lens):
    // after calibrating, a look at each corner of the view lands within a degree of it.
    {
      const auto lens = [](float yaw, float pitch, float &ry, float &rp) {
        const float k = 0.8f * (1 + 0.00025f * (yaw * yaw + pitch * pitch));
        ry = k * yaw - 3; rp = k * pitch + 1.5f;
      };
      visor.calibrate(true);
      for (int frame = 0; frame < 4000 && visor.calibrating(); ++frame) {
        visor.update(system);
        float yaw = 0, pitch = 0, ry = 0, rp = 0;
        if (!visor.calibrationTarget(yaw, pitch)) break;
        lens(yaw, pitch, ry, rp); visor.setGaze(true, ry, rp);
        QThread::msleep(2);
      }
      assert(!visor.calibrating());
      for (const auto &[yaw, pitch] : {std::pair{29.0f, 21.0f}, {-29.0f, 21.0f}, {0.0f, 22.0f}, {29.0f, -25.0f}, {-14.0f, -12.0f}}) {
        float ry = 0, rp = 0; lens(yaw, pitch, ry, rp);
        visor.setGaze(true, ry, rp); visor.update(system); visor.update(system);
        assert(visible["com.framework.visor.gaze"]);
        const V3 g = at(relative["com.framework.visor.gaze"]);
        const float gy = std::atan2(g.x, -g.z) * 180 / 3.14159265f, gp = std::atan2(g.y, std::hypot(g.x, g.z)) * 180 / 3.14159265f;
        if (std::hypot(gy - yaw, gp - pitch) > 1.0f) { std::fprintf(stderr, "corner %g %g read as %g %g\n", yaw, pitch, gy, gp); std::abort(); }
      }
    }
    // Eyes that wander over every target: none is kept, and it says why.
    visor.calibrate(true);
    for (int frame = 0; frame < 4000 && visor.calibrating(); ++frame) {
      visor.update(system);
      float yaw = 0, pitch = 0;
      if (!visor.calibrationTarget(yaw, pitch)) break;
      visor.setGaze(true, yaw + (frame % 2 ? 9.0f : -9.0f), pitch);
      QThread::msleep(2);
    }
    assert(!visor.calibrating());
    visor.setGaze(false);
    // Too few readings (the eyes not tracked): it fails and the correction stays as it was.
    visor.calibrate(true);
    for (int frame = 0; frame < 4000 && visor.calibrating(); ++frame) { visor.update(system); QThread::msleep(2); }
    assert(!visor.calibrating());
    // Cancelled part way.
    visor.calibrate(true); visor.update(system); visor.calibrate(false);
    assert(!visor.calibrating());
  }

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
                               ('WIDTH', 'IVROverlay', 'SetOverlayWidthInMeters'),
                               ('POSES', 'IVRSystem', 'GetDeviceToAbsoluteTrackingPose'),
                               ('CLASS', 'IVRSystem', 'GetTrackedDeviceClass'),
                               ('STATE', 'IVRSystem', 'GetControllerState')):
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
            import json
            lines = [json.loads(line) for line in result.stdout.splitlines() if line.startswith('{')]
            # The press without a move saved nothing; the drag saved the clock.
            saved = [m['request']['arg']['changes'] for m in lines if m.get('type') == 'rpc']
            # The button moved once, by its Panel's grip; its clicks were not moves.
            moves = [c['items']['panel'] for c in saved if 'panel' in c.get('items', {})]
            self.assertEqual(len(moves), 1, 'a click is not a move')
            self.assertEqual(moves[0]['place'], 'free')
            places = [item['at'] for c in saved for item in c.get('items', {}).values()]
            self.assertTrue(places)
            for at in places:
                self.assertEqual((round(at['x'], 1), round(at['y'], 1)), (at['x'], at['y']), 'saved in tenths')
            # The calibration's fits, saved through set_visor with the readings they came from.
            fits = [c['look']['calibration'] for c in saved if 'look' in c]
            self.assertEqual(len(fits), 3, 'three calibrations saved (the failed ones are not)')
            self.assertEqual(fits[0]['fit'], 'straight', 'a straight error: a straight fit')
            self.assertEqual(len(fits[0]['points']), 25)
            for read_yaw, read_pitch, true_yaw, true_pitch in fits[0]['points']:
                self.assertAlmostEqual(read_yaw, 0.8 * true_yaw - 4, delta=0.05)
                self.assertAlmostEqual(read_pitch, 0.8 * true_pitch, delta=0.05)
            for fit in fits[1:]:
                self.assertEqual(fit['fit'], 'spline', 'a curved error: a spline')
                self.assertIn(fit['smooth'], (1, 4, 16, 64, 256))
                change_visor({}, {'look': {'calibration': fit}})  # the service takes it
            reports = [m['calibration'] for m in lines if m.get('type') == 'visor' and 'calibration' in m]
            states = [r['state'] for r in reports]
            self.assertEqual(states.count('done'), 3)
            straight, curved, lens = [r for r in reports if r['state'] == 'done']
            self.assertEqual((straight['points'], straight['of'], straight['curved']), (25, 25, False))
            self.assertGreater(straight['before'], 3)
            self.assertLess(straight['after'], 0.3)
            self.assertTrue(curved['curved'] and lens['curved'])
            self.assertLess(curved['after'], 0.5)
            self.assertLess(lens['after'], 0.8)
            failures = [r['reason'] for r in reports if r['state'] == 'failed']
            self.assertTrue(any('wandering' in reason and 'of the 25' in reason for reason in failures), failures)
            self.assertTrue(any('0 of the 25' in reason and 'wandering' not in reason for reason in failures), failures)
            self.assertEqual(states[-2:], ['running', 'cancelled'])


if __name__ == '__main__':
    unittest.main()

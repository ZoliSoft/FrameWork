// Visor: FrameWork modules held in view, following the headset (see framework/visor.py).
// Part of frame_overlay.cpp, included after its anonymous namespace: one translation unit, so it
// uses what the file defines above it (V3, fromAxes, sendLine, ...). Not a standalone header.
//
// Slots round the edge of the view, `distance` metres out: the Command Bar mounts at the top or
// bottom, held by that edge so it grows away from it (down from the top, up from the bottom) as
// its cards open; the Panel mounts at the left or right as its FrameWork button and opens from
// there toward the middle. The clock and battery are in the Command Bar while it shows, else
// cards at any of eight places. The edges are the wearer's (`edges`, degrees from the middle of
// the view): each surface's outer edge is placed on them, and a frame shows where they are for a
// few seconds after they change. Hard follow fixes the Visor to the headset; soft follow lets the
// head turn a little before it catches up.
// They take SteamVR's laser only while interaction is on (the button chord, worked out by the
// service, turns it on and off), so a game keeps its controllers the rest of the time.
// Each shows always, only while interaction is on, or on a look: once the wearer has looked
// toward its slot for `dwell` ms, until they have looked away for `linger` ms (and while
// interaction is on). The gaze comes from native/framework_gaze, run by the owner while
// gazeWanted(); it is told with setGaze().
#pragma once
class Visor {
 public:
  struct Item {
    bool on = false, armedOnly = false, lookOnly = false; QString place = "top"; float opacity = 1;
    // On a look: shown now, and since when it has been looked toward / when it last was (ms).
    bool revealed = false; qint64 lookingSince = -1, lookedAt = -1;
  };
  bool enabled = false, hard = true, armed = false;
  float distance = 1.0f, progress = 0;
  // The edges' directions from the middle of the view, as tangents (degrees in modules.visor.edges).
  float sideTan = std::tan(30 * kDegree), topTan = std::tan(20 * kDegree), bottomTan = std::tan(20 * kDegree);
  int idleSeconds = 20, dwellMs = 300, lingerMs = 1500;
  Item bar, panel, clock, battery;
  // The headset's battery (percent, -1 unknown) and the clock's format (-1 the locale's).
  int batteryPercent = -1, hour24 = -1;
  bool charging = false;
  // Opens (true) or closes the Panel on the Visor; the owner says whether it did.
  std::function<bool(bool)> showPanel;
  // A sound on interaction turning on ("tab") or off ("close").
  std::function<void(const QString &)> cue;
  // The Panel is open on the Visor (set by the owner).
  bool panelOpen = false;

  Visor(vr::IVROverlay *overlay, const QString &iconPath) : overlay(overlay) {
    QFile file(iconPath);
    if (file.open(QIODevice::ReadOnly)) icon = QString::fromUtf8(file.readAll());
    button = make("com.framework.visor.panel", "FrameWork Visor Panel Button", 12);
    clockCard = make("com.framework.visor.clock", "FrameWork Visor Clock", 11);
    batteryCard = make("com.framework.visor.battery", "FrameWork Visor Battery", 11);
    ring = make("com.framework.visor.hold", "FrameWork Visor Hold", 13);
    barSurface = make("com.framework.visor.bar", "FrameWork Visor Command Bar", 12);
    guide = make("com.framework.visor.edges", "FrameWork Visor Edges", 10);
    if (barSurface != vr::k_ulOverlayHandleInvalid) overlay->SetOverlayInputMethod(barSurface, vr::VROverlayInputMethod_Mouse);
    if (button != vr::k_ulOverlayHandleInvalid) {
      overlay->SetOverlayInputMethod(button, vr::VROverlayInputMethod_Mouse);
      const vr::HmdVector2_t scale = {{1, 1}};
      overlay->SetOverlayMouseScale(button, &scale);
    }
    sinceUsed.start(); sinceStep.start(); lookClock.start();
  }

  // modules.visor, as the service sends it in every state (defaults as in framework/visor.py).
  void load(const QJsonObject &v) {
    if (loaded && v == lastLoaded) return;
    loaded = true; lastLoaded = v;
    const bool wasEnabled = enabled;
    enabled = v.value("enabled").toBool(false);
    const bool wasHard = hard;
    hard = v.value("follow").toString("hard") == "hard";
    if (hard != wasHard) haveFrame = false;  // soft follow starts from where the head is now
    const float wasDistance = distance, wasSide = sideTan, wasTop = topTan, wasBottom = bottomTan;
    distance = std::clamp(float(v.value("distance").toDouble(1.0)), 0.5f, 2.0f);
    const QJsonObject edges = v.value("edges").toObject();
    const auto edge = [&](const char *name, int fallback, int low, int high) {
      return std::tan(std::clamp(edges.value(name).toInt(fallback), low, high) * kDegree);
    };
    sideTan = edge("side", 30, 10, 60); topTan = edge("top", 20, 5, 50); bottomTan = edge("bottom", 20, 5, 50);
    // Edges moved (or the distance): the frame shows where they are now.
    if (wasEnabled && (distance != wasDistance || sideTan != wasSide || topTan != wasTop || bottomTan != wasBottom)) {
      guideFor.start(); guideDirty = true;
    }
    idleSeconds = std::clamp(v.value("idle_seconds").toInt(20), 0, 300);
    const QJsonObject items = v.value("items").toObject();
    const auto item = [&](Item &out, const char *name, bool on, const char *place, int opacity) {
      const QJsonObject o = items.value(name).toObject();
      out.on = o.value("on").toBool(on);
      out.place = o.value("place").toString(place);
      const QString show = o.value("show").toString("always");
      out.armedOnly = show == "armed"; out.lookOnly = show == "look";
      if (!out.lookOnly) { out.revealed = false; out.lookingSince = -1; }
      out.opacity = std::clamp(o.value("opacity").toInt(opacity), 20, 100) / 100.0f;
    };
    item(bar, "bar", true, "top", 100);
    if (bar.place != "bottom") bar.place = "top";
    item(panel, "panel", true, "right", 100);
    if (panel.place != "left") panel.place = "right";
    item(clock, "clock", true, "top-right", 90);
    item(battery, "battery", true, "top-right", 90);
    const QJsonObject look = v.value("look").toObject();
    dwellMs = std::clamp(look.value("dwell_ms").toInt(300), 0, 2000);
    lingerMs = std::clamp(look.value("linger_ms").toInt(1500), 0, 10000);
    if (!enabled && armed) setArmed(false);
    if (enabled != wasEnabled) log(enabled ? "Visor on" : "Visor off");
    layoutKey.clear(); redraw = true;
  }
  void setColors(QColor surface, QColor accent, QColor blue, QColor soft) {
    if (surface == colors[0] && accent == colors[1] && blue == colors[2] && soft == colors[3]) return;
    colors[0] = surface; colors[1] = accent; colors[2] = blue; colors[3] = soft;
    redraw = true;
  }
  void setStatus(const QJsonObject &o) {
    const int percent = o.value("battery").toInt(-1);
    const bool charge = o.value("charging").toBool(false);
    const int h24 = o.contains("hour24") && o.value("hour24").isBool() ? (o.value("hour24").toBool() ? 1 : 0) : -1;
    if (percent != batteryPercent || charge != charging || h24 != hour24) redraw = true;
    batteryPercent = percent; charging = charge; hour24 = h24;
  }
  // The button chord was completed: interaction on, or off again.
  void chord() { if (enabled) setArmed(!armed); }
  void setProgress(float value) {
    value = std::clamp(value, 0.0f, 1.0f);
    if (std::abs(value - progress) < 0.005f) return;
    progress = value; ringDirty = true;
  }
  // The wearer used the Visor (its button, or the Panel open on it): interaction stays on.
  void used() { sinceUsed.restart(); }
  // A module shows on a look: the gaze helper is wanted.
  bool gazeWanted() const {
    if (!enabled) return false;
    for (const Item *i : {&bar, &panel, &clock, &battery}) if (i->on && i->lookOnly) return true;
    return false;
  }
  // Where the wearer looks: degrees from straight ahead, relative to the headset (right and up
  // positive); `tracked` false when the eyes are not tracked now.
  void setGaze(bool tracked, float yaw = 0, float pitch = 0) {
    gazeTracked = tracked; gazeYaw = yaw; gazePitch = pitch;
  }
  // The gaze helper's state, for the service (framework/visor.py GAZE_STATES).
  void setGazeState(const QString &state) {
    if (state == gazeState) return;
    gazeState = state;
    if (state != "tracking") gazeTracked = false;
    sendLine(QJsonObject{{"type", "visor"}, {"gaze", state}});
    log("Visor eye tracking: " + state);
  }
  const QString &gazeStateNow() const { return gazeState; }
  // The Visor's surfaces that take the laser now: only while interaction is on.
  void laserSurfaces(std::vector<LaserGate::Surface> &out) const {
    if (armed && buttonShown) out.push_back({button, "the Visor's Panel button"});
    if (armed && barShown) out.push_back({barSurface, "the Visor's Command Bar"});
  }
  // The Command Bar's page is wanted (mounted, and the Visor on).
  bool barMounted() const { return enabled && bar.on; }
  // Its picture is on its surface: `w` x `h` metres at a metre away (0 x 0: nothing to show).
  void setBarSize(float w, float h) {
    if (std::abs(w - barW) < 0.0005f && std::abs(h - barH) < 0.0005f) return;
    barW = w; barH = h; redraw = true;
  }
  vr::VROverlayHandle_t barHandle() const { return barSurface; }
  bool barVisible() const { return barShown; }
  // Where the Panel stands, open on the Visor (`w` m wide): its outer edge where its button's is,
  // reaching in toward the middle, so at the right it opens leftward and at the left rightward.
  // Relative to the headset (`relative`) or in the room. False while the Visor has no head pose.
  bool panelPose(bool relative, float w, vr::HmdMatrix34_t &out) const {
    if (!relative && !haveFrame) return false;
    const float side = panel.place == "left" ? -1.0f : 1.0f;
    const V3 local{side * inside(sideTan, w), 0, -distance};
    out = relative ? faceEye(local) : world(faceEye(local));
    return true;
  }
  // The Panel's width on the Visor for one of `metres` in the room: the same in view at any distance.
  float panelScale() const { return distance; }
  // Every event frame: the head's pose, the surfaces' places, what is shown, and the button's events.
  void update(vr::IVRSystem *system) {
    const qint64 dt = std::clamp<qint64>(sinceStep.restart(), 1, 100);
    if (!enabled) { hideAll(); return; }
    if (armed && idleSeconds > 0 && !panelOpen && sinceUsed.elapsed() > idleSeconds * 1000LL) {
      log(QString("Visor interaction off after %1 s unused").arg(idleSeconds));
      setArmed(false);
    }
    if (!system) return;
    vr::TrackedDevicePose_t poses[1];
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, poses, 1);
    if (!poses[0].bPoseIsValid) return;
    const vr::HmdMatrix34_t &head = poses[0].mDeviceToAbsoluteTracking;
    const V3 forward = unit(column(head, 2) * -1.0f), up = unit(column(head, 1)), at = column(head, 3);
    if (!haveFrame || hard) { viewForward = forward; viewUp = up; catching = false; }
    else {
      // Soft: still until the head has turned past the dead zone, then eased back to centre.
      const float off = std::acos(std::clamp(dot(viewForward, forward), -1.0f, 1.0f));
      if (off > kDeadZone) catching = true;
      if (catching) {
        const float k = 1.0f - std::exp(-float(dt) / 1000.0f * kCatchRate);
        viewForward = unit(viewForward + (forward - viewForward) * k);
        viewUp = unit(viewUp + (up - viewUp) * k);
        if (off < kSettled) catching = false;
      }
    }
    viewAt = at; haveFrame = true;
    look(column(head, 0), up, column(head, 2));
    poll();
    if (redraw) { redraw = false; drawAll(); }
    if (ringDirty) { ringDirty = false; drawRing(); }
    const bool guideWanted = guideFor.isValid() && guideFor.elapsed() < kGuideMs;
    if (guideWanted && guideDirty) { guideDirty = false; drawGuide(); }
    if (!guideWanted && guideFor.isValid()) guideFor.invalidate();
    show(guide, guideWanted, guideShown);
    // The clock's minute changes.
    const QString minute = QTime::currentTime().toString("hh:mm");
    if (minute != drawnMinute && clockWanted()) drawClock();
    place();
  }
  vr::VROverlayHandle_t buttonHandle() const { return button; }

 private:
  static constexpr float kDeadZone = 0.21f;   // 12 degrees
  static constexpr float kSettled = 0.03f;    // under 2 degrees
  static constexpr float kCatchRate = 5.0f;   // per second
  static constexpr float kDegree = 0.0174533f;
  static constexpr qint64 kGuideMs = 4000;    // the edges' frame shows this long after a change
  static constexpr float kGuidePx = 400;      // its picture's pixels per metre at a metre away
  vr::IVROverlay *overlay;
  QString icon, drawnMinute, layoutKey;
  QColor colors[4] = {QColor("#17283b"), QColor("#9d66ff"), QColor("#30b9ff"), QColor("#2a3f57")};
  vr::VROverlayHandle_t button, clockCard, batteryCard, ring, barSurface, guide;
  bool buttonShown = false, clockShown = false, batteryShown = false, ringShown = false, barShown = false;
  bool guideShown = false, guideDirty = false;
  QElapsedTimer guideFor;
  float barW = 0, barH = 0, barAlpha = -1;
  bool gazeTracked = false;
  float gazeYaw = 0, gazePitch = 0;
  QString gazeState = "off";
  QElapsedTimer lookClock;
  bool redraw = true, ringDirty = false, haveFrame = false, catching = false, buttonHover = false;
  V3 viewForward{0, 0, -1}, viewUp{0, 1, 0}, viewAt{};
  QElapsedTimer sinceUsed, sinceStep;
  QJsonObject lastLoaded;
  bool loaded = false;

  static void log(const QString &text) { sendLine(QJsonObject{{"type", "log"}, {"text", text}}); }
  vr::VROverlayHandle_t make(const char *key, const char *name, uint32_t order) {
    vr::VROverlayHandle_t h = vr::k_ulOverlayHandleInvalid;
    if (overlay->CreateOverlay(key, name, &h) != vr::VROverlayError_None) return vr::k_ulOverlayHandleInvalid;
    overlay->SetOverlayFlag(h, vr::VROverlayFlags_IsPremultiplied, true);
    overlay->SetOverlaySortOrder(h, order);
    return h;
  }
  void setArmed(bool on) {
    if (armed == on) return;
    armed = on; sinceUsed.restart(); redraw = true;
    log(on ? "Visor interaction on" : "Visor interaction off");
    sendLine(QJsonObject{{"type", "visor"}, {"armed", armed}});
    if (cue) cue(on ? "tab" : "close");
    // Interaction off: the Panel folds back into its button.
    if (!on && panelOpen && showPanel) showPanel(false);
  }
  // Shown by its Visible setting: always, while interaction is on, or on a look (or interaction).
  bool showing(const Item &i) const { return i.lookOnly ? armed || i.revealed : !i.armedOnly || armed; }
  // The Command Bar shows its own clock and battery: the cards stand in only while it is not shown.
  bool barWanted() const { return bar.on && barW > 0 && barH > 0 && showing(bar); }
  bool clockWanted() const { return clock.on && !barWanted() && showing(clock); }
  bool batteryWanted() const { return battery.on && !barWanted() && batteryPercent >= 0 && showing(battery); }
  bool buttonWanted() const { return panel.on && !panelOpen && showing(panel); }

  // Looking toward a slot: past 60% of the way to its edge (top, bottom, left, right; a corner
  // both). `yaw` and `pitch` are degrees in the Visor's frame.
  bool lookingToward(const QString &place, float yaw, float pitch) const {
    constexpr float kToward = 0.6f, kDeg = 57.29578f;
    const bool across = place.endsWith("right") ? yaw >= kToward * std::atan(sideTan) * kDeg
                      : place.endsWith("left") ? yaw <= -kToward * std::atan(sideTan) * kDeg : true;
    const bool upDown = place.startsWith("top") ? pitch >= kToward * std::atan(topTan) * kDeg
                      : place.startsWith("bottom") ? pitch <= -kToward * std::atan(bottomTan) * kDeg : true;
    return across && upDown;
  }
  // Each frame: the gaze in the Visor's frame (the headset's under hard follow; the eased view's
  // under soft), and which Look modules it reveals or lets go. `x`, `y`, `z`: the head's axes.
  void look(V3 x, V3 y, V3 z) {
    const qint64 now = lookClock.elapsed();
    float yaw = 0, pitch = 0;
    if (gazeTracked) {
      const float a = gazeYaw / 57.29578f, b = gazePitch / 57.29578f;
      const V3 g = x * (std::sin(a) * std::cos(b)) + y * std::sin(b) + z * (-std::cos(a) * std::cos(b));
      const V3 vz = viewForward * -1.0f, vx = unit(cross(viewUp, vz)), vy = cross(vz, vx);
      const float lx = dot(g, vx), ly = dot(g, vy), lz = dot(g, vz);
      yaw = std::atan2(lx, -lz) * 57.29578f; pitch = std::atan2(ly, std::sqrt(lx * lx + lz * lz)) * 57.29578f;
    }
    for (Item *i : {&bar, &panel, &clock, &battery}) {
      if (!i->lookOnly) continue;
      const bool toward = gazeTracked && i->on && lookingToward(i->place, yaw, pitch);
      bool reveal = i->revealed;
      if (toward) {
        if (i->lookingSince < 0) i->lookingSince = now;
        if (now - i->lookingSince >= dwellMs) { reveal = true; i->lookedAt = now; }
      } else {
        i->lookingSince = -1;
        if (reveal && now - i->lookedAt >= lingerMs) reveal = false;
      }
      if (reveal != i->revealed) { i->revealed = reveal; redraw = true; }
    }
  }

  // How far from the middle (metres, on the Visor's plane `distance` out) a surface `size` metres
  // across stands for its outer edge to be on the edge whose direction is `edgeTan`. Surfaces turn
  // to face the eyes, so it is worked out by angle: the outer edge reaches no further out than the
  // edge, even far to the side.
  float inside(float edgeTan, float size) const {
    const float edge = std::atan(edgeTan);
    float centre = edge;
    for (int i = 0; i < 4; ++i) centre = edge - std::atan(size / 2 * std::cos(centre) / distance);
    return std::max(0.0f, std::tan(centre) * distance);
  }
  // A pose at `local` (headset coordinates) turned to face the eyes.
  static vr::HmdMatrix34_t faceEye(V3 local) {
    const V3 z = unit(local * -1.0f);                  // toward the eye
    const V3 x = unit(cross(V3{0, 1, 0}, z));
    const V3 y = cross(z, x);
    return fromAxes(x, y, z, local);
  }
  // A headset-relative pose in the room, by the (soft) view frame.
  vr::HmdMatrix34_t world(const vr::HmdMatrix34_t &local) const {
    const V3 z = viewForward * -1.0f, x = unit(cross(viewUp, z)), y = cross(z, x);
    const vr::HmdMatrix34_t frame = fromAxes(x, y, z, viewAt);
    vr::HmdMatrix34_t out{};
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 4; ++c) {
      float sum = c == 3 ? frame.m[r][3] : 0.0f;
      for (int k = 0; k < 3; ++k) sum += frame.m[r][k] * local.m[k][c];
      out.m[r][c] = sum;
    }
    return out;
  }
  // The surfaces at one place stand in a row, centred on it; rows at the right end grow
  // leftward, at the left rightward. Poses are relative to the headset.
  // Sizes (width, height) are metres at a metre away.
  struct Slot { vr::VROverlayHandle_t handle; float width, height; const Item *item; vr::HmdMatrix34_t pose{}; };
  std::vector<Slot> layout() const {
    std::vector<Slot> parts;
    if (buttonShown) parts.push_back({button, 0.07f, 0.07f, &panel});
    if (clockShown) parts.push_back({clockCard, 0.12f, 0.048f, &clock});
    if (batteryShown) parts.push_back({batteryCard, 0.10f, 0.048f, &battery});
    std::vector<Slot> out;
    if (barShown) {
      // Held by its top edge at the top slot (it grows downward), by its bottom edge at the bottom.
      const float w = barW * distance, h = barH * distance;
      const float y = bar.place == "bottom" ? -inside(bottomTan, h) : inside(topTan, h);
      out.push_back({barSurface, w, h, &bar, faceEye(V3{0, y, -distance})});
    }
    for (const char *where : {"top-left", "top", "top-right", "left", "right", "bottom-left", "bottom", "bottom-right"}) {
      const QString w = where;
      std::vector<Slot> row;
      for (const Slot &s : parts) if (s.item->place == w) row.push_back(s);
      if (row.empty()) continue;
      // The row's outer end on the side edge (at the middle, centred); each card's outer edge on
      // the top or bottom edge (at the sides, level with the middle).
      const float gap = 0.015f;
      float total = -gap;
      for (const Slot &s : row) total += s.width + gap;
      const float side = w.endsWith("right") ? 1.0f : w.endsWith("left") ? -1.0f : 0.0f;
      const float middle = side * inside(sideTan, total * distance);
      float cursor = middle / distance - total / 2;
      for (Slot s : row) {
        const float h = s.height * distance;
        const float y = w.startsWith("top") ? inside(topTan, h) : w.startsWith("bottom") ? -inside(bottomTan, h) : 0.0f;
        const V3 local{(cursor + s.width / 2) * distance, y, -distance};
        cursor += s.width + gap;
        s.pose = faceEye(local);
        out.push_back(s);
      }
    }
    return out;
  }
  // Hard follow: set once, relative to the headset (SteamVR keeps them there without lag).
  // Soft: placed in the room every frame by the eased view.
  void place() {
    const std::vector<Slot> parts = layout();
    QString key = QString("%1 %2 %3 %4 %5").arg(hard).arg(distance).arg(sideTan).arg(topTan).arg(bottomTan);
    for (const Slot &s : parts) key += QString(" %1:%2:%3").arg(quintptr(s.handle)).arg(s.item->place).arg(s.pose.m[1][3], 0, 'f', 4);
    const bool changed = key != layoutKey;
    layoutKey = key;
    for (const Slot &s : parts) {
      if (changed) overlay->SetOverlayWidthInMeters(s.handle, s.handle == barSurface ? s.width : s.width * distance);
      if (hard) {
        if (changed) overlay->SetOverlayTransformTrackedDeviceRelative(s.handle, vr::k_unTrackedDeviceIndex_Hmd, &s.pose);
      } else {
        const vr::HmdMatrix34_t at = world(s.pose);
        overlay->SetOverlayTransformAbsolute(s.handle, vr::TrackingUniverseStanding, &at);
      }
    }
    // The edges' frame: flat across the view, so its sides are where the edges are.
    if (guideShown) {
      const vr::HmdMatrix34_t pose = fromAxes(V3{1, 0, 0}, V3{0, 1, 0}, V3{0, 0, 1},
                                              V3{0, (topTan - bottomTan) / 2 * distance, -distance});
      if (changed) overlay->SetOverlayWidthInMeters(guide, 2 * sideTan * distance);
      if (hard) {
        if (changed) overlay->SetOverlayTransformTrackedDeviceRelative(guide, vr::k_unTrackedDeviceIndex_Hmd, &pose);
      } else {
        const vr::HmdMatrix34_t at = world(pose);
        overlay->SetOverlayTransformAbsolute(guide, vr::TrackingUniverseStanding, &at);
      }
    }
    // The hold's ring, just below the middle of the view.
    if (ringShown && changed) {
      const vr::HmdMatrix34_t pose = faceEye(V3{0, -0.12f * distance, -distance});
      overlay->SetOverlayTransformTrackedDeviceRelative(ring, vr::k_unTrackedDeviceIndex_Hmd, &pose);
      overlay->SetOverlayWidthInMeters(ring, 0.06f * distance);
    }
  }
  void show(vr::VROverlayHandle_t h, bool want, bool &shown) {
    if (h == vr::k_ulOverlayHandleInvalid || want == shown) return;
    if (want ? overlay->ShowOverlay(h) == vr::VROverlayError_None : overlay->HideOverlay(h) == vr::VROverlayError_None) {
      shown = want; layoutKey.clear();
    }
  }
  void hideAll() {
    show(barSurface, false, barShown);
    show(button, false, buttonShown); show(clockCard, false, clockShown);
    show(batteryCard, false, batteryShown); show(ring, false, ringShown);
    show(guide, false, guideShown); guideFor.invalidate();
    haveFrame = false;
  }
  void upload(vr::VROverlayHandle_t h, QImage &image) {
    if (h == vr::k_ulOverlayHandleInvalid) return;
    overlay->SetOverlayRaw(h, image.bits(), uint32_t(image.width()), uint32_t(image.height()), 4);
  }
  // A card: the theme's surface (at the item's opacity), the accent's edge while interaction is on.
  QImage card(int w, int h, float opacity) const {
    QImage image(w, h, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    QColor face = colors[0]; face.setAlphaF(0.92f * opacity);
    QColor edge = armed ? colors[1] : colors[3];
    edge.setAlphaF(armed ? 1.0f : 0.8f * opacity);
    p.setPen(QPen(edge, armed ? 4 : 2)); p.setBrush(face);
    p.drawRoundedRect(QRectF(3, 3, w - 6, h - 6), h * 0.32, h * 0.32);
    return image;
  }
  void drawClock() {
    const QTime now = QTime::currentTime();
    drawnMinute = now.toString("hh:mm");
    QImage image = card(240, 96, clock.opacity);
    QPainter p(&image);
    p.setRenderHint(QPainter::TextAntialiasing);
    QFont font = p.font(); font.setPixelSize(48); font.setBold(true); p.setFont(font);
    p.setPen(QColor(255, 255, 255, int(255 * clock.opacity)));
    const bool h24 = hour24 == 1 || (hour24 < 0 && !QLocale().timeFormat(QLocale::ShortFormat).contains("AP", Qt::CaseInsensitive));
    p.drawText(image.rect(), Qt::AlignCenter, now.toString(h24 ? "HH:mm" : "h:mm"));
    p.end();
    upload(clockCard, image);
  }
  void drawBattery() {
    QImage image = card(200, 96, battery.opacity);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor text(255, 255, 255, int(255 * battery.opacity));
    // The battery's outline, filled to its charge (the accent; amber under 20%).
    const QRectF body(26, 30, 56, 36);
    p.setPen(QPen(text, 4)); p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(body, 6, 6);
    p.fillRect(QRectF(body.right() + 2, 41, 6, 14), text);
    QColor fill = batteryPercent < 20 && !charging ? QColor("#ffb020") : colors[2];
    fill.setAlphaF(battery.opacity);
    p.setPen(Qt::NoPen); p.setBrush(fill);
    p.drawRoundedRect(QRectF(body.left() + 5, body.top() + 5, (body.width() - 10) * std::clamp(batteryPercent, 0, 100) / 100.0, body.height() - 10), 3, 3);
    QFont font = p.font(); font.setPixelSize(38); font.setBold(true); p.setFont(font);
    p.setPen(text);
    p.drawText(QRectF(96, 0, 100, 96), Qt::AlignVCenter | Qt::AlignLeft,
               QString::number(batteryPercent) + (charging ? QString::fromUtf8("⚡") : "%"));
    p.end();
    upload(batteryCard, image);
  }
  // The Panel's button: FrameWork's icon (as on the Bracer), its ring the accent while it can be pressed.
  void drawButton() {
    if (icon.isEmpty()) return;
    QString svg = icon;
    const QColor face = buttonHover ? colors[3] : colors[0];
    svg.replace("#17283b", face.name()).replace("#30b9ff", colors[2].name()).replace("#9d66ff", colors[1].name());
    QSvgRenderer renderer(svg.toUtf8());
    const int px = 160;
    QImage image(px, px, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(panel.opacity);
    renderer.render(&p, QRectF(10, 10, px - 20, px - 20));
    if (armed) {
      p.setOpacity(1);
      p.setPen(QPen(colors[1], 6)); p.setBrush(Qt::NoBrush);
      p.drawEllipse(QRectF(4, 4, px - 8, px - 8));
    }
    p.end();
    upload(button, image);
  }
  // The edges' frame: the accent's outline where the Visor's edges are, with its corners marked.
  void drawGuide() {
    const int w = std::clamp(int(2 * sideTan * kGuidePx), 64, 2048);
    const int h = std::clamp(int((topTan + bottomTan) * kGuidePx), 32, 2048);
    QImage image(w, h, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    const float line = std::max(3.0f, 0.006f * kGuidePx), corner = std::min(w, h) * 0.12f;
    QColor faint = colors[1]; faint.setAlphaF(0.55f);
    p.setPen(QPen(faint, line)); p.setBrush(Qt::NoBrush);
    const QRectF r(line, line, w - 2 * line, h - 2 * line);
    p.drawRect(r);
    p.setPen(QPen(colors[1], line * 2.5f, Qt::SolidLine, Qt::SquareCap));
    for (const QPointF &c : {r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight()}) {
      const float dx = c.x() < w / 2 ? corner : -corner, dy = c.y() < h / 2 ? corner : -corner;
      p.drawLine(c, c + QPointF(dx, 0)); p.drawLine(c, c + QPointF(0, dy));
    }
    p.end();
    upload(guide, image);
  }
  // The hold's progress: a ring that fills while the chord is held.
  void drawRing() {
    const bool want = enabled && progress > 0.001f;
    if (want) {
      const int px = 128;
      QImage image(px, px, QImage::Format_RGBA8888_Premultiplied);
      image.fill(Qt::transparent);
      QPainter p(&image);
      p.setRenderHint(QPainter::Antialiasing);
      QColor track = colors[0]; track.setAlphaF(0.8f);
      p.setPen(QPen(track, 14)); p.setBrush(Qt::NoBrush);
      const QRectF r(12, 12, px - 24, px - 24);
      p.drawEllipse(r);
      p.setPen(QPen(armed ? colors[3] : colors[1], 14, Qt::SolidLine, Qt::RoundCap));
      p.drawArc(r, 90 * 16, -int(360 * 16 * progress));
      p.end();
      upload(ring, image);
    }
    show(ring, want, ringShown);
  }
  void drawAll() {
    if (clockWanted()) drawClock();
    if (batteryWanted()) drawBattery();
    if (buttonWanted()) drawButton();
    show(clockCard, clockWanted(), clockShown);
    show(batteryCard, batteryWanted(), batteryShown);
    show(button, buttonWanted(), buttonShown);
    if (barSurface != vr::k_ulOverlayHandleInvalid && std::abs(barAlpha - bar.opacity) > 0.001f) {
      barAlpha = bar.opacity; overlay->SetOverlayAlpha(barSurface, barAlpha);
    }
    show(barSurface, barWanted(), barShown);
  }
  // SteamVR's laser on the Panel's button: a click opens the Panel on the Visor.
  void poll() {
    if (button == vr::k_ulOverlayHandleInvalid) return;
    vr::VREvent_t event;
    while (overlay->PollNextOverlayEvent(button, &event, sizeof(event))) {
      if (gate) gate->note(button, event);
      switch (event.eventType) {
        case vr::VREvent_FocusEnter: if (!buttonHover) { buttonHover = true; drawButton(); } break;
        case vr::VREvent_FocusLeave: if (buttonHover) { buttonHover = false; drawButton(); } break;
        case vr::VREvent_MouseButtonUp:
          if (!armed || event.data.mouse.button != vr::VRMouseButton_Left) break;
          used();
          if (showPanel && showPanel(true)) { buttonHover = false; redraw = true; }
          break;
        default: break;
      }
    }
    // The button hides while the Panel is open, and comes back when it closes.
    if (buttonWanted() != buttonShown || barWanted() != barShown) redraw = true;
  }

 public:
  LaserGate *gate = nullptr;
};

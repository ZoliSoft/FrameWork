// Visor: FrameWork modules held in view, following the headset (see framework/visor.py).
// Part of frame_overlay.cpp, included after its anonymous namespace: one translation unit, so it
// uses what the file defines above it (V3, fromAxes, sendLine, ...). Not a standalone header.
//
// Slots round the edge of the view, `distance` metres out: the Command Bar mounts at the top or
// bottom, held by that edge so it grows away from it (down from the top, up from the bottom) as
// its cards open; the Panel mounts at the left or right as its FrameWork button. The button opens
// the Visor's own Panel (a copy of the panel page the owner draws: the dashboard's stays where it
// is) beside it, toward the middle, its top level with the button's and its rail on the button's
// side; the button closes it again. It takes the Panel module's opacity, moves with the button,
// and is moved by its own grip. The clock and battery are in the Command Bar while it shows, else
// cards at any of eight places. The edges are the wearer's (`edges`, degrees from the middle of
// the view): each surface's outer edge is placed on them, and a frame shows where they are for a
// few seconds after they change. Hard follow fixes the Visor to the headset; soft follow lets the
// head turn a little before it catches up.
// They take SteamVR's laser only while interaction is on (the button chord, worked out by the
// service, turns it on and off), so a game keeps its controllers the rest of the time.
// Each shows always, only while interaction is on, or on a look: once the wearer has looked into
// its zone for `dwell` ms, until they have looked away for `linger` ms (and while interaction is
// on). A zone is the module's own area grown by its `zone` degrees on each side, within the edges;
// zones are worked out on the Visor's plane (a metre out, as the PC's map draws them), and the
// edges' frame shows them. The gaze comes from native/framework_gaze, run by the owner while
// gazeWanted(); it is told with setGaze().
// Any module may be placed freely instead (`place` "free", `at` degrees from the middle of the
// view): unlocked (setUnlocked, from the service), every module shows, the edges' frame stays up,
// and the laser drags a module (its button, card or bar) to where it points; letting go saves it
// through the service's set_visor. Unlocking turns interaction on; interaction off locks it.
// A press that does not move is still a click (the button opens the Panel).
// The gaze ring (`look.ring`, degrees) shows where the Visor sees the wearer look: while unlocked,
// always, or never (`look.ring_show`), and for a few seconds after a calibration. It is also what a
// look is: a Look module shows once any part of the ring has been in its zone for `dwell` ms, so a
// larger ring forgives a tracker that reads a little off. A module shown keeps kKeepDeg more round
// it, so looking right at it never lets it go. The gaze is smoothed a little (small movements eased
// over kSmoothMs; a jump is taken at once).
// Eye trackers read a little off, differently for each wearer and most toward the edges and
// corners: calibrate() shows a target at 25 places in turn (a 5 x 5 grid out to kCalOuter of each
// edge, corners included) and fits the gaze read at each to where it was. The fit is a thin-plate
// spline through the readings, smoothed by the amount that best predicts targets left out of it, or
// a straight (affine) correction where that predicts them as well (`look.calibration`: the readings
// themselves and the fit, saved through set_visor; the spline is worked out again from them on
// load). The ring then shows for a few seconds, to check it.
// The Visor's Panel opens from its button toward the middle and down, unless the Panel module's
// `expand` says otherwise ({x: auto|left|right, y: auto|down|up}; auto: toward the middle across,
// and up when the button is below the middle of the view).
#pragma once
#include <array>
class Visor {
 public:
  struct Item {
    bool on = false, armedOnly = false, lookOnly = false; QString place = "top"; float opacity = 1;
    // Placed freely: its centre (the Command Bar: the middle of the edge it is held by), degrees
    // from the middle of the view, right and up positive.
    bool free = false; float atX = 0, atY = 0;
    // Its look zone: degrees round it to the left, right, up and down.
    float zoneL = 6, zoneR = 6, zoneU = 6, zoneD = 6;
    // The Panel's: which way its Panel opens from the button ("auto", "left"/"right", "down"/"up").
    QString expandX = "auto", expandY = "auto";
    // On a look: shown now, and since when it has been looked toward / when it last was (ms).
    bool revealed = false; qint64 lookingSince = -1, lookedAt = -1;
  };
  bool enabled = false, hard = true, armed = false, unlocked = false;
  // The id of the Visor's own set_visor requests (a dropped module), below the Bracers' range.
  static constexpr int kRpcId = 599999999;
  float distance = 1.0f, progress = 0;
  // The edges' directions from the middle of the view, as tangents (degrees in modules.visor.edges).
  float sideTan = std::tan(30 * kDegree), topTan = std::tan(20 * kDegree), bottomTan = std::tan(20 * kDegree);
  int idleSeconds = 20, dwellMs = 300, lingerMs = 1500;
  Item bar, panel, clock, battery;
  // The headset's battery (percent, -1 unknown) and the clock's format (-1 the locale's).
  int batteryPercent = -1, hour24 = -1;
  bool charging = false;
  // A sound on interaction turning on ("tab") or off ("close").
  std::function<void(const QString &)> cue;
  // The Visor's Panel is open (see openPanel); the owner draws its page while it is.
  bool panelOpen = false;
  // Uploads a picture (RGBA, premultiplied) to one of the Visor's surfaces without a flash; false
  // when it cannot (the raw upload is used then).
  std::function<bool(vr::VROverlayHandle_t, const QImage &)> texture;

  Visor(vr::IVROverlay *overlay, const QString &iconPath) : overlay(overlay) {
    QFile file(iconPath);
    if (file.open(QIODevice::ReadOnly)) icon = QString::fromUtf8(file.readAll());
    button = make("com.framework.visor.panel", "FrameWork Visor Panel Button", 12);
    clockCard = make("com.framework.visor.clock", "FrameWork Visor Clock", 11);
    batteryCard = make("com.framework.visor.battery", "FrameWork Visor Battery", 11);
    ring = make("com.framework.visor.hold", "FrameWork Visor Hold", 13);
    barSurface = make("com.framework.visor.bar", "FrameWork Visor Command Bar", 12);
    guide = make("com.framework.visor.edges", "FrameWork Visor Edges", 10);
    target = make("com.framework.visor.target", "FrameWork Visor Calibration Target", 16);
    panelView = make("com.framework.visor.panelview", "FrameWork Visor Panel", 12);
    if (panelView != vr::k_ulOverlayHandleInvalid) overlay->SetOverlayInputMethod(panelView, vr::VROverlayInputMethod_Mouse);
    cursor = make("com.framework.visor.gaze", "FrameWork Visor Gaze", 16);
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
    bool zonesMoved = false;
    const auto item = [&](Item &out, const char *name, bool on, const char *place, int opacity) {
      const QJsonObject o = items.value(name).toObject();
      out.on = o.value("on").toBool(on);
      const QJsonObject at = o.value("at").toObject();
      const QString nextPlace = o.value("place").toString(place);
      const float x = std::clamp(float(at.value("x").toDouble(0)), -60.0f, 60.0f);
      const float y = std::clamp(float(at.value("y").toDouble(0)), -50.0f, 50.0f);
      // A module being dragged, or just dropped and not yet saved, keeps where the hand put it.
      if (&out == held && nextPlace == "free" && std::abs(x - out.atX) < 0.2f && std::abs(y - out.atY) < 0.2f) held = nullptr;
      const bool keep = &out == dragging || (&out == held && heldClock.isValid() && heldClock.elapsed() < 3000);
      if (!keep) { out.place = nextPlace; out.free = nextPlace == "free"; out.atX = x; out.atY = y; }
      const QString show = o.value("show").toString("always");
      out.armedOnly = show == "armed"; out.lookOnly = show == "look";
      if (!out.lookOnly) { out.revealed = false; out.lookingSince = -1; }
      out.opacity = std::clamp(o.value("opacity").toInt(opacity), 20, 100) / 100.0f;
      const QJsonObject zone = o.value("zone").toObject();
      const auto side = [&](const char *key) { return float(std::clamp(zone.value(key).toInt(6), 0, 30)); };
      const float l = side("left"), r = side("right"), u = side("up"), d = side("down");
      // A Look module's zone changed: the frame shows it for a few seconds.
      if (wasEnabled && out.lookOnly && (l != out.zoneL || r != out.zoneR || u != out.zoneU || d != out.zoneD)) zonesMoved = true;
      out.zoneL = l; out.zoneR = r; out.zoneU = u; out.zoneD = d;
      const QJsonObject expand = o.value("expand").toObject();
      const QString ex = expand.value("x").toString("auto"), ey = expand.value("y").toString("auto");
      out.expandX = ex == "left" || ex == "right" ? ex : "auto";
      out.expandY = ey == "down" || ey == "up" ? ey : "auto";
    };
    item(bar, "bar", true, "top", 100);
    if (bar.place != "bottom" && !bar.free) bar.place = "top";
    item(panel, "panel", true, "right", 100);
    if (panel.place != "left" && !panel.free) panel.place = "right";
    item(clock, "clock", true, "top-right", 90);
    item(battery, "battery", true, "top-right", 90);
    if (zonesMoved) { guideFor.start(); guideDirty = true; }
    guideDirty = guideDirty || unlocked;  // (what the frame shows may have changed)
    const QJsonObject look = v.value("look").toObject();
    dwellMs = std::clamp(look.value("dwell_ms").toInt(300), 0, 2000);
    lingerMs = std::clamp(look.value("linger_ms").toInt(1500), 0, 10000);
    const float ringSize = float(std::clamp(look.value("ring").toInt(kRingDefault), 0, 15));
    const QString ringShowing = look.value("ring_show").toString("moving");
    if (ringSize != ringDeg) cursorDirty = true;
    ringDeg = ringSize; ringShow = ringShowing == "always" ? 2 : ringShowing == "never" ? 0 : 1;
    // The wearer's gaze correction (none: the gaze as read).
    loadCalibration(look.value("calibration").toObject());
    if (!enabled && cal.active) calibrate(false);
    if ((!enabled || !panel.on) && panelOpen) openPanel(false);
    if (!enabled && armed) setArmed(false);
    if (!enabled && unlocked) setUnlocked(false);
    if (enabled != wasEnabled) log(enabled ? "Visor on" : "Visor off");
    layoutKey.clear(); redraw = true;
  }
  void setColors(QColor surface, QColor accent, QColor blue, QColor soft) {
    if (surface == colors[0] && accent == colors[1] && blue == colors[2] && soft == colors[3]) return;
    colors[0] = surface; colors[1] = accent; colors[2] = blue; colors[3] = soft;
    redraw = true; targetDirty = cursorDirty = true;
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
  // Unlocked (asked by the service): every module shows, the edges' frame stays up and the laser
  // moves modules. It turns interaction on; locking again, or interaction turning off, ends it.
  // The service is told what it is now either way.
  void setUnlocked(bool on) {
    if (on && !enabled) on = false;
    if (on != unlocked) {
      if (!on && dragging) finishDrag();
      unlocked = on;
      for (vr::VROverlayHandle_t h : {clockCard, batteryCard})
        if (h != vr::k_ulOverlayHandleInvalid)
          overlay->SetOverlayInputMethod(h, on ? vr::VROverlayInputMethod_Mouse : vr::VROverlayInputMethod_None);
      log(on ? "Visor unlocked: modules can be moved with the laser" : "Visor locked");
      if (on) { guideDirty = true; setArmed(true); }
      redraw = true; layoutKey.clear();
    }
    sendLine(QJsonObject{{"type", "visor"}, {"unlocked", unlocked}});
  }
  // The laser took a module (unlocked): it follows the laser on the Visor's plane until the
  // trigger is let go. `device`: the controller the press came from.
  // `grip`: taken by the Panel's own grip, which moves it locked or not (and is never a click).
  void beginDrag(Item &item, vr::TrackedDeviceIndex_t device, bool grip = false) {
    if ((!unlocked && !grip) || dragging || !haveFrame) return;
    device = controllerFor(device);
    float hitX = 0, hitY = 0;
    if (device == vr::k_unTrackedDeviceIndexInvalid || !laserAt(device, hitX, hitY)) return;
    float x = item.atX, y = item.atY;
    currentAt(item, x, y);
    dragWas = Was{item.free, item.place, item.atX, item.atY};
    item.free = true; item.place = "free"; item.atX = x; item.atY = y;
    dragging = &item; dragDevice = device; dragDX = x - hitX; dragDY = y - hitY;
    dragStartX = hitX; dragStartY = hitY; dragMoved = false; dragGrip = grip;
    bool down = false;
    dragTrigger = triggerDown(device, down) && down;
    dragSince.start(); used(); layoutKey.clear();
    log("Visor: the " + nameOf(&item) + " taken by the laser");
  }
  // The laser let go over a module's own surface.
  void released(const Item &item) { if (dragging == &item) finishDrag(); }
  bool draggingNow() const { return dragging != nullptr; }
  // The service's answer to a dropped module's set_visor: if it was refused, the module goes back.
  void replied(const QJsonObject &reply) {
    if (reply.value("ok").toBool()) return;
    log("Visor: the module's new place was not saved: " + reply.value("error").toString());
    held = nullptr; heldClock.invalidate();
    const QJsonObject last = lastLoaded;
    loaded = false; load(last);
  }
  // A Look module's zone on the Visor's plane a metre out (see zoneRect).
  bool lookZone(const Item &item, float &x0, float &x1, float &y0, float &y1) const { return zoneRect(item, x0, x1, y0, y1); }
  // A module shows on a look: the gaze helper is wanted.
  bool gazeWanted() const {
    if (!enabled) return false;
    if (cal.active || ringShow == 2) return true;
    for (const Item *i : {&bar, &panel, &clock, &battery}) if (i->on && i->lookOnly) return true;
    return false;
  }
  // Eye-tracking calibration, asked by the service (visor_calibrate): a target at 25 places
  // in turn, each looked at until it moves; on (true) starts it again, off cancels it. What
  // happens is reported to the service ({"type": "visor", "calibration": {...}}).
  void calibrate(bool on) {
    if (!on) {
      if (!cal.active) return;
      cal.active = false; targetDirty = true;
      report("cancelled");
      log("Visor eye tracking calibration cancelled");
      return;
    }
    if (!enabled) { report("failed", "Turn the Visor on first"); return; }
    // A 5 x 5 grid inside the edges, out to kCalOuter of each (where modules stand, corners too):
    // the middle first, then row by row from the top, each row the other way from the last.
    const auto at = [](float edgeTan, float part) { return std::tan(part * std::atan(edgeTan)); };
    const float parts[5] = {-kCalOuter, -kCalInner, 0, kCalInner, kCalOuter};
    cal = Calibration{};
    cal.targets.push_back({0, 0});
    for (int row = 4; row >= 0; --row) {
      const float y = parts[row] >= 0 ? at(topTan, parts[row]) : -at(bottomTan, -parts[row]);
      for (int k = 0; k < 5; ++k) {
        const int column = (row % 2) ? k : 4 - k;
        const float x = parts[column] >= 0 ? at(sideTan, parts[column]) : -at(sideTan, -parts[column]);
        if (row != 2 || column != 2) cal.targets.push_back({x, y});
      }
    }
    checkClock.invalidate();
    cal.active = true; cal.clock.start(); targetDirty = true;
    report("running");
    log("Visor eye tracking calibration started");
  }
  bool calibrating() const { return cal.active; }
  // For tests: how long each target waits before it is read, how long it is read, and the first
  // target's extra wait (ms).
  void calibrationTiming(int settle, int sample, int intro) { calSettleMs = settle; calSampleMs = sample; calIntroMs = intro; }
  // For tests: how long small gaze movements are eased over (0: the gaze as read, at once).
  void gazeSmoothing(float ms) { smoothMs = ms; }
  // While calibrating: where the target is now, from the headset (degrees, right and up positive).
  bool calibrationTarget(float &yaw, float &pitch) const {
    if (!cal.active) return false;
    yaw = cal.trueYaw; pitch = cal.truePitch;
    return true;
  }
  // Where the wearer looks: degrees from straight ahead, relative to the headset (right and up
  // positive), as the eye tracker reads it; `tracked` false when the eyes are not tracked now.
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
  // Opens or closes the Visor's Panel (its button does, while interaction is on). It opens only
  // with the Visor on and its Panel module on.
  bool openPanel(bool on) {
    if (on && (!enabled || !panel.on)) return false;
    if (on == panelOpen) return true;
    panelOpen = on; redraw = true; layoutKey.clear(); used();
    if (!on) { panelW = panelH = 0; show(panelView, false, panelShown); }
    log(on ? "Visor Panel opened" : "Visor Panel closed");
    return true;
  }
  // Its page's picture is up: `w` x `h` metres at a metre away (0 x 0: none yet).
  void setPanelSize(float w, float h) {
    if (std::abs(w - panelW) < 0.0005f && std::abs(h - panelH) < 0.0005f) return;
    panelW = w; panelH = h; layoutKey.clear();
  }
  vr::VROverlayHandle_t panelHandle() const { return panelView; }
  bool panelVisible() const { return panelShown; }
  // The side of the Panel its rail is on: toward the button ("right" when the button is right of it).
  QString panelSide() const { return panelRight ? "right" : "left"; }
  // The Visor's surfaces that take the laser now: only while interaction is on.
  void laserSurfaces(std::vector<LaserGate::Surface> &out) const {
    if (armed && buttonShown) out.push_back({button, "the Visor's Panel button"});
    if (armed && panelShown) out.push_back({panelView, "the Visor's Panel"});
    if (armed && barShown) out.push_back({barSurface, "the Visor's Command Bar"});
    if (armed && unlocked && clockShown) out.push_back({clockCard, "the Visor's clock"});
    if (armed && unlocked && batteryShown) out.push_back({batteryCard, "the Visor's battery"});
  }
  // The Command Bar's page is wanted (mounted, and the Visor on).
  bool barMounted() const { return enabled && bar.on; }
  // Its picture is on its surface: `w` x `h` metres at a metre away (0 x 0: nothing to show).
  void setBarSize(float w, float h) {
    if (std::abs(w - barW) < 0.0005f && std::abs(h - barH) < 0.0005f) return;
    barW = w; barH = h; redraw = true; guideDirty = true;
    // For the PC's map of the Visor.
    sendLine(QJsonObject{{"type", "visor"}, {"bar_size", QJsonArray{std::round(w * 1e4) / 1e4, std::round(h * 1e4) / 1e4}}});
  }
  vr::VROverlayHandle_t barHandle() const { return barSurface; }
  bool barVisible() const { return barShown; }
  // Every event frame: the head's pose, the surfaces' places, what is shown, and the button's events.
  void update(vr::IVRSystem *system) {
    const qint64 dt = std::clamp<qint64>(sinceStep.restart(), 1, 100);
    vrSystem = system;
    if (!enabled) { hideAll(); return; }
    if (armed && !unlocked && idleSeconds > 0 && !panelOpen && sinceUsed.elapsed() > idleSeconds * 1000LL) {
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
    look(column(head, 0), up, column(head, 2), dt);
    poll();
    stepDrag();
    if (redraw) { redraw = false; drawAll(); }
    if (ringDirty) { ringDirty = false; drawRing(); }
    const bool guideWanted = unlocked || cal.active || (guideFor.isValid() && guideFor.elapsed() < kGuideMs);
    if (guideWanted && guideDirty) { guideDirty = false; drawGuide(); }
    if (!guideWanted && guideFor.isValid()) guideFor.invalidate();
    show(guide, guideWanted, guideShown);
    // The clock's minute changes.
    const QString minute = QTime::currentTime().toString("hh:mm");
    if (minute != drawnMinute && clockWanted()) drawClock();
    place();
    updateMarkers();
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
  // The gaze correction (look.calibration). Terms of a polynomial one: (yaw, pitch, 1, yaw², yaw
  // pitch, pitch²); a straight (affine) correction uses the first three. The older saved form is
  // {yaw: [...], pitch: [...]} of these; the current one keeps the readings and refits from them.
  static constexpr int kTerms = 6;
  static std::array<double, kTerms> terms(double yaw, double pitch) {
    return {yaw, pitch, 1.0, yaw * yaw, yaw * pitch, pitch * pitch};
  }
  // A correction: the polynomial terms (`poly`), plus, for a spline, a weight for each reading's
  // place (`at`, the gaze as read there), for yaw and pitch: out += w . U(|gaze - at|).
  struct GazeFit {
    double poly[2][kTerms] = {{1, 0, 0, 0, 0, 0}, {0, 1, 0, 0, 0, 0}};
    std::vector<std::array<double, 2>> at;
    std::vector<double> w[2];
  };
  GazeFit gazeFit;
  // The thin-plate spline's kernel, r² log r, from r².
  static double kernel(double r2) { return r2 > 1e-12 ? 0.5 * r2 * std::log(r2) : 0.0; }
  static void correct(const GazeFit &fit, double yaw, double pitch, double &outYaw, double &outPitch) {
    const auto t = terms(yaw, pitch);
    double out[2] = {0, 0};
    for (int a = 0; a < 2; ++a) {
      for (int i = 0; i < kTerms; ++i) out[a] += fit.poly[a][i] * t[size_t(i)];
      for (size_t k = 0; k < fit.at.size(); ++k) {
        const double dy = yaw - fit.at[k][0], dp = pitch - fit.at[k][1];
        out[a] += fit.w[a][k] * kernel(dy * dy + dp * dp);
      }
    }
    outYaw = out[0]; outPitch = out[1];
  }
  // A spline through `points` (read yaw, read pitch, true yaw, true pitch), smoothed by `smooth`
  // (larger: closer to straight, less bent to fit each reading). False when it cannot be solved.
  static bool fitSpline(const std::vector<std::array<float, 4>> &points, double smooth, GazeFit &out) {
    const int n = int(points.size()), m = n + 3;
    if (n < 4) return false;
    std::vector<double> a(size_t(m) * size_t(m + 2), 0.0);
    const auto cell = [&](int r, int c) -> double & { return a[size_t(r) * size_t(m + 2) + size_t(c)]; };
    for (int i = 0; i < n; ++i) {
      for (int j = 0; j < n; ++j) {
        const double dy = points[size_t(i)][0] - points[size_t(j)][0], dp = points[size_t(i)][1] - points[size_t(j)][1];
        cell(i, j) = kernel(dy * dy + dp * dp) + (i == j ? smooth : 0.0);
      }
      const double row[3] = {points[size_t(i)][0], points[size_t(i)][1], 1.0};
      for (int k = 0; k < 3; ++k) { cell(i, n + k) = row[k]; cell(n + k, i) = row[k]; }
      cell(i, m) = points[size_t(i)][2]; cell(i, m + 1) = points[size_t(i)][3];
    }
    for (int c = 0; c < m; ++c) {
      int pivot = c;
      for (int r = c + 1; r < m; ++r) if (std::abs(cell(r, c)) > std::abs(cell(pivot, c))) pivot = r;
      if (std::abs(cell(pivot, c)) < 1e-9) return false;
      if (pivot != c) for (int k = 0; k < m + 2; ++k) std::swap(cell(c, k), cell(pivot, k));
      for (int r = 0; r < m; ++r) {
        if (r == c) continue;
        const double f = cell(r, c) / cell(c, c);
        if (f != 0) for (int k = c; k < m + 2; ++k) cell(r, k) -= f * cell(c, k);
      }
    }
    out = GazeFit{};
    for (int axis = 0; axis < 2; ++axis) {
      out.w[axis].resize(size_t(n));
      for (int i = 0; i < n; ++i) out.w[axis][size_t(i)] = cell(i, m + axis) / cell(i, i);
      for (int i = 0; i < kTerms; ++i) out.poly[axis][i] = i < 3 ? cell(n + i, m + axis) / cell(n + i, n + i) : 0.0;
    }
    for (const auto &p : points) out.at.push_back({p[0], p[1]});
    return true;
  }
  // A straight correction (an affine one, by least squares) through `points`.
  static bool fitStraight(const std::vector<std::array<float, 4>> &points, GazeFit &out) {
    double yaw[kTerms], pitch[kTerms];
    if (!fitGaze(points, 0, 3, yaw) || !fitGaze(points, 1, 3, pitch)) return false;
    out = GazeFit{};
    for (int i = 0; i < kTerms; ++i) { out.poly[0][i] = yaw[i]; out.poly[1][i] = pitch[i]; }
    return true;
  }
  // `smooth` < 0: straight.
  static bool fitWith(const std::vector<std::array<float, 4>> &points, double smooth, GazeFit &out) {
    return smooth < 0 ? fitStraight(points, out) : fitSpline(points, smooth, out);
  }
  void loadCalibration(const QJsonObject &fix) {
    gazeFit = GazeFit{};
    const QJsonArray rows = fix.value("points").toArray();
    if (!rows.isEmpty()) {
      std::vector<std::array<float, 4>> points;
      for (const QJsonValue &row : rows) {
        const QJsonArray r = row.toArray();
        if (r.size() == 4) points.push_back({float(r[0].toDouble()), float(r[1].toDouble()), float(r[2].toDouble()),
                                             float(r[3].toDouble())});
      }
      const double smooth = fix.value("fit").toString() == "spline" ? fix.value("smooth").toDouble(-1) : -1;
      GazeFit fit;
      if (fitWith(points, smooth, fit)) gazeFit = fit;
      return;
    }
    const QJsonArray fy = fix.value("yaw").toArray(), fp = fix.value("pitch").toArray();
    if (fy.size() != fp.size() || (fy.size() != 3 && fy.size() != 6)) return;
    for (int i = 0; i < kTerms; ++i) {
      gazeFit.poly[0][i] = i < fy.size() ? fy[i].toDouble() : 0.0;
      gazeFit.poly[1][i] = i < fp.size() ? fp[i].toDouble() : 0.0;
    }
  }
  // After a calibration, the ring shows where the Visor sees the wearer look, this long (ms).
  static constexpr qint64 kCheckMs = 10000;
  QElapsedTimer checkClock;
  // Where the corrected gaze meets the Visor's plane (a metre out), for the ring.
  bool gazeSeen = false;
  float gazeX = 0, gazeY = 0;
  // The gaze ring: its radius (degrees), and when it shows (0 never, 1 while unlocked, 2 always).
  static constexpr int kRingDefault = 3;
  float ringDeg = kRingDefault;
  int ringShow = 1;
  // A module shown on a look keeps this many degrees more round it, until the eyes leave that.
  static constexpr float kKeepDeg = 4;
  // The gaze as smoothed (degrees): small movements eased over smoothMs, a jump of more than
  // kSnapDeg taken at once (the eyes moved to something else).
  static constexpr float kSnapDeg = 2.5f;
  float smoothMs = 70;
  bool smoothed = false;
  float smoothYaw = 0, smoothPitch = 0;
  // Calibrating: the targets (on the plane a metre out, from the middle of the view), which one
  // is up and since when, whether it is being read, the readings (yaw and pitch read, and where the
  // target was, degrees from the headset) for it and the medians kept for each target.
  struct Calibration {
    bool active = false, sampling = false;
    int step = 0;
    QElapsedTimer clock;
    std::vector<std::array<float, 2>> targets;
    std::vector<std::array<float, 4>> samples, points;
    float trueYaw = 0, truePitch = 0;
    int unsteady = 0;  // targets left out: the readings spread too widely
  } cal;
  int calSettleMs = 900, calSampleMs = 900, calIntroMs = 1500;
  // The targets' places (parts of each edge's angle), a target left out when the readings spread
  // more than kCalSpread degrees about their middle, the fewest kept targets for any fit and for a
  // curved one, how much closer a curve must be to be used (a part, and degrees), and its limits
  // (as framework/visor.py).
  static constexpr float kCalOuter = 0.92f, kCalInner = 0.5f, kCalSpread = 3.0f;
  static constexpr int kCalMinPoints = 9, kCalSplinePoints = 12;
  // A spline must be this much closer on targets left out than the straight fit to be used (a part,
  // and degrees); the smoothing amounts tried; how far any correction may move a gaze.
  static constexpr double kCalCurveGain = 0.9, kCalCurveMin = 0.15, kCalMaxShift = 25;
  static constexpr double kCalSmooth[5] = {1, 4, 16, 64, 256};
  vr::VROverlayHandle_t target = vr::k_ulOverlayHandleInvalid, cursor = vr::k_ulOverlayHandleInvalid;
  bool targetShown = false, cursorShown = false, targetDirty = true, cursorDirty = true;
  // A module held by the laser (unlocked): its controller, the offset from the laser's point to
  // the module's `at` (degrees), whether its trigger has been seen down, and since when. `held`:
  // just dropped, kept where it was put until the service's state agrees (or 3 s).
  Item *dragging = nullptr, *held = nullptr;
  vr::IVRSystem *vrSystem = nullptr;  // as update() was last given it
  vr::TrackedDeviceIndex_t dragDevice = vr::k_unTrackedDeviceIndexInvalid;
  float dragDX = 0, dragDY = 0;
  bool dragTrigger = false;
  // Where the module was before it was taken (put back if it was only pressed), and the laser's
  // point then: it moves once the laser has moved kDragStart degrees.
  struct Was { bool free = false; QString place; float x = 0, y = 0; } dragWas;
  float dragStartX = 0, dragStartY = 0;
  bool dragMoved = false, dragGrip = false;
  static constexpr float kDragStart = 1.5f;
  // The Visor's Panel: its surface, its picture's size (metres at a metre away), whether it shows,
  // its opacity as set, and whether its button is right of it.
  vr::VROverlayHandle_t panelView = vr::k_ulOverlayHandleInvalid;
  float panelW = 0, panelH = 0, panelAlpha = -1;
  bool panelShown = false, panelRight = true;
  QElapsedTimer dragSince, heldClock;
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
    if (!on && unlocked) setUnlocked(false);
    armed = on; sinceUsed.restart(); redraw = true;
    log(on ? "Visor interaction on" : "Visor interaction off");
    sendLine(QJsonObject{{"type", "visor"}, {"armed", armed}});
    if (cue) cue(on ? "tab" : "close");
    // Interaction off: the Panel folds back into its button.
    if (!on && panelOpen) openPanel(false);
  }
  // Shown by its Visible setting: always, while interaction is on, or on a look (or interaction).
  // Unlocked, every module shows so it can be moved.
  bool showing(const Item &i) const {
    return unlocked || (i.lookOnly ? armed || i.revealed : !i.armedOnly || armed);
  }
  // The Command Bar shows its own clock and battery: the cards stand in only while it is not shown.
  bool barWanted() const { return bar.on && barW > 0 && barH > 0 && showing(bar); }
  bool clockWanted() const { return clock.on && !barWanted() && showing(clock); }
  bool batteryWanted() const { return battery.on && !barWanted() && batteryPercent >= 0 && showing(battery); }
  // The button stays while its Panel is open (it closes it again).
  bool buttonWanted() const { return panel.on && (panelOpen || showing(panel)); }

  // A module's zone on the Visor's plane, a metre out (x right, y up): its own area there (where
  // it stands, or would when shown) grown by its zone's degrees, within the edges. False when the
  // module has no place in view now.
  bool zoneRect(const Item &item, float &x0, float &x1, float &y0, float &y1) const {
    for (const Slot &s : layout(true)) {
      if (s.item != &item) continue;
      // The surface faces the eyes: its corners, seen from the eye, on the plane.
      const float w = &item == &bar ? s.width : s.width * distance, h = &item == &bar ? s.height : s.height * distance;
      seen(column(s.pose, 3), w, h, x0, x1, y0, y1);
      const auto grow = [](float at, float degrees) { return std::tan(std::clamp(std::atan(at) + degrees * kDegree, -1.4f, 1.4f)); };
      x0 = std::max(-sideTan, grow(x0, -item.zoneL)); x1 = std::min(sideTan, grow(x1, item.zoneR));
      y0 = std::max(-bottomTan, grow(y0, -item.zoneD)); y1 = std::min(topTan, grow(y1, item.zoneU));
      return x0 < x1 && y0 < y1;
    }
    return false;
  }
  // Looking into a module's zone: some of a ring of `radius` degrees round the gaze is in it. `gx`,
  // `gy`: where the gaze meets the Visor's plane.
  bool lookingAt(const Item &item, float gx, float gy, float radius = 0) const {
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    if (!zoneRect(item, x0, x1, y0, y1)) return false;
    const float nx = std::clamp(gx, x0, x1), ny = std::clamp(gy, y0, y1);
    if (nx == gx && ny == gy) return true;
    // The angle from the gaze to the zone's nearest point, as the eye sees it.
    const float c = (gx * nx + gy * ny + 1) / (std::sqrt(gx * gx + gy * gy + 1) * std::sqrt(nx * nx + ny * ny + 1));
    return std::acos(std::clamp(c, -1.0f, 1.0f)) <= radius * kDegree;
  }
  // Each frame: the gaze in the Visor's frame (the headset's under hard follow; the eased view's
  // under soft), and which Look modules it reveals or lets go. `x`, `y`, `z`: the head's axes.
  void look(V3 x, V3 y, V3 z, qint64 dt) {
    const qint64 now = lookClock.elapsed();
    // Where the gaze meets the Visor's plane (none when it points away from it).
    const V3 vz = viewForward * -1.0f, vx = unit(cross(viewUp, vz)), vy = cross(vz, vx);
    if (cal.active) stepCalibration(x, y, z, vx, vy, vz);
    float gx = 0, gy = 0;
    bool seen = false;
    if (!gazeTracked) smoothed = false;
    else if (!smoothed || smoothMs <= 0 || std::hypot(gazeYaw - smoothYaw, gazePitch - smoothPitch) > kSnapDeg) {
      smoothYaw = gazeYaw; smoothPitch = gazePitch; smoothed = true;
    } else {
      const float k = 1.0f - std::exp(-float(dt) / smoothMs);
      smoothYaw += (gazeYaw - smoothYaw) * k; smoothPitch += (gazePitch - smoothPitch) * k;
    }
    if (gazeTracked) {
      // As the wearer's calibration corrects it.
      double cy = 0, cp = 0;
      correct(gazeFit, smoothYaw, smoothPitch, cy, cp);
      const float a = float(cy) / 57.29578f, b = float(cp) / 57.29578f;
      const V3 g = x * (std::sin(a) * std::cos(b)) + y * std::sin(b) + z * (-std::cos(a) * std::cos(b));
      const float lx = dot(g, vx), ly = dot(g, vy), lz = dot(g, vz);
      if (lz < -0.05f) { gx = lx / -lz; gy = ly / -lz; seen = true; }
    }
    gazeSeen = seen; gazeX = gx; gazeY = gy;
    for (Item *i : {&bar, &panel, &clock, &battery}) {
      if (!i->lookOnly) continue;
      // (While calibrating, a look reveals nothing: the wearer is looking at the targets.)
      const bool toward = seen && !cal.active && i->on && lookingAt(*i, gx, gy, ringDeg + (i->revealed ? kKeepDeg : 0));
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

  // Each frame while calibrating: where the target is from the headset, and, once it has waited,
  // the gaze read while it is looked at; then the next target, and after the last, the fit.
  void stepCalibration(V3 x, V3 y, V3 z, V3 vx, V3 vy, V3 vz) {
    if (cal.step >= int(cal.targets.size())) return;
    const std::array<float, 2> &t = cal.targets[cal.step];
    const V3 p = vx * t[0] + vy * t[1] - vz;
    const float hx = dot(p, x), hy = dot(p, y), hz = dot(p, z);
    cal.trueYaw = std::atan2(hx, -hz) * 57.29578f;
    cal.truePitch = std::atan2(hy, std::sqrt(hx * hx + hz * hz)) * 57.29578f;
    const qint64 settle = calSettleMs + (cal.step == 0 ? calIntroMs : 0), now = cal.clock.elapsed();
    const bool sampling = now >= settle;
    if (sampling != cal.sampling) { cal.sampling = sampling; targetDirty = true; }
    if (sampling && gazeTracked) cal.samples.push_back({gazeYaw, gazePitch, cal.trueYaw, cal.truePitch});
    if (now < settle + calSampleMs) return;
    // The middle of the readings: a blink or a glance away does not count. Eyes that wandered
    // over the target (the readings spread widely about their middle) leave it out.
    if (cal.samples.size() >= 8) {
      const auto median = [](std::vector<float> column) {
        std::nth_element(column.begin(), column.begin() + column.size() / 2, column.end());
        return column[column.size() / 2];
      };
      std::array<float, 4> point{};
      bool steady = true;
      for (int c = 0; c < 4; ++c) {
        std::vector<float> column;
        for (const auto &s : cal.samples) column.push_back(s[c]);
        point[c] = median(column);
        if (c < 2) {
          for (float &v : column) v = std::abs(v - point[c]);
          if (median(column) > kCalSpread) steady = false;
        }
      }
      if (steady) cal.points.push_back(point);
      else ++cal.unsteady;
    }
    cal.samples.clear(); cal.sampling = false; targetDirty = true;
    ++cal.step; cal.clock.restart();
    if (cal.step >= int(cal.targets.size())) finishCalibration();
    else report("running");
  }
  // The least-squares fit, over `points`, of where the targets were (column 2 + `of`) to the first
  // `n` terms of what was read (3: straight; 6: curved): true = out . terms(yaw, pitch).
  static bool fitGaze(const std::vector<std::array<float, 4>> &points, int of, int n, double out[kTerms]) {
    double m[kTerms][kTerms + 1] = {};
    for (const auto &p : points) {
      const auto t = terms(p[0], p[1]);
      for (int i = 0; i < n; ++i) {
        m[i][n] += t[size_t(i)] * p[2 + of];
        for (int j = 0; j < n; ++j) m[i][j] += t[size_t(i)] * t[size_t(j)];
      }
    }
    // Gaussian elimination with partial pivoting (in double: the square terms run to ~1000).
    for (int c = 0; c < n; ++c) {
      int pivot = c;
      for (int r = c + 1; r < n; ++r) if (std::abs(m[r][c]) > std::abs(m[pivot][c])) pivot = r;
      if (std::abs(m[pivot][c]) < 1e-9) return false;
      if (pivot != c) for (int k = 0; k <= n; ++k) std::swap(m[c][k], m[pivot][k]);
      for (int r = 0; r < n; ++r) {
        if (r == c) continue;
        const double f = m[r][c] / m[c][c];
        for (int k = c; k <= n; ++k) m[r][k] -= f * m[c][k];
      }
    }
    for (int i = 0; i < kTerms; ++i) out[i] = i < n ? m[i][n] / m[i][i] : 0.0;
    return true;
  }
  // How far off a fit (`smooth`; below 0: straight) is on targets it has not seen: each left out in
  // turn, fitted from the rest. -1 when it cannot be fitted.
  double heldOutError(double smooth) const {
    const auto &all = cal.points;
    if (int(all.size()) < (smooth < 0 ? 6 : kCalSplinePoints)) return -1;
    double sum = 0;
    for (size_t k = 0; k < all.size(); ++k) {
      std::vector<std::array<float, 4>> rest;
      for (size_t i = 0; i < all.size(); ++i) if (i != k) rest.push_back(all[i]);
      GazeFit fit;
      if (!fitWith(rest, smooth, fit)) return -1;
      double yaw = 0, pitch = 0;
      correct(fit, all[k][0], all[k][1], yaw, pitch);
      sum += std::hypot(yaw - all[k][2], pitch - all[k][3]);
    }
    return sum / double(all.size());
  }
  // A correction that only nudges: across the Visor (a little past its edges) it moves no gaze
  // more than kCalMaxShift degrees, and each axis keeps going the way the eyes do (scaled 0.4 to
  // 2.5 there, no more of the other axis than of its own).
  bool sane(const GazeFit &fit) const {
    const float side = std::atan(sideTan) / kDegree + 5, top = std::atan(topTan) / kDegree + 5;
    const float bottom = std::atan(bottomTan) / kDegree + 5;
    const double h = 0.5;
    for (int i = 0; i <= 10; ++i) for (int j = 0; j <= 10; ++j) {
      const double y = -side + 2 * side * i / 10.0, q = -bottom + (top + bottom) * j / 10.0;
      double cy = 0, cq = 0, ry = 0, rq = 0, uy = 0, uq = 0;
      correct(fit, y, q, cy, cq); correct(fit, y + h, q, ry, rq); correct(fit, y, q + h, uy, uq);
      if (!std::isfinite(cy) || !std::isfinite(cq)) return false;
      if (std::abs(cy - y) > kCalMaxShift || std::abs(cq - q) > kCalMaxShift) return false;
      // The slopes here: d(yaw)/d(yaw), d(yaw)/d(pitch), and the same for pitch.
      const double yy = (ry - cy) / h, yq = (uy - cy) / h, qy = (rq - cq) / h, qq = (uq - cq) / h;
      if (yy < 0.4 || yy > 2.5 || qq < 0.4 || qq > 2.5 || std::abs(yq) > 1 || std::abs(qy) > 1) return false;
    }
    return true;
  }
  void finishCalibration() {
    cal.active = false; targetDirty = true;
    const int n = int(cal.points.size()), of = int(cal.targets.size());
    if (n < kCalMinPoints) {
      QString why = QString("The eyes were read steadily at %1 of the %2 targets; at least %3 are needed")
                        .arg(n).arg(of).arg(kCalMinPoints);
      if (cal.unsteady) why += QString(" (%1 had the eyes wandering: look at the dot in each until it moves)").arg(cal.unsteady);
      report("failed", why);
      return;
    }
    // Saved to two places; fitted from what is saved, so the fit after a restart is this one.
    for (auto &p : cal.points) for (float &v : p) v = std::round(v * 100) / 100;
    // Straight, unless a spline (with the smoothing that best predicts targets left out) is clearly
    // closer on targets it has not seen.
    GazeFit straight, best;
    const double straightOff = fitStraight(cal.points, straight) && sane(straight) ? heldOutError(-1) : -1;
    double bestOff = -1, bestSmooth = -1;
    if (n >= kCalSplinePoints) {
      for (double smooth : kCalSmooth) {
        GazeFit fit;
        if (!fitSpline(cal.points, smooth, fit) || !sane(fit)) continue;
        const double off = heldOutError(smooth);
        if (off >= 0 && (bestOff < 0 || off < bestOff)) { bestOff = off; bestSmooth = smooth; best = fit; }
      }
    }
    const bool spline = bestOff >= 0 &&
                        (straightOff < 0 || (bestOff < straightOff * kCalCurveGain && straightOff - bestOff > kCalCurveMin));
    if (!spline && straightOff < 0) {
      report("failed", "The readings were too scattered to use: try again, looking at each target until it moves");
      return;
    }
    gazeFit = spline ? best : straight;
    double before = 0;
    for (const auto &p : cal.points) before += std::hypot(p[0] - p[2], p[1] - p[3]);
    before /= n;
    const double after = spline ? bestOff : straightOff;
    QJsonArray rows;
    for (const auto &p : cal.points) rows.append(QJsonArray{p[0], p[1], p[2], p[3]});
    QJsonObject saved{{"points", rows}, {"fit", spline ? "spline" : "straight"}};
    if (spline) saved["smooth"] = bestSmooth;
    const QJsonObject change{{"look", QJsonObject{{"calibration", saved}}}};
    sendLine(QJsonObject{{"type", "rpc"}, {"request", QJsonObject{{"id", kRpcId}, {"action", "set_visor"},
                                                               {"arg", QJsonObject{{"changes", change}}}}}});
    report("done", QString(), n, before, after, spline);
    checkClock.start();
    log(QString("Visor eye tracking calibrated (%1) from %2 of %3 targets: off by %4 degrees on average before, "
                "%5 after (on targets left out of the fit)")
          .arg(spline ? QString("spline, smoothing %1").arg(bestSmooth) : QString("straight")).arg(n).arg(of)
          .arg(before, 0, 'f', 1).arg(after, 0, 'f', 1));
  }
  void report(const QString &state, const QString &reason = QString(), int points = -1, double before = -1,
              double after = -1, bool curved = false) {
    QJsonObject o{{"state", state}, {"step", cal.step}, {"of", int(cal.targets.size())}};
    if (state == "done") o["curved"] = curved;
    if (!reason.isEmpty()) { o["reason"] = reason; log("Visor eye tracking calibration: " + reason); }
    if (points >= 0) o["points"] = points;
    if (before >= 0) { o["before"] = std::round(before * 10) / 10; o["after"] = std::round(after * 10) / 10; }
    sendLine(QJsonObject{{"type", "visor"}, {"calibration", o}});
  }
  // The calibration's target and the gaze's dot: small surfaces on the Visor's plane, facing the eye.
  void placeMarker(vr::VROverlayHandle_t h, float x, float y, float width) {
    if (h == vr::k_ulOverlayHandleInvalid) return;
    const vr::HmdMatrix34_t pose = faceEye(V3{x * distance, y * distance, -distance});
    overlay->SetOverlayWidthInMeters(h, width * distance);
    if (hard) overlay->SetOverlayTransformTrackedDeviceRelative(h, vr::k_unTrackedDeviceIndex_Hmd, &pose);
    else { const vr::HmdMatrix34_t at = world(pose); overlay->SetOverlayTransformAbsolute(h, vr::TrackingUniverseStanding, &at); }
  }
  void drawTarget() {
    const int px = 128;
    QImage image(px, px, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    // Waiting: a ring to find; being read: filled, so the eyes stay on it until it moves.
    QColor fill = colors[1]; fill.setAlphaF(cal.sampling ? 0.9f : 0.15f);
    p.setPen(QPen(colors[1], 10)); p.setBrush(fill);
    p.drawEllipse(QRectF(8, 8, px - 16, px - 16));
    p.setPen(Qt::NoPen); p.setBrush(Qt::white);
    p.drawEllipse(QPointF(px / 2.0, px / 2.0), 9, 9);
    p.end();
    upload(target, image);
  }
  // The gaze ring: a thin circle the size of the look ring, with a small dot at its middle (just
  // the dot when the ring is 0).
  void drawCursor() {
    const int px = ringDeg > 0.5f ? 256 : 64;
    QImage image(px, px, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    QColor tint = colors[2]; tint.setAlphaF(0.85f);
    if (ringDeg > 0.5f) {
      p.setPen(QPen(QColor(255, 255, 255, 140), 9)); p.setBrush(Qt::NoBrush);
      p.drawEllipse(QRectF(6, 6, px - 12, px - 12));
      p.setPen(QPen(tint, 5));
      p.drawEllipse(QRectF(6, 6, px - 12, px - 12));
      p.setPen(Qt::NoPen); p.setBrush(tint);
      p.drawEllipse(QPointF(px / 2.0, px / 2.0), 7, 7);
    } else {
      p.setPen(QPen(QColor(255, 255, 255, 220), 5)); p.setBrush(tint);
      p.drawEllipse(QRectF(6, 6, px - 12, px - 12));
    }
    p.end();
    upload(cursor, image);
  }
  // Metres across, a metre out: the ring's diameter (as the eye sees it), or the dot's.
  float cursorWidth() const { return ringDeg > 0.5f ? 2 * std::tan(ringDeg * kDegree) : 0.022f; }
  void updateMarkers() {
    const bool wantTarget = cal.active && cal.step < int(cal.targets.size());
    if (wantTarget) {
      if (targetDirty) { targetDirty = false; drawTarget(); }
      placeMarker(target, cal.targets[cal.step][0], cal.targets[cal.step][1], 0.05f);
    }
    show(target, wantTarget, targetShown);
    // Where the Visor sees the wearer look, with their calibration: always, or while unlocked
    // (`look.ring_show`), and for a few seconds after a calibration.
    const bool checking = checkClock.isValid() && checkClock.elapsed() < kCheckMs;
    if (!checking && checkClock.isValid()) checkClock.invalidate();
    const bool wantCursor = (ringShow == 2 || (ringShow == 1 && unlocked) || checking) && !cal.active && gazeSeen;
    if (wantCursor) {
      if (cursorDirty) { cursorDirty = false; drawCursor(); }
      placeMarker(cursor, gazeX, gazeY, cursorWidth());
    }
    show(cursor, wantCursor, cursorShown);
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
  // A module's size: metres across and high at a metre away (as large in view at any distance).
  void size(const Item &i, float &w, float &h) const {
    if (&i == &bar) { w = barW > 0 ? barW : 0.30f; h = barH > 0 ? barH : 0.05f; }
    else if (&i == &panel) { w = 0.07f; h = 0.07f; }
    else if (&i == &clock) { w = 0.12f; h = 0.048f; }
    else { w = 0.10f; h = 0.048f; }
  }
  // `x`, `y` (degrees) kept so a free module of that size stays inside the edges. The Command
  // Bar's point is its held edge: its top above the middle of the view, its bottom below.
  void clampAt(const Item &i, float w, float h, float x, float y, float &outX, float &outY) const {
    const float side = std::atan(sideTan) / kDegree, top = std::atan(topTan) / kDegree;
    const float bottom = std::atan(bottomTan) / kDegree;
    const float hw = std::atan(w / 2) / kDegree, hh = std::atan(h / 2) / kDegree;
    outX = std::clamp(x, -std::max(0.0f, side - hw), std::max(0.0f, side - hw));
    outY = &i == &bar ? std::clamp(y, -bottom, top)
                      : std::clamp(y, -std::max(0.0f, bottom - hh), std::max(0.0f, top - hh));
  }
  // Where a free module's centre stands, on the Visor's plane (headset coordinates).
  V3 freeLocal(const Item &i, float w, float h) const {
    float x = 0, y = 0;
    clampAt(i, w, h, i.atX, i.atY, x, y);
    V3 at{std::tan(x * kDegree) * distance, std::tan(y * kDegree) * distance, -distance};
    if (&i == &bar) at.y += (y >= 0 ? -0.5f : 0.5f) * h * distance;  // held by that edge
    return at;
  }
  // Where a module is now, as a free `at` (degrees): from its place in the layout when shown.
  void currentAt(const Item &item, float &x, float &y) const {
    for (const Slot &s : layout()) {
      if (s.item != &item) continue;
      const float px = s.pose.m[0][3], py = s.pose.m[1][3];
      x = std::atan2(px, distance) / kDegree;
      // The Bar's slot height is metres already; its point is its held edge.
      y = std::atan2(&item == &bar ? py + (py >= 0 ? 0.5f : -0.5f) * s.height : py, distance) / kDegree;
      return;
    }
  }
  static QString nameOf(const Item *i, const Visor &v) {
    return i == &v.bar ? "bar" : i == &v.panel ? "panel" : i == &v.clock ? "clock" : "battery";
  }
  QString nameOf(const Item *i) const { return nameOf(i, *this); }
  // The controller the laser came from (else the dashboard's, else either hand).
  vr::TrackedDeviceIndex_t controllerFor(vr::TrackedDeviceIndex_t device) const {
    vr::IVRSystem *system = vrSystem;
    if (!system) return vr::k_unTrackedDeviceIndexInvalid;
    const auto controller = [&](vr::TrackedDeviceIndex_t d) {
      return d < vr::k_unMaxTrackedDeviceCount && system->GetTrackedDeviceClass(d) == vr::TrackedDeviceClass_Controller;
    };
    if (controller(device)) return device;
    if (controller(overlay->GetPrimaryDashboardDevice())) return overlay->GetPrimaryDashboardDevice();
    for (auto role : {vr::TrackedControllerRole_RightHand, vr::TrackedControllerRole_LeftHand}) {
      const auto d = system->GetTrackedDeviceIndexForControllerRole(role);
      if (controller(d)) return d;
    }
    return vr::k_unTrackedDeviceIndexInvalid;
  }
  // Whether the controller's trigger is down (false when its state cannot be read).
  bool triggerDown(vr::TrackedDeviceIndex_t device, bool &down) const {
    vr::VRControllerState_t state{};
    vr::IVRSystem *system = vrSystem;
    if (!system || !system->GetControllerState(device, &state, sizeof(state))) return false;
    down = state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger);
    return true;
  }
  // Where the controller's laser meets the Visor's plane, degrees from the middle of the view.
  bool laserAt(vr::TrackedDeviceIndex_t device, float &x, float &y) const {
    vr::TrackedDevicePose_t pose{};
    vr::IVRSystem *system = vrSystem;
    if (!system) return false;
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount];
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, poses, vr::k_unMaxTrackedDeviceCount);
    if (device >= vr::k_unMaxTrackedDeviceCount || !poses[device].bPoseIsValid) return false;
    pose = poses[device];
    const V3 vz = viewForward * -1.0f, vx = unit(cross(viewUp, vz)), vy = cross(vz, vx);
    const V3 from = column(pose.mDeviceToAbsoluteTracking, 3) - viewAt;
    const V3 toward = column(pose.mDeviceToAbsoluteTracking, 2) * -1.0f;
    const V3 o{dot(from, vx), dot(from, vy), dot(from, vz)}, d{dot(toward, vx), dot(toward, vy), dot(toward, vz)};
    if (d.z > -0.05f) return false;  // pointing away from the Visor
    const float t = (-distance - o.z) / d.z;
    if (t <= 0) return false;
    x = std::atan2(o.x + d.x * t, distance) / kDegree;
    y = std::atan2(o.y + d.y * t, distance) / kDegree;
    return true;
  }
  // Each frame while a module is held: it follows the laser; letting the trigger go (or 4 s with
  // no trigger seen) drops it there.
  void stepDrag() {
    if (!dragging) return;
    bool down = false;
    const bool known = triggerDown(dragDevice, down);
    if (known && down) dragTrigger = true;
    if (known && !down && dragTrigger) { finishDrag(); return; }
    if (!dragTrigger && dragSince.elapsed() > 4000) { finishDrag(false); return; }
    float x = 0, y = 0, w = 0, h = 0;
    if (!laserAt(dragDevice, x, y)) return;
    if (!dragMoved) {
      if (std::hypot(x - dragStartX, y - dragStartY) < kDragStart) return;
      dragMoved = true;
    }
    size(*dragging, w, h);
    clampAt(*dragging, w, h, x + dragDX, y + dragDY, dragging->atX, dragging->atY);
    used();
  }
  // Dropped: saved through the service (set_visor), and kept here until the state says so. Let go
  // without moving, it stays where it was and the press was a click (`click`: a real let-go, not
  // the wait for a trigger that was never seen): the button opens the Panel.
  void finishDrag(bool click = true) {
    Item *item = dragging;
    dragging = nullptr;
    if (!item) return;
    if (!dragMoved) {
      item->free = dragWas.free; item->place = dragWas.place; item->atX = dragWas.x; item->atY = dragWas.y;
      layoutKey.clear(); redraw = true;
      if (click && !dragGrip && item == &panel && armed) { openPanel(!panelOpen); buttonHover = false; }
      return;
    }
    // (In double: a float's tenth, widened, is not a tenth, and would be saved as 27.100000381.)
    const double x = std::round(double(item->atX) * 10) / 10, y = std::round(double(item->atY) * 10) / 10;
    item->atX = float(x); item->atY = float(y);
    held = item; heldClock.start();
    const QString name = nameOf(item);
    const QJsonObject at{{"x", x}, {"y", y}};
    const QJsonObject change{{"items", QJsonObject{{name, QJsonObject{{"place", "free"}, {"at", at}}}}}};
    sendLine(QJsonObject{{"type", "rpc"}, {"request", QJsonObject{{"id", kRpcId}, {"action", "set_visor"},
                                                               {"arg", QJsonObject{{"changes", change}}}}}});
    log(QString("Visor: the %1 placed at %2, %3 degrees").arg(name).arg(x).arg(y));
    layoutKey.clear();
  }
  // A pose at `local` (headset coordinates) turned to face the eyes.
  static vr::HmdMatrix34_t faceEye(V3 local) {
    const V3 z = unit(local * -1.0f);                  // toward the eye
    const V3 x = unit(cross(V3{0, 1, 0}, z));
    const V3 y = cross(z, x);
    return fromAxes(x, y, z, local);
  }
  // A surface w x h metres facing the eye from `local`: its extent as seen on the plane a metre
  // out (where the edges' frame is drawn).
  static void seen(V3 local, float w, float h, float &x0, float &x1, float &y0, float &y1) {
    const vr::HmdMatrix34_t m = faceEye(local);
    const V3 ax = column(m, 0), ay = column(m, 1);
    x0 = y0 = 1e9f; x1 = y1 = -1e9f;
    for (float i : {-0.5f, 0.5f}) for (float j : {-0.5f, 0.5f}) {
      const V3 c = local + ax * (w * i) + ay * (h * j);
      const float px = c.x / -c.z, py = c.y / -c.z;
      x0 = std::min(x0, px); x1 = std::max(x1, px); y0 = std::min(y0, py); y1 = std::max(y1, py);
    }
  }
  // How far to move, on the plane, for an extent to be on the edge it is held by (`sx`: -1 left,
  // 1 right; `sy`: -1 bottom, 1 top), or else just inside the edges.
  float onEdge(float lo, float hi, int s, float low, float high) const {
    return s > 0 ? high - hi : s < 0 ? -low - lo : hi > high ? high - hi : lo < -low ? -low - lo : 0.0f;
  }
  // Moved until what is seen of it is inside the edges (on the one it is held by): its corners,
  // turned to face the eye, are what the eye sees against the edges' frame.
  V3 fit(V3 local, float w, float h, int sx, int sy) const {
    for (int k = 0; k < 6; ++k) {
      float x0, x1, y0, y1;
      seen(local, w, h, x0, x1, y0, y1);
      const float dx = onEdge(x0, x1, sx, sideTan, sideTan), dy = onEdge(y0, y1, sy, bottomTan, topTan);
      if (std::abs(dx) < 1e-6f && std::abs(dy) < 1e-6f) break;
      local.x += dx * distance; local.y += dy * distance;
    }
    return local;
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
  // `zones`: where each module would stand if it showed (a Look module hidden now included).
  std::vector<Slot> layout(bool zones = false) const {
    std::vector<Slot> parts;
    const bool barThere = zones ? bar.on && barW > 0 && barH > 0 : barShown;
    if (zones ? panel.on : buttonShown) parts.push_back({button, 0.07f, 0.07f, &panel});
    if (zones ? clock.on && !barThere : clockShown) parts.push_back({clockCard, 0.12f, 0.048f, &clock});
    if (zones ? battery.on && !barThere : batteryShown) parts.push_back({batteryCard, 0.10f, 0.048f, &battery});
    std::vector<Slot> out;
    if (barThere) {
      // Held by its top edge at the top slot (it grows downward), by its bottom edge at the bottom.
      const float w = barW * distance, h = barH * distance;
      const float y = bar.place == "bottom" ? -inside(bottomTan, h) : inside(topTan, h);
      const V3 at = bar.free ? fit(freeLocal(bar, barW, barH), w, h, 0, 0)
                             : fit(V3{0, y, -distance}, w, h, 0, bar.place == "bottom" ? -1 : 1);
      out.push_back({barSurface, w, h, &bar, faceEye(at)});
    }
    // Free modules stand where they were put (inside the edges).
    for (Slot s : parts) {
      if (!s.item->free) continue;
      s.pose = faceEye(fit(freeLocal(*s.item, s.width, s.height), s.width * distance, s.height * distance, 0, 0));
      out.push_back(s);
    }
    for (const char *where : {"top-left", "top", "top-right", "left", "right", "bottom-left", "bottom", "bottom-right"}) {
      const QString w = where;
      std::vector<Slot> row;
      for (const Slot &s : parts) if (!s.item->free && s.item->place == w) row.push_back(s);
      if (row.empty()) continue;
      // The row's outer end on the side edge (at the middle, centred); each card's outer edge on
      // the top or bottom edge (at the sides, level with the middle).
      const float gap = 0.015f;
      float total = -gap;
      for (const Slot &s : row) total += s.width + gap;
      const float side = w.endsWith("right") ? 1.0f : w.endsWith("left") ? -1.0f : 0.0f;
      const float middle = side * inside(sideTan, total * distance);
      float cursor = middle / distance - total / 2;
      const int sy = w.startsWith("top") ? 1 : w.startsWith("bottom") ? -1 : 0;
      std::vector<V3> at;
      for (const Slot &s : row) {
        const float h = s.height * distance;
        const float y = sy > 0 ? inside(topTan, h) : sy < 0 ? -inside(bottomTan, h) : 0.0f;
        at.push_back({(cursor + s.width / 2) * distance, y, -distance});
        cursor += s.width + gap;
      }
      // Then as the eye sees them: the row's outer end on the side edge, each card on the top or
      // bottom edge (turned to face the eye, a card's far corner reaches further than its middle).
      for (int k = 0; k < 6; ++k) {
        // Side by side as seen, the gap between them (as seen at a metre) kept.
        for (size_t n = 1; n < row.size(); ++n) {
          float a0, a1, b0, b1, c0, c1, d0, d1;
          seen(at[n - 1], row[n - 1].width * distance, row[n - 1].height * distance, a0, a1, b0, b1);
          seen(at[n], row[n].width * distance, row[n].height * distance, c0, c1, d0, d1);
          at[n].x += (std::tan(std::atan(a1) + std::atan(gap)) - c0) * distance;
        }
        float lo = 1e9f, hi = -1e9f;
        for (size_t n = 0; n < row.size(); ++n) {
          float x0, x1, y0, y1;
          seen(at[n], row[n].width * distance, row[n].height * distance, x0, x1, y0, y1);
          lo = std::min(lo, x0); hi = std::max(hi, x1);
          at[n].y += onEdge(y0, y1, sy, bottomTan, topTan) * distance;
        }
        const float dx = onEdge(lo, hi, int(side), sideTan, sideTan);
        for (V3 &a : at) a.x += dx * distance;
      }
      for (size_t n = 0; n < row.size(); ++n) {
        Slot s = row[n];
        s.pose = faceEye(at[n]);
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
    for (const Slot &s : parts)
      key += QString(" %1:%2:%3:%4").arg(quintptr(s.handle)).arg(s.item->place).arg(s.pose.m[0][3], 0, 'f', 4).arg(s.pose.m[1][3], 0, 'f', 4);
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
    placePanel(parts, changed);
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
  // Where the Visor's Panel stands (headset coordinates) and how wide (metres), from its button's
  // slot: beside the button, toward the middle unless `expand.x` says left or right; its top level
  // with the button's (opening down), or its bottom (opening up: `expand.y`, or by itself when the
  // button is below the middle of the view); inside the edges, and made smaller if it would not fit
  // between the button and the edge it opens toward or between top and bottom.
  bool panelPlace(const std::vector<Slot> &parts, V3 &local, float &w, float &h, bool &right) const {
    if (panelW <= 0 || panelH <= 0) return false;
    const Slot *slot = nullptr;
    for (const Slot &s : parts) if (s.item == &panel) slot = &s;
    if (!slot) return false;
    const V3 b = column(slot->pose, 3);
    const float half = 0.035f * distance, gap = 0.012f * distance;
    // `right`: the button is right of the Panel (it opens to the left).
    right = panel.expandX == "left" ? true : panel.expandX == "right" ? false : b.x >= 0;
    const bool up = panel.expandY == "up" || (panel.expandY != "down" && b.y < -0.02f * distance);
    const float side = right ? 1.0f : -1.0f;
    w = panelW * distance; h = panelH * distance;
    const float roomW = std::max(0.05f, (side * b.x - half - gap + sideTan * distance) * 0.97f);
    const float roomH = (topTan + bottomTan) * distance * 0.95f;
    const float scale = std::min({1.0f, roomW / w, roomH / h});
    w *= scale; h *= scale;
    local = fit(V3{b.x - side * (half + gap + w / 2), up ? b.y - half + h / 2 : b.y + half - h / 2, -distance}, w, h, 0, 0);
    return true;
  }
  void placePanel(const std::vector<Slot> &parts, bool changed) {
    V3 local{}; float w = 0, h = 0; bool right = true;
    const bool want = enabled && panelOpen && buttonShown && panelPlace(parts, local, w, h, right);
    if (want) {
      if (right != panelRight) panelRight = right;
      const vr::HmdMatrix34_t pose = faceEye(local);
      if (std::abs(panelAlpha - panel.opacity) > 0.001f) { panelAlpha = panel.opacity; overlay->SetOverlayAlpha(panelView, panelAlpha); }
      if (changed || !panelShown) {
        overlay->SetOverlayWidthInMeters(panelView, w);
        if (hard) overlay->SetOverlayTransformTrackedDeviceRelative(panelView, vr::k_unTrackedDeviceIndex_Hmd, &pose);
      }
      if (!hard) { const vr::HmdMatrix34_t at = world(pose); overlay->SetOverlayTransformAbsolute(panelView, vr::TrackingUniverseStanding, &at); }
    }
    show(panelView, want, panelShown);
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
    show(target, false, targetShown); show(cursor, false, cursorShown);
    show(panelView, false, panelShown);
    haveFrame = false;
  }
  // A picture onto a surface: through `texture` when the owner has one (two images handed over in
  // turn, so a repaint never shows the scene behind for a frame, as SetOverlayRaw does: the hold's
  // ring flashed as it filled), else raw.
  void upload(vr::VROverlayHandle_t h, QImage &image) {
    if (h == vr::k_ulOverlayHandleInvalid) return;
    if (texture && texture(h, image)) return;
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
      // Its Panel open: the ring filled faintly, so it reads as the Panel's (pressed again, it closes).
      p.setOpacity(1);
      QColor fill = colors[1]; fill.setAlphaF(panelOpen ? 0.3f : 0.0f);
      p.setPen(QPen(colors[1], panelOpen ? 9 : 6)); p.setBrush(fill);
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
    // The Look modules' zones, faintly: the frame covers the plane from edge to edge.
    QColor zoneFill = colors[2]; zoneFill.setAlphaF(0.12f);
    QColor zoneLine = colors[2]; zoneLine.setAlphaF(0.6f);
    p.setPen(QPen(zoneLine, line * 0.8f, Qt::DashLine)); p.setBrush(zoneFill);
    for (const Item *i : {&bar, &panel, &clock, &battery}) {
      float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
      if (!i->on || !i->lookOnly || !zoneRect(*i, x0, x1, y0, y1)) continue;
      const auto px = [&](float x) { return (x + sideTan) / (2 * sideTan) * w; };
      const auto py = [&](float y) { return (topTan - y) / (topTan + bottomTan) * h; };
      p.drawRect(QRectF(QPointF(px(x0), py(y1)), QPointF(px(x1), py(y0))));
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
  // SteamVR's laser on the Panel's button: a click opens the Panel on the Visor. Unlocked, a
  // press on the button or a card takes it to move instead.
  void poll() {
    const std::pair<vr::VROverlayHandle_t, Item *> surfaces[] = {{button, &panel}, {clockCard, &clock}, {batteryCard, &battery}};
    for (const auto &[surface, item] : surfaces) {
      if (surface == vr::k_ulOverlayHandleInvalid) continue;
      vr::VREvent_t event;
      while (overlay->PollNextOverlayEvent(surface, &event, sizeof(event))) {
        if (gate) gate->note(surface, event);
        const bool left = event.data.mouse.button == vr::VRMouseButton_Left;
        switch (event.eventType) {
          case vr::VREvent_FocusEnter: if (surface == button && !buttonHover) { buttonHover = true; drawButton(); } break;
          case vr::VREvent_FocusLeave: if (surface == button && buttonHover) { buttonHover = false; drawButton(); } break;
          case vr::VREvent_MouseButtonDown:
            if (unlocked && left) beginDrag(*item, event.trackedDeviceIndex);
            break;
          case vr::VREvent_MouseButtonUp:
            if (!left) break;
            if (dragging == item) { finishDrag(); break; }
            if (surface != button || !armed || unlocked) break;
            used();
            openPanel(!panelOpen); buttonHover = false;
            break;
          default: break;
        }
      }
    }
    // The button hides while the Panel is open, and comes back when it closes.
    if (buttonWanted() != buttonShown || barWanted() != barShown) redraw = true;
  }

 public:
  LaserGate *gate = nullptr;
};

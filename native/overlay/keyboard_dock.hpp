// KeyboardDock: where SteamVR's keyboard opens, the slim bar under it, and moving it (Move mode).
// Part of frame_overlay.cpp, included after its anonymous namespace at this point: one translation unit,
// so it uses what the file defines above it (and WristMenu). Not a standalone header.
#pragma once
// Every keyboard opens in the room, at one place kept relative to the way the wearer faces when
// it opens (KeyboardPlaces): a Bracer's Keyboard button, Steam's menus, games, a text box on the
// Panel. (Keyboards on a Bracer's arm were retired in beta.17: SteamVR hides the controllers from
// every other app while its keyboard shows, so an arm keyboard could only stay where the arm was
// when it opened, and Steam moved it to its own place for its text boxes anyway.)
//
// While a SteamVR keyboard shows, nothing can be carried by hand over it (the hands are hidden).
// Moving is a mode of its own: the keyboard closes and a stand-in takes its place, the laser picks
// it up (it follows the hand, turning with it) and lets it go - by letting go of the trigger after
// a drag, or a second click after a click - where it is. It can be moved again and again; Done
// under it ends the mode (FrameWork's keyboard opens again there). Started by the handle under a
// keyboard, or from Controls → Keyboard (no keyboard need be open). If Steam's own keyboard can't
// be closed, the stand-in says so and waits.
//
// Under a keyboard FrameWork placed (and still where FrameWork put it), a slim bar sized to it:
//   [pin] (FrameWork's own keyboard only: Keep Open) [handle] (Move)
// In Move mode the same bar, under the stand-in, is Done. At its lower-right corner, a resize grip
// drawn like the Panel's (two diagonal lines, lit in the accent while pointed at or held): hold
// it and move the laser to size the keyboard, its top-left corner staying put; let go and that size
// is saved (Controls → Keyboard → Size). The hands are hidden while the keyboard shows, so the
// drag follows the laser on a large unseen surface laid over it while the grip is held.

// A room place: relative to the head, levelled (ahead, to the right, up, in metres; tilt, turn and
// roll in degrees, as a Bracer's places turn). Default: half a metre ahead, low, tilted up.
struct KeyboardRoom {
  float ahead = 0.5f, right = 0.0f, up = -0.42f, tilt = -35.0f, turn = 0.0f, roll = 0.0f;
  struct Limit { const char *key; float KeyboardRoom::*field; float low, high; };
  static constexpr Limit kLimits[] = {{"ahead", &KeyboardRoom::ahead, 0.15f, 1.5f}, {"right", &KeyboardRoom::right, -1.0f, 1.0f},
                                      {"up", &KeyboardRoom::up, -1.2f, 0.6f}, {"tilt", &KeyboardRoom::tilt, -90.0f, 90.0f},
                                      {"turn", &KeyboardRoom::turn, -90.0f, 90.0f}, {"roll", &KeyboardRoom::roll, -180.0f, 180.0f}};
  // The head's level frame: right and back (the way it faces, flattened).
  static bool level(const vr::HmdMatrix34_t &head, V3 &r, V3 &b) {
    V3 forward = column(head, 2) * -1.0f; forward.y = 0;
    if (length(forward) < 0.1f) return false;
    b = unit(forward) * -1.0f; r = cross(V3{0, 1, 0}, b);
    return true;
  }
  std::optional<vr::HmdMatrix34_t> pose(const vr::HmdMatrix34_t &head) const {
    V3 r, b; if (!level(head, r, b)) return std::nullopt;
    const V3 u{0, 1, 0};
    V3 x = r, y = u, z = b;
    turnAxes(y, z, tilt); turnAxes(z, x, turn); turnAxes(x, y, roll);
    return fromAxes(x, y, z, column(head, 3) - b * ahead + r * right + u * up);
  }
  bool set(const vr::HmdMatrix34_t &world, const vr::HmdMatrix34_t &head) {
    V3 r, b; if (!level(head, r, b)) return false;
    float a, t, c;
    axesToTurns(column(world, 0), column(world, 1), column(world, 2), r, V3{0, 1, 0}, b, a, t, c);
    const V3 rel = column(world, 3) - column(head, 3);
    tilt = std::clamp(a, -90.0f, 90.0f); turn = std::clamp(t, -90.0f, 90.0f); roll = wrapDegrees(c);
    ahead = std::clamp(-dot(rel, b), 0.15f, 1.5f); right = std::clamp(dot(rel, r), -1.0f, 1.0f); up = std::clamp(rel.y, -1.2f, 0.6f);
    return true;
  }
  void write(QJsonObject &o) const { for (const Limit &l : kLimits) o[l.key] = double(this->*l.field); }
  bool load(const QJsonObject &o) {
    bool any = false;
    for (const Limit &l : kLimits) {
      const double v = o.value(l.key).toDouble(std::nan(""));
      if (std::isfinite(v) && v >= l.low && v <= l.high) { this->*l.field = float(v); any = true; }
    }
    return any;
  }
};

// The keyboard's room place, the same for every opener (0 the left Bracer's button, 1 the right
// one's, 2 anything else: "steam"). Saved with the panel placement as the room place's keys
// (older saves' per-opener arms and rooms are ignored: Steam's room place is the one kept).
struct KeyboardPlaces {
  static constexpr int kOther = 2;
  KeyboardRoom place{};
  const KeyboardRoom &room(int) const { return place; }
  bool setRoom(const vr::HmdMatrix34_t &world, const vr::HmdMatrix34_t &head) {
    KeyboardRoom next = place;
    if (!next.set(world, head)) return false;
    place = next;
    return true;
  }
  QJsonObject json() const { QJsonObject o; place.write(o); return o; }
  void load(const QJsonObject &o) { place.load(o); }
};

class KeyboardDock {
 public:
  KeyboardDock(vr::IVROverlay *overlay, WristMenu &primary, WristMenu &secondary)
      : overlay(overlay), arms{&primary, &secondary} {
    bar = make("framework.keyboard.bar", "FrameWork Keyboard Bar", 30);
    stand = make("framework.keyboard.stand", "FrameWork Keyboard Stand-in", 30);
    grip = make("framework.keyboard.grip", "FrameWork Keyboard Resize", 31);
    sizing = make("framework.keyboard.sizing", "FrameWork Keyboard Resizing", 32);
    for (vr::VROverlayHandle_t surface : {bar, stand, grip, sizing})
      if (surface != vr::k_ulOverlayHandleInvalid) overlay->SetOverlayInputMethod(surface, vr::VROverlayInputMethod_Mouse);
    clock.start();
  }
  // FrameWork's keyboard: closed for Move, opened again after it (Keep Open restored).
  std::function<void()> closeKeyboard, openKeyboard;
  std::function<void(bool)> keptChanged;
  // A place changed (to be saved).
  std::function<void()> saved;
  // The resize grip: the keyboard shown `width` wide at `pose` now, and its size (% of Steam's own)
  // let go at.
  std::function<void(float, const vr::HmdMatrix34_t &)> resizeTo;
  std::function<void(int)> resizeDone;
  LaserGate *gate = nullptr;
  KeyboardPlaces places;
  // Where the keyboard last was in the room while it showed, and whether the next open is
  // FrameWork's keyboard opening again (kept open, or after Move): it goes back there then.
  std::optional<vr::HmdMatrix34_t> lastRoom;
  bool again = false;
  // Steam's keyboard's own width, and the size it is shown at (Controls → Keyboard: % of that).
  float roomWidth = 0, scale = 1.0f;
  // Where `opener`'s keyboard goes in the room now (from the way the wearer faces).
  std::optional<vr::HmdMatrix34_t> roomPose(int opener) const {
    vr::TrackedDevicePose_t head{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, &head, 1);
    if (!head.bPoseIsValid) return std::nullopt;
    return places.room(opener).pose(head.mDeviceToAbsoluteTracking);
  }
  static int openerOf(const WristMenu &arm) { return arm.side() == "right" ? 1 : 0; }
  void setColors(QColor face, QColor accent, QColor blue, QColor soft) {
    if (face == colors[0] && accent == colors[1] && blue == colors[2] && soft == colors[3]) return;
    colors[0] = face; colors[1] = accent; colors[2] = blue; colors[3] = soft; barDrawn = -1; standDrawn.clear(); gripDrawn = -1;
  }
  bool busy() const { return moving; }
  bool resizingNow() const { return resizing; }
  void laserSurfaces(std::vector<LaserGate::Surface> &out) const {
    if (barShown) out.push_back({bar, "the keyboard's bar"});
    if (gripShown) out.push_back({grip, "the keyboard's resize grip"});
    if (sizingShown) out.push_back({sizing, "the keyboard's resize"});
    if (standShown && standLive) out.push_back({stand, "the keyboard's stand-in"});
  }
  bool keep() const { return arms[0]->settings.keyboardKeep || arms[1]->settings.keyboardKeep; }
  // Move mode for the keyboard `opener` opens (its stand-in where that keyboard goes); `reopen`:
  // FrameWork's keyboard opens again at Done.
  void move(int opener, bool reopen) {
    if (resizing) endResize("Move");
    if (moving) finish(false);
    moveOpener = std::clamp(opener, 0, 2); reopenAfter = reopen && openKeyboard;
    // In the room it starts where the keyboard is, if one shows there now.
    const bool up = keyboard != vr::k_ulOverlayHandleInvalid && overlay->IsOverlayVisible(keyboard);
    const Placement now = up ? placementOf(keyboard) : Placement{};
    if (closeKeyboard) closeKeyboard();
    if (up) overlay->HideKeyboard();
    const auto place = now.valid && now.device >= vr::k_unMaxTrackedDeviceCount ? std::optional<vr::HmdMatrix34_t>(now.at) : roomPose(moveOpener);
    if (!place) { log("Keyboard: Move needs the headset's place"); return; }
    standRoom = *place;
    moving = true; dragging = false; lastUse = clock.elapsed();
    log(QString("Keyboard: Move (%1)").arg(title()));
  }
  // Leaves Move mode (a keyboard opening, the Bracer's button).
  void cancel() { if (moving) finish(false); }
  // Each frame. `keyboardNow`: Steam's keyboard overlay; `own`: FrameWork's keyboard is the one
  // showing (it has the pin); `opener`: who opened the one showing; `placedHere`: it is where
  // FrameWork put it (the bar shows only then: not under a keyboard Steam moved itself).
  void update(vr::IVRSystem *system, vr::VROverlayHandle_t keyboardNow, bool own, int opener, bool placedHere) {
    if (!system) return;
    keyboard = keyboardNow;
    poses.fill({});
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, poses.data(), uint32_t(poses.size()));
    if (moving) { if (resizing) endResize("Move"); showGrip(false); arrange(system); return; }
    const bool visible = keyboard != vr::k_ulOverlayHandleInvalid && overlay->IsOverlayVisible(keyboard);
    Placement p = visible && placedHere ? placementOf(keyboard) : Placement{};
    float width = 0; if (p.valid) overlay->GetOverlayWidthInMeters(keyboard, &width);
    barMode = own ? Bar::PinMove : Bar::Move;
    if (p.valid && width > 0) { placeBar(p, width); placeGrip(p, width); }
    else { showBar(false); showGrip(false); if (resizing) endResize("the keyboard closed"); }
    pollGrip(system, p, width);
    hideStand();
    // Left over from Move: dropped, so a stale click can't pick the stand-in up next time.
    vr::VREvent_t e;
    while (stand != vr::k_ulOverlayHandleInvalid && overlay->PollNextOverlayEvent(stand, &e, sizeof e)) if (gate) gate->note(stand, e);
    pollBar(system, own, opener);
  }

 private:
  enum class Bar { PinMove, Move, Done };
  // The bar's image: square cells of kUnit pixels (the pin one, the handle or Done three).
  static constexpr int kUnit = 64;
  static constexpr float kGap = 0.006f;
  struct Placement { vr::TrackedDeviceIndex_t device = vr::k_unTrackedDeviceIndexInvalid; vr::HmdMatrix34_t at{}; bool valid = false; };

  vr::VROverlayHandle_t make(const char *key, const char *name, uint32_t order) {
    vr::VROverlayHandle_t h = vr::k_ulOverlayHandleInvalid;
    if (overlay->CreateOverlay(key, name, &h) != vr::VROverlayError_None) return vr::k_ulOverlayHandleInvalid;
    overlay->SetOverlayFlag(h, vr::VROverlayFlags_IsPremultiplied, true);
    overlay->SetOverlayFlag(h, vr::VROverlayFlags_VisibleInDashboard, true);
    overlay->SetOverlaySortOrder(h, order);
    return h;
  }
  static void log(const QString &text) { sendLine(QJsonObject{{"type", "log"}, {"text", text}}); }
  Placement placementOf(vr::VROverlayHandle_t k) const {
    Placement p;
    vr::VROverlayTransformType type = vr::VROverlayTransform_Invalid;
    if (overlay->GetOverlayTransformType(k, &type) != vr::VROverlayError_None) return p;
    if (type == vr::VROverlayTransform_TrackedDeviceRelative)
      p.valid = overlay->GetOverlayTransformTrackedDeviceRelative(k, &p.device, &p.at) == vr::VROverlayError_None;
    else if (type == vr::VROverlayTransform_Absolute) {
      vr::ETrackingUniverseOrigin origin = vr::TrackingUniverseStanding;
      p.valid = overlay->GetOverlayTransformAbsolute(k, &origin, &p.at) == vr::VROverlayError_None && origin == vr::TrackingUniverseStanding;
    }
    return p;
  }
  bool seen(vr::TrackedDeviceIndex_t d) const { return d < poses.size() && poses[d].bPoseIsValid && poses[d].bDeviceIsConnected; }
  vr::HmdMatrix34_t world(const Placement &p) const {
    return p.device < vr::k_unMaxTrackedDeviceCount ? compose(poses[p.device].mDeviceToAbsoluteTracking, p.at) : p.at;
  }
  void put(vr::VROverlayHandle_t h, const Placement &p) {
    if (p.device < vr::k_unMaxTrackedDeviceCount) overlay->SetOverlayTransformTrackedDeviceRelative(h, p.device, &p.at);
    else overlay->SetOverlayTransformAbsolute(h, vr::TrackingUniverseStanding, &p.at);
  }
  // The bar's height for a keyboard this wide: a twentieth of it, within reach of the laser.
  static float barHeight(float width) { return std::clamp(width * 0.05f, 0.014f, 0.03f); }
  float aspect() const { return arms[0]->keyboardShape(); }

  // ---- the bar: under the keyboard (or the stand-in), on whatever that is placed on ----
  void placeBar(const Placement &p, float width) {
    const float h = barHeight(width), units = barMode == Bar::PinMove ? 4.0f : 3.0f;
    const V3 x = column(p.at, 0), y = column(p.at, 1), z = column(p.at, 2);
    Placement b = p;
    b.at = fromAxes(x, y, z, column(p.at, 3) - y * (width * aspect() / 2 + h / 2 + kGap) + z * 0.003f);
    const float barW = h * units;
    if (!barPlaced || b.device != barDevice || std::memcmp(&b.at, &barPose, sizeof b.at) != 0 || barW != barWidth) {
      put(bar, b);
      overlay->SetOverlayWidthInMeters(bar, barW);
      barPose = b.at; barDevice = b.device; barWidth = barW; barPlaced = true;
    }
    const int look = (hovered + 1) * 8 + int(barMode) * 2 + (keep() ? 1 : 0);
    if (look != barDrawn) drawBar(look);
    showBar(true);
  }
  void showBar(bool want) {
    if (bar == vr::k_ulOverlayHandleInvalid || want == barShown) return;
    if (want) overlay->ShowOverlay(bar); else { overlay->HideOverlay(bar); hovered = -1; }
    barShown = want;
  }
  // 0 the pin, 1 the handle (or Done).
  int cellAt(float x) const { return barMode == Bar::PinMove && x < kUnit ? 0 : 1; }
  void pollBar(vr::IVRSystem *system, bool own, int opener) {
    vr::VREvent_t e;
    while (bar != vr::k_ulOverlayHandleInvalid && overlay->PollNextOverlayEvent(bar, &e, sizeof e)) {
      if (gate) gate->note(bar, e);
      if (!barShown) continue;
      const int cell = cellAt(e.data.mouse.x);
      if (e.eventType == vr::VREvent_MouseMove) hovered = cell;
      else if (e.eventType == vr::VREvent_FocusLeave) hovered = -1;
      else if (e.eventType == vr::VREvent_MouseButtonDown && e.data.mouse.button == vr::VRMouseButton_Left) {
        if (e.trackedDeviceIndex < vr::k_unMaxTrackedDeviceCount) system->TriggerHapticPulse(e.trackedDeviceIndex, 0, 1500);
        if (barMode == Bar::Done) { lastUse = clock.elapsed(); finish(reopenAfter); return; }
        if (cell == 0) {
          const bool on = !keep();
          for (WristMenu *arm : arms) arm->keepKeyboard(on);
          if (keptChanged) keptChanged(on);
          log(on ? "Keyboard: kept open" : "Keyboard: closes as usual");
        } else { move(opener, own); return; }
      }
    }
  }

  // ---- the resize grip ----
  // Its square: about 6% of the keyboard's width, centred just off its lower-right corner so the
  // lines sit on the corner's edge and most of it is beyond the keys.
  static float gripSize(float width) { return std::clamp(width * 0.06f, 0.025f, 0.045f); }
  void placeGrip(const Placement &p, float width) {
    if (grip == vr::k_ulOverlayHandleInvalid || p.device < vr::k_unMaxTrackedDeviceCount) { showGrip(false); return; }
    const float g = gripSize(width), h = width * aspect();
    const V3 x = column(p.at, 0), y = column(p.at, 1), z = column(p.at, 2);
    const V3 at = column(p.at, 3) + x * (width / 2) - y * (h / 2) + (x - y) * (g * 0.1f) + z * 0.004f;
    const vr::HmdMatrix34_t pose = fromAxes(x, y, z, at);
    if (!gripShown || std::memcmp(&pose, &gripPose, sizeof pose) != 0 || g != gripWidth) {
      overlay->SetOverlayTransformAbsolute(grip, vr::TrackingUniverseStanding, &pose);
      gripPose = pose; gripWidth = g;
      if (gripDrawn >= 0) overlay->SetOverlayWidthInMeters(grip, g);
    }
    const int look = gripHover || resizing ? 1 : 0;
    if (look != gripDrawn) drawGrip(look);
    showGrip(true);
  }
  void showGrip(bool want) {
    if (grip == vr::k_ulOverlayHandleInvalid || want == gripShown) return;
    if (want) overlay->ShowOverlay(grip); else { overlay->HideOverlay(grip); gripHover = false; }
    gripShown = want;
  }
  // Two diagonal lines in the square's lower right, as the Panel's corner (panel.html #fw-resize):
  // the inactive grey at 55%, or the accent with a glow while pointed at or held.
  void drawGrip(int look) {
    gripDrawn = look;
    QImage image(128, 128, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto lines = [&](QColor color, float width) {
      painter.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
      painter.drawLine(QPointF(53, 112), QPointF(112, 53));
      painter.drawLine(QPointF(79, 112), QPointF(112, 79));
    };
    if (look) { QColor glow = colors[1]; glow.setAlphaF(0.35); lines(glow, 18); lines(colors[1], 8); }
    else { QColor grey(170, 176, 188); grey.setAlphaF(0.55); lines(grey, 8); }
    painter.end();
    upload(grip, image, gripWidth);
  }
  void pollGrip(vr::IVRSystem *system, const Placement &p, float width) {
    vr::VREvent_t e;
    while (grip != vr::k_ulOverlayHandleInvalid && overlay->PollNextOverlayEvent(grip, &e, sizeof e)) {
      if (gate) gate->note(grip, e);
      if (e.eventType == vr::VREvent_MouseMove) gripHover = true;
      else if (e.eventType == vr::VREvent_FocusLeave) gripHover = false;
      else if (e.eventType == vr::VREvent_MouseButtonDown && e.data.mouse.button == vr::VRMouseButton_Left && !resizing && p.valid && width > 0)
        startResize(system, p, width, e.trackedDeviceIndex);
      else if (e.eventType == vr::VREvent_MouseButtonUp && resizing && clock.elapsed() - resizeFrom > 250) endResize("");
    }
    while (sizing != vr::k_ulOverlayHandleInvalid && overlay->PollNextOverlayEvent(sizing, &e, sizeof e)) {
      if (gate) gate->note(sizing, e);
      if (!resizing) continue;
      if (e.eventType == vr::VREvent_MouseMove) dragTo(e.data.mouse.x, e.data.mouse.y);
      else if ((e.eventType == vr::VREvent_MouseButtonUp || e.eventType == vr::VREvent_MouseButtonDown) &&
               e.data.mouse.button == vr::VRMouseButton_Left && clock.elapsed() - resizeFrom > 250) endResize("");
    }
    // Held without a let-go seen (the laser left it): kept as it is after 20 s.
    if (resizing && clock.elapsed() - resizeFrom > 20000) endResize("held 20 s");
  }
  static constexpr float kSizing = 1.6f;  // the unseen surface: metres across
  void startResize(vr::IVRSystem *system, const Placement &p, float width, vr::TrackedDeviceIndex_t by) {
    if (sizing == vr::k_ulOverlayHandleInvalid || roomWidth <= 0) return;
    const float h = width * aspect();
    sizeX = column(p.at, 0); sizeY = column(p.at, 1); sizeZ = column(p.at, 2);
    sizeCorner = column(p.at, 3) - sizeX * (width / 2) + sizeY * (h / 2);
    sizeAspect = aspect(); sizeStart = width; sizeOriginSet = false;
    // Centred on the grip, a little in front of the keyboard and the grip.
    sizeCentre = column(gripPose, 3) + sizeZ * 0.006f;
    const vr::HmdMatrix34_t pose = fromAxes(sizeX, sizeY, sizeZ, sizeCentre);
    if (!sizingDrawn) {
      QImage image(8, 8, QImage::Format_RGBA8888_Premultiplied); image.fill(Qt::transparent);
      upload(sizing, image, kSizing); sizingDrawn = true;
    }
    overlay->SetOverlayTransformAbsolute(sizing, vr::TrackingUniverseStanding, &pose);
    overlay->SetOverlayWidthInMeters(sizing, kSizing);
    // Its mouse places in metres (y from the bottom).
    const vr::HmdVector2_t metres{{kSizing, kSizing}};
    overlay->SetOverlayMouseScale(sizing, &metres);
    overlay->ShowOverlay(sizing); sizingShown = true;
    resizing = true; resizeFrom = clock.elapsed();
    if (by < vr::k_unMaxTrackedDeviceCount) system->TriggerHapticPulse(by, 0, 2000);
    drawGrip(1);
  }
  // The laser at (mx, my) on the unseen surface: the keyboard's lower-right corner moved as far as
  // the laser has from where the drag began (along the corner's diagonal: its shape is kept),
  // between half and twice Steam's own width.
  void dragTo(float mx, float my) {
    const V3 at = sizeCentre + sizeX * (mx - kSizing / 2) + sizeY * (my - kSizing / 2);
    if (!sizeOriginSet) { sizeOrigin = at; sizeOriginSet = true; }
    const V3 d = at - sizeOrigin;
    const float a = sizeAspect;
    float w = sizeStart + (dot(d, sizeX) - dot(d, sizeY) * a) / (1 + a * a);
    w = std::clamp(w, roomWidth * 0.5f, roomWidth * 2.0f);
    scale = w / roomWidth;
    const vr::HmdMatrix34_t pose = fromAxes(sizeX, sizeY, sizeZ, sizeCorner + sizeX * (w / 2) - sizeY * (w * a / 2));
    if (resizeTo) resizeTo(w, pose);
    lastRoom = pose;
  }
  void endResize(const QString &why) {
    resizing = false;
    if (sizingShown) { overlay->HideOverlay(sizing); sizingShown = false; }
    const int percent = int(std::lround(std::clamp(scale, 0.5f, 2.0f) * 100));
    scale = percent / 100.0f; gripDrawn = -1;
    log(QString("Keyboard: resized to %1%%2").arg(percent).arg(why.isEmpty() ? QString() : QString(" (%1)").arg(why)));
    if (resizeDone) resizeDone(percent);
  }

  // ---- Move mode ----
  QString title() const { return "keyboard"; }
  // Where the stand-in rests: in the room, at the keyboard's size.
  Placement restPlace(float &width) const {
    Placement p; p.valid = true; p.at = standRoom;
    width = (roomWidth > 0 ? roomWidth : 0.6f) * scale;
    return p;
  }
  vr::TrackedDeviceIndex_t otherHand(vr::IVRSystem *system) const {
    // The laser's hand when SteamVR didn't name it.
    const auto left = system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand);
    const auto right = system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_RightHand);
    return right < vr::k_unMaxTrackedDeviceCount ? right : left;
  }
  void arrange(vr::IVRSystem *system) {
    // A keyboard showing (Steam's, which FrameWork can't close) hides the hands: wait for it.
    const bool keyboardUp = keyboard != vr::k_ulOverlayHandleInvalid && overlay->IsOverlayVisible(keyboard);
    float width = 0;
    Placement rest = restPlace(width);
    if (dragging) {
      if (!seen(device)) { log("Keyboard: tracking lost while moved; put back"); dragging = false; }
      else held = compose(poses[device].mDeviceToAbsoluteTracking, grabRel);
    }
    Placement shown = rest;
    if (dragging) { shown.device = vr::k_unTrackedDeviceIndexInvalid; shown.at = held; width = dragWidth; }
    const QString hint = keyboardUp ? QString("Close the keyboard to move it")
                         : !dragging ? QString("Drag to move it") : QString("Let go: here");
    standLive = !keyboardUp;
    placeStand(shown, width, hint, false);
    if (dragging) showBar(false);
    else { barMode = Bar::Done; placeBar(rest, width); }
    // The stand-in: picked up by a press on it (the laser stays on it, as it follows the hand),
    // let go by letting go after a drag or by a second click after a click.
    vr::VREvent_t e;
    while (stand != vr::k_ulOverlayHandleInvalid && overlay->PollNextOverlayEvent(stand, &e, sizeof e)) {
      if (gate) gate->note(stand, e);
      const bool left = e.data.mouse.button == vr::VRMouseButton_Left;
      if (e.eventType == vr::VREvent_MouseButtonDown && left) {
        lastUse = clock.elapsed();
        if (dragging) { drop(system); continue; }
        if (keyboardUp) continue;
        vr::TrackedDeviceIndex_t by = e.trackedDeviceIndex;
        if (by >= vr::k_unMaxTrackedDeviceCount || by == vr::k_unTrackedDeviceIndex_Hmd) by = otherHand(system);
        if (!seen(by)) continue;
        device = by; dragging = true; dragWidth = width; pickedAt = clock.elapsed();
        held = world(rest); grabRel = compose(invertRigid(poses[device].mDeviceToAbsoluteTracking), held);
        system->TriggerHapticPulse(device, 0, 2000);
      } else if (e.eventType == vr::VREvent_MouseButtonUp && left && dragging && clock.elapsed() - pickedAt > 350) {
        drop(system);
      }
    }
    pollBar(system, false, moveOpener);
    if (moving && !dragging && clock.elapsed() - lastUse > 90000) { log("Keyboard: Move ended (unused for 90 s)"); finish(reopenAfter); }
  }
  void drop(vr::IVRSystem *system) {
    dragging = false;
    if (seen(vr::k_unTrackedDeviceIndex_Hmd) && places.setRoom(held, poses[vr::k_unTrackedDeviceIndex_Hmd].mDeviceToAbsoluteTracking)) {
      standRoom = held;
      if (roomWidth <= 0) roomWidth = dragWidth / std::max(scale, 0.1f);
      log("Keyboard: put in the room");
    }
    if (saved) saved();
    system->TriggerHapticPulse(device, 0, 3000);
  }
  void finish(bool reopen) {
    moving = dragging = false;
    hideStand(); showBar(false);
    log("Keyboard: Move done");
    if (reopen && openKeyboard) {
      lastRoom = standRoom;
      again = true; openKeyboard();
    }
  }
  void hideStand() { if (standShown) { overlay->HideOverlay(stand); standShown = false; } }
  void placeStand(const Placement &p, float width, const QString &hint, bool lit) {
    if (stand == vr::k_ulOverlayHandleInvalid) return;
    const QString look = QString("%1|%2|%3|%4|%5").arg(width, 0, 'f', 3).arg(hint).arg(lit).arg(aspect(), 0, 'f', 3).arg(standLive);
    if (look != standDrawn) drawStand(width, hint, lit, look);
    put(stand, p);
    if (!standShown) { overlay->ShowOverlay(stand); standShown = true; }
  }
  void upload(vr::VROverlayHandle_t surface, const QImage &image, float width) {
    overlay->SetOverlayRaw(surface, const_cast<uchar *>(image.constBits()), uint32_t(image.width()), uint32_t(image.height()), 4);
    overlay->SetOverlayWidthInMeters(surface, width);
    const vr::HmdVector2_t scale{{float(image.width()), float(image.height())}};
    overlay->SetOverlayMouseScale(surface, &scale);
  }
  // The stand-in: the keyboard's outline at its size with rows of keys, which keyboard it is, and
  // what to do. While a keyboard still shows it
  // is only an outline and its words, so that keyboard (and its hide key) can be seen through it.
  void drawStand(float width, const QString &hint, bool lit, const QString &look) {
    standDrawn = look;
    const int w = 640, h = std::max(96, int(std::lround(640 * aspect())));
    QImage image(w, h, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor back = colors[0]; back.setAlphaF(standLive ? 0.82 : 0.0);
    painter.setPen(QPen(lit ? colors[1] : colors[2], 7, lit ? Qt::SolidLine : Qt::DashLine));
    painter.setBrush(back);
    painter.drawRoundedRect(QRectF(5, 5, w - 10, h - 10), 22, 22);
    if (!standLive) {
      QColor pill = colors[0]; pill.setAlphaF(0.85);
      painter.setPen(Qt::NoPen); painter.setBrush(pill);
      painter.drawRoundedRect(QRectF(w * 0.12f, h * 0.05f, w * 0.76f, h * 0.34f), 18, 18);
    }
    painter.setPen(Qt::NoPen);
    QColor key = colors[3]; key.setAlphaF(0.5); painter.setBrush(key);
    const float top = h * 0.42f, rows = standLive ? 3 : 0, gap = 8, rowH = (h - top - 22 - gap * 2) / 3;
    for (int r = 0; r < rows; ++r) {
      const int count = r == 2 ? 1 : 10;
      const float inset = r == 2 ? w * 0.25f : 26 + r * 14, span = w - 2 * inset, kw = (span - gap * (count - 1)) / count;
      for (int k = 0; k < count; ++k) painter.drawRoundedRect(QRectF(inset + k * (kw + gap), top + r * (rowH + gap), kw, rowH), 7, 7);
    }
    QFont font = painter.font(); font.setBold(true); font.setPixelSize(std::clamp(int(h * 0.13f), 18, 40)); painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(QRectF(0, h * 0.06f, w, h * 0.18f), Qt::AlignCenter, title());
    font.setBold(false); font.setPixelSize(std::clamp(int(h * 0.11f), 16, 34)); painter.setFont(font);
    painter.setPen(lit ? colors[1] : QColor(220, 224, 232));
    painter.drawText(QRectF(0, h * 0.22f, w, h * 0.16f), Qt::AlignCenter, hint);
    painter.end();
    upload(stand, image, width);
  }
  // Pin | handle, the handle alone, or Done (a check).
  void drawBar(int look) {
    barDrawn = look;
    const int hover = look / 8 - 1; const Bar mode = Bar((look / 2) % 4); const bool kept = look & 1;
    const bool pin = mode == Bar::PinMove;
    const int units = pin ? 4 : 3, x0 = pin ? kUnit : 0;
    QImage image(kUnit * units, kUnit, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    if (pin) {
      painter.setPen(QPen(kept ? colors[1] : colors[2], 4));
      painter.setBrush(hover == 0 ? colors[3] : colors[0]);
      painter.drawRoundedRect(QRectF(4, 4, kUnit - 8, kUnit - 8), 14, 14);
      painter.setPen(QPen(Qt::white, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); painter.setBrush(kept ? QBrush(Qt::white) : Qt::NoBrush);
      painter.drawEllipse(QPointF(32, 24), 8, 8);
      painter.drawLine(QPointF(32, 33), QPointF(32, 50));
    }
    const bool done = mode == Bar::Done;
    painter.setPen(QPen(done ? colors[1] : colors[2], 4));
    painter.setBrush(hover == 1 ? colors[3] : colors[0]);
    painter.drawRoundedRect(QRectF(x0 + 4, 4, kUnit * 3 - 8, kUnit - 8), 26, 26);
    if (done) {
      QFont font = painter.font(); font.setBold(true); font.setPixelSize(30); painter.setFont(font);
      painter.setPen(Qt::white);
      painter.drawText(QRectF(x0, 0, kUnit * 3, kUnit), Qt::AlignCenter, "Done");
    } else {
      painter.setPen(Qt::NoPen); painter.setBrush(hover == 1 ? colors[1] : QColor(170, 176, 188));
      painter.drawRoundedRect(QRectF(x0 + kUnit * 0.6f, kUnit / 2.f - 7, kUnit * 1.8f, 14), 7, 7);
    }
    painter.end();
    upload(bar, image, barWidth);
  }

  vr::IVROverlay *overlay;
  std::array<WristMenu *, 2> arms;
  std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
  vr::VROverlayHandle_t bar = vr::k_ulOverlayHandleInvalid, stand = vr::k_ulOverlayHandleInvalid, keyboard = vr::k_ulOverlayHandleInvalid;
  vr::VROverlayHandle_t grip = vr::k_ulOverlayHandleInvalid, sizing = vr::k_ulOverlayHandleInvalid;
  bool gripShown = false, gripHover = false, sizingShown = false, sizingDrawn = false, resizing = false;
  int gripDrawn = -1;
  float gripWidth = 0.03f, sizeAspect = 0.36f, sizeStart = 0;
  bool sizeOriginSet = false;
  vr::HmdMatrix34_t gripPose{};
  V3 sizeX{1, 0, 0}, sizeY{0, 1, 0}, sizeZ{0, 0, 1}, sizeCorner{}, sizeCentre{}, sizeOrigin{};
  qint64 resizeFrom = 0;
  QColor colors[4] = {QColor(28, 31, 38), QColor(166, 117, 255), QColor(48, 185, 255), QColor(70, 76, 90)};
  Bar barMode = Bar::Move;
  bool barShown = false, barPlaced = false, standShown = false, standLive = true, moving = false, dragging = false, reopenAfter = false;
  int barDrawn = -1, hovered = -1, moveOpener = KeyboardPlaces::kOther;
  QString standDrawn;
  float barWidth = 0.06f, dragWidth = 0.4f;
  vr::HmdMatrix34_t barPose{}, grabRel{}, held{}, standRoom{};
  vr::TrackedDeviceIndex_t barDevice = vr::k_unTrackedDeviceIndexInvalid, device = vr::k_unTrackedDeviceIndexInvalid;
  QElapsedTimer clock; qint64 lastUse = 0, pickedAt = 0;
};

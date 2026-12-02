// KeyboardDock: the slim bar under SteamVR's keyboard, and moving the keyboard to a new place.
// Part of frame_overlay.cpp, included after its anonymous namespace at this point: one translation unit,
// so it uses what the file defines above it (and WristMenu). Not a standalone header.
#pragma once
// Where the keyboard opens depends on what opened it: a Bracer's Keyboard button opens FrameWork's
// keyboard on that arm (its place there: Fit → Keyboard), anything else (Steam's own UI, a game, a
// text field on the Panel) in the room, at the room place: in front of the wearer, as they face
// when it opens.
//
// Under the keyboard, wherever FrameWork placed it, a slim bar scaled to it takes the laser:
//   [pin] (FrameWork's own keyboard only: Keep Open) [handle]
// Clicking the handle moves the place it is in. While a SteamVR keyboard shows, SteamVR keeps the
// controllers' places from every other app (its keyboard privacy), so the handle closes it and the
// laser carries its outline instead (the hands are seen again once it is closed). The outline
// covers the bar's strip too, so the laser that clicked the handle stays on it, and follows the
// hand as it turns, so the keyboard can be turned too. A click on it (or a fresh trigger press,
// where SteamVR reports the trigger) puts it down: that is the new place - on the arm, kept
// relative to it; in the room, relative to the way the wearer faces. Then FrameWork's keyboard
// opens again there (Steam's own opens there the next time it is opened). Nothing is dropped by
// itself: after 30 s untouched it goes back.

// The room place: relative to the head, levelled (ahead, to the right, up, in metres; tilt, turn
// and roll in degrees, as a Bracer's places turn). Default: half a metre ahead, low, tilted up.
struct KeyboardRoomPlace {
  float ahead = 0.5f, right = 0.0f, up = -0.42f, tilt = -35.0f, turn = 0.0f, roll = 0.0f;
  struct Limit { const char *key; float KeyboardRoomPlace::*field; float low, high; };
  static constexpr Limit kLimits[] = {{"ahead", &KeyboardRoomPlace::ahead, 0.15f, 1.5f}, {"right", &KeyboardRoomPlace::right, -1.0f, 1.0f},
                                      {"up", &KeyboardRoomPlace::up, -1.2f, 0.6f}, {"tilt", &KeyboardRoomPlace::tilt, -90.0f, 90.0f},
                                      {"turn", &KeyboardRoomPlace::turn, -90.0f, 90.0f}, {"roll", &KeyboardRoomPlace::roll, -180.0f, 180.0f}};
  // The head's level frame: right and back (the way it faces, flattened).
  static bool level(const vr::HmdMatrix34_t &head, V3 &right, V3 &back) {
    V3 forward = column(head, 2) * -1.0f; forward.y = 0;
    if (length(forward) < 0.1f) return false;
    back = unit(forward) * -1.0f; right = cross(V3{0, 1, 0}, back);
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
  QJsonObject json() const {
    QJsonObject o;
    for (const Limit &l : kLimits) o[l.key] = double(this->*l.field);
    return o;
  }
  void load(const QJsonObject &o) {
    for (const Limit &l : kLimits) {
      const double v = o.value(l.key).toDouble(std::nan(""));
      if (std::isfinite(v) && v >= l.low && v <= l.high) this->*l.field = float(v);
    }
  }
};

class KeyboardDock {
 public:
  KeyboardDock(vr::IVROverlay *overlay, WristMenu &primary, WristMenu &secondary)
      : overlay(overlay), arms{&primary, &secondary} {
    bar = make("framework.keyboard.bar", "FrameWork Keyboard Bar", 30);
    ghost = make("framework.keyboard.ghost", "FrameWork Keyboard Outline", 30);
    for (vr::VROverlayHandle_t surface : {bar, ghost})
      if (surface != vr::k_ulOverlayHandleInvalid) overlay->SetOverlayInputMethod(surface, vr::VROverlayInputMethod_Mouse);
    clock.start();
  }
  // FrameWork's keyboard: closed for a move, opened again after it (Keep Open restored).
  std::function<void()> closeKeyboard, openKeyboard;
  std::function<void(bool)> keptChanged;
  // The room place changed (to be saved).
  std::function<void()> saved;
  LaserGate *gate = nullptr;
  KeyboardRoomPlace roomPlace;
  // Where the keyboard last was in the room while it showed (followed), and whether the next open
  // is FrameWork's keyboard opening again (kept open, or after a move): it goes back there then.
  std::optional<vr::HmdMatrix34_t> lastRoom;
  bool again = false;
  std::optional<vr::HmdMatrix34_t> roomPose() const {
    vr::TrackedDevicePose_t head{};
    vr::VRSystem()->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, &head, 1);
    if (!head.bPoseIsValid) return std::nullopt;
    return roomPlace.pose(head.mDeviceToAbsoluteTracking);
  }
  void setColors(QColor face, QColor accent, QColor blue, QColor soft) {
    if (face == colors[0] && accent == colors[1] && blue == colors[2] && soft == colors[3]) return;
    colors[0] = face; colors[1] = accent; colors[2] = blue; colors[3] = soft; barDrawn = ghostDrawn = -1;
  }
  bool busy() const { return stage != Stage::None; }
  void laserSurfaces(std::vector<LaserGate::Surface> &out) const {
    if (barShown) out.push_back({bar, "the keyboard's bar"});
    if (ghostShown) out.push_back({ghost, "the keyboard's outline"});
  }
  bool keep() const { return arms[0]->settings.keyboardKeep || arms[1]->settings.keyboardKeep; }
  // Each frame. `keyboard`: Steam's keyboard overlay; `own`: FrameWork's keyboard is the one
  // showing (it has the pin, and is opened again after a move); `home`: the arm it is on, or none
  // (in the room).
  void update(vr::IVRSystem *system, vr::VROverlayHandle_t keyboard, bool own, WristMenu *home) {
    if (!system) return;
    const bool visible = keyboard != vr::k_ulOverlayHandleInvalid && overlay->IsOverlayVisible(keyboard);
    poses.fill({});
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, poses.data(), uint32_t(poses.size()));
    if (stage == Stage::None) placeBar(keyboard, visible, own);
    else showBar(false);
    if (barShown) pollBar(system, keyboard, own, home);
    else drain(bar);
    if (stage == Stage::Waiting) waitForHands(system);
    if (stage == Stage::Carrying) carry(system);
    else drain(ghost);
  }

 private:
  enum class Stage { None, Waiting, Carrying };
  // The bar's image: square cells of kUnit pixels, one for the pin, three for the handle.
  static constexpr int kUnit = 64;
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
  Placement placementOf(vr::VROverlayHandle_t keyboard) const {
    Placement p;
    vr::VROverlayTransformType type = vr::VROverlayTransform_Invalid;
    if (overlay->GetOverlayTransformType(keyboard, &type) != vr::VROverlayError_None) return p;
    if (type == vr::VROverlayTransform_TrackedDeviceRelative)
      p.valid = overlay->GetOverlayTransformTrackedDeviceRelative(keyboard, &p.device, &p.at) == vr::VROverlayError_None;
    else if (type == vr::VROverlayTransform_Absolute) {
      vr::ETrackingUniverseOrigin origin = vr::TrackingUniverseStanding;
      p.valid = overlay->GetOverlayTransformAbsolute(keyboard, &origin, &p.at) == vr::VROverlayError_None &&
                origin == vr::TrackingUniverseStanding;
    }
    return p;
  }
  bool seen(vr::TrackedDeviceIndex_t d) const {
    return d < poses.size() && poses[d].bPoseIsValid && poses[d].bDeviceIsConnected;
  }
  // The bar's height for a keyboard this wide: a twentieth of it, within reach of the laser.
  static float barHeight(float width) { return std::clamp(width * 0.05f, 0.014f, 0.03f); }
  static constexpr float kGap = 0.006f;
  // The bar sits under the keyboard's middle, on whatever the keyboard is placed on (only where
  // FrameWork can read that: where it placed it).
  void placeBar(vr::VROverlayHandle_t keyboard, bool visible, bool own) {
    Placement p = visible ? placementOf(keyboard) : Placement{};
    float width = 0; if (p.valid) overlay->GetOverlayWidthInMeters(keyboard, &width);
    const bool want = p.valid && width > 0;
    if (want) {
      keyboardWidth = width; withPin = own;
      const float h = barHeight(width), units = own ? 4.0f : 3.0f;
      const V3 x = column(p.at, 0), y = column(p.at, 1), z = column(p.at, 2);
      const vr::HmdMatrix34_t m = fromAxes(x, y, z, column(p.at, 3) - y * (width * arms[0]->keyboardShape() / 2 + h / 2 + kGap) + z * 0.003f);
      const float barW = h * units;
      if (!barPlaced || p.device != barDevice || std::memcmp(&m, &barPose, sizeof m) != 0 || barW != barWidth) {
        if (p.device < vr::k_unMaxTrackedDeviceCount) overlay->SetOverlayTransformTrackedDeviceRelative(bar, p.device, &m);
        else overlay->SetOverlayTransformAbsolute(bar, vr::TrackingUniverseStanding, &m);
        overlay->SetOverlayWidthInMeters(bar, barW);
        barPose = m; barDevice = p.device; barWidth = barW; barPlaced = true;
      }
      const int look = (hovered + 1) * 4 + (own && keep() ? 2 : 0) + (own ? 1 : 0);
      if (look != barDrawn) drawBar(look);
    }
    showBar(want);
  }
  void showBar(bool want) {
    if (bar == vr::k_ulOverlayHandleInvalid || want == barShown) return;
    if (want) overlay->ShowOverlay(bar); else { overlay->HideOverlay(bar); hovered = -1; }
    barShown = want;
  }
  void drain(vr::VROverlayHandle_t surface) {
    vr::VREvent_t e;
    while (surface != vr::k_ulOverlayHandleInvalid && overlay->PollNextOverlayEvent(surface, &e, sizeof e)) if (gate) gate->note(surface, e);
  }
  // 0 the pin, 1 the handle.
  int cellAt(float x) const { return withPin && x < kUnit ? 0 : 1; }
  void pollBar(vr::IVRSystem *system, vr::VROverlayHandle_t keyboard, bool own, WristMenu *home) {
    vr::VREvent_t e;
    while (overlay->PollNextOverlayEvent(bar, &e, sizeof e)) {
      if (gate) gate->note(bar, e);
      const int cell = cellAt(e.data.mouse.x);
      if (e.eventType == vr::VREvent_MouseMove) hovered = cell;
      else if (e.eventType == vr::VREvent_FocusLeave) hovered = -1;
      else if (e.eventType == vr::VREvent_MouseButtonDown && e.data.mouse.button == vr::VRMouseButton_Left && stage == Stage::None) {
        if (cell == 0) {
          const bool on = !keep();
          for (WristMenu *arm : arms) arm->keepKeyboard(on);
          if (keptChanged) keptChanged(on);
          log(on ? "Keyboard: kept open" : "Keyboard: closes as usual");
        } else begin(system, keyboard, e.trackedDeviceIndex, own, home);
      }
    }
  }
  // Move: close the keyboard (Steam's own closes itself at the click) and wait for SteamVR to
  // show the hands again.
  void begin(vr::IVRSystem *system, vr::VROverlayHandle_t keyboard, vr::TrackedDeviceIndex_t by, bool own, WristMenu *home) {
    from = placementOf(keyboard);
    if (!from.valid || (own && !closeKeyboard)) return;
    movedOwn = own; movedHome = home;
    device = by; stage = Stage::Waiting; since = clock.elapsed();
    if (device < vr::k_unMaxTrackedDeviceCount) system->TriggerHapticPulse(device, 0, 1500);
    if (own) closeKeyboard();
    log(home ? QString("Keyboard: moving its place on the %1 Bracer").arg(home->side()) : QString("Keyboard: moving its place in the room"));
  }
  void waitForHands(vr::IVRSystem *system) {
    if (device >= vr::k_unMaxTrackedDeviceCount || device == vr::k_unTrackedDeviceIndex_Hmd) device = otherHand(system);
    const bool placeKnown = from.device >= vr::k_unMaxTrackedDeviceCount || seen(from.device);
    if (!placeKnown || !seen(device)) {
      if (clock.elapsed() - since > 1500) { log("Keyboard: the hands weren't seen again; left as it was"); finish(); }
      return;
    }
    const vr::HmdMatrix34_t world = from.device < vr::k_unMaxTrackedDeviceCount
                                        ? compose(poses[from.device].mDeviceToAbsoluteTracking, from.at) : from.at;
    // Carried rigidly, as the panels are by laser: it turns with the hand.
    held = world; grabRel = compose(invertRigid(poses[device].mDeviceToAbsoluteTracking), world);
    triggerUp = false; stage = Stage::Carrying; since = carryStart = clock.elapsed();
  }
  vr::TrackedDeviceIndex_t otherHand(vr::IVRSystem *system) const {
    // The laser's hand when SteamVR didn't name it: the one not wearing the keyboard.
    const auto left = system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand);
    const auto right = system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_RightHand);
    if (movedHome && movedHome->keyboardHand() == left) return right;
    if (movedHome && movedHome->keyboardHand() == right) return left;
    return right < vr::k_unMaxTrackedDeviceCount ? right : left;
  }
  void carry(vr::IVRSystem *system) {
    if (!seen(device)) {
      if (clock.elapsed() - since > 1500) { log("Keyboard: tracking lost while moved; put back"); finish(); }
      return;
    }
    since = clock.elapsed();
    held = compose(poses[device].mDeviceToAbsoluteTracking, grabRel);
    placeGhost(held);
    // Put down by a click on the outline, or by a new press of the trigger where SteamVR reports
    // it (seen let go first: the press on the handle may still be held).
    bool click = false;
    vr::VREvent_t e;
    while (overlay->PollNextOverlayEvent(ghost, &e, sizeof e)) {
      if (gate) gate->note(ghost, e);
      if (e.eventType == vr::VREvent_MouseButtonDown && e.data.mouse.button == vr::VRMouseButton_Left) click = true;
    }
    vr::VRControllerState_t state{};
    const auto physical = gate ? gate->physicalTrigger(device) : std::optional<bool>{};
    bool pressed = false;
    if (physical) pressed = *physical;
    else if (system->GetControllerState(device, &state, sizeof state))
      pressed = (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger)) != 0 || state.rAxis[1].x > 0.5f;
    const bool press = pressed && triggerUp;
    if (!pressed) triggerUp = true;
    if (clock.elapsed() - carryStart > 300 && (click || press)) drop(system);
    else if (clock.elapsed() - carryStart > 30000) { log("Keyboard: not put down in 30 s; put back"); finish(); }
  }
  void drop(vr::IVRSystem *system) {
    if (movedHome) {
      if (movedHome->armSeen()) movedHome->placeKeyboard(held);
      else log("Keyboard: the arm wasn't seen; its place there is unchanged");
    } else if (seen(vr::k_unTrackedDeviceIndex_Hmd) && roomPlace.set(held, poses[vr::k_unTrackedDeviceIndex_Hmd].mDeviceToAbsoluteTracking)) {
      lastRoom = held;
      log("Keyboard: its place in the room moved");
      if (saved) saved();
    }
    system->TriggerHapticPulse(device, 0, 3000);
    finish();
  }
  void finish() {
    stage = Stage::None;
    if (ghostShown) { overlay->HideOverlay(ghost); ghostShown = false; }
    if (movedOwn && openKeyboard) { again = true; openKeyboard(); }
    else if (!movedOwn) log("Keyboard: Steam's keyboard opens there the next time");
  }
  // The outline: the keyboard and, under it, the bar's strip with its handle where it was.
  float strip() const { return barHeight(keyboardWidth) + kGap; }
  void placeGhost(const vr::HmdMatrix34_t &world) {
    if (ghost == vr::k_ulOverlayHandleInvalid) return;
    if (ghostDrawn != 1 || ghostWidth != keyboardWidth) drawGhost();
    const V3 y = column(world, 1);
    const vr::HmdMatrix34_t at = fromAxes(column(world, 0), y, column(world, 2), column(world, 3) - y * (strip() / 2));
    overlay->SetOverlayTransformAbsolute(ghost, vr::TrackingUniverseStanding, &at);
    if (!ghostShown) { overlay->ShowOverlay(ghost); ghostShown = true; }
  }
  void upload(vr::VROverlayHandle_t surface, const QImage &image, float width) {
    overlay->SetOverlayRaw(surface, const_cast<uchar *>(image.constBits()), uint32_t(image.width()), uint32_t(image.height()), 4);
    overlay->SetOverlayWidthInMeters(surface, width);
    const vr::HmdVector2_t scale{{float(image.width()), float(image.height())}};
    overlay->SetOverlayMouseScale(surface, &scale);
  }
  void drawGhost() {
    ghostDrawn = 1; ghostWidth = keyboardWidth;
    const float perMetre = 640 / std::max(keyboardWidth, 0.05f), h = barHeight(keyboardWidth);
    const int w = 640, kh = std::max(64, int(std::lround(640 * arms[0]->keyboardShape()))), sh = int(std::lround(strip() * perMetre));
    QImage image(w, kh + sh, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor back = colors[0]; back.setAlphaF(0.72);
    painter.setPen(QPen(colors[2], 6, Qt::DashLine));
    painter.setBrush(back);
    painter.drawRoundedRect(QRectF(4, 4, w - 8, kh - 8), 22, 22);
    // The handle, where it was on the bar (right of the middle when there is a pin).
    const float cx = w / 2.f + (withPin ? 0.5f * h * perMetre : 0), pw = 2.6f * h * perMetre, ph = std::max(8.f, 0.7f * h * perMetre);
    painter.setPen(Qt::NoPen); painter.setBrush(colors[1]);
    painter.drawRoundedRect(QRectF(cx - pw / 2, kh + kGap * perMetre + (h * perMetre - ph) / 2, pw, ph), ph / 2, ph / 2);
    QFont font = painter.font(); font.setPixelSize(std::clamp(kh / 7, 18, 44)); font.setBold(true); painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(QRectF(0, 0, w, kh), Qt::AlignCenter, "Click to put it here");
    painter.end();
    upload(ghost, image, keyboardWidth);
  }
  // A pin (lit while kept open), then the handle: the panels' grip pill in a rounded strip.
  void drawBar(int look) {
    barDrawn = look;
    const int hover = look / 4 - 1; const bool kept = look & 2, pin = look & 1;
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
    painter.setPen(QPen(colors[2], 4));
    painter.setBrush(hover == 1 ? colors[3] : colors[0]);
    painter.drawRoundedRect(QRectF(x0 + 4, 4, kUnit * 3 - 8, kUnit - 8), 26, 26);
    painter.setPen(Qt::NoPen); painter.setBrush(hover == 1 ? colors[1] : QColor(170, 176, 188));
    painter.drawRoundedRect(QRectF(x0 + kUnit * 0.6f, kUnit / 2.f - 7, kUnit * 1.8f, 14), 7, 7);
    painter.end();
    upload(bar, image, barWidth);
  }

  vr::IVROverlay *overlay;
  std::array<WristMenu *, 2> arms;
  std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
  vr::VROverlayHandle_t bar = vr::k_ulOverlayHandleInvalid, ghost = vr::k_ulOverlayHandleInvalid;
  QColor colors[4] = {QColor(28, 31, 38), QColor(166, 117, 255), QColor(48, 185, 255), QColor(70, 76, 90)};
  bool barShown = false, barPlaced = false, ghostShown = false, triggerUp = false, withPin = false, movedOwn = false;
  int barDrawn = -1, ghostDrawn = -1, hovered = -1;
  float barWidth = 0.06f, ghostWidth = 0, keyboardWidth = 1.0f;
  vr::HmdMatrix34_t barPose{}, grabRel{}, held{};
  vr::TrackedDeviceIndex_t barDevice = vr::k_unTrackedDeviceIndexInvalid, device = vr::k_unTrackedDeviceIndexInvalid;
  Stage stage = Stage::None;
  Placement from;
  WristMenu *movedHome = nullptr;
  QElapsedTimer clock; qint64 since = 0, carryStart = 0;
};

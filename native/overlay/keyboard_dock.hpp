// KeyboardDock: FrameWork's keyboard's bar, docking it on a Bracer, and moving it in the room.
// Part of frame_overlay.cpp, included after its anonymous namespace at this point: one translation unit,
// so it uses what the file defines above it (and WristMenu). Not a standalone header.
#pragma once
// Under FrameWork's own keyboard (the Bracer's Keyboard button) a bar takes the laser:
//   Keep Open (pin) | Move (handle) | Dock / Undock
// Dock puts the keyboard on a Bracer's dock point (Fit → Keyboard) at once: the arm whose hand
// didn't press, else the one that's on. Undock puts it back in front of the wearer.
// Move: while a SteamVR keyboard shows, SteamVR keeps the controllers' places from every other app
// (its keyboard privacy), so FrameWork can't follow a hand that holds the keyboard itself. The
// handle closes the keyboard and the laser carries its outline instead (the hands are seen again
// once it is closed). The outline covers the bar's strip too, so the laser that grabbed the handle
// stays on it. A click on it - or a fresh trigger press where SteamVR reports the trigger - puts it
// down: on a Bracer's dock point when it is over one (that dock point lights up), else where it
// is. Then the keyboard opens again there. Nothing is dropped by itself: after 30 s untouched it
// goes back to where it was.
class KeyboardDock {
 public:
  KeyboardDock(vr::IVROverlay *overlay, WristMenu &primary, WristMenu &secondary)
      : overlay(overlay), arms{&primary, &secondary} {
    bar = make("framework.keyboard.bar", "FrameWork Keyboard Bar", 30);
    ghost = make("framework.keyboard.ghost", "FrameWork Keyboard Outline", 30);
    for (int i = 0; i < 2; ++i)
      spots[i].handle = make(i ? "framework.keyboard.spot.1" : "framework.keyboard.spot.0", "FrameWork Keyboard Dock Point", 29);
    const vr::HmdVector2_t barScale{{float(kCell * 3), float(kCell)}}, ghostScale{{640, 640}};
    for (auto [surface, scale] : {std::pair{bar, barScale}, std::pair{ghost, ghostScale}})
      if (surface != vr::k_ulOverlayHandleInvalid) {
        overlay->SetOverlayMouseScale(surface, &scale);
        overlay->SetOverlayInputMethod(surface, vr::VROverlayInputMethod_Mouse);
      }
    clock.start();
  }
  // FrameWork's keyboard: closed for a move, opened again after it (Keep Open restored).
  std::function<void()> closeKeyboard, openKeyboard;
  std::function<void(bool)> keptChanged;
  // In front of the wearer, low and tilted up (an undocked keyboard's place when there is no other).
  std::function<std::optional<vr::HmdMatrix34_t>()> inFront;
  LaserGate *gate = nullptr;
  // Where FrameWork's keyboard last was in the room this session (followed while it shows), so it
  // opens there again.
  std::optional<vr::HmdMatrix34_t> room;
  void setColors(QColor face, QColor accent, QColor blue, QColor soft) {
    if (face == colors[0] && accent == colors[1] && blue == colors[2] && soft == colors[3]) return;
    colors[0] = face; colors[1] = accent; colors[2] = blue; colors[3] = soft; barDrawn = ghostDrawn = -1;
    for (Spot &spot : spots) spot.drawn = -1;
  }
  bool busy() const { return stage != Stage::None; }
  void laserSurfaces(std::vector<LaserGate::Surface> &out) const {
    if (barShown) out.push_back({bar, "the keyboard's bar"});
    if (ghostShown) out.push_back({ghost, "the keyboard's outline"});
  }
  WristMenu *dockedArm() const {
    for (WristMenu *arm : arms) if (arm->keyboardCarried()) return arm;
    return nullptr;
  }
  bool keep() const { return arms[0]->settings.keyboardKeep || arms[1]->settings.keyboardKeep; }
  // Each frame. `keyboard`: Steam's keyboard overlay; `own`: FrameWork's desktop keyboard is the
  // one showing (only that one has the bar, and can be closed and opened again around a move).
  void update(vr::IVRSystem *system, vr::VROverlayHandle_t keyboard, bool own) {
    if (!system) return;
    const bool visible = keyboard != vr::k_ulOverlayHandleInvalid && overlay->IsOverlayVisible(keyboard);
    poses.fill({});
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, poses.data(), uint32_t(poses.size()));
    if (stage == Stage::None) placeBar(keyboard, visible && own);
    else showBar(false);
    if (barShown) pollBar(system, keyboard);
    else drain(bar);
    if (stage == Stage::Waiting) waitForHands(system);
    if (stage == Stage::Carrying) carry(system);
    else drain(ghost);
  }

 private:
  enum class Stage { None, Waiting, Carrying };
  static constexpr int kCell = 96;
  // Where the keyboard is: on a device (its place there) or in the room.
  struct Placement { vr::TrackedDeviceIndex_t device = vr::k_unTrackedDeviceIndexInvalid; vr::HmdMatrix34_t at{}; bool valid = false; };
  struct Spot { vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid; bool shown = false; int drawn = -1; float width = 0; };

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
  // The bar sits under the keyboard, on whatever the keyboard is placed on.
  void placeBar(vr::VROverlayHandle_t keyboard, bool want) {
    Placement p = want ? placementOf(keyboard) : Placement{};
    float width = 0; if (want) overlay->GetOverlayWidthInMeters(keyboard, &width);
    want = want && p.valid && width > 0;
    if (want) {
      keyboardWidth = width;
      const float aspect = arms[0]->keyboardShape(), barW = std::clamp(width * 0.4f, 0.15f, 0.30f);
      const V3 x = column(p.at, 0), y = column(p.at, 1), z = column(p.at, 2);
      const vr::HmdMatrix34_t m = fromAxes(x, y, z, column(p.at, 3) - y * (width * aspect / 2 + barW / 6 + 0.012f) + z * 0.004f);
      if (!barPlaced || p.device != barDevice || std::memcmp(&m, &barPose, sizeof m) != 0 || barW != barWidth) {
        if (p.device < vr::k_unMaxTrackedDeviceCount) overlay->SetOverlayTransformTrackedDeviceRelative(bar, p.device, &m);
        else overlay->SetOverlayTransformAbsolute(bar, vr::TrackingUniverseStanding, &m);
        overlay->SetOverlayWidthInMeters(bar, barW);
        barPose = m; barDevice = p.device; barWidth = barW; barPlaced = true;
      }
      const int look = (hovered + 1) * 8 + (keep() ? 4 : 0) + (dockedArm() ? 2 : 0);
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
  void pollBar(vr::IVRSystem *system, vr::VROverlayHandle_t keyboard) {
    vr::VREvent_t e;
    while (overlay->PollNextOverlayEvent(bar, &e, sizeof e)) {
      if (gate) gate->note(bar, e);
      const int cell = std::clamp(int(e.data.mouse.x / kCell), 0, 2);
      if (e.eventType == vr::VREvent_MouseMove) hovered = cell;
      else if (e.eventType == vr::VREvent_FocusLeave) hovered = -1;
      else if (e.eventType == vr::VREvent_MouseButtonDown && e.data.mouse.button == vr::VRMouseButton_Left && stage == Stage::None) {
        if (cell == 0) {
          const bool on = !keep();
          for (WristMenu *arm : arms) arm->keepKeyboard(on);
          if (keptChanged) keptChanged(on);
          log(on ? "Keyboard: kept open" : "Keyboard: closes as usual");
        } else if (cell == 1) begin(system, keyboard, e.trackedDeviceIndex);
        else if (dockedArm()) undock();
        else dock(system, e.trackedDeviceIndex);
      }
    }
  }
  // Docked at once on the arm whose hand didn't press (else the one that's on).
  void dock(vr::IVRSystem *system, vr::TrackedDeviceIndex_t by) {
    WristMenu *pick = nullptr;
    for (WristMenu *arm : arms) if (arm->armReady() && (!pick || arm->keyboardHand() != by)) pick = arm;
    if (!pick) { log("Keyboard: turn on a Bracer to dock it on"); return; }
    for (WristMenu *arm : arms) if (arm != pick) arm->undockKeyboard();
    pick->dockKeyboardHere();
    if (by < vr::k_unMaxTrackedDeviceCount) system->TriggerHapticPulse(by, 0, 3000);
    log(QString("Keyboard: docked on the %1 Bracer").arg(pick->side()));
  }
  // Back in the room, in front of the wearer (its hand-held place can't be read while it shows).
  void undock() {
    if (inFront) if (const auto place = inFront()) room = place;
    for (WristMenu *arm : arms) arm->undockKeyboard();
    log("Keyboard: undocked");
  }
  // Move: close the keyboard and wait for SteamVR to show the hands again.
  void begin(vr::IVRSystem *system, vr::VROverlayHandle_t keyboard, vr::TrackedDeviceIndex_t by) {
    from = placementOf(keyboard);
    if (!from.valid || !closeKeyboard) return;
    device = by; stage = Stage::Waiting; since = clock.elapsed();
    if (device < vr::k_unMaxTrackedDeviceCount) system->TriggerHapticPulse(device, 0, 1500);
    closeKeyboard();
    log("Keyboard: picked up");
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
    // Carried rigidly, as the panels are by laser.
    start = held = world; grabRel = compose(invertRigid(poses[device].mDeviceToAbsoluteTracking), world);
    triggerUp = false; stage = Stage::Carrying; target = nullptr; since = carryStart = clock.elapsed();
  }
  vr::TrackedDeviceIndex_t otherHand(vr::IVRSystem *system) const {
    // The laser's hand when SteamVR didn't name it: the one not wearing the docked keyboard.
    const auto left = system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand);
    const auto right = system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_RightHand);
    WristMenu *docked = dockedArm();
    if (docked && docked->keyboardHand() == left) return right;
    if (docked && docked->keyboardHand() == right) return left;
    return right < vr::k_unMaxTrackedDeviceCount ? right : left;
  }
  void carry(vr::IVRSystem *system) {
    if (!seen(device)) {
      if (clock.elapsed() - since > 1500) { log("Keyboard: tracking lost while moved; put back"); putBack(); }
      return;
    }
    since = clock.elapsed();
    const vr::HmdMatrix34_t dev = poses[device].mDeviceToAbsoluteTracking;
    const vr::HmdMatrix34_t free = compose(dev, grabRel);
    // Over an arm's dock point (its middle within 25 cm of the keyboard's): that one lights up. The
    // outline stays under the laser, so the click lands on it.
    WristMenu *found = nullptr; float best = 0.25f;
    for (WristMenu *arm : arms) {
      if (!arm->armSeen() || arm->keyboardHand() == device) continue;
      const float d = length(column(free, 3) - column(arm->keyboardWorld(), 3));
      if (d < best) { best = d; found = arm; }
    }
    if (found != target) {
      target = found;
      system->TriggerHapticPulse(device, 0, found ? 3000 : 800);
    }
    held = free;
    placeGhost(free, keyboardWidth, target ? 2 : 1);
    for (int i = 0; i < 2; ++i) {
      WristMenu *arm = arms[i];
      if (arm->armSeen() && arm->keyboardHand() != device) placeSpot(spots[i], arm->keyboardWorld(), arm->settings.keyboardWidth, arm == target);
      else hideSpot(spots[i]);
    }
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
    const bool settled = clock.elapsed() - carryStart > 300;
    if (settled && (click || press)) drop(system);
    else if (clock.elapsed() - carryStart > 30000) { log("Keyboard: not put down in 30 s; put back"); putBack(); }
  }
  void drop(vr::IVRSystem *system) {
    if (target) {
      for (WristMenu *arm : arms) if (arm != target) arm->undockKeyboard();
      target->dockKeyboardHere();
      log(QString("Keyboard: docked on the %1 Bracer").arg(target->side()));
    } else {
      for (WristMenu *arm : arms) arm->undockKeyboard();
      room = held;
      log("Keyboard: put down in the room");
    }
    system->TriggerHapticPulse(device, 0, 3000);
    finish();
  }
  // Where it was before the move (docked, it still is).
  void putBack() {
    if (from.device >= vr::k_unMaxTrackedDeviceCount) room = start;
    finish();
  }
  void finish() {
    stage = Stage::None; target = nullptr;
    if (ghostShown) { overlay->HideOverlay(ghost); ghostShown = false; }
    for (Spot &spot : spots) hideSpot(spot);
    if (openKeyboard) openKeyboard();
  }
  // The bar's strip under the keyboard (its height and gap), which the outline covers too.
  float barStrip() const { return barWidth / 3 + 0.012f; }
  void placeGhost(const vr::HmdMatrix34_t &world, float width, int look) {
    if (ghost == vr::k_ulOverlayHandleInvalid) return;
    if (look != ghostDrawn || width != ghostWidth) drawGhost(look, width);
    const V3 y = column(world, 1);
    const vr::HmdMatrix34_t at = fromAxes(column(world, 0), y, column(world, 2), column(world, 3) - y * (barStrip() / 2));
    overlay->SetOverlayTransformAbsolute(ghost, vr::TrackingUniverseStanding, &at);
    if (!ghostShown) { overlay->ShowOverlay(ghost); ghostShown = true; }
  }
  void placeSpot(Spot &spot, const vr::HmdMatrix34_t &world, float width, bool lit) {
    if (spot.handle == vr::k_ulOverlayHandleInvalid) return;
    const int look = lit ? 4 : 3;
    if (spot.drawn != look || spot.width != width) {
      spot.drawn = look; spot.width = width;
      upload(spot.handle, outline(look), width);
    }
    overlay->SetOverlayTransformAbsolute(spot.handle, vr::TrackingUniverseStanding, &world);
    if (!spot.shown) { overlay->ShowOverlay(spot.handle); spot.shown = true; }
  }
  void hideSpot(Spot &spot) {
    if (spot.shown) { overlay->HideOverlay(spot.handle); spot.shown = false; }
  }
  void upload(vr::VROverlayHandle_t surface, const QImage &image, float width) {
    overlay->SetOverlayRaw(surface, const_cast<uchar *>(image.constBits()), uint32_t(image.width()), uint32_t(image.height()), 4);
    overlay->SetOverlayWidthInMeters(surface, width);
  }
  // The keyboard's outline while it is moved: dashed, solid in the accent over a dock point.
  void drawGhost(int look, float width) {
    ghostDrawn = look; ghostWidth = width;
    const QImage image = outline(look, barStrip() / std::max(width, 0.05f));
    upload(ghost, image, width);
    const vr::HmdVector2_t scale{{float(image.width()), float(image.height())}};
    overlay->SetOverlayMouseScale(ghost, &scale);
  }
  // 1 moved (dashed, "Click to put it here"), 2 over a dock point (solid, "Click to dock here"),
  // 3 a dock point (dashed frame and a dock mark), 4 the one it will dock on (solid, brighter).
  // `strip`: the bar's strip under the keyboard, as a share of its width (the moved outline's
  // handle, where the laser holds it).
  QImage outline(int look, float strip = 0) const {
    const float aspect = arms[0]->keyboardShape();
    const int w = 640, kh = std::max(64, int(std::lround(640 * aspect))), sh = int(std::lround(640 * strip)), h = kh + sh;
    QImage image(w, h, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor back = colors[0]; back.setAlphaF(look == 3 ? 0.28 : look == 4 ? 0.5 : 0.72);
    painter.setPen(QPen(look == 1 ? colors[2] : colors[1], look == 4 ? 9 : 6, look == 2 || look == 4 ? Qt::SolidLine : Qt::DashLine));
    painter.setBrush(back);
    painter.drawRoundedRect(QRectF(4, 4, w - 8, kh - 8), 22, 22);
    if (sh > 0) {
      // The handle, where the bar was.
      const float pw = 640 * (barWidth / 3) / std::max(keyboardWidth, 0.05f) * 0.7f, ph = std::max(8.f, sh * 0.3f);
      painter.setPen(Qt::NoPen); painter.setBrush(colors[1]);
      painter.drawRoundedRect(QRectF(w / 2.f - pw / 2, kh + sh / 2.f - ph / 2, pw, ph), ph / 2, ph / 2);
    }
    if (look >= 3) {
      // A down arrow onto a base line, as on the bar's Dock.
      const float x = w / 2.f, y = h / 2.f, s = std::min(h * 0.3f, 60.f);
      painter.setPen(QPen(look == 4 ? QColor(Qt::white) : colors[1], 8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); painter.setBrush(Qt::NoBrush);
      painter.drawLine(QPointF(x - s, y + s), QPointF(x + s, y + s));
      painter.drawLine(QPointF(x, y - s), QPointF(x, y + s * 0.6f));
      painter.drawLine(QPointF(x - s * 0.5f, y + s * 0.1f), QPointF(x, y + s * 0.6f));
      painter.drawLine(QPointF(x + s * 0.5f, y + s * 0.1f), QPointF(x, y + s * 0.6f));
      painter.end();
      return image;
    }
    QFont font = painter.font(); font.setPixelSize(std::clamp(h / 7, 18, 44)); font.setBold(true); painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(QRectF(0, 0, w, kh), Qt::AlignCenter, look == 2 ? "Click to dock here" : "Click to put it here");
    painter.end();
    return image;
  }
  // Three round cells: a pin (lit while kept open), the panels' grip pill, Dock or Undock.
  void drawBar(int look) {
    barDrawn = look;
    const int hover = look / 8 - 1; const bool kept = look & 4, docked = look & 2;
    QImage image(kCell * 3, kCell, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    auto cell = [&](int i, bool lit) {
      painter.setPen(QPen(lit ? colors[1] : colors[2], 5));
      painter.setBrush(hover == i ? colors[3] : colors[0]);
      painter.drawRoundedRect(QRectF(i * kCell + 6, 6, kCell - 12, kCell - 12), 26, 26);
    };
    cell(0, kept); cell(1, false); cell(2, docked);
    const QPen mark(Qt::white, 7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    // A pushpin.
    painter.setPen(mark); painter.setBrush(kept ? QBrush(Qt::white) : Qt::NoBrush);
    painter.drawEllipse(QPointF(48, 36), 12, 12);
    painter.drawLine(QPointF(48, 50), QPointF(48, 74));
    // The grip pill.
    painter.setPen(Qt::NoPen); painter.setBrush(hover == 1 ? colors[1] : QColor(170, 176, 188));
    painter.drawRoundedRect(QRectF(kCell + 20, 40, kCell - 40, 16), 8, 8);
    // Dock: an arrow down onto a base line; Undock: up and away from it.
    const float x = 2 * kCell + 48;
    painter.setPen(mark); painter.setBrush(Qt::NoBrush);
    painter.drawLine(QPointF(x - 18, 72), QPointF(x + 18, 72));
    if (docked) {
      painter.drawLine(QPointF(x, 60), QPointF(x, 26));
      painter.drawLine(QPointF(x - 12, 38), QPointF(x, 26)); painter.drawLine(QPointF(x + 12, 38), QPointF(x, 26));
    } else {
      painter.drawLine(QPointF(x, 24), QPointF(x, 60));
      painter.drawLine(QPointF(x - 12, 48), QPointF(x, 60)); painter.drawLine(QPointF(x + 12, 48), QPointF(x, 60));
    }
    painter.end();
    upload(bar, image, barWidth);
  }

  vr::IVROverlay *overlay;
  std::array<WristMenu *, 2> arms;
  std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{};
  vr::VROverlayHandle_t bar = vr::k_ulOverlayHandleInvalid, ghost = vr::k_ulOverlayHandleInvalid;
  std::array<Spot, 2> spots{};
  QColor colors[4] = {QColor(28, 31, 38), QColor(166, 117, 255), QColor(48, 185, 255), QColor(70, 76, 90)};
  bool barShown = false, barPlaced = false, ghostShown = false, triggerUp = false;
  int barDrawn = -1, ghostDrawn = -1, hovered = -1;
  float barWidth = 0.18f, ghostWidth = 0, keyboardWidth = 1.0f;
  vr::HmdMatrix34_t barPose{}, grabRel{}, held{}, start{};
  vr::TrackedDeviceIndex_t barDevice = vr::k_unTrackedDeviceIndexInvalid, device = vr::k_unTrackedDeviceIndexInvalid;
  Stage stage = Stage::None;
  Placement from;
  WristMenu *target = nullptr;
  QElapsedTimer clock; qint64 since = 0, carryStart = 0;
};

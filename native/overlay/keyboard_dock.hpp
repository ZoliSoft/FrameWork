// KeyboardDock: docking SteamVR's keyboard on a Bracer by hand, and the bar under it.
// Part of frame_overlay.cpp, included after its anonymous namespace at this point: one translation unit,
// so it uses what the file defines above it (and WristMenu). Not a standalone header.
#pragma once
// While a SteamVR keyboard shows, SteamVR keeps the controllers' places from every other app (its
// keyboard privacy), so FrameWork can't follow a hand that grabs the keyboard itself. Under
// FrameWork's own keyboard (the Bracer's Keyboard button) a bar takes the laser instead:
//   Keep Open (pin) | handle | Undock (docked only)
// The handle closes the keyboard, puts its outline where it was and lets the laser carry that
// (the hands are seen again once it is closed). Let go with the outline on a Bracer, or with the
// carrying hand at the other wrist, and the keyboard docks there; anywhere else, it stays where it
// was let go. Then the keyboard opens again, in its new place. Undock leaves it where it is.
class KeyboardDock {
 public:
  KeyboardDock(vr::IVROverlay *overlay, WristMenu &primary, WristMenu &secondary)
      : overlay(overlay), arms{&primary, &secondary} {
    bar = make("framework.keyboard.bar", "FrameWork Keyboard Bar", 30);
    ghost = make("framework.keyboard.ghost", "FrameWork Keyboard Outline", 30);
    for (int i = 0; i < 2; ++i)
      spots[i].handle = make(i ? "framework.keyboard.spot.1" : "framework.keyboard.spot.0", "FrameWork Keyboard Dock Point", 29);
    if (bar != vr::k_ulOverlayHandleInvalid) {
      const vr::HmdVector2_t scale{{float(kCell * 3), float(kCell)}};
      overlay->SetOverlayMouseScale(bar, &scale);
      overlay->SetOverlayInputMethod(bar, vr::VROverlayInputMethod_Mouse);
    }
    clock.start();
  }
  // FrameWork's keyboard: closed for a carry, opened again after it (Keep Open restored).
  std::function<void()> closeKeyboard, openKeyboard;
  std::function<void(bool)> keptChanged;
  LaserGate *gate = nullptr;
  // Where an undocked keyboard was last left this session (opened there again), if anywhere.
  std::optional<vr::HmdMatrix34_t> room;
  void setColors(QColor face, QColor accent, QColor blue, QColor soft) {
    if (face == colors[0] && accent == colors[1] && blue == colors[2] && soft == colors[3]) return;
    colors[0] = face; colors[1] = accent; colors[2] = blue; colors[3] = soft; barDrawn = ghostDrawn = -1;
    for (Spot &spot : spots) spot.drawn = -1;
  }
  bool busy() const { return stage != Stage::None; }
  void laserSurfaces(std::vector<LaserGate::Surface> &out) const {
    if (barShown) out.push_back({bar, "the keyboard's bar"});
  }
  WristMenu *dockedArm() const {
    for (WristMenu *arm : arms) if (arm->keyboardCarried()) return arm;
    return nullptr;
  }
  bool keep() const { return arms[0]->settings.keyboardKeep || arms[1]->settings.keyboardKeep; }
  // Each frame. `keyboard`: Steam's keyboard overlay; `own`: FrameWork's desktop keyboard is the
  // one showing (only that one can be closed and opened again around a carry).
  void update(vr::IVRSystem *system, vr::VROverlayHandle_t keyboard, bool own) {
    if (!system) return;
    const bool visible = keyboard != vr::k_ulOverlayHandleInvalid && overlay->IsOverlayVisible(keyboard);
    poses.fill({});
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, poses.data(), uint32_t(poses.size()));
    if (stage == Stage::None) placeBar(keyboard, visible && own);
    else showBar(false);
    if (barShown) pollBar(system, keyboard);
    else drainBar();
    if (stage == Stage::Waiting) waitForHands(system);
    if (stage == Stage::Carrying) carry(system);
  }

 private:
  enum class Stage { None, Waiting, Carrying };
  enum class Next { Carry, Undock };
  static constexpr int kCell = 96;
  // Where the keyboard is: on a device (its place there) or in the room.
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
      const int look = hovered * 8 + (keep() ? 4 : 0) + (dockedArm() ? 2 : 0);
      if (look != barDrawn) drawBar(look);
    }
    showBar(want);
  }
  void showBar(bool want) {
    if (bar == vr::k_ulOverlayHandleInvalid || want == barShown) return;
    if (want) overlay->ShowOverlay(bar); else { overlay->HideOverlay(bar); hovered = -1; }
    barShown = want;
  }
  void drainBar() {
    vr::VREvent_t e;
    while (bar != vr::k_ulOverlayHandleInvalid && overlay->PollNextOverlayEvent(bar, &e, sizeof e)) if (gate) gate->note(bar, e);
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
        } else if (cell == 1) begin(system, keyboard, Next::Carry, e.trackedDeviceIndex);
        else if (cell == 2 && dockedArm()) begin(system, keyboard, Next::Undock, e.trackedDeviceIndex);
      }
    }
  }
  // Close the keyboard and wait for SteamVR to show the hands again.
  void begin(vr::IVRSystem *system, vr::VROverlayHandle_t keyboard, Next what, vr::TrackedDeviceIndex_t by) {
    from = placementOf(keyboard);
    if (!from.valid || !closeKeyboard) return;
    next = what; device = by; stage = Stage::Waiting; since = clock.elapsed();
    if (device < vr::k_unMaxTrackedDeviceCount) system->TriggerHapticPulse(device, 0, 1500);
    closeKeyboard();
    log(what == Next::Carry ? "Keyboard: picked up" : "Keyboard: undocking");
  }
  void waitForHands(vr::IVRSystem *system) {
    if (device >= vr::k_unMaxTrackedDeviceCount || device == vr::k_unTrackedDeviceIndex_Hmd) device = otherHand(system);
    const bool placeKnown = from.device >= vr::k_unMaxTrackedDeviceCount || seen(from.device);
    const bool ready = placeKnown && (next == Next::Undock || seen(device));
    if (!ready) {
      if (clock.elapsed() - since > 1500) { log("Keyboard: the hands weren't seen again; left as it was"); finish(); }
      return;
    }
    const vr::HmdMatrix34_t world = from.device < vr::k_unMaxTrackedDeviceCount
                                        ? compose(poses[from.device].mDeviceToAbsoluteTracking, from.at) : from.at;
    if (next == Next::Undock) {
      for (WristMenu *arm : arms) arm->undockKeyboard();
      room = world; finish(); return;
    }
    // Carried rigidly, as the panels are by laser.
    held = world; grabRel = compose(invertRigid(poses[device].mDeviceToAbsoluteTracking), world);
    triggerSeen = false; stage = Stage::Carrying; target = nullptr; since = clock.elapsed();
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
      if (clock.elapsed() - since > 1500) { log("Keyboard: tracking lost while carried; left as it was"); finish(); }
      return;
    }
    since = clock.elapsed();
    const vr::HmdMatrix34_t dev = poses[device].mDeviceToAbsoluteTracking;
    const vr::HmdMatrix34_t free = compose(dev, grabRel);
    // A Bracer under it (its centre within 30 cm of the outline's), or the carrying hand at the
    // other wrist (15 cm): the outline shows where it will sit on that arm.
    WristMenu *found = nullptr; float best = 1e9f;
    for (WristMenu *arm : arms) {
      if (!arm->armSeen() || arm->keyboardHand() == device) continue;
      const float toBracer = length(column(free, 3) - arm->bracerCentre());
      const float toHand = length(column(dev, 3) - column(arm->handWorld(), 3));
      const float score = std::min(toBracer / 0.30f, toHand / 0.15f);
      if (score <= 1 && score < best) { best = score; found = arm; }
    }
    if (found != target) {
      target = found;
      system->TriggerHapticPulse(device, 0, found ? 2500 : 800);
    }
    held = target ? (length(column(free, 3) - target->bracerCentre()) <= 0.30f ? target->keyboardSnap(free) : target->keyboardWorld()) : free;
    const float width = target ? target->settings.keyboardWidth : keyboardWidth;
    placeGhost(held, width, target ? 2 : 1);
    // Each other arm's dock point (its keyboard place, set in Fit → Keyboard): a dashed outline to
    // aim for, until the carried one is over it.
    for (int i = 0; i < 2; ++i) {
      WristMenu *arm = arms[i];
      const bool want = arm != target && arm->armSeen() && arm->keyboardHand() != device;
      if (want) placeSpot(spots[i], arm->keyboardWorld(), arm->settings.keyboardWidth);
      else hideSpot(spots[i]);
    }
    // Let go of the trigger to let go (5 s without the trigger's state seen, or 20 s at most).
    vr::VRControllerState_t state{};
    const auto physical = gate ? gate->physicalTrigger(device) : std::optional<bool>{};
    bool known = false, pressed = false;
    if (physical) { known = true; pressed = *physical; }
    else if (system->GetControllerState(device, &state, sizeof state)) {
      known = true;
      pressed = (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger)) != 0 || state.rAxis[1].x > 0.5f;
    }
    if (known && pressed) triggerSeen = true;
    const qint64 age = clock.elapsed() - carriedSince();
    if ((known && triggerSeen && !pressed) || (!triggerSeen && age > 5000) || age > 20000) drop(system);
  }
  qint64 carriedSince() {
    if (carryStart < 0) carryStart = clock.elapsed();
    return carryStart;
  }
  void drop(vr::IVRSystem *system) {
    if (target) {
      for (WristMenu *arm : arms) if (arm != target) arm->undockKeyboard();
      target->dockKeyboard(held);
      room.reset();
    } else {
      for (WristMenu *arm : arms) arm->undockKeyboard();
      room = held;
      log("Keyboard: left in the room");
    }
    system->TriggerHapticPulse(device, 0, 3000);
    finish();
  }
  void finish() {
    stage = Stage::None; target = nullptr; carryStart = -1;
    if (ghostShown) { overlay->HideOverlay(ghost); ghostShown = false; }
    for (Spot &spot : spots) hideSpot(spot);
    if (openKeyboard) openKeyboard();
  }
  void placeGhost(const vr::HmdMatrix34_t &world, float width, int look) {
    if (ghost == vr::k_ulOverlayHandleInvalid) return;
    if (look != ghostDrawn || width != ghostWidth) drawGhost(look, width);
    overlay->SetOverlayTransformAbsolute(ghost, vr::TrackingUniverseStanding, &world);
    if (!ghostShown) { overlay->ShowOverlay(ghost); ghostShown = true; }
  }
  struct Spot { vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid; bool shown = false; int drawn = -1; float width = 0; };
  void placeSpot(Spot &spot, const vr::HmdMatrix34_t &world, float width) {
    if (spot.handle == vr::k_ulOverlayHandleInvalid) return;
    if (spot.drawn != 3 || spot.width != width) {
      spot.drawn = 3; spot.width = width;
      upload(spot.handle, outline(3), width);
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
  // The keyboard's outline (as the Bracer's stand-in): dashed while carried, solid over a Bracer.
  void drawGhost(int look, float width) {
    ghostDrawn = look; ghostWidth = width;
    upload(ghost, outline(look), width);
  }
  // 1 carried (dashed), 2 over a Bracer (solid), 3 a dock point (dashed frame and a dock mark).
  QImage outline(int look) const {
    const float aspect = arms[0]->keyboardShape();
    const int w = 640, h = std::max(64, int(std::lround(640 * aspect)));
    QImage image(w, h, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor back = colors[0]; back.setAlphaF(look == 3 ? 0.28 : 0.72);
    painter.setPen(QPen(look == 1 ? colors[2] : colors[1], 6, look == 2 ? Qt::SolidLine : Qt::DashLine));
    painter.setBrush(back);
    painter.drawRoundedRect(QRectF(4, 4, w - 8, h - 8), 22, 22);
    if (look == 3) {
      // A down arrow onto a base line, as on the bar's Undock reversed.
      const float x = w / 2.f, y = h / 2.f, s = std::min(h * 0.3f, 60.f);
      painter.setPen(QPen(colors[1], 8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); painter.setBrush(Qt::NoBrush);
      painter.drawLine(QPointF(x - s, y + s), QPointF(x + s, y + s));
      painter.drawLine(QPointF(x, y - s), QPointF(x, y + s * 0.6f));
      painter.drawLine(QPointF(x - s * 0.5f, y + s * 0.1f), QPointF(x, y + s * 0.6f));
      painter.drawLine(QPointF(x + s * 0.5f, y + s * 0.1f), QPointF(x, y + s * 0.6f));
      painter.end();
      return image;
    }
    painter.setPen(Qt::NoPen);
    QColor key = colors[3]; key.setAlphaF(0.55); painter.setBrush(key);
    const float top = h * 0.12f, rows = 4, gap = 8, rowH = (h - top - 24 - gap * (rows - 1)) / rows;
    for (int r = 0; r < rows; ++r) {
      const int count = r == 3 ? 1 : 10;
      const float inset = r == 3 ? w * 0.25f : 24 + r * 12, span = w - 2 * inset, kw = (span - gap * (count - 1)) / count;
      for (int k = 0; k < count; ++k) painter.drawRoundedRect(QRectF(inset + k * (kw + gap), top + r * (rowH + gap), kw, rowH), 8, 8);
    }
    painter.end();
    return image;
  }
  // Three round cells: a pin (lit while kept open), the panels' grip pill, Undock (docked only).
  void drawBar(int look) {
    barDrawn = look;
    const int hover = look / 8; const bool kept = look & 4, docked = look & 2;
    QImage image(kCell * 3, kCell, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    auto cell = [&](int i, bool lit) {
      if (i == 2 && !docked) return;
      painter.setPen(QPen(lit ? colors[1] : colors[2], 5));
      painter.setBrush(hover == i ? colors[3] : colors[0]);
      painter.drawRoundedRect(QRectF(i * kCell + 6, 6, kCell - 12, kCell - 12), 26, 26);
    };
    cell(0, kept); cell(1, false); cell(2, false);
    const QPen mark(Qt::white, 7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    // A pushpin.
    painter.setPen(mark); painter.setBrush(kept ? QBrush(Qt::white) : Qt::NoBrush);
    painter.drawEllipse(QPointF(48, 36), 12, 12);
    painter.drawLine(QPointF(48, 50), QPointF(48, 74));
    // The grip pill.
    painter.setPen(Qt::NoPen); painter.setBrush(hover == 1 ? colors[1] : QColor(170, 176, 188));
    painter.drawRoundedRect(QRectF(kCell + 20, 40, kCell - 40, 16), 8, 8);
    // Undock: an arrow up and away from a base line.
    if (docked) {
      const float x = 2 * kCell + 48;
      painter.setPen(mark); painter.setBrush(Qt::NoBrush);
      painter.drawLine(QPointF(x - 18, 72), QPointF(x + 18, 72));
      painter.drawLine(QPointF(x, 60), QPointF(x, 26));
      painter.drawLine(QPointF(x - 12, 38), QPointF(x, 26)); painter.drawLine(QPointF(x + 12, 38), QPointF(x, 26));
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
  bool barShown = false, barPlaced = false, ghostShown = false, triggerSeen = false;
  int barDrawn = -1, ghostDrawn = -1, hovered = -1;
  float barWidth = 0.18f, ghostWidth = 0, keyboardWidth = 1.0f;
  vr::HmdMatrix34_t barPose{}, grabRel{}, held{};
  vr::TrackedDeviceIndex_t barDevice = vr::k_unTrackedDeviceIndexInvalid, device = vr::k_unTrackedDeviceIndexInvalid;
  Stage stage = Stage::None; Next next = Next::Carry;
  Placement from;
  WristMenu *target = nullptr;
  QElapsedTimer clock; qint64 since = 0, carryStart = -1;
};

// OwnKeyboard: FrameWork's keyboard on a panel of its own (`framework.keyboard`).
// Part of frame_overlay.cpp, included after its anonymous namespace at this point: one translation unit,
// so it uses what the file defines above it. Not a standalone header.
#pragma once
// SteamVR hides the controllers from every other app while one of its keyboards shows (seen on the
// Frame: SystemKeyboardPrivacy), and with them everything of FrameWork's that follows a controller: the
// PC's monitors, moving the Panel, the Bracer's touch. So FrameWork's own keyboards (the desktop
// keyboard, and FrameWork's own text fields) show here instead of on Steam's keyboard: the same keyboard
// (modules/customization/framework_keyboard.js in its host mode, which the service sends as a script:
// framework/framework_keyboard.py own_message) on a page of FrameWork's (native/keyboard.html). Its keys
// go to whoever opened it (`typed`). Steam's own fields and games still get Steam's keyboard.
//
// It opens where it was last left, relative to the wearer's head (KeyboardRoom). The strip below its
// keys is its handle: pressed there, the keyboard follows the controller, kept level (the thumbstick
// pushes it away or pulls it in), until the trigger is let go; pressed at the strip's right end (the
// resize grip), its lower right corner follows the laser while its top left stays put (Size).
class OwnKeyboard {
 public:
  // A key is kUnitM wide at 100% (Controls → Keyboard → Size), drawn kUnitPx wide on its page.
  static constexpr float kUnitM = 0.042f;
  static constexpr int kUnitPx = 56;
  OwnKeyboard(vr::IVROverlay *overlay, KeyboardPlaces &places, QString pageFile)
      : overlay(overlay), places(places), pageFile(std::move(pageFile)) {
    if (overlay->CreateOverlay(testMode() ? "framework.keyboard.test" : "framework.keyboard", "FrameWork Keyboard",
                               &surface) != vr::VROverlayError_None) {
      surface = vr::k_ulOverlayHandleInvalid;
      return;
    }
    overlay->SetOverlayInputMethod(surface, vr::VROverlayInputMethod_Mouse);
    overlay->SetOverlayFlag(surface, vr::VROverlayFlags_VisibleInDashboard, true);
    overlay->SetOverlayFlag(surface, vr::VROverlayFlags_SendVRSmoothScrollEvents, true);
    overlay->SetOverlayFlag(surface, vr::VROverlayFlags_IsPremultiplied, true);
    overlay->SetOverlaySortOrder(surface, 6);  // over the Panel (4) and the Command Bar (5)
    for (auto *t : {&sinceInput, &sinceDirty, &sinceUpload, &sinceUsed, &sinceShown, &sinceHoldEvent, &sinceResized}) t->start();
  }
  // Its picture onto its surface; a key's text (desktop: terminal sequences; field: characters, \b, \n);
  // its Hide key; one of its buttons switched ("pc_keyboard", "swipe"); to the service (own_keyboard
  // messages); it couldn't show for `mode` (SteamVR's keyboard instead); moved (save the placement);
  // resized (the new Size, %).
  std::function<bool(vr::VROverlayHandle_t, const QImage &)> texture;
  std::function<void(const QString &)> typed;
  std::function<void()> closed;
  std::function<void(const QString &, bool)> switched;
  std::function<void(const QJsonObject &)> report;
  std::function<void(const QString &)> fellBack;
  std::function<void()> placed;
  std::function<void(int)> resized;
  LaserGate *gate = nullptr;

  // The service's script for the page ('' : the panel isn't used, SteamVR's keyboard is).
  void setScript(const QString &next) {
    if (next == script) return;
    script = next;
    if (script.isEmpty()) { hide(); return; }
    run();
  }
  bool available() const { return surface != vr::k_ulOverlayHandleInvalid && !script.isEmpty() && !failed; }
  // Controls → Keyboard → Size: a share of kUnitM a key.
  void setScale(float next) {
    if (!(next >= 0.5f && next <= 2.0f) || holding() || std::abs(next - scale) < 1e-4f) return;
    scale = next;
    if (!mode.isEmpty()) overlay->SetOverlayWidthInMeters(surface, widthMeters());
  }
  // Opens for `next` ("desktop" or "field"), at its place in front of the wearer (already open: in
  // place, for that now). It shows once its page shows the keyboard for that.
  void show(const QString &next, const QString &purpose = {}) {
    if (!available()) { if (fellBack) fellBack(next); return; }
    const bool opening = mode.isEmpty();
    if (next != mode) sinceShown.restart();  // its page shows the keyboard for that before it shows
    mode = next; sinceUsed.restart();
    if (opening) {
      placeAtHead();
      fresh = true;
      log(QString("FrameWork keyboard panel opened for %1 (%2)").arg(!purpose.isEmpty() ? purpose : mode == "field" ? "a FrameWork field" : "typing on the PC or the Frame",
                                                                     loaded ? "its page is ready" : "loading its page"));
    }
    ensurePage();
    if (report) report(QJsonObject{{"type", "own_keyboard"}, {"mode", mode}});
    sync();
  }
  void hide() {
    if (mode.isEmpty()) return;
    endHold(false);
    if (down && view) pageMouse(*view, QEvent::MouseButtonRelease, at, Qt::LeftButton, Qt::NoButton);  // no key left repeating
    down = false;
    mode.clear(); sinceUsed.restart();
    if (visible) overlay->HideOverlay(surface);
    visible = false;
    if (report) report(QJsonObject{{"type", "own_keyboard"}, {"mode", QJsonValue()}});
    run();  // what it picked from Swipe Typing's strip goes back with its answer
  }
  const QString &showing() const { return mode; }
  bool busy() const { return holding(); }
  vr::VROverlayHandle_t visibleSurface() const { return visible ? surface : vr::k_ulOverlayHandleInvalid; }
  void laserSurfaces(std::vector<LaserGate::Surface> &out) const {
    if (visible) out.push_back({surface, "the keyboard"});
  }
  // Every frame: the laser's events to its page or its handle, a held handle followed, its picture.
  void update(vr::IVRSystem *system) {
    if (surface == vr::k_ulOverlayHandleInvalid) return;
    vr::VREvent_t event;
    bool moved = false;
    while (overlay->PollNextOverlayEvent(surface, &event, sizeof(event))) {
      if (gate) gate->note(surface, event);
      if (mode.isEmpty() || !view || !loaded) continue;
      const bool mouse = event.eventType == vr::VREvent_MouseMove || event.eventType == vr::VREvent_MouseButtonDown ||
                         event.eventType == vr::VREvent_MouseButtonUp;
      if (mouse) { at = pointOf(event.data.mouse); sinceHoldEvent.restart(); }
      switch (event.eventType) {
        case vr::VREvent_MouseMove: moved = true; break;
        case vr::VREvent_MouseButtonDown:
          if (event.data.mouse.button != vr::VRMouseButton_Left || holding()) break;
          sinceInput.restart();
          if (at.y() >= keysPx) { beginHold(system, event.trackedDeviceIndex, at.x() >= pixelsW - kGripPx); moved = false; break; }
          pageMouse(*view, QEvent::MouseMove, at, Qt::NoButton, down ? Qt::LeftButton : Qt::NoButton);
          moved = false; down = true;
          pageMouse(*view, QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton);
          break;
        case vr::VREvent_MouseButtonUp:
          if (event.data.mouse.button != vr::VRMouseButton_Left) break;
          if (holding()) { endHold(true); break; }
          if (!down) break;
          sinceInput.restart();
          if (moved) pageMouse(*view, QEvent::MouseMove, at, Qt::NoButton, Qt::LeftButton);
          moved = false; down = false;
          pageMouse(*view, QEvent::MouseButtonRelease, at, Qt::LeftButton, Qt::NoButton);
          break;
        case vr::VREvent_ScrollSmooth: case vr::VREvent_ScrollDiscrete:
          if (holding() && !resizing) { sinceHoldEvent.restart(); push(event.data.scroll.ydelta); }
          break;
        case vr::VREvent_FocusLeave:
          if (down) pageMouse(*view, QEvent::MouseButtonRelease, at, Qt::LeftButton, Qt::NoButton);
          down = false; moved = false;
          pageMouse(*view, QEvent::MouseMove, QPoint(-50, -50), Qt::NoButton, Qt::NoButton);
          sinceInput.restart();
          break;
        default: break;
      }
    }
    // A press held on a key follows the laser (a swipe), one move a frame.
    if (moved) { sinceInput.restart(); pageMouse(*view, QEvent::MouseMove, at, Qt::NoButton, down ? Qt::LeftButton : Qt::NoButton); }
    if (holding()) follow(system);
    if (!mode.isEmpty()) {
      copy();
      // Nothing to show for a while (no script came, or the page can't draw it): SteamVR's keyboard.
      if (!visible && sinceShown.elapsed() > kShowWaitMs) {
        const QString was = mode;
        log(QString("FrameWork keyboard panel showed nothing in %1 s: SteamVR's keyboard instead").arg(kShowWaitMs / 1000));
        hide();
        if (fellBack) fellBack(was);
      }
    } else if (view && sinceUsed.elapsed() > kKeepPageMs) {
      view.reset(); page = nullptr; loaded = false; applied.clear(); uploaded = false; picture.clear();
    }
    sync();
  }

  // ---- placing (public for the test) ----
  float widthMeters() const { return widthUnits * kUnitM * scale; }
  const vr::HmdMatrix34_t &pose() const { return current; }
  // `pose` kept level: its right edge horizontal, facing where it faced (straight up or down: as it was).
  static vr::HmdMatrix34_t level(const vr::HmdMatrix34_t &pose) {
    const V3 z = unit(column(pose, 2)), vertical{0, 1, 0};
    V3 x = cross(vertical, z);
    if (length(x) < 0.05f) return pose;
    x = unit(x);
    return fromAxes(x, cross(z, x), z, column(pose, 3));
  }
  static vr::HmdMatrix34_t compose(const vr::HmdMatrix34_t &a, const vr::HmdMatrix34_t &b) {
    vr::HmdMatrix34_t out{};
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 4; ++c)
        out.m[r][c] = a.m[r][0] * b.m[0][c] + a.m[r][1] * b.m[1][c] + a.m[r][2] * b.m[2][c] + (c == 3 ? a.m[r][3] : 0);
    return out;
  }
  static vr::HmdMatrix34_t rigidInverse(const vr::HmdMatrix34_t &m) {
    vr::HmdMatrix34_t out{};
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c) out.m[r][c] = m.m[c][r];
    for (int r = 0; r < 3; ++r) out.m[r][3] = -(out.m[r][0] * m.m[0][3] + out.m[r][1] * m.m[1][3] + out.m[r][2] * m.m[2][3]);
    return out;
  }

 private:
  static constexpr int kGripPx = int(kUnitPx * 1.4f);
  static constexpr qint64 kShowWaitMs = 3000, kKeepPageMs = 10 * 60 * 1000, kHoldQuietMs = 4000;
  static void log(const QString &text) { sendLine(QJsonObject{{"type", "log"}, {"text", text}}); }
  bool holding() const { return holdDevice != vr::k_unTrackedDeviceIndexInvalid; }
  QPoint pointOf(const vr::VREvent_Mouse_t &mouse) const {
    return QPoint(std::clamp(int(mouse.x), 0, std::max(0, pixelsW - 1)),
                  std::clamp(pixelsH - 1 - int(mouse.y), 0, std::max(0, pixelsH - 1)));
  }
  void ensurePage() {
    if (view) return;
    view = std::make_unique<QWebEngineView>();
    view->resize(pixelsW, pixelsH);
    view->setAttribute(Qt::WA_TranslucentBackground);
    page = new BridgePage(view.get());
    page->setBackgroundColor(Qt::transparent);
    view->setPage(page);
    page->onConsole = [this](const QString &line) {
      if (line.startsWith("FW_KEYBOARD:")) message(QJsonDocument::fromJson(line.mid(12).toUtf8()).object());
    };
    QObject::connect(view.get(), &QWebEngineView::loadFinished, [this](bool ok) {
      if (!ok) {
        failed = true;
        const QString was = mode;
        log("FrameWork keyboard panel failed to load: SteamVR's keyboard instead");
        hide();
        if (!was.isEmpty() && fellBack) fellBack(was);
        return;
      }
      loaded = true;
      run();
    });
    view->load(QUrl::fromLocalFile(pageFile));
    view->show();
  }
  // The script on the page; its answer goes to the service (words wanted, strip picks) and says what
  // the page shows and at what size. It comes back as JSON text: an object handed straight back can
  // come through empty.
  void run() {
    if (!loaded || script.isEmpty()) return;
    page->runJavaScript("JSON.stringify(" + script + ")", [this](const QVariant &value) {
      answered(QJsonDocument::fromJson(value.toString().toUtf8()).object());
    });
  }
  void answered(const QJsonObject &result) {
    if (report) report(QJsonObject{{"type", "own_keyboard"}, {"result", result}});
    if (!result.value("active").toBool()) {
      applied.clear();
      return;
    }
    if (result.contains("mode")) {
      if (applied != result.value("mode").toString())
        log(QString("FrameWork keyboard panel draws the %1 keyboard (%2 layout)").arg(result.value("mode").toString(), result.value("layout").toString()));
      applied = result.value("mode").toString();
    }
    const QJsonObject size = result.value("host").toObject();
    const double w = size.value("width").toDouble(), h = size.value("height").toDouble(), keys = size.value("keys").toDouble();
    if (w > 1 && w < 40 && h > 1 && h < 20 && keys > 0 && keys < h) {
      widthUnits = float(w);
      pixelsW = int(std::lround(w * kUnitPx)); pixelsH = int(std::lround(h * kUnitPx)); keysPx = int(std::lround(keys * kUnitPx));
      if (view && view->size() != QSize(pixelsW, pixelsH)) {
        view->resize(pixelsW, pixelsH);  // it lays itself out again: its next picture, not this one
        uploaded = false; picture.clear(); sinceResized.restart();
      }
      if (!mode.isEmpty() && !holding()) overlay->SetOverlayWidthInMeters(surface, widthMeters());
    }
    sinceDirty.restart();
    sync();
  }
  void message(const QJsonObject &object) {
    const QString type = object.value("type").toString();
    if (type == "dirty") { sinceDirty.restart(); return; }
    if (mode.isEmpty()) return;
    if (type == "key") {
      const QString text = object.value("text").toString();
      if (!text.isEmpty() && text.size() <= 32 && typed) typed(text);
    } else if (type == "close") {
      if (closed) closed();
    } else if (type == "switch") {
      const QString which = object.value("which").toString();
      if ((which == "pc_keyboard" || which == "swipe") && object.value("on").isBool() && switched)
        switched(which, object.value("on").toBool());
    }
  }
  // Shown once its page shows the keyboard for what it is open for, and has a picture of it.
  void sync() {
    const bool want = !mode.isEmpty() && applied == mode && uploaded;
    if (want && fresh && loaded) {
      fresh = false;  // opened again: no latch or half-typed swipe left over from before
      page->runJavaScript("window.__frameworkKeyboard&&__frameworkKeyboard.reset&&__frameworkKeyboard.reset()");
    }
    if (want == visible) return;
    visible = want;
    if (visible) overlay->ShowOverlay(surface); else overlay->HideOverlay(surface);
  }
  // Its picture while it may be changing (after the laser or a change it reported), otherwise every 2 s.
  void copy() {
    if (!view || !loaded || applied != mode || view->size() != QSize(pixelsW, pixelsH) || sinceResized.elapsed() < 150) return;
    const bool active = sinceInput.elapsed() < 300 || sinceDirty.elapsed() < 200 || holding();
    if ((!active && uploaded && sinceUpload.elapsed() < 2000) || sinceUpload.elapsed() < 33) return;
    sinceUpload.restart();
    const QImage image = asTexture(view->grab().toImage());
    if (image.width() != pixelsW || image.height() != pixelsH || image.bytesPerLine() != pixelsW * 4) return;
    const QByteArray hash = frameHash(image.constBits(), size_t(image.sizeInBytes()));
    if (hash == picture) return;
    if (!texture || !texture(surface, image)) return;
    picture = hash;
    const vr::HmdVector2_t mouseScale{{float(pixelsW), float(pixelsH)}};
    overlay->SetOverlayMouseScale(surface, &mouseScale);
    uploaded = true;
  }
  static bool deviceSeen(vr::IVRSystem *system, vr::TrackedDeviceIndex_t device, vr::HmdMatrix34_t &out) {
    if (!system || device >= vr::k_unMaxTrackedDeviceCount) return false;
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, poses, device + 1);
    if (!poses[device].bPoseIsValid) return false;
    out = poses[device].mDeviceToAbsoluteTracking;
    return true;
  }
  void placeAtHead() {
    vr::HmdMatrix34_t head = fromAxes({1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 1.6f, 0});
    deviceSeen(vr::VRSystem(), vr::k_unTrackedDeviceIndex_Hmd, head);
    current = places.room.pose(head);
    overlay->SetOverlayWidthInMeters(surface, widthMeters());
    overlay->SetOverlayTransformAbsolute(surface, vr::TrackingUniverseStanding, &current);
  }
  // ---- the handle: moving and resizing ----
  void beginHold(vr::IVRSystem *system, vr::TrackedDeviceIndex_t device, bool grip) {
    vr::HmdMatrix34_t controller{};
    if (!deviceSeen(system, device, controller)) return;
    held = current; heldWidth = widthMeters(); resizing = grip;
    inController = compose(rigidInverse(controller), current);
    if (grip && !laserOnPlane(controller, gripStart)) return;
    holdDevice = device; triggerSeen = false; sinceHoldEvent.restart();
  }
  // Where `controller`'s laser meets the keyboard's plane as it was when the grip was pressed.
  bool laserOnPlane(const vr::HmdMatrix34_t &controller, V3 &out) const {
    const V3 from = column(controller, 3), along = column(controller, 2) * -1.0f, normal = column(held, 2);
    const float facing = dot(along, normal);
    if (std::abs(facing) < 1e-3f) return false;
    const float distance = dot(column(held, 3) - from, normal) / facing;
    if (!(distance > 0 && distance < 6)) return false;
    out = from + along * distance;
    return true;
  }
  bool triggerHeld(vr::IVRSystem *system) {
    if (gate)
      if (const auto physical = gate->physicalTrigger(holdDevice)) {
        if (*physical) { triggerSeen = true; sinceHoldEvent.restart(); }
        return *physical || !triggerSeen;
      }
    vr::VRControllerState_t state{};
    if (!system || !system->GetControllerState(holdDevice, &state, sizeof(state))) return true;
    if (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger)) { triggerSeen = true; sinceHoldEvent.restart(); return true; }
    return !triggerSeen;  // never seen pressed (a runtime that doesn't say): the release event or quiet ends it
  }
  void follow(vr::IVRSystem *system) {
    vr::HmdMatrix34_t controller{};
    if (!triggerHeld(system) || sinceHoldEvent.elapsed() > kHoldQuietMs || !deviceSeen(system, holdDevice, controller)) {
      endHold(true);
      return;
    }
    if (!resizing) {
      current = level(compose(controller, inController));
    } else {
      V3 hit;
      if (!laserOnPlane(controller, hit)) return;
      const float aspect = float(pixelsH) / float(std::max(1, pixelsW)), heldHeight = heldWidth * aspect;
      const V3 x = unit(column(held, 0)), y = unit(column(held, 1));
      const V3 diagonal = x * heldWidth - y * heldHeight;
      const float span = length(diagonal), base = widthUnits * kUnitM;
      const float width = std::clamp(heldWidth * (span + dot(hit - gripStart, diagonal * (1.0f / span))) / span, base * 0.5f, base * 2.0f);
      const V3 topLeft = column(held, 3) - x * (heldWidth / 2) + y * (heldHeight / 2);
      const V3 centre = topLeft + x * (width / 2) - y * (width * aspect / 2);
      current = held;
      for (int r = 0; r < 3; ++r) current.m[r][3] = r == 0 ? centre.x : r == 1 ? centre.y : centre.z;
      scale = width / base;
      overlay->SetOverlayWidthInMeters(surface, width);
    }
    overlay->SetOverlayTransformAbsolute(surface, vr::TrackingUniverseStanding, &current);
  }
  // The thumbstick while it is held: further away or nearer along the controller's hold on it.
  void push(float ydelta) {
    const V3 offset = column(inController, 3);
    const float distance = length(offset);
    if (distance < 0.01f) return;
    const float next = std::clamp(distance * (1.0f + ydelta * 0.08f), 0.1f, 2.5f);
    for (int r = 0; r < 3; ++r) inController.m[r][3] *= next / distance;
  }
  void endHold(bool keep) {
    if (!holding()) return;
    holdDevice = vr::k_unTrackedDeviceIndexInvalid;
    if (!keep) return;
    if (resizing) {
      const int percent = int(std::lround(std::clamp(scale, 0.5f, 2.0f) * 20)) * 5;
      log(QString("FrameWork keyboard resized to %1%").arg(percent));
      if (resized) resized(percent);
      return;
    }
    vr::HmdMatrix34_t head{};
    if (!deviceSeen(vr::VRSystem(), vr::k_unTrackedDeviceIndex_Hmd, head)) return;
    places.room = KeyboardRoom::from(current, head);
    log(QString("FrameWork keyboard moved: %1 m ahead, %2 m right, %3 m up, tilted %4°, turned %5°")
        .arg(places.room.ahead, 0, 'f', 2).arg(places.room.right, 0, 'f', 2).arg(places.room.up, 0, 'f', 2)
        .arg(places.room.tilt, 0, 'f', 0).arg(places.room.turn, 0, 'f', 0));
    if (placed) placed();
  }

  vr::IVROverlay *overlay;
  KeyboardPlaces &places;
  QString pageFile, script, mode, applied;  // what it is open for; what its page shows
  vr::VROverlayHandle_t surface = vr::k_ulOverlayHandleInvalid;
  std::unique_ptr<QWebEngineView> view;
  BridgePage *page = nullptr;
  bool loaded = false, failed = false, visible = false, uploaded = false, down = false, fresh = false;
  bool resizing = false, triggerSeen = false;
  QByteArray picture;
  // Its page's size (pixels, for a 75% layout until it says) and where the handle strip starts.
  float widthUnits = 18.05f, scale = 1.0f;
  int pixelsW = 1011, pixelsH = 410, keysPx = 345;
  QPoint at;
  vr::TrackedDeviceIndex_t holdDevice = vr::k_unTrackedDeviceIndexInvalid;
  vr::HmdMatrix34_t current{}, held{}, inController{};
  float heldWidth = 0;
  V3 gripStart;
  QElapsedTimer sinceInput, sinceDirty, sinceUpload, sinceUsed, sinceShown, sinceHoldEvent, sinceResized;
};

// KeyboardDock: the resize grip on SteamVR's keyboard.
// Part of frame_overlay.cpp, included after its anonymous namespace at this point: one translation unit,
// so it uses what the file defines above it (and WristMenu). Not a standalone header.
#pragma once
// Steam places its keyboard (FrameWork's own and Steam's: Steam draws both), and its own handle
// moves it. FrameWork placing it was retired in beta.17: Steam takes its keyboard back at any click
// elsewhere (and for its own text boxes), and SteamVR hides the controllers from every other app
// while its keyboard shows.
//
// At the keyboard's lower-right corner FrameWork adds a resize grip drawn like the Panel's (two
// diagonal lines, lit in the accent while pointed at or held). Where Steam's keyboard is can't be
// read as a transform (Steam mounts it), but where points on it are can
// (GetTransformForOverlayCoordinates): its corners are read each frame, so the grip follows the
// keyboard wherever Steam's handle puts it. Two ways to size it, between half and twice Steam's own
// width (saved as Controls → Keyboard → Size):
//   - point at it and push the thumbstick up or down (no click, so Steam's keyboard is left alone);
//   - hold it and move the laser: the keyboard grows or shrinks about its middle until let go. The
//     hands are hidden while the keyboard shows, so the drag follows the laser's places on the grip
//     itself (SteamVR keeps sending them to the surface pressed) or on a large faint surface laid
//     over the keyboard while it is held, whichever reports first.

// The keyboard's saved values: Steam's own keyboard width (what Size is a percentage of), kept so
// a size Steam kept from an earlier run isn't taken for its own. Saved with the panel placement as
// {steamWidth} (older saves' room places and openers are ignored).
struct KeyboardPlaces {
  float steamWidth = 0;
  QJsonObject json() const { QJsonObject o; if (steamWidth > 0) o["steamWidth"] = double(steamWidth); return o; }
  void load(const QJsonObject &o) {
    const double w = o.value("steamWidth").toDouble(0);
    if (std::isfinite(w) && w >= 0.1 && w <= 3) steamWidth = float(w);
  }
};

class KeyboardDock {
 public:
  KeyboardDock(vr::IVROverlay *overlay, WristMenu &primary, WristMenu &secondary)
      : overlay(overlay), arms{&primary, &secondary} {
    grip = make("framework.keyboard.grip", "FrameWork Keyboard Resize", 31);
    sizing = make("framework.keyboard.sizing", "FrameWork Keyboard Resizing", 32);
    for (vr::VROverlayHandle_t surface : {grip, sizing})
      if (surface != vr::k_ulOverlayHandleInvalid) overlay->SetOverlayInputMethod(surface, vr::VROverlayInputMethod_Mouse);
    if (grip != vr::k_ulOverlayHandleInvalid) overlay->SetOverlayFlag(grip, vr::VROverlayFlags_SendVRSmoothScrollEvents, true);
    clock.start();
  }
  // The keyboard shown `width` wide now (the grip held), and its size (% of Steam's own) let go at.
  std::function<void(float)> resizeTo;
  std::function<void(int)> resizeDone;
  LaserGate *gate = nullptr;
  KeyboardPlaces places;
  // The size it is shown at (Controls → Keyboard: a fraction of places.steamWidth).
  float scale = 1.0f;
  void setColors(QColor face, QColor accent, QColor blue, QColor soft) {
    if (face == colors[0] && accent == colors[1] && blue == colors[2] && soft == colors[3]) return;
    colors[0] = face; colors[1] = accent; colors[2] = blue; colors[3] = soft; gripDrawn = -1;
  }
  bool busy() const { return resizing; }
  bool resizingNow() const { return resizing; }
  void laserSurfaces(std::vector<LaserGate::Surface> &out) const {
    if (gripShown) out.push_back({grip, "the keyboard's resize grip"});
    if (sizingShown) out.push_back({sizing, "the keyboard's resize"});
  }
  // Ends a resize (the Keyboard system switched off, a Bracer's Keyboard button).
  void cancel() { if (resizing) endResize("ended"); }
  // Each frame. `keyboardNow`: Steam's keyboard overlay (invalid: the Keyboard system is off).
  void update(vr::IVRSystem *system, vr::VROverlayHandle_t keyboardNow) {
    if (!system) return;
    keyboard = keyboardNow;
    const bool visible = keyboard != vr::k_ulOverlayHandleInvalid && overlay->IsOverlayVisible(keyboard);
    if (!visible) readLogged = false;
    float width = 0;
    if (visible && places.steamWidth > 0 && read(width)) placeGrip(width);
    else { showGrip(false); if (resizing) endResize("the keyboard closed"); }
    pollGrip(system, width);
    // Sized by the thumbstick: saved once it rests.
    if (scrolled && clock.elapsed() - scrolledAt > 900) { scrolled = false; save(""); }
  }

 private:
  vr::VROverlayHandle_t make(const char *key, const char *name, uint32_t order) {
    vr::VROverlayHandle_t h = vr::k_ulOverlayHandleInvalid;
    if (overlay->CreateOverlay(key, name, &h) != vr::VROverlayError_None) return vr::k_ulOverlayHandleInvalid;
    overlay->SetOverlayFlag(h, vr::VROverlayFlags_IsPremultiplied, true);
    overlay->SetOverlayFlag(h, vr::VROverlayFlags_VisibleInDashboard, true);
    overlay->SetOverlaySortOrder(h, order);
    return h;
  }
  static void log(const QString &text) { sendLine(QJsonObject{{"type", "log"}, {"text", text}}); }
  // The keyboard's place now, from three of its points (lower left, lower right, upper left, in
  // its own coordinates: its mouse scale): its lower-right corner, its axes (x right, y up, z towards
  // the viewer) and its width in metres.
  V3 corner{}, axisX{1, 0, 0}, axisY{0, 1, 0}, axisZ{0, 0, 1};
  bool readLogged = false;
  float shape = 0.36f;  // height over width, as read
  bool read(float &width) {
    vr::HmdVector2_t scale{{1, 1}};
    if (overlay->GetOverlayMouseScale(keyboard, &scale) != vr::VROverlayError_None || scale.v[0] <= 0 || scale.v[1] <= 0)
      scale = {{1, 1}};
    vr::HmdMatrix34_t m00{}, m10{}, m01{};
    const auto e1 = overlay->GetTransformForOverlayCoordinates(keyboard, vr::TrackingUniverseStanding, {{0, 0}}, &m00);
    const auto e2 = overlay->GetTransformForOverlayCoordinates(keyboard, vr::TrackingUniverseStanding, {{scale.v[0], 0}}, &m10);
    const auto e3 = overlay->GetTransformForOverlayCoordinates(keyboard, vr::TrackingUniverseStanding, {{0, scale.v[1]}}, &m01);
    if (e1 != vr::VROverlayError_None || e2 != vr::VROverlayError_None || e3 != vr::VROverlayError_None) {
      if (!readLogged) log(QString("Keyboard resize grip: the keyboard's place can't be read (%1/%2/%3)").arg(int(e1)).arg(int(e2)).arg(int(e3)));
      readLogged = true;
      return false;
    }
    // The points give its lower-left corner and its axes; its coordinates don't span its whole width
    // (they read about 0.74 of it), so its size is SteamVR's width, and its height that width times
    // the shape the points give.
    const V3 p00 = column(m00, 3), p10 = column(m10, 3), p01 = column(m01, 3);
    const float across = length(p10 - p00), up = length(p01 - p00);
    float reported = 0; overlay->GetOverlayWidthInMeters(keyboard, &reported);
    if (!(across > 0.01f) || !(up > 0.01f) || !(reported > 0.05f && reported < 5)) {
      if (!readLogged) log(QString("Keyboard resize grip: the keyboard reads %1 x %2 (mouse scale %3 x %4, width %5 m)")
                               .arg(double(across), 0, 'f', 3).arg(double(up), 0, 'f', 3).arg(double(scale.v[0])).arg(double(scale.v[1]))
                               .arg(double(reported), 0, 'f', 3));
      readLogged = true;
      return false;
    }
    width = reported; shape = up / across;
    axisX = unit(p10 - p00); axisY = unit(p01 - p00); axisZ = unit(cross(axisX, axisY));
    corner = p00 + axisX * width;
    if (!readLogged) {
      uint32_t tw = 0, th = 0; overlay->GetOverlayTextureSize(keyboard, &tw, &th);
      vr::VRTextureBounds_t b{0, 0, 1, 1}; overlay->GetOverlayTextureBounds(keyboard, &b);
      log(QString("Keyboard resize grip on the keyboard: %1 m wide, %2 m tall (its points span %3 x %4 m; mouse scale %5 x %6; texture %7 x %8, bounds u %9-%10)")
              .arg(double(width), 0, 'f', 3).arg(double(width * shape), 0, 'f', 3).arg(double(across), 0, 'f', 3).arg(double(up), 0, 'f', 3)
              .arg(double(scale.v[0])).arg(double(scale.v[1])).arg(tw).arg(th).arg(double(b.uMin), 0, 'f', 2).arg(double(b.uMax), 0, 'f', 2));
      readLogged = true;
    }
    return true;
  }

  // ---- the grip ----
  // Its square: about 6% of the keyboard's width, centred just off its lower-right corner so the
  // lines sit on the corner's edge and most of it is beyond the keys.
  static float gripSize(float width) { return std::clamp(width * 0.06f, 0.025f, 0.045f); }
  void placeGrip(float width) {
    if (grip == vr::k_ulOverlayHandleInvalid) return;
    const float g = gripSize(width);
    const vr::HmdMatrix34_t pose = fromAxes(axisX, axisY, axisZ, corner + (axisX - axisY) * (g * 0.1f) + axisZ * 0.004f);
    if (!gripShown || std::memcmp(&pose, &gripPose, sizeof pose) != 0) {
      overlay->SetOverlayTransformAbsolute(grip, vr::TrackingUniverseStanding, &pose);
      gripPose = pose;
    }
    if (g != gripWidth || gripDrawn < 0) { gripWidth = g; overlay->SetOverlayWidthInMeters(grip, g); }
    const int look = gripHover || resizing ? 1 : 0;
    if (look != gripDrawn) drawGrip(look);
    showGrip(true);
  }
  void showGrip(bool want) {
    if (grip == vr::k_ulOverlayHandleInvalid || want == gripShown) return;
    if (want) overlay->ShowOverlay(grip); else { overlay->HideOverlay(grip); gripHover = false; }
    gripShown = want;
  }
  void upload(vr::VROverlayHandle_t surface, const QImage &image, float width) {
    overlay->SetOverlayRaw(surface, const_cast<uchar *>(image.constBits()), uint32_t(image.width()), uint32_t(image.height()), 4);
    overlay->SetOverlayWidthInMeters(surface, width);
    const vr::HmdVector2_t scale{{float(image.width()), float(image.height())}};
    overlay->SetOverlayMouseScale(surface, &scale);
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
  void pollGrip(vr::IVRSystem *system, float width) {
    vr::VREvent_t e;
    while (grip != vr::k_ulOverlayHandleInvalid && overlay->PollNextOverlayEvent(grip, &e, sizeof e)) {
      if (gate) gate->note(grip, e);
      if (e.eventType == vr::VREvent_MouseMove) {
        gripHover = true;
        if (resizing) { ++gripMoves; if (source != 2) { source = 1; dragOnGrip(e.data.mouse.x, e.data.mouse.y); } }
      } else if (e.eventType == vr::VREvent_FocusLeave) gripHover = false;
      else if (e.eventType == vr::VREvent_MouseButtonDown && e.data.mouse.button == vr::VRMouseButton_Left && !resizing && gripShown && width > 0)
        startResize(system, width, e.trackedDeviceIndex);
      else if (e.eventType == vr::VREvent_MouseButtonUp && resizing && clock.elapsed() - resizeFrom > 250) endResize("");
      else if (e.eventType == vr::VREvent_ScrollSmooth && !resizing && width > 0 && places.steamWidth > 0) {
        // Up grows it, down shrinks it: about a tenth of Steam's own width per full push.
        const float own = places.steamWidth;
        const float w = std::clamp(width + e.data.scroll.ydelta * own * 0.1f, own * 0.5f, own * 2.0f);
        if (std::abs(w - width) > 1e-4f) { scale = w / own; if (resizeTo) resizeTo(w); scrolled = true; scrolledAt = clock.elapsed(); }
      }
    }
    while (sizing != vr::k_ulOverlayHandleInvalid && overlay->PollNextOverlayEvent(sizing, &e, sizeof e)) {
      if (gate) gate->note(sizing, e);
      if (!resizing) continue;
      if (e.eventType == vr::VREvent_MouseMove) { ++sizingMoves; if (source != 1) { source = 2; dragTo(e.data.mouse.x, e.data.mouse.y); } }
      else if ((e.eventType == vr::VREvent_MouseButtonUp || e.eventType == vr::VREvent_MouseButtonDown) &&
               e.data.mouse.button == vr::VRMouseButton_Left && clock.elapsed() - resizeFrom > 250) endResize("");
    }
    // Held without a let-go seen (the laser left it): kept as it is after 20 s.
    if (resizing && clock.elapsed() - resizeFrom > 20000) endResize("held 20 s");
  }

  // ---- resizing ----
  static constexpr float kSizing = 1.6f;  // the unseen surface: metres across
  void startResize(vr::IVRSystem *system, float width, vr::TrackedDeviceIndex_t by) {
    if (sizing == vr::k_ulOverlayHandleInvalid) return;
    // Centred on the grip, a little in front of it, and fixed there while held (its mouse places
    // are measured from where the drag began).
    if (!sizingDrawn) {
      // Faint, not clear: a fully clear surface may not be one the laser stops on.
      QImage image(8, 8, QImage::Format_RGBA8888_Premultiplied); image.fill(QColor(0, 0, 0, 3));
      upload(sizing, image, kSizing); sizingDrawn = true;
    }
    const vr::HmdMatrix34_t pose = fromAxes(axisX, axisY, axisZ, column(gripPose, 3) + axisZ * 0.006f);
    overlay->SetOverlayTransformAbsolute(sizing, vr::TrackingUniverseStanding, &pose);
    overlay->SetOverlayWidthInMeters(sizing, kSizing);
    // Its mouse places in metres (y from the bottom).
    const vr::HmdVector2_t metres{{kSizing, kSizing}};
    overlay->SetOverlayMouseScale(sizing, &metres);
    overlay->ShowOverlay(sizing); sizingShown = true;
    resizing = true; resizeFrom = clock.elapsed(); sizeStart = width; sizeAspect = shape; originSet = false;
    source = 0; gripMoves = sizingMoves = 0; gripGrab = false; liveWidth = width;
    if (by < vr::k_unMaxTrackedDeviceCount) system->TriggerHapticPulse(by, 0, 2000);
    drawGrip(1);
  }
  // The laser at (mx, my) on the unseen surface: the keyboard's corner moved as far as the laser
  // has from where the drag began (along the corner's diagonal: its shape is kept; Steam holds its
  // middle, so the width changes twice as much), between half and twice Steam's own width.
  void dragTo(float mx, float my) {
    const float x = mx - kSizing / 2, y = my - kSizing / 2;
    if (!originSet) { originX = x; originY = y; originSet = true; }
    const float dx = x - originX, dy = y - originY, a = sizeAspect;
    const float own = places.steamWidth;
    const float w = std::clamp(sizeStart + 2 * (dx - dy * a) / (1 + a * a), own * 0.5f, own * 2.0f);
    scale = w / own; liveWidth = w;
    if (resizeTo) resizeTo(w);
  }
  // The laser at (mx, my) on the grip (128 units across, y from the bottom), which sits on the
  // corner and so moves as the keyboard does: the corner is moved on to where the laser holds the
  // grip now, measured from where on the grip it was first held.
  void dragOnGrip(float mx, float my) {
    const float x = (mx / 128.0f - 0.5f) * gripWidth, y = (my / 128.0f - 0.5f) * gripWidth;
    if (!gripGrab) { grabX = x; grabY = y; gripGrab = true; return; }
    const float dx = x - grabX, dy = y - grabY, a = sizeAspect, own = places.steamWidth;
    const float w = std::clamp(liveWidth + 2 * (dx - dy * a) / (1 + a * a), own * 0.5f, own * 2.0f);
    if (std::abs(w - liveWidth) < 1e-4f) return;
    liveWidth = w; scale = w / own;
    if (resizeTo) resizeTo(w);
  }
  void endResize(const QString &why) {
    resizing = false;
    if (sizingShown) { overlay->HideOverlay(sizing); sizingShown = false; }
    gripDrawn = -1;
    save(QString("%1 laser moves on the grip, %2 on the surface%3").arg(gripMoves).arg(sizingMoves)
             .arg(why.isEmpty() ? QString() : QString("; ") + why));
  }
  void save(const QString &note) {
    const int percent = int(std::lround(std::clamp(scale, 0.5f, 2.0f) * 100));
    scale = percent / 100.0f;
    log(QString("Keyboard: resized to %1%%2").arg(percent).arg(note.isEmpty() ? QString(" (thumbstick)") : QString(" (%1)").arg(note)));
    if (resizeDone) resizeDone(percent);
  }

  vr::IVROverlay *overlay;
  std::array<WristMenu *, 2> arms;
  vr::VROverlayHandle_t grip = vr::k_ulOverlayHandleInvalid, sizing = vr::k_ulOverlayHandleInvalid;
  vr::VROverlayHandle_t keyboard = vr::k_ulOverlayHandleInvalid;
  QColor colors[4] = {QColor(28, 31, 38), QColor(166, 117, 255), QColor(48, 185, 255), QColor(70, 76, 90)};
  bool gripShown = false, gripHover = false, sizingShown = false, sizingDrawn = false, resizing = false;
  bool originSet = false, gripGrab = false, scrolled = false;
  int source = 0, gripMoves = 0, sizingMoves = 0;  // source: 1 the grip, 2 the surface
  float grabX = 0, grabY = 0, liveWidth = 0;
  qint64 scrolledAt = 0;
  int gripDrawn = -1;
  float gripWidth = 0.03f, sizeAspect = 0.36f, sizeStart = 0, originX = 0, originY = 0;
  vr::HmdMatrix34_t gripPose{};
  QElapsedTimer clock; qint64 resizeFrom = 0;
};

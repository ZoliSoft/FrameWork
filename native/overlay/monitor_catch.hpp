// MonitorCatch: the PC's monitors pressable while SteamVR's keyboard shows.
// Part of frame_overlay.cpp, included after its anonymous namespace at this point: one translation unit,
// so it uses what the file defines above it. Not a standalone header.
#pragma once
// While SteamVR's keyboard shows, SteamVR gives the controllers to no other app: the PC's Monitors helper
// hears no trigger and its monitors (in the streamed picture, not the Frame's surfaces) get no laser. So
// for as long as the keyboard shows, an invisible surface the shape of each monitor (where it shows in
// the Frame's room, as wide and as curved: the monitor_dock targets) takes Steam's laser, and its press,
// drag and release go to the PC as `monitor_press` lines (framework/monitor_press.py), at the point in
// OpenVR's unit mouse scale (from the lower left), as the helper's own monitors read the laser.
// Only while the helper takes them (its frame_press feature). The laser's moves between presses go too
// (`hover`), so the PC's pointer is there before a press, as with the helper's own laser (apps such
// as VSCodium took no press that came with the pointer's first move there).
// The Frame's own surfaces (SteamVR's keyboard, FrameWork's panels) draw over the streamed picture,
// even where they stand behind a monitor in the room, and SteamVR's laser takes the nearest surface it
// meets: there, a press surface would take the press meant for them (seen 2026-12-14: Steam's keyboard,
// behind a monitor, could not be pressed again after a press on the monitor). So each press surface has a
// hole (its intersection mask) where one of them stands behind it as seen from the head, a margin wider
// for the hand being below the eyes. Not by the hands' lasers: SteamVR gives other apps no controller
// poses while its keyboard shows. Never by hiding a press surface either: SteamVR hands its keyboard to
// the surface last pressed, and the keyboard closes with its owner (seen 2026-12-15), so the keyboard is
// FrameWork's on these surfaces too (owns, keyboardEvents).
// How the mask's rectangles read (OpenVR does not say which way up) is measured once on a shown surface
// (learnMask); until it is known, or if it cannot be, there are no holes.
class MonitorCatch {
 public:
  static constexpr int kMost = 16;
  static constexpr qint64 kTargetsMs = 30000;  // the last targets stand this long (monitors stay put)
  static constexpr qint64 kMoveMs = 33;         // a drag's (or the hover's) moves at most this often
  static constexpr qint64 kHolesMs = 100;       // holes measured again at most this often
  static constexpr float kHoleMargin = 0.08f;   // metres around a hole: the hand is not at the eye
  static constexpr int kSamplesX = 9, kSamplesY = 5;   // points looked through on each surface above
  LaserGate *gate = nullptr;
  // SteamVR's keyboard events that came to a press surface (the keyboard's owner after a press there).
  std::function<void(const vr::VREvent_t &)> keyboardEvents;
  explicit MonitorCatch(vr::IVROverlay *overlay) : overlay(overlay) {}
  // From each valid monitor_dock message: the monitors shown and whether the PC takes presses.
  void setTargets(const QJsonArray &list, bool taken) {
    targets.clear();
    pressesTaken = taken;
    if (taken)
      for (const auto &value : list) {
        const QJsonObject t = value.toObject();
        Target target;
        target.id = t.value("id").toString();
        const double w = t.value("width_m").toDouble(), h = t.value("height_m").toDouble(), curve = t.value("curvature").toDouble(-1);
        if (target.id.isEmpty() || !t.value("visible").toBool() || !monitorMatrix(t.value("pose"), target.pose) ||
            !(w >= 0.15 && w <= 8 && h >= 0.01 && h <= 20 && curve >= 0 && curve <= 0.35)) continue;
        target.width = float(w); target.aspect = float(w / h); target.curve = float(curve);
        if (int(targets.size()) < kMost) targets.push_back(target);
      }
    sinceTargets.start();
  }
  // The tracking origin changed: the targets' places are in another space.
  void forget() { targets.clear(); }
  // One of the press surfaces (SteamVR may hand its keyboard to one).
  bool owns(vr::VROverlayHandle_t handle) const {
    if (handle == vr::k_ulOverlayHandleInvalid) return false;
    for (const Slot &s : places) if (s.handle == handle) return true;
    return false;
  }
  // Every frame: `wanted` while SteamVR's keyboard shows; `above`, the Frame's surfaces that take the
  // laser (SteamVR's keyboard among them), and `head`, the headset's pose (none: no holes).
  void update(bool wanted, const std::vector<vr::VROverlayHandle_t> &above = {}, const vr::HmdMatrix34_t *head = nullptr) {
    const bool fresh = sinceTargets.isValid() && sinceTargets.elapsed() < kTargetsMs;
    bool placed = false;
    for (int i = 0; i < kMost; ++i) {
      Slot &s = places[i];
      const Target *t = wanted && fresh && i < int(targets.size()) ? &targets[i] : nullptr;
      if (s.down && (!t || t->id != s.id)) letGo(s);
      if (!t) { if (s.shown) { overlay->HideOverlay(s.handle); s.shown = false; } continue; }
      if (!make(s, i)) continue;
      s.id = t->id;
      const QByteArray place = QByteArray(reinterpret_cast<const char *>(&t->pose), sizeof t->pose) +
                               QByteArray::number(t->width) + ' ' + QByteArray::number(t->aspect) + ' ' + QByteArray::number(t->curve);
      if (place != s.place) {
        s.place = place; placed = true;
        overlay->SetOverlayWidthInMeters(s.handle, t->width);
        overlay->SetOverlayTexelAspect(s.handle, t->aspect);   // a 1 x 1 picture, as tall as the monitor
        overlay->SetOverlayCurvature(s.handle, t->curve);
        overlay->SetOverlayTransformAbsolute(s.handle, vr::TrackingUniverseStanding, &t->pose);
        s.width = t->width; s.aspect = t->aspect; s.facing = column(t->pose, 2);
      }
      if (!s.shown && overlay->ShowOverlay(s.handle) == vr::VROverlayError_None) s.shown = true;
    }
    // A line each time the press surfaces come or go (and why there are none: no monitors from the
    // PC, a stale list, or the PC taking no presses), so a headset test's log says whether they were up.
    int up = 0;
    for (const Slot &s : places) up += s.shown ? 1 : 0;
    if (wanted && up != reportedUp)
      note(up ? QString("Monitor presses: %1 surface(s) over the monitors while the keyboard shows").arg(up)
              : QString("Monitor presses: none while the keyboard shows (%1)")
                    .arg(!pressesTaken ? "the PC takes no presses" : targets.empty() ? "no monitors from the PC" : "the monitors' places are stale"));
    if (wanted && up != reportedUp) reportedUp = up;
    if (!wanted) reportedUp = -1;
    if (head && (placed || !sinceHoles.isValid() || sinceHoles.elapsed() >= kHolesMs)) {
      sinceHoles.start();
      cutHoles(above, column(*head, 3));
    }
    poll();
  }
  void laserSurfaces(std::vector<LaserGate::Surface> &out) const {
    for (const Slot &s : places) if (s.shown) out.push_back({s.handle, "a monitor"});
  }

 private:
  struct Target { QString id; vr::HmdMatrix34_t pose{}; float width = 0, aspect = 1, curve = 0; };
  struct Rect { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; };   // mouse units (0-1), y from the bottom
  struct Slot {
    vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid;
    bool shown = false, down = false;
    QString id; QByteArray place;
    float x = 0, y = 0; QElapsedTimer sinceMove;
    float width = 1, aspect = 1; V3 facing{0, 0, 1};
    std::vector<Rect> holes;   // as last masked
  };
  // How the intersection mask reads, measured by learnMask: unknown until a surface shows.
  enum class MaskReads { Unknown, AsMouse, Flipped, UpFromTop, Unusable };
  bool make(Slot &s, int i) {
    if (s.handle != vr::k_ulOverlayHandleInvalid) return true;
    const QByteArray key = "framework.monitor.press." + QByteArray::number(i);
    if (overlay->CreateOverlay(key.constData(), "FrameWork Monitor Press", &s.handle) != vr::VROverlayError_None) {
      s.handle = vr::k_ulOverlayHandleInvalid; return false;
    }
    uint32_t clear = 0;
    const vr::HmdVector2_t unit{{1, 1}};
    overlay->SetOverlayRaw(s.handle, &clear, 1, 1, 4);
    overlay->SetOverlayMouseScale(s.handle, &unit);
    overlay->SetOverlayInputMethod(s.handle, vr::VROverlayInputMethod_Mouse);
    overlay->SetOverlaySortOrder(s.handle, 0);
    return true;
  }
  void send(const Slot &s, const char *phase) {
    sendLine(QJsonObject{{"type", "monitor_press"}, {"screen", s.id}, {"phase", phase},
                         {"x", double(s.x)}, {"y", double(s.y)}});
  }
  void letGo(Slot &s) { s.down = false; send(s, "up"); }
  void note(const QString &text) { sendLine(QJsonObject{{"type", "log"}, {"text", text}}); }
  // Where the ray from `from` towards `to` meets the surface (its mouse point), when it does before `to`.
  bool through(vr::VROverlayHandle_t h, V3 from, V3 to, float &x, float &y, float &distance) const {
    const V3 along = to - from;
    if (length(along) < 1e-4f) return false;
    const V3 direction = unit(along);
    vr::VROverlayIntersectionParams_t ray{};
    ray.eOrigin = vr::TrackingUniverseStanding;
    ray.vSource = {{from.x, from.y, from.z}}; ray.vDirection = {{direction.x, direction.y, direction.z}};
    vr::VROverlayIntersectionResults_t hit{};
    if (!overlay->ComputeOverlayIntersection(h, &ray, &hit) || !(hit.fDistance > 0) || hit.fDistance > length(along) + 0.01f ||
        hit.vUVs.v[0] < 0 || hit.vUVs.v[0] > 1 || hit.vUVs.v[1] < 0 || hit.vUVs.v[1] > 1) return false;
    x = hit.vUVs.v[0]; y = uvFlipped ? 1 - hit.vUVs.v[1] : hit.vUVs.v[1]; distance = hit.fDistance;
    return true;
  }
  // The room point of a mouse point on a surface whose mouse scale is `scale`.
  bool at(vr::VROverlayHandle_t h, float x, float y, V3 &point) const {
    vr::HmdMatrix34_t m{};
    if (overlay->GetTransformForOverlayCoordinates(h, vr::TrackingUniverseStanding, {{x, y}}, &m) != vr::VROverlayError_None) return false;
    point = column(m, 3);
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
  }
  bool mask(Slot &s, const std::vector<Rect> &allowed) {
    std::vector<vr::VROverlayIntersectionMaskPrimitive_t> list;
    for (const Rect &r : allowed) {
      vr::VROverlayIntersectionMaskPrimitive_t p{};
      p.m_nPrimitiveType = vr::OverlayIntersectionPrimitiveType_Rectangle;
      const float top = reads == MaskReads::Flipped ? 1 - r.y1 : reads == MaskReads::UpFromTop ? r.y1 : r.y0;
      p.m_Primitive.m_Rectangle = {r.x0, top, r.x1 - r.x0, r.y1 - r.y0};
      list.push_back(p);
    }
    return overlay->SetOverlayIntersectionMask(s.handle, list.empty() ? nullptr : list.data(), uint32_t(list.size())) == vr::VROverlayError_None;
  }
  // Which way up the mask's rectangles (and the intersections' UVs) read, from rays at two points of a
  // shown surface, with a mask over either half.
  void learnMask(Slot &s) {
    V3 low, high;
    if (!at(s.handle, .5f, .25f, low) || !at(s.handle, .5f, .75f, high)) return;
    const auto hits = [&](V3 point, float &y) {
      float x = 0, d = 0;
      return through(s.handle, point + s.facing * .5f, point - s.facing * .01f, x, y, d);
    };
    float lowY = -1, highY = -1;
    if (!hits(low, lowY) || !hits(high, highY)) {   // not shown to the eyes yet: later
      if (!missedNoted) { missedNoted = true; note("Monitor presses: a surface took no test ray yet; holes wait until one does"); }
      return;
    }
    uvFlipped = lowY > highY;
    const auto halves = [&](float top, bool &a, bool &b) {
      vr::VROverlayIntersectionMaskPrimitive_t p{};
      p.m_nPrimitiveType = vr::OverlayIntersectionPrimitiveType_Rectangle;
      p.m_Primitive.m_Rectangle = {0, top, 1, .5f};
      float y = 0;
      overlay->SetOverlayIntersectionMask(s.handle, &p, 1);
      a = hits(low, y); b = hits(high, y);
    };
    bool lowA = false, highA = false, lowB = false, highB = false;
    halves(0, lowA, highA); halves(.5f, lowB, highB);
    overlay->SetOverlayIntersectionMask(s.handle, nullptr, 0);
    float y = 0;
    const bool cleared = hits(low, y) && hits(high, y);
    reads = !cleared ? MaskReads::Unusable :
            lowA && !highA && !lowB && highB ? MaskReads::AsMouse :
            !lowA && highA && lowB && !highB ? MaskReads::Flipped :
            !lowA && !highA && lowB && !highB ? MaskReads::UpFromTop : MaskReads::Unusable;
    note(reads == MaskReads::Unusable
         ? QString("Monitor presses: SteamVR's intersection masks could not be measured (%1%2 %3%4, cleared %5): "
                   "no holes for the surfaces behind the monitors").arg(lowA).arg(highA).arg(lowB).arg(highB).arg(cleared)
         : QString("Monitor presses: holes where the keyboard or a panel stands behind a monitor (masks read %1)")
               .arg(reads == MaskReads::AsMouse ? "as the mouse" : reads == MaskReads::Flipped ? "upside down" : "up from their top"));
  }
  // The holes in each press surface, and its mask: everywhere but them.
  void cutHoles(const std::vector<vr::VROverlayHandle_t> &above, V3 eye) {
    for (Slot &s : places) {
      if (!s.shown) continue;
      if (reads == MaskReads::Unknown) learnMask(s);
      if (reads == MaskReads::Unknown || reads == MaskReads::Unusable) return;
      // Measured without a mask (a ray through a hole might not count).
      if (!s.holes.empty()) overlay->SetOverlayIntersectionMask(s.handle, nullptr, 0);
      std::vector<Rect> holes;
      for (const auto h : above) {
        vr::HmdVector2_t scale{};
        if (h == vr::k_ulOverlayHandleInvalid || !overlay->IsOverlayVisible(h) ||
            overlay->GetOverlayMouseScale(h, &scale) != vr::VROverlayError_None || !(scale.v[0] > 0 && scale.v[1] > 0)) continue;
        Rect hole{2, 2, -1, -1};
        for (int i = 0; i < kSamplesX; ++i)
          for (int j = 0; j < kSamplesY; ++j) {
            V3 point; float x = 0, y = 0, d = 0;
            if (at(h, scale.v[0] * i / (kSamplesX - 1), scale.v[1] * j / (kSamplesY - 1), point) &&
                through(s.handle, eye, point, x, y, d) && d + 0.02f < length(point - eye)) {
              hole.x0 = std::min(hole.x0, x); hole.x1 = std::max(hole.x1, x);
              hole.y0 = std::min(hole.y0, y); hole.y1 = std::max(hole.y1, y);
            }
          }
        if (hole.x1 < hole.x0) continue;
        const float mx = kHoleMargin / s.width, my = kHoleMargin * s.aspect / s.width;
        holes.push_back({std::max(0.f, hole.x0 - mx), std::max(0.f, hole.y0 - my), std::min(1.f, hole.x1 + mx), std::min(1.f, hole.y1 + my)});
      }
      if (holes.empty() && s.holes.empty()) continue;
      if (!holes.empty() || !s.holes.empty()) mask(s, outside(holes));
      s.holes = holes;
    }
  }
  // The rectangles covering [0,1]^2 but the holes (at most OpenVR's count: past it, their outline).
  static std::vector<Rect> outside(std::vector<Rect> holes) {
    if (holes.empty()) return {};
    for (int pass = 0; pass < 2; ++pass) {
      std::vector<float> xs{0, 1}, ys{0, 1};
      for (const Rect &r : holes) { xs.push_back(r.x0); xs.push_back(r.x1); ys.push_back(r.y0); ys.push_back(r.y1); }
      for (auto *v : {&xs, &ys}) { std::sort(v->begin(), v->end()); v->erase(std::unique(v->begin(), v->end()), v->end()); }
      std::vector<Rect> out, row, last;
      for (size_t j = 0; j + 1 < ys.size(); ++j) {
        row.clear();
        const float cy = (ys[j] + ys[j + 1]) / 2;
        for (size_t i = 0; i + 1 < xs.size(); ++i) {
          const float cx = (xs[i] + xs[i + 1]) / 2;
          const bool open = std::none_of(holes.begin(), holes.end(), [&](const Rect &r) { return cx > r.x0 && cx < r.x1 && cy > r.y0 && cy < r.y1; });
          if (!open) continue;
          if (!row.empty() && row.back().x1 == xs[i]) row.back().x1 = xs[i + 1];
          else row.push_back({xs[i], ys[j], xs[i + 1], ys[j + 1]});
        }
        // A band with the same spans as the one below it extends those.
        const bool same = row.size() == last.size() &&
            std::equal(row.begin(), row.end(), last.begin(), [](const Rect &a, const Rect &b) { return a.x0 == b.x0 && a.x1 == b.x1; });
        if (same) for (size_t k = 0; k < row.size(); ++k) out[out.size() - row.size() + k].y1 = ys[j + 1];
        else out.insert(out.end(), row.begin(), row.end());
        last = row;
      }
      if (out.size() <= vr::k_unMaxOverlayIntersectionMaskPrimitivesCount) return out;
      Rect all{1, 1, 0, 0};
      for (const Rect &r : holes) { all.x0 = std::min(all.x0, r.x0); all.y0 = std::min(all.y0, r.y0); all.x1 = std::max(all.x1, r.x1); all.y1 = std::max(all.y1, r.y1); }
      holes = {all};
    }
    return {};
  }
  void poll() {
    for (Slot &s : places) {
      if (!s.shown) continue;
      vr::VREvent_t e;
      while (overlay->PollNextOverlayEvent(s.handle, &e, sizeof e)) {
        if (e.eventType == vr::VREvent_KeyboardCharInput || e.eventType == vr::VREvent_KeyboardDone ||
            e.eventType == vr::VREvent_KeyboardClosed || e.eventType == vr::VREvent_KeyboardClosed_Global) {
          if (keyboardEvents) keyboardEvents(e);
          continue;
        }
        if (gate) gate->note(s.handle, e);
        const bool mouse = e.eventType == vr::VREvent_MouseMove || e.eventType == vr::VREvent_MouseButtonDown ||
                           e.eventType == vr::VREvent_MouseButtonUp;
        if (!mouse || !std::isfinite(e.data.mouse.x) || !std::isfinite(e.data.mouse.y)) continue;
        const float x = std::clamp(e.data.mouse.x, 0.f, 1.f), y = std::clamp(e.data.mouse.y, 0.f, 1.f);
        const bool left = e.data.mouse.button & vr::VRMouseButton_Left;
        if (e.eventType == vr::VREvent_MouseButtonDown && left) {
          s.x = x; s.y = y; s.down = true; s.sinceMove.start(); send(s, "down");
        } else if (e.eventType == vr::VREvent_MouseButtonUp && left && s.down) {
          s.x = x; s.y = y; letGo(s);
        } else if (e.eventType == vr::VREvent_MouseMove && (x != s.x || y != s.y)) {
          s.x = x; s.y = y;
          if (!s.sinceMove.isValid() || s.sinceMove.elapsed() >= kMoveMs) { s.sinceMove.start(); send(s, s.down ? "move" : "hover"); }
        }
      }
    }
  }
  vr::IVROverlay *overlay;
  std::vector<Target> targets;
  Slot places[kMost];
  QElapsedTimer sinceTargets, sinceHoles;
  MaskReads reads = MaskReads::Unknown;
  int reportedUp = -1;          // press surfaces last logged as up (-1: keyboard down)
  bool pressesTaken = false, missedNoted = false;
  bool uvFlipped = false;   // the intersections' UVs run from the top (measured with the mask)
};

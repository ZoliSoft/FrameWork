// LaserGate: which surface SteamVR's laser may click, and when.
// Part of frame_overlay.cpp, included after its anonymous namespace at this point: one translation unit,
// so it uses what the file defines above it. Not a standalone header.
#pragma once
// SteamVR's laser takes the controllers away from the game whenever a visible overlay has
// MakeOverlaysInteractiveIfVisible. FrameWork's surfaces always take the laser's mouse input,
// but ask for the laser only while a controller points at one of them (or the laser is in use
// on one), so a game keeps its input until the user aims at FrameWork.
class LaserGate {
 public:
  static int64_t clockMs(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
  void physicalInput(const QJsonObject &input){
    const auto sequence=input.value("sample_id").toDouble(-1),clock=input.value("frame_clock_ms").toDouble(-1);const auto now=clockMs();
    if(!std::isfinite(sequence)||sequence<0||sequence!=std::floor(sequence)||sequence>9007199254740992.0||sequence<=physicalSequence || !std::isfinite(clock)||clock<0||clock>now||now-clock>500)return;
    const auto values=input.value("hands").toObject();if(values.size()!=2)return;
    bool known[2]{},pressed[2]{};
    for(int i=0;i<2;++i){const auto h=values.value(i?"right":"left").toObject();if(!h.value("trigger_known").isBool() || !h.value("trigger").isBool())return;
      known[i]=h.value("trigger_known").toBool();pressed[i]=h.value("trigger").toBool();if(pressed[i]&&!known[i])return;}
    physicalSequence=sequence;physicalExpires=int64_t(clock)+500;
    for(int i=0;i<2;++i){physicalKnown[i]=known[i];physicalPressed[i]=pressed[i];}
  }
  std::vector<vr::HmdVector3_t> hitPoints(vr::VROverlayHandle_t surface,vr::TrackedDeviceIndex_t preferred){
    std::vector<vr::HmdVector3_t> out;auto *system=vr::VRSystem();if(!system)return out;
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding,0,poses,vr::k_unMaxTrackedDeviceCount);
    const bool specific=preferred!=vr::k_unTrackedDeviceIndexInvalid && std::any_of(std::begin(hands),std::end(hands),[&](const auto &h){return h.device==preferred;});
    for(const auto &h:hands){
      if((specific && h.device!=preferred) || h.device>=vr::k_unMaxTrackedDeviceCount || !poses[h.device].bPoseIsValid || !poses[h.device].bDeviceIsConnected)continue;
      const auto &m=poses[h.device].mDeviceToAbsoluteTracking;const V3 from=apply(m,h.at),direction=unit(apply(m,h.at+h.forward)-from);
      vr::VROverlayIntersectionParams_t p{};p.eOrigin=vr::TrackingUniverseStanding;p.vSource={{from.x,from.y,from.z}};p.vDirection={{direction.x,direction.y,direction.z}};
      vr::VROverlayIntersectionResults_t hit{};
      if(overlay->ComputeOverlayIntersection(surface,&p,&hit) && hit.fDistance>0 && hit.fDistance<6)
        out.push_back({{from.x+direction.x*hit.fDistance,from.y+direction.y*hit.fDistance,from.z+direction.z*hit.fDistance}});
    }
    return out;
  }
  QJsonObject pointerDistances(const std::vector<vr::VROverlayHandle_t> &surfaces){
    QJsonObject result;auto *system=vr::VRSystem();if(!system)return result;
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding,0,poses,vr::k_unMaxTrackedDeviceCount);
    for(int i=0;i<2;++i){const auto &h=hands[i];float distance=6;
      if(h.device>=vr::k_unMaxTrackedDeviceCount || !poses[h.device].bPoseIsValid || !poses[h.device].bDeviceIsConnected)continue;
      const auto &m=poses[h.device].mDeviceToAbsoluteTracking;const V3 from=apply(m,h.at),direction=unit(apply(m,h.at+h.forward)-from);
      vr::VROverlayIntersectionParams_t p{};p.eOrigin=vr::TrackingUniverseStanding;p.vSource={{from.x,from.y,from.z}};p.vDirection={{direction.x,direction.y,direction.z}};
      for(auto surface:surfaces)if(surface && overlay->IsOverlayVisible(surface)){
        vr::VROverlayIntersectionResults_t hit{};if(overlay->ComputeOverlayIntersection(surface,&p,&hit) && hit.fDistance>0 && hit.fDistance<distance)distance=hit.fDistance;
      }
      result.insert(i?"right":"left",distance<6?QJsonValue(distance):QJsonValue());
    }
    return result;
  }
  struct TriggerRay {vr::TrackedDeviceIndex_t device;bool known=false,pressed=false,rising=false;vr::HmdVector3_t point{};vr::VROverlayHandle_t surface=0;vr::VREvent_Mouse_t mouse{};};
  // Fresh trigger edges use the same model-tip ray as laser focus. This covers
  // streamed runtimes that omit MouseButtonDown on a docked Command Bar.
  std::array<TriggerRay,2> triggerRays(vr::VROverlayHandle_t surface,const MouseMap &map) {
    std::array<TriggerRay,2> out{};auto *system=vr::VRSystem();if(!system)return out;
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding,0,poses,vr::k_unMaxTrackedDeviceCount);
    for(int i=0;i<2;++i){auto &h=hands[i];auto &r=out[i];r.device=h.device;
      if(triggerDevices[i]!=h.device){triggerKnown[i]=false;triggerDevices[i]=h.device;}
      vr::VRControllerState_t state{};
      r.known=h.device<vr::k_unMaxTrackedDeviceCount && poses[h.device].bPoseIsValid && poses[h.device].bDeviceIsConnected && system->GetControllerState(h.device,&state,sizeof(state));
      const int physicalHand=i;
      const bool physical=physicalHand>=0 && clockMs()<=physicalExpires && physicalKnown[physicalHand] && h.device<vr::k_unMaxTrackedDeviceCount && poses[h.device].bPoseIsValid && poses[h.device].bDeviceIsConnected;
      if(physical)r.known=true;
      if(r.known){r.pressed=state.ulButtonPressed&vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger);
        for(int axis=0;axis<5;++axis)if(system->GetInt32TrackedDeviceProperty(h.device,vr::ETrackedDeviceProperty(int(vr::Prop_Axis0Type_Int32)+axis))==vr::k_eControllerAxis_Trigger)
          r.pressed|=state.rAxis[axis].x>=(triggerHeld[i]?0.15f:0.30f);
        if(physical)r.pressed=physicalPressed[physicalHand];
        const auto &m=poses[h.device].mDeviceToAbsoluteTracking;
        const V3 from=apply(m,h.at),direction=unit(apply(m,h.at+h.forward)-from);
        vr::VROverlayIntersectionParams_t p{};p.eOrigin=vr::TrackingUniverseStanding;p.vSource={{from.x,from.y,from.z}};p.vDirection={{direction.x,direction.y,direction.z}};
        vr::VROverlayIntersectionResults_t hit{};
        if(surface && overlay->ComputeOverlayIntersection(surface,&p,&hit) && hit.fDistance>0 && hit.fDistance<6 && hit.vUVs.v[0]>=0 && hit.vUVs.v[0]<=1 && hit.vUVs.v[1]>=0 && hit.vUVs.v[1]<=1){
          r.surface=surface;r.point={{from.x+direction.x*hit.fDistance,from.y+direction.y*hit.fDistance,from.z+direction.z*hit.fDistance}};r.mouse.x=hit.vUVs.v[0]*map.w;r.mouse.y=hit.vUVs.v[1]*map.h;r.mouse.button=vr::VRMouseButton_Left;}
      }
      r.rising=r.known && triggerKnown[i] && r.pressed && !triggerHeld[i];triggerKnown[i]=r.known;triggerHeld[i]=r.pressed;
    }
    return out;
  }
  // A visible surface that takes the laser, and what to call it in the log.
  struct Surface { vr::VROverlayHandle_t handle; const char *name; };
  explicit LaserGate(vr::IVROverlay *overlay) : overlay(overlay) {
    sinceAim.start(); sinceEvent.start(); sinceDevices.start(); sinceCheck.start(); sinceStats.start();
  }
  bool active() const { return on; }
  // How long since the laser last pressed on one of FrameWork's surfaces (ms).
  int64_t lastPress() const { return pressedAt; }
  int64_t sincePress() const { return clockMs() - pressedAt; }
  // Called with the point (in the room) of each left click the laser makes on a surface.
  std::function<void(const vr::HmdVector3_t &)> clicked;
  std::optional<bool> physicalTrigger(vr::TrackedDeviceIndex_t device)const{
    if(clockMs()>physicalExpires)return {};
    for(int i=0;i<2;++i)if(hands[i].device==device && physicalKnown[i])return physicalPressed[i];
    return {};
  }
  // An event SteamVR's laser sent to one of the surfaces: it is in use there.
  void note(vr::VROverlayHandle_t surface, const vr::VREvent_t &event) {
    switch (event.eventType) {
      case vr::VREvent_MouseMove:
        ++moves;
        if (surface == aimed) ++agreed;
        break;
      case vr::VREvent_MouseButtonDown:
        down = true;
        if (event.data.mouse.button == vr::VRMouseButton_Left) pressedAt = clockMs() - int64_t(event.eventAgeSeconds * 1000);
        // Where the laser clicked, for whoever learns from it (the Visor's eye tracking).
        if (clicked && event.data.mouse.button == vr::VRMouseButton_Left) {
          const auto hits = hitPoints(surface, event.trackedDeviceIndex);
          if (hits.size() == 1) clicked(hits.front());
        }
        break;
      case vr::VREvent_MouseButtonUp: down = false; break;
      case vr::VREvent_ScrollSmooth: case vr::VREvent_ScrollDiscrete: break;
      default: return;
    }
    sinceEvent.restart(); used = true;
  }
  // Every frame. `busy`: something is held by the laser, or typed with SteamVR's keyboard.
  void update(const std::vector<Surface> &surfaces, bool busy) {
    bool want = false;
    const char *why = "";
    if (surfaces.empty()) {
      down = false; aimed = vr::k_ulOverlayHandleInvalid;
    } else {
      // About 30 looks a second: a few rays per controller, ~10 µs each.
      if (sinceCheck.elapsed() >= 30) {
        sinceCheck.restart();
        aimed = aim(surfaces);
        if (aimed != vr::k_ulOverlayHandleInvalid) { sinceAim.restart(); aimSeen = true; }
      }
      // A press whose release never came (the surface went away mid-press) stops counting.
      if (down && sinceEvent.elapsed() > 5000) down = false;
      if (busy) { want = true; why = "held"; }
      else if (down) { want = true; why = "pressed"; }
      else if (aimSeen && sinceAim.elapsed() < kHoldMs) { want = true; why = "aimed"; }
      else if (used && sinceEvent.elapsed() < kHoldMs) { want = true; why = "in use"; }
    }
    std::vector<vr::VROverlayHandle_t> next;
    if (want) for (const Surface &s : surfaces) next.push_back(s.handle);
    for (vr::VROverlayHandle_t h : flagged)
      if (std::find(next.begin(), next.end(), h) == next.end())
        overlay->SetOverlayFlag(h, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, false);
    for (vr::VROverlayHandle_t h : next)
      if (std::find(flagged.begin(), flagged.end(), h) == flagged.end())
        overlay->SetOverlayFlag(h, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, true);
    flagged = std::move(next);
    if (want != on) {
      on = want;
      if (on) {
        QString target = "FrameWork";
        for (const Surface &s : surfaces) if (s.handle == aimed) target = s.name;
        log(QString("Laser on (%1: %2)").arg(why, aimed != vr::k_ulOverlayHandleInvalid ? target : QString("FrameWork")));
        moves = agreed = 0; sinceStats.restart();
      } else {
        log("Laser off: the controllers are back with the game");
      }
    }
    // How often SteamVR's own laser was on the surface this aims at: a check of the aim.
    if (on && moves >= 30 && sinceStats.elapsed() > 10000) {
      log(QString("Laser aim check: %1 of %2 laser moves were on the surface aimed at").arg(agreed).arg(moves));
      moves = agreed = 0; sinceStats.restart();
    }
  }

 private:
  static constexpr qint64 kHoldMs = 600;
  struct Hand {
    vr::TrackedDeviceIndex_t device = vr::k_unTrackedDeviceIndexInvalid;
    std::string model;
    V3 at, forward{0, 0, -1};  // where the laser starts and goes, in the controller's space
  };
  static void log(const QString &text) { sendLine(QJsonObject{{"type", "log"}, {"text", text}}); }
  // The laser starts at the controller's tip (from SteamVR's model of it) and goes along its -Z;
  // without a tip, from the controller itself.
  void findTip(vr::IVRSystem *system, Hand &hand) {
    hand.at = {}; hand.forward = {0, 0, -1};
    char model[vr::k_unMaxPropertyStringSize] = {};
    system->GetStringTrackedDeviceProperty(hand.device, vr::Prop_RenderModelName_String, model, sizeof(model));
    hand.model = model;
    vr::IVRRenderModels *models = vr::VRRenderModels();
    vr::VRControllerState_t state{};
    vr::RenderModel_ControllerMode_State_t mode{};
    vr::RenderModel_ComponentState_t component{};
    if (models && model[0] && models->GetComponentState(model, "tip", &state, &mode, &component)) {
      const vr::HmdMatrix34_t &m = component.mTrackingToComponentLocal;
      const V3 forward = column(m, 2) * -1.0f;
      if (length(forward) > 0.5f) { hand.at = column(m, 3); hand.forward = unit(forward); }
    }
    log(QString("Laser aim: controller %1 ('%2') from %3, %4, %5 cm towards %6, %7, %8")
        .arg(hand.device).arg(model)
        .arg(hand.at.x * 100, 0, 'f', 1).arg(hand.at.y * 100, 0, 'f', 1).arg(hand.at.z * 100, 0, 'f', 1)
        .arg(hand.forward.x, 0, 'f', 2).arg(hand.forward.y, 0, 'f', 2).arg(hand.forward.z, 0, 'f', 2));
  }
  vr::VROverlayHandle_t cast(V3 from, V3 direction, const std::vector<Surface> &surfaces) {
    vr::VROverlayIntersectionParams_t params{};
    params.eOrigin = vr::TrackingUniverseStanding;
    params.vSource = {{from.x, from.y, from.z}};
    params.vDirection = {{direction.x, direction.y, direction.z}};
    for (const Surface &s : surfaces) {
      vr::VROverlayIntersectionResults_t result{};
      if (overlay->ComputeOverlayIntersection(s.handle, &params, &result) &&
          result.fDistance > 0.0f && result.fDistance < kReach) return s.handle;
    }
    return vr::k_ulOverlayHandleInvalid;
  }
  // The surface either controller points at, if any: its laser's line first, then a narrow cone
  // round it so an aim at an edge or small button still counts.
  vr::VROverlayHandle_t aim(const std::vector<Surface> &surfaces) {
    vr::IVRSystem *system = vr::VRSystem();
    if (!system) return vr::k_ulOverlayHandleInvalid;
    if (sinceDevices.elapsed() > 1000 || !looked) {
      sinceDevices.restart(); looked = true;
      const vr::ETrackedControllerRole roles[2] = {vr::TrackedControllerRole_LeftHand, vr::TrackedControllerRole_RightHand};
      for (int i = 0; i < 2; ++i) {
        const auto device = system->GetTrackedDeviceIndexForControllerRole(roles[i]);
        char model[vr::k_unMaxPropertyStringSize] = {};
        if (device < vr::k_unMaxTrackedDeviceCount)
          system->GetStringTrackedDeviceProperty(device, vr::Prop_RenderModelName_String, model, sizeof(model));
        if (device != hands[i].device || model != hands[i].model) {
          hands[i].device = device;
          if (device < vr::k_unMaxTrackedDeviceCount) findTip(system, hands[i]);
        }
      }
    }
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount];
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, poses, vr::k_unMaxTrackedDeviceCount);
    V3 from[2], along[2];
    bool valid[2] = {false, false};
    for (int i = 0; i < 2; ++i) {
      const Hand &hand = hands[i];
      if (hand.device >= vr::k_unMaxTrackedDeviceCount || !poses[hand.device].bPoseIsValid) continue;
      const vr::HmdMatrix34_t &m = poses[hand.device].mDeviceToAbsoluteTracking;
      from[i] = apply(m, hand.at);
      along[i] = unit(apply(m, hand.at + hand.forward) - from[i]);
      valid[i] = true;
      const vr::VROverlayHandle_t hit = cast(from[i], along[i], surfaces);
      if (hit != vr::k_ulOverlayHandleInvalid) return hit;
    }
    const float spread = std::tan(kConeDegrees * kPi / 180.0f);
    for (int i = 0; i < 2; ++i) {
      if (!valid[i]) continue;
      V3 side = cross(along[i], V3{0, 1, 0});
      if (length(side) < 0.1f) side = cross(along[i], V3{1, 0, 0});
      side = unit(side);
      const V3 up = cross(side, along[i]);
      for (const V3 offset : {side, side * -1.0f, up, up * -1.0f}) {
        const vr::VROverlayHandle_t hit = cast(from[i], unit(along[i] + offset * spread), surfaces);
        if (hit != vr::k_ulOverlayHandleInvalid) return hit;
      }
    }
    return vr::k_ulOverlayHandleInvalid;
  }
  static constexpr float kReach = 6.0f, kConeDegrees = 3.0f;
  vr::IVROverlay *overlay;
  Hand hands[2];
  double physicalSequence=-1;int64_t physicalExpires=-1,pressedAt=-100000;bool physicalKnown[2]{},physicalPressed[2]{};
  bool triggerKnown[2]{},triggerHeld[2]{};
  vr::TrackedDeviceIndex_t triggerDevices[2]{vr::k_unTrackedDeviceIndexInvalid,vr::k_unTrackedDeviceIndexInvalid};
  bool looked = false, on = false, down = false, used = false, aimSeen = false;
  vr::VROverlayHandle_t aimed = vr::k_ulOverlayHandleInvalid;
  std::vector<vr::VROverlayHandle_t> flagged;
  int moves = 0, agreed = 0;
  QElapsedTimer sinceAim, sinceEvent, sinceDevices, sinceCheck, sinceStats;
};

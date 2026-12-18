#pragma once
#include "screens_arrange.hpp"
#include "screens_input.hpp"
#include "../../native/monitor_controls.hpp"
#include <openvr.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <vector>
#include <functional>

// SteamVR's laser takes the controllers away from a game while any visible overlay has
// MakeOverlaysInteractiveIfVisible. As on the Frame panel (LaserGate in frame_overlay.cpp), every
// monitor surface and handle always accepts the laser's mouse input, and the flag is set on all of
// them together: only while a controller aims at one (after a short dwell, so a sweep across a large
// monitor does not take a game's input) or the laser is in use there, and for 600 ms after. Moving
// between a monitor, its handles and other monitors changes nothing in SteamVR. Every change of
// SteamVR's laser mode makes the compositor rebuild its floor mesh, the path that asserts "Vulkan
// transfer ring buffer overflow" (SteamVR-for-Linux #1006), so the mode changes as rarely as possible.
class ScreensLaser {
 public:
  static constexpr int64_t kDwellMs=100, kHoldMs=600;
  explicit ScreensLaser(vr::IVROverlay *overlay):overlay(overlay){}
  // `surfaces`: every visible monitor and handle. `aimed`: a controller points at one of them.
  // `busy`: something is held, or a laser button is down.
  void update(const std::vector<vr::VROverlayHandle_t> &surfaces,bool aimed,bool busy,int64_t now) {
    if(aimed){if(!aiming){aiming=true;aimSince=now;}lastUse=now;} else aiming=false;
    if(busy)lastUse=now;
    bool want=false;
    if(!surfaces.empty()) {
      if(busy)want=true;
      else if(aiming && (on || now-aimSince>=kDwellMs))want=true;
      else if(on && now-lastUse<kHoldMs)want=true;
    }
    std::vector<vr::VROverlayHandle_t> next;
    if(want)next=surfaces;
    for(auto h:flagged)if(std::find(next.begin(),next.end(),h)==next.end())
      overlay->SetOverlayFlag(h,vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible,false);
    std::vector<vr::VROverlayHandle_t> set;
    for(auto h:next) {
      const bool already=std::find(flagged.begin(),flagged.end(),h)!=flagged.end();
      if(already || overlay->SetOverlayFlag(h,vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible,true)==vr::VROverlayError_None)
        set.push_back(h);
      else ++failures;
    }
    flagged=std::move(set);
    if(want!=on){on=want;++changes;}
  }
  // Give the controllers back at once (Quit, everything hidden, a failure).
  void release() {
    for(auto h:flagged)overlay->SetOverlayFlag(h,vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible,false);
    flagged.clear();on=false;aiming=false;
  }
  bool active()const{return on;}
  int64_t modeChanges()const{return changes;}
  int64_t flagFailures()const{return failures;}
 private:
  vr::IVROverlay *overlay;
  std::vector<vr::VROverlayHandle_t> flagged;
  bool on=false,aiming=false;
  int64_t aimSince=0,lastUse=0,changes=0,failures=0;
};

// One monitor's handles: move (the button row below it), resize (bottom-right corner) and lock, plus the picture
// itself, whose mouse events are forwarded to its capture's desktop pointer. No overlay flags or input
// methods change here: ScreensLaser owns the laser for every monitor at once.
class ScreensArrange {
 public:
  std::function<void(const vr::VREvent_t &,bool)> desktopEvent;
  vr::TrackedDeviceIndex_t surfaceDevice(){for(const auto &h:hands)if(hits(h,parts[Surface]))return h.device;return vr::k_unTrackedDeviceIndexInvalid;}
  bool surfaceAimedBy(vr::TrackedDeviceIndex_t device){for(const auto &h:hands)if(h.device==device){
    if(!hits(h,parts[Surface]))return false;
    for(int part:{Move,Resize,Lock,BendLeft,BendRight,Remove,Link})if(parts[part] && eligible(part) && hits(h,parts[part]))return false;
    return true;
  }return false;}
  bool surfaceAimed()const{return hoveredPart==Surface;}
  // The trigger was pressed this tick (as the header's buttons read it) on the picture itself.
  bool surfacePressedBy(vr::TrackedDeviceIndex_t device){
    for(const auto &h:hands)if(h.device==device && h.rose)return surfaceAimedBy(device);
    return false;
  }
  float surfaceDistance(vr::TrackedDeviceIndex_t device){
    if(!surfaceAimedBy(device))return -1;
    for(const auto &h:hands)if(h.device==device){vr::VROverlayIntersectionResults_t hit{};if(hits(h,parts[Surface],&hit))return hit.fDistance;}
    return -1;
  }
  bool controllerTracked(vr::TrackedDeviceIndex_t device)const{return tracked(device);}
  bool surfacePoint(vr::TrackedDeviceIndex_t device,vr::VREvent_Mouse_t &mouse,bool captured=false) {
    for(const auto &hand:hands)if(hand.device==device){
      vr::VROverlayIntersectionResults_t hit{};
      if(!hits(hand,parts[Surface],&hit)){
        if(!captured || !tracked(device))return false;
        const auto controller=convert(poses[device].mDeviceToAbsoluteTracking),base=screens::frame(layoutNow);
        const auto from=screens::apply(controller,hand.at),to=screens::apply(controller,{hand.at.x+hand.forward.x,hand.at.y+hand.forward.y,hand.at.z+hand.forward.z});
        const auto origin=screens::inverseRotate(base,{from.x-layoutNow.x,from.y-layoutNow.y,from.z-layoutNow.z});
        const auto ray=screens::inverseRotate(base,{to.x-from.x,to.y-from.y,to.z-from.z});
        float distance=-1;const float theta=float(M_PI)*layoutNow.curvature;
        if(theta<0.0001f){if(std::abs(ray.z)>0.0001f)distance=-origin.z/ray.z;}
        else {const float radius=layoutNow.width/(2*theta),a=ray.x*ray.x+ray.z*ray.z,b=2*(origin.x*ray.x+(origin.z-radius)*ray.z),c=origin.x*origin.x+(origin.z-radius)*(origin.z-radius)-radius*radius,discriminant=b*b-4*a*c;
          if(a>0.000001f && discriminant>=0){const float first=(-b-std::sqrt(discriminant))/(2*a),second=(-b+std::sqrt(discriminant))/(2*a);distance=first>0?first:second;}}
        if(distance<=0 || distance>8)return false;
        const float x=origin.x+ray.x*distance,y=origin.y+ray.y*distance,z=origin.z+ray.z*distance;
        mouse.x=std::clamp(theta>0.0001f?0.5f+std::atan2(x,layoutNow.width/(2*theta)-z)/(2*theta):0.5f+x/layoutNow.width,0.f,1.f);
        mouse.y=std::clamp(0.5f+y/(layoutNow.width*aspect),0.f,1.f);return true;
      }
      return screens::surfaceUV({hit.vPoint.v[0],hit.vPoint.v[1],hit.vPoint.v[2]},layoutNow,aspect,mouse.x,mouse.y);
    }
    return false;
  }
  enum Part {Move=0,Resize=1,Lock=2,BendLeft=3,BendRight=4,Remove=5,Link=6,Surface=7,Add=8,Framework=9,Hide=10,Undock=11,Opacity=12,Keyboard=13};
  // Buttons drawn on the header's grip texture (told apart by where on it they are), and every one-shot button.
  static bool onGrip(int part){return part==Add || part==Framework || part==Hide || part==Undock || part==Opacity || part==Keyboard;}
  static bool oneShot(int part){return part==Lock || part==Remove || part==Link || onGrip(part);}
  ScreensArrange(vr::IVRSystem *system,vr::IVROverlay *overlay,vr::VROverlayHandle_t monitor,
                 std::array<vr::VROverlayHandle_t,7> controls,ScreensInput *input=nullptr):input(input),system(system),overlay(overlay) {
    for(size_t i=0;i<controls.size();++i)parts[i]=controls[i];
    parts[Surface]=monitor;
  }
  void resizeTargets(const std::vector<float> &widths){size.targets(widths);}
  void controlInsets(monitor_controls::Insets value){outside=value;}
  void controlHeader(monitor_controls::Header<screens::Matrix> value){
    if(customHeader && header.enabled && !value.enabled){endDrag();down=false;rawLockHeld=false;headerAt=-1000;}
    header=value;customHeader=true;
  }
  // Seconds from now until the headset shows the frame being made (0: none).
  void predict(float seconds){predictSeconds=std::isfinite(seconds)?std::clamp(seconds,0.f,0.06f):0;}
  // `panel`: the Panel is docked to this monitor (or one linked to it): locked, its FrameWork button still works.
  void settings(bool lock,float ratio,float curve,bool left=false,bool right=false,bool panel=false){
    locked=lock;aspect=ratio;curvature=curve;leftLinked=left;rightLinked=right;panelDocked=panel;}
  bool update(bool visible,screens::Layout &layout,int64_t now) {
    layoutNow=layout;if(locked)removeUntil=0;
    const bool before=dragging();finished=false;
    if(!visible) {
      const bool release=wasVisible || before || down || hoveredPart>=0;
      wasVisible=false;finished=before;hoveredPart=-1;
      for(auto &hand:hands){hand.triggerKnown=false;hand.lockConsumed=false;hand.rose=false;}
      if(release)cancel();
      return false;
    }
    wasVisible=true;
    // Held, it is placed where the hand will be when the frame shows, as SteamVR draws the laser.
    poses.fill({});system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding,dragging()?predictSeconds:0,poses.data(),poses.size());
    if(now-lastDevices>=1000 || !devicesKnown) {
      devicesKnown=true;lastDevices=now;
      findTip(hands[0],system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand));
      findTip(hands[1],system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_RightHand));
    }
    bool rising[2]{};
    for(int h=0;h<2;++h) {
      auto &hand=hands[h];vr::VRControllerState_t state{};
      const bool known=tracked(hand.device) && readState(hand.device,&state);
      const bool digital=known && (state.ulButtonPressed&vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger));
      const bool analog=known && hand.triggerAxis>=0 && state.rAxis[hand.triggerAxis].x>=(hand.trigger?0.15f:0.30f);
      const bool pressed=digital||analog;
      rising[h]=known && hand.triggerKnown && pressed && !hand.trigger;hand.rose=rising[h];
      if(!pressed)hand.lockConsumed=false;
      hand.trigger=pressed;hand.triggerKnown=known;
      const bool digitalGrip=known && (state.ulButtonPressed&vr::ButtonMaskFromId(vr::k_EButton_Grip));
      float squeeze=0;
      if(known)for(int a=0;a<5;++a)if(hand.gripAxes&(1<<a))squeeze=std::max(squeeze,std::max(state.rAxis[a].x,state.rAxis[a].y));
      bool modifier=false;
      if(input && input->rotationState(hand.device,modifier))hand.grip=tracked(hand.device) && modifier;
      else hand.grip=known && (digitalGrip || squeeze>=(hand.grip?0.05f:0.10f));
      if(hand.grip)++gripFrames;
    }
    if(rawLockHeld && !std::any_of(std::begin(hands),std::end(hands),[](const Hand &h){return h.trigger;}))rawLockHeld=false;
    if(locked && dragging())endDrag();
    // Handles sit in front of the picture's edge, so they win over it.
    const bool wasLock=hoveredPart==Lock;
    hoveredPart=-1;
    for(int i:{Lock,Remove,Link,Move,Resize,BendLeft,BendRight,Surface})if(parts[i] && eligible(i) && aimedAt(parts[i])){hoveredPart=i;break;}
    const bool onHeader=hoveredPart==Move;
    if(onHeader)for(const auto &hand:hands){vr::VROverlayIntersectionResults_t hit{};if(hits(hand,parts[Move],&hit)){
      const int part=monitor_controls::headerPart(hit.vUVs.v[0]*monitor_controls::headerPixelsWidth,hit.vUVs.v[1]*monitor_controls::headerPixelsHeight,locked,header.carried);
      if(onGrip(part)){hoveredPart=part;break;}
    }}
    // Between SteamVR's moves on the header, the part its last move was over: the ray alone finds only
    // the grips, so a button lit on each move went dark on the frames between them (it flashed).
    // In a gap between two buttons the header is still aimed at, but nothing lights: the grip's own
    // highlight there lit the whole header for a moment on every pass from button to button.
    if(!onHeader){headerHover=-1;headerGap=false;}else if(hoveredPart==Move && headerHover>=0)hoveredPart=headerHover;
    if(hoveredPart==Lock || hoveredPart==Remove || hoveredPart==Link){if(!wasLock)lockAimSince=now;}else lockAimSince=-1;
    if(down && now-downAt>5000)down=false; // A release that never came (the surface went away).
    bool changed=false;float scrollDepth=0;
    for(int i=0;i<int(parts.size());++i) {
      if(!parts[i])continue;
      vr::VREvent_t event{};
      for(int n=0;n<128 && overlay->PollNextOverlayEvent(parts[i],&event,sizeof(event));++n) {
        if(i==Move && event.eventType==vr::VREvent_MouseMove){headerMouse=event.data.mouse;headerAt=now;headerDevice=event.trackedDeviceIndex;}
        if(i==Move && event.eventType==vr::VREvent_MouseButtonDown && event.data.mouse.x==0 && event.data.mouse.y==0 && now-headerAt<250 &&
            (event.trackedDeviceIndex==headerDevice || event.trackedDeviceIndex==vr::k_unTrackedDeviceIndexInvalid || headerDevice==vr::k_unTrackedDeviceIndexInvalid)){
          event.data.mouse.x=headerMouse.x;event.data.mouse.y=headerMouse.y;
        }
        if(i==Move && event.eventType==vr::VREvent_MouseButtonDown && event.data.mouse.x==0 && event.data.mouse.y==0 && now-headerAt>=250 && hoveredPart==Move && !locked){
          event.data.mouse.x=monitor_controls::headerPixelsWidth/2;event.data.mouse.y=monitor_controls::headerPixelsHeight/2;
        }
        if(move.active() && (event.eventType==vr::VREvent_ScrollSmooth || event.eventType==vr::VREvent_ScrollDiscrete)){
          scrollDepth+=event.data.scroll.ydelta*(event.eventType==vr::VREvent_ScrollSmooth?2.4f:0.9f);continue;
        }
        const int channel=i==Move?monitor_controls::headerPart(event.data.mouse.x,event.data.mouse.y,locked,header.carried):i;
        if(i==Move && event.eventType==vr::VREvent_MouseMove){  // between two buttons, none stays lit
          headerHover=channel;headerGap=channel<0;if(channel>=0){hoveredPart=channel;++headerMoves;}else if(onHeader)hoveredPart=Move;}
        if(i==Surface && desktopEvent) {
          if(event.eventType==vr::VREvent_MouseButtonDown){event.trackedDeviceIndex=eventDevice(event.trackedDeviceIndex,parts[i]);pointerRequested=true;}
          if(event.eventType!=vr::VREvent_MouseButtonDown || event.trackedDeviceIndex!=vr::k_unTrackedDeviceIndexInvalid)
            desktopEvent(event,hoveredPart==Surface);
        }
        if(!(event.data.mouse.button&vr::VRMouseButton_Left))continue;
        if(event.eventType==vr::VREvent_MouseButtonDown) {
          down=true;downAt=now;
          if(i==Move){++headerPresses;std::fprintf(stderr,"Monitor header: pressed %d by device %u\n",channel,unsigned(event.trackedDeviceIndex));}
          if(channel<0 || channel==Surface || !eligible(channel) || (channel==Move && locked))continue;
          // A lock is a one-shot overlay click, not a controller-owned drag.
          // VR Link can omit the source index on a quick/light trigger tap.
          if(oneShot(channel)){
            const bool consumed=std::any_of(std::begin(hands),std::end(hands),[](const Hand &h){return h.lockConsumed;});
            if(!consumed)requestAction(channel,now,false);
            for(auto &hand:hands)if(hand.trigger)hand.lockConsumed=true;
            endDrag();continue;
          }
          const auto device=eventDevice(event.trackedDeviceIndex,parts[i]);
          if(device==vr::k_unTrackedDeviceIndexInvalid)continue;
          if(dragging())continue;
          heldDevice=device;heldChannel=i;triggerSeen=false;
          const auto pose=convert(poses[device].mDeviceToAbsoluteTracking);
          if(i==Move){
            vr::VROverlayIntersectionResults_t hit{};bool found=false;
            for(const auto &hand:hands)if(hand.device==device)found=hits(hand,parts[i],&hit);
            const screens::Point point{hit.vPoint.v[0],hit.vPoint.v[1],hit.vPoint.v[2]};
            const auto &head=poses[vr::k_unTrackedDeviceIndex_Hmd];
            const screens::Point viewer{head.mDeviceToAbsoluteTracking.m[0][3],head.mDeviceToAbsoluteTracking.m[1][3],head.mDeviceToAbsoluteTracking.m[2][3]};
            move.begin(pose,layout,now,found?&point:nullptr,tracked(vr::k_unTrackedDeviceIndex_Hmd)?&viewer:nullptr);
          }
          else if(i==Resize)size.begin(pose,layout,aspect,curvature,now);
          else {
            const auto &head=poses[vr::k_unTrackedDeviceIndex_Hmd];
            const screens::Point viewer{head.mDeviceToAbsoluteTracking.m[0][3],head.mDeviceToAbsoluteTracking.m[1][3],head.mDeviceToAbsoluteTracking.m[2][3]};
            bend.begin(pose,layout,now,tracked(vr::k_unTrackedDeviceIndex_Hmd)?&viewer:nullptr);
          }
        } else if(event.eventType==vr::VREvent_MouseButtonUp) {
          down=false;
          // The owner's release ends the grab wherever its laser now points; the other hand's does not.
          if(dragging() && event.trackedDeviceIndex==heldDevice)endDrag();
        }
      }
    }
    // Some streamed runtimes display the laser on a padlock without delivering
    // its mouse-down. Use the same tracked tip ray plus a fresh trigger edge;
    // moving an already-held trigger over the icon must never toggle it.
    if(!dragging() && eligible(hoveredPart) && oneShot(hoveredPart))for(int h=0;h<2;++h)if(rising[h] && !hands[h].lockConsumed &&
        (hits(hands[h],parts[onGrip(hoveredPart)?Move:hoveredPart]) || (now-headerAt<250 && monitor_controls::headerPart(headerMouse.x,headerMouse.y,locked,header.carried)==hoveredPart &&
          (headerDevice==hands[h].device || headerDevice==vr::k_unTrackedDeviceIndexInvalid)))) {
      requestAction(hoveredPart,now,true);hands[h].lockConsumed=true;
    }
    if(dragging()) {
      if(!tracked(heldDevice))endDrag();
      else {
        vr::VRControllerState_t state{};
        if(readState(heldDevice,&state)) {
          const bool pressed=std::any_of(std::begin(hands),std::end(hands),[&](const Hand &h){return h.device==heldDevice && h.trigger;});
          if(pressed)triggerSeen=true;else if(triggerSeen)endDrag();
        }
        if(dragging()) {
          const auto old=layout;const auto pose=convert(poses[heldDevice].mDeviceToAbsoluteTracking);
          if(move.active()) {
            vr::VRControllerState_t state{};
            const bool stateValid=readState(heldDevice,&state);
            const bool rotating=std::any_of(std::begin(hands),std::end(hands),[&](const Hand &h){return h.device==heldDevice && h.grip;});
            bool depthStick=false;
            if(stateValid)for(int i=0;i<5;++i)
              if(const auto axis=axisType(heldDevice,i);axis==vr::k_eControllerAxis_Joystick || axis==vr::k_eControllerAxis_TrackPad){
                const auto dead=[](float v){return std::abs(v)<=0.08f?0.0f:std::copysign((std::abs(v)-0.08f)/0.92f,v);};
                depthStick=dead(state.rAxis[i].y)!=0;
                move.adjust(dead(state.rAxis[i].y),dead(state.rAxis[i].x),lastUpdate?std::clamp((now-lastUpdate)/1000.0f,0.0f,0.05f):0,rotating);break;
              }
            if(!depthStick)move.push(scrollDepth);
            const auto &head=poses[vr::k_unTrackedDeviceIndex_Hmd];
            const screens::Point viewer{head.mDeviceToAbsoluteTracking.m[0][3],head.mDeviceToAbsoluteTracking.m[1][3],head.mDeviceToAbsoluteTracking.m[2][3]};
            move.update(pose,now,layout,rotating,tracked(vr::k_unTrackedDeviceIndex_Hmd)?&viewer:nullptr);
          }else if(size.active())size.update(pose,now,layout);else bend.update(pose,now,layout);
          changed=std::abs(layout.x-old.x)>0.0001f || std::abs(layout.y-old.y)>0.0001f ||
              std::abs(layout.z-old.z)>0.0001f || std::abs(layout.yaw-old.yaw)>0.01f || std::abs(layout.pitch-old.pitch)>0.01f || std::abs(layout.roll-old.roll)>0.01f || std::abs(layout.width-old.width)>0.0001f || std::abs(layout.curvature-old.curvature)>0.0001f;
        }
      }
    }
    lastUpdate=now;finished=before && !dragging();
    return changed;
  }
  bool dragging()const{return move.active() || size.active() || bend.active();}
  bool released()const{return finished;}
  bool aimed()const{return hoveredPart>=0;}
  bool busy()const{return dragging() || down || rawLockHeld;}
  // The handle to highlight: the one held, else the one aimed at (-1: none).
  int highlighted()const{if(dragging())return int(heldChannel);return hoveredPart>=0 && hoveredPart!=Surface && !(hoveredPart==Move && (locked || headerGap)) ? hoveredPart : -1;}
  uint64_t lockClicks()const{return eventLocks+triggerLocks;}
  uint64_t triggerLockClicks()const{return triggerLocks;}
  uint64_t headerClickCount()const{return headerPresses;}
  uint64_t headerMoveCount()const{return headerMoves;}
  uint64_t linkClickCount()const{return linkClicks;}
  uint64_t gripFrameCount()const{return gripFrames;}
  bool takeAddRequest(){const bool v=addRequested;addRequested=false;return v;}
  bool takeFrameworkRequest(){const bool v=frameworkRequested;frameworkRequested=false;return v;}
  bool takeKeyboardRequest(){const bool v=keyboardRequested;keyboardRequested=false;return v;}
  // A press on the picture itself (the Frame's keyboard then types on the PC).
  bool takePointerRequest(){const bool v=pointerRequested;pointerRequested=false;return v;}
  bool takeLockRequest(){const bool value=lockRequested;lockRequested=false;return value;}
  bool removeArmed(int64_t now)const{return removeUntil>now;}
  bool takeHideRequest(){const bool value=hideRequested;hideRequested=false;return value;}
  bool takeOpacityRequest(){const bool value=opacityRequested;opacityRequested=false;return value;}
  bool takeUndockRequest(){const bool value=undockRequested;undockRequested=false;return value;}
  // The controller holding the monitor (none when it isn't held), and its place this frame.
  vr::TrackedDeviceIndex_t holder()const{return dragging()?heldDevice:vr::k_unTrackedDeviceIndexInvalid;}
  vr::TrackedDeviceIndex_t releasedBy()const{return finished?heldDevice:vr::k_unTrackedDeviceIndexInvalid;}
  bool takeRemoveRequest(){const bool value=removeRequested;removeRequested=false;return value;}
  bool takeLinkRequest(){const bool value=linkRequested;linkRequested=false;return value;}
  bool moving()const{return move.active();}
  // The laser of the hand holding the monitor, in the room: from, and a unit direction.
  bool holderRay(screens::Point &from,screens::Point &direction)const{
    if(!dragging() || !tracked(heldDevice))return false;
    for(const auto &hand:hands)if(hand.device==heldDevice){
      const auto m=convert(poses[heldDevice].mDeviceToAbsoluteTracking);if(!screens::valid(m))return false;
      from=screens::apply(m,hand.at);
      const auto end=screens::apply(m,{hand.at.x+hand.forward.x,hand.at.y+hand.forward.y,hand.at.z+hand.forward.z});
      direction={end.x-from.x,end.y-from.y,end.z-from.z};
      const float length=std::hypot(direction.x,direction.y,direction.z);if(length<1e-4f)return false;
      direction={direction.x/length,direction.y/length,direction.z/length};return true;
    }
    return false;
  }
  void cancel() {
    endDrag();down=false;rawLockHeld=false;removeUntil=0;
    for(auto h:parts)if(h){vr::VREvent_t stale{};for(int n=0;n<128 && overlay->PollNextOverlayEvent(h,&stale,sizeof(stale));++n){}}
  }
 private:
  ScreensInput *input=nullptr;
  bool readState(vr::TrackedDeviceIndex_t device,vr::VRControllerState_t *state){return input?input->read(system,device,state):system->GetControllerState(device,state,sizeof(*state));}
  int axisType(vr::TrackedDeviceIndex_t device,int axis){return input?input->axisType(system,device,axis):system->GetInt32TrackedDeviceProperty(device,vr::ETrackedDeviceProperty(int(vr::Prop_Axis0Type_Int32)+axis));}
  struct Hand {vr::TrackedDeviceIndex_t device=vr::k_unTrackedDeviceIndexInvalid;screens::Point at,forward{0,0,-1};int triggerAxis=-1,gripAxes=0;bool trigger=false,triggerKnown=false,lockConsumed=false,grip=false,rose=false;};
  static screens::Matrix convert(const vr::HmdMatrix34_t &pose){screens::Matrix m;std::memcpy(m.m,pose.m,sizeof(m.m));return m;}
  void requestAction(int part,int64_t now,bool raw) {
    if(now-lastLockClick<250)return;
    lastLockClick=now;rawLockHeld=raw;
    if(part!=Remove)removeUntil=0;
    if(part==Add)addRequested=true;
    else if(part==Framework)frameworkRequested=true;
    else if(part==Keyboard)keyboardRequested=true;
    else if(part==Hide)hideRequested=true;
    else if(part==Opacity)opacityRequested=true;
    else if(part==Undock)undockRequested=true;
    else if(part==Remove){if(removeUntil>now){removeRequested=true;removeUntil=0;}else removeUntil=now+4000;}
    else if(part==Link){linkRequested=true;++linkClicks;}
    else {lockRequested=true;if(raw)++triggerLocks;else ++eventLocks;}
  }
  uint64_t eventLocks=0,triggerLocks=0,headerPresses=0,headerMoves=0,linkClicks=0,gripFrames=0;bool rawLockHeld=false;
  bool eligible(int part)const{
    if(customHeader && !header.enabled && monitor_controls::headerPart(part))return false;
    // Locked: the lock alone (and the monitor itself, and typing on it), and on the Panel's monitor
    // FrameWork's button: aimed at on the header (Move), which still never moves it.
    if(locked)return part==Lock || part==Surface || part==Keyboard || (panelDocked && (part==Framework || part==Move));
    if(part==Undock)return header.carried;
    return part==Hide || part==Opacity || part==Framework || part==Keyboard || part==Move || part==Lock || part==Surface || (!locked && !(part==BendLeft && leftLinked) && !(part==BendRight && rightLinked) && !(part==Resize && rightLinked));
  }
  void endDrag(){move.end();size.end();bend.end();}
  bool tracked(vr::TrackedDeviceIndex_t d)const{return d<poses.size() && poses[d].bPoseIsValid && poses[d].bDeviceIsConnected;}
  bool hits(const Hand &hand,vr::VROverlayHandle_t handle,vr::VROverlayIntersectionResults_t *where=nullptr) {
    if(!tracked(hand.device))return false;
    const auto m=convert(poses[hand.device].mDeviceToAbsoluteTracking);if(!screens::valid(m))return false;
    const auto from=screens::apply(m,hand.at);
    const auto end=screens::apply(m,{hand.at.x+hand.forward.x,hand.at.y+hand.forward.y,hand.at.z+hand.forward.z});
    vr::VROverlayIntersectionParams_t p{};p.eOrigin=vr::TrackingUniverseStanding;
    p.vSource={{from.x,from.y,from.z}};p.vDirection={{end.x-from.x,end.y-from.y,end.z-from.z}};
    const float blocker=input?input->uiDistance(hand.device):0;
    // The padlock is a small explicit control. Test its rendered plane directly
    // instead of relying on the compositor's mouse/alpha hit-testing path.
    if(handle==parts[Lock] || handle==parts[Remove] || handle==parts[Link]) {
      const int part=handle==parts[Lock]?Lock:handle==parts[Remove]?Remove:Link;
      const auto control=customHeader?monitor_controls::headerPose(header,part):monitor_controls::pose(screens::frame(layoutNow),layoutNow.width,layoutNow.width*aspect,layoutNow.curvature,part,outside,monitor_controls::roomScale);
      const screens::Point direction{end.x-from.x,end.y-from.y,end.z-from.z};
      const auto origin=screens::inverseRotate(control,{from.x-control.m[0][3],from.y-control.m[1][3],from.z-control.m[2][3]});
      const auto ray=screens::inverseRotate(control,direction);
      if(std::abs(ray.z)<0.0001f)return false;
      const float t=-origin.z/ray.z;
      const float scale=customHeader?header.scale:monitor_controls::roomScale;
      if(t>0 && t<6 && (!blocker || t<blocker-0.015f) && std::abs(origin.x+ray.x*t)<monitor_controls::width(part)*scale/2+0.018f*scale &&
          std::abs(origin.y+ray.y*t)<monitor_controls::height(part)*scale/2+0.018f*scale)return true;
    }
    vr::VROverlayIntersectionResults_t result{};
    const bool ok=overlay->ComputeOverlayIntersection(handle,&p,&result) && result.fDistance>0 && result.fDistance<6 && (!blocker || result.fDistance<blocker-0.015f);
    if(ok && where){*where=result;where->vPoint={{from.x+p.vDirection.v[0]*result.fDistance,from.y+p.vDirection.v[1]*result.fDistance,from.z+p.vDirection.v[2]*result.fDistance}};}
    return ok;
  }
  bool aimedAt(vr::VROverlayHandle_t handle){for(const auto &h:hands)if(hits(h,handle))return true;return false;}
  vr::TrackedDeviceIndex_t eventDevice(vr::TrackedDeviceIndex_t source,vr::VROverlayHandle_t handle) {
    for(const auto &h:hands)if(source==h.device && tracked(source))return source;
    auto candidate=vr::k_unTrackedDeviceIndexInvalid;
    for(const auto &h:hands) {
      vr::VRControllerState_t state{};
      if(!hits(h,handle) || !readState(h.device,&state) ||
          !(state.ulButtonPressed&vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger)))continue;
      if(candidate!=vr::k_unTrackedDeviceIndexInvalid)return vr::k_unTrackedDeviceIndexInvalid;
      candidate=h.device;
    }
    return candidate;
  }
  void findTip(Hand &hand,vr::TrackedDeviceIndex_t device) {
    if(hand.device==device)return;
    hand=Hand{};hand.device=device;
    if(device>=poses.size())return;
    for(int i=0;i<5;++i)if(axisType(device,i)==vr::k_eControllerAxis_Trigger){hand.triggerAxis=i;break;}
    char name[vr::k_unMaxPropertyStringSize]{};
    system->GetStringTrackedDeviceProperty(device,vr::Prop_RenderModelName_String,name,sizeof(name));
    for(int i=0;i<5;++i)if(i!=hand.triggerAxis){
      const auto type=axisType(device,i);
      if(type==vr::k_eControllerAxis_Trigger || (i==2 && (type==vr::k_eControllerAxis_None || std::strstr(name,"frame_controller") || std::strstr(name,"oculus_touch"))))hand.gripAxes|=1<<i;
    }
    if(!name[0])return;
    auto *models=vr::VRRenderModels();vr::VRControllerState_t state{};vr::RenderModel_ControllerMode_State_t mode{};
    vr::RenderModel_ComponentState_t tip{};
    if(models && models->GetComponentState(name,"tip",&state,&mode,&tip)) {
      const auto &m=tip.mTrackingToComponentLocal;
      hand.at={m.m[0][3],m.m[1][3],m.m[2][3]};hand.forward={-m.m[0][2],-m.m[1][2],-m.m[2][2]};
    }
  }
  vr::IVRSystem *system;vr::IVROverlay *overlay;
  std::array<vr::VROverlayHandle_t,8> parts{};
  std::array<vr::TrackedDevicePose_t,vr::k_unMaxTrackedDeviceCount> poses{};Hand hands[2];
  screens::ArrangeDrag move;screens::ResizeDrag size;screens::BendDrag bend;
  screens::Layout layoutNow;
  vr::VREvent_Mouse_t headerMouse{};int64_t headerAt=-1000;vr::TrackedDeviceIndex_t headerDevice=vr::k_unTrackedDeviceIndexInvalid;
  monitor_controls::Insets outside;
  monitor_controls::Header<screens::Matrix> header;bool customHeader=false;
  int64_t lastUpdate=0;
  int64_t lastLockClick=-1000,lockAimSince=-1;
  vr::TrackedDeviceIndex_t heldDevice=vr::k_unTrackedDeviceIndexInvalid;
  size_t heldChannel=0;int64_t lastDevices=0,downAt=0;float aspect=0.5625f,curvature=0;
  int hoveredPart=-1,headerHover=-1;bool headerGap=false;float predictSeconds=0;   // headerHover: the header part SteamVR's last move on it was over
  int64_t removeUntil=0;bool hideRequested=false,undockRequested=false,opacityRequested=false;
  bool addRequested=false,frameworkRequested=false,keyboardRequested=false,pointerRequested=false;
  bool locked=true,leftLinked=false,rightLinked=false,panelDocked=false,devicesKnown=false,triggerSeen=false,finished=false,lockRequested=false,removeRequested=false,linkRequested=false,wasVisible=false,down=false;
};

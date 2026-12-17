#pragma once
#include <openvr.h>
#include "screens_input.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <utility>

namespace monitor_input {
enum class Kind {Motion,Button,Axis,Key};
struct Event {Kind kind;double x=0,y=0;int button=0;bool pressed=false;};
class Arbiter {
 public:
  bool allows(const void *source)const{return !owner || owner==source;}
  const void *holder()const{return owner;}
  // Crossing a picture moves the same desktop cursor; it does not release the
  // button or transfer its portal session. Only the holder can choose a target.
  bool routeMotion(const void *holder,const void *target){
    if(!owner || holder!=owner)return false;
    motionTarget=target;return true;
  }
  bool accept(const void *source,const Event &event) {
    if(!allows(source) && !(event.kind==Kind::Motion && source==motionTarget))return false;
    if(event.kind==Kind::Button) {
      if(event.pressed){owner=source;buttons.insert(event.button);}
      else {if(owner!=source || !buttons.erase(event.button))return false;if(buttons.empty()){owner=nullptr;motionTarget=nullptr;}}
    }
    return true;
  }
 private:const void *owner=nullptr,*motionTarget=nullptr;std::set<int> buttons;
};
// One cursor owner for the entire desktop, independent of which monitor is hit.
// Passive rays never steal it. SteamVR's primary laser or an explicit click
// selects a hand; a held drag keeps that hand through primary-laser changes.
class LaserOwner {
 public:
  vr::TrackedDeviceIndex_t device()const{return active;}
  void primary(vr::TrackedDeviceIndex_t value){
    const bool changed=value!=preferred;preferred=value;
    if(!buttons.empty()){if(changed)pending=true;return;}
    if(value!=vr::k_unTrackedDeviceIndexInvalid && (changed || active==vr::k_unTrackedDeviceIndexInvalid))active=value;
  }
  bool accept(vr::TrackedDeviceIndex_t value,bool explicitPress=false){
    if(value==vr::k_unTrackedDeviceIndexInvalid)value=active;
    if(value==vr::k_unTrackedDeviceIndexInvalid)return false;
    if(buttons.empty() && (explicitPress || active==vr::k_unTrackedDeviceIndexInvalid))active=value;
    return active==value;
  }
  void button(vr::TrackedDeviceIndex_t value,int key,bool down){
    if(down){if(buttons.empty())active=value;if(value==active)buttons.insert(key);}
    else if(value==active){buttons.erase(key);if(buttons.empty() && pending){pending=false;if(preferred!=vr::k_unTrackedDeviceIndexInvalid)active=preferred;}}
  }
  void lost(vr::TrackedDeviceIndex_t value){if(value==active && buttons.empty())active=vr::k_unTrackedDeviceIndexInvalid;}
 private:
  vr::TrackedDeviceIndex_t active=vr::k_unTrackedDeviceIndexInvalid,preferred=vr::k_unTrackedDeviceIndexInvalid;
  bool pending=false;std::set<int> buttons;
};
// Coordinates from OpenVR's unit mouse scale, in the portal stream's logical
// pixels. Only this monitor's picture can inject input; handles never do.
class Pointer {
 public:
  std::function<void(const Event &)> send;
  ScreensInput *input=nullptr;
  void geometry(int w,int h){width=w;height=h;}
  vr::TrackedDeviceIndex_t device()const{return owner;}
  void event(const vr::VREvent_t &e,bool aimed,int64_t now) {
    if(!send || width<1 || height<1)return;
    if(e.eventType==vr::VREvent_MouseMove && (aimed || !buttons.empty()) &&
        (buttons.empty() || e.trackedDeviceIndex==owner || e.trackedDeviceIndex==vr::k_unTrackedDeviceIndexInvalid))motion(e.data.mouse);
    if(e.eventType==vr::VREvent_MouseButtonDown)steamPressAt=now;
    if(e.eventType==vr::VREvent_MouseButtonDown && aimed) {
      if(!buttons.empty() && e.trackedDeviceIndex!=owner)return;
      if(buttons.empty())triggerSeen=false;
      motion(e.data.mouse,true);owner=e.trackedDeviceIndex;pressedAt=now;
      for(auto pair:{std::pair<uint32_t,int>{vr::VRMouseButton_Left,272},{vr::VRMouseButton_Right,273},{vr::VRMouseButton_Middle,274}})
        if((e.data.mouse.button&pair.first) && buttons.insert(pair.second).second)send({Kind::Button,0,0,pair.second,true});
    }
    if(e.eventType==vr::VREvent_MouseButtonUp && (owner==e.trackedDeviceIndex || e.trackedDeviceIndex==vr::k_unTrackedDeviceIndexInvalid)) {
      for(auto pair:{std::pair<uint32_t,int>{vr::VRMouseButton_Left,272},{vr::VRMouseButton_Right,273},{vr::VRMouseButton_Middle,274}})
        if((e.data.mouse.button&pair.first) && buttons.erase(pair.second))send({Kind::Button,0,0,pair.second,false});
      if(buttons.empty()){triggerSeen=false;owner=vr::k_unTrackedDeviceIndexInvalid;}
    }
    if(aimed && (e.eventType==vr::VREvent_ScrollSmooth || e.eventType==vr::VREvent_ScrollDiscrete)) {
      axis(e.data.scroll.xdelta*60,e.data.scroll.ydelta*60);scrollAt=now;
    }
  }
  // A trigger press on this picture at `m`, read from the controller (as the header's buttons are).
  // SteamVR's laser gives the pictures no press while the Frame's keyboard shows, though the trigger
  // still reads; a press soon after SteamVR's own is that same press, seen both ways. The trigger's
  // release lets it go (update()).
  static constexpr int64_t kSamePressMs=400;
  bool triggerPress(const vr::VREvent_Mouse_t &m,vr::TrackedDeviceIndex_t device,int64_t now) {
    if(!send || width<1 || height<1 || !buttons.empty() || now-steamPressAt<kSamePressMs)return false;
    triggerSeen=false;motion(m,true);owner=device;pressedAt=now;
    buttons.insert(272);send({Kind::Button,0,0,272,true});return true;
  }
  // A press from the Frame's laser: while the Frame's keyboard shows, SteamVR gives the PC neither the
  // trigger nor the laser, and FrameWork's surfaces over the monitors take Steam's laser on the Frame
  // instead (`phase` 'd'own, 'm'ove or 'u'p, or 'h'over between presses, at `m` in OpenVR's unit mouse
  // scale). Held until the Frame says it was let go, or kRemoteMs without word of it; the controllers'
  // state never releases it. The hover only moves the pointer, as the helper's own laser does, so it
  // is where the press lands before it does (some apps take no press that comes with the first move).
  static constexpr vr::TrackedDeviceIndex_t kFrameLaser=vr::k_unMaxTrackedDeviceCount;
  static constexpr int64_t kRemoteMs=15000;
  bool remote(char phase,const vr::VREvent_Mouse_t &m,int64_t now){
    if(!send || width<1 || height<1)return false;
    if(phase=='h'){if(!buttons.empty())return false;motion(m);return true;}
    if(phase=='d'){
      if(!buttons.empty())release();
      motion(m,true);owner=kFrameLaser;pressedAt=remoteAt=now;remoteHeld=true;
      buttons.insert(272);send({Kind::Button,0,0,272,true});return true;
    }
    if(!remoteHeld)return false;
    remoteAt=now;motion(m,phase=='u');
    if(phase=='u')release();
    return true;
  }
  bool remoteHolding()const{return remoteHeld;}
  bool held()const{return !buttons.empty();}
  void forgetPoint(){havePoint=false;}
  void update(bool eligible,bool aimed,int64_t now,vr::IVRSystem *system,vr::TrackedDeviceIndex_t aimedDevice) {
    if(!eligible || (remoteHeld && now-remoteAt>kRemoteMs)){release();lastTick=now;return;}
    if(remoteHeld){lastTick=now;return;}
    const auto device=buttons.empty()?aimedDevice:owner;
    vr::VRControllerState_t state{};
    const bool valid=device<vr::k_unMaxTrackedDeviceCount && (input?input->read(system,device,&state):system->GetControllerState(device,&state,sizeof(state)));
    if(valid)lastValidAt=now;
    if(!buttons.empty()) {
      const bool trigger=valid && (state.ulButtonPressed&vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger));
      if(trigger)triggerSeen=true;
      if((valid && triggerSeen && !trigger) || (!valid && now-std::max(pressedAt,lastValidAt)>750))release();
    }
    const double seconds=lastTick ? std::clamp((now-lastTick)/1000.0,0.0,0.05) : 0;
    lastTick=now;
    if(aimed && valid && now-scrollAt>180) {
      for(int i=0;i<5;++i) {
        const auto type=input?input->axisType(system,device,i):system->GetInt32TrackedDeviceProperty(device,vr::ETrackedDeviceProperty(int(vr::Prop_Axis0Type_Int32)+i));
        if(type!=vr::k_eControllerAxis_Joystick && type!=vr::k_eControllerAxis_TrackPad)continue;
        auto dead=[](double v){return std::abs(v)<0.12?0.0:std::copysign((std::abs(v)-0.12)/0.88,v);};
        axis(dead(state.rAxis[i].x)*1100*seconds,dead(state.rAxis[i].y)*1100*seconds);break;
      }
    }
  }
  void release(){if(send)for(int button:buttons)send({Kind::Button,0,0,button,false});buttons.clear();triggerSeen=false;remoteHeld=false;owner=vr::k_unTrackedDeviceIndexInvalid;}
 private:
  void motion(const vr::VREvent_Mouse_t &m,bool deliberate=false){
    if(!std::isfinite(m.x)||!std::isfinite(m.y))return;
    const double x=std::clamp(double(m.x),0.0,1.0)*(width-1),y=std::clamp(1.0-double(m.y),0.0,1.0)*(height-1);
    // A stationary or trembling laser must not repeatedly warp the desktop cursor.
    if(!deliberate && havePoint && std::hypot(x-lastX,y-lastY)<1.5)return;
    havePoint=true;lastX=x;lastY=y;send({Kind::Motion,x,y,0,deliberate});
  }
  void axis(double x,double y){if(send && std::isfinite(x)&&std::isfinite(y)&&(x||y)){
    if(havePoint)send({Kind::Motion,lastX,lastY,0,true});
    send({Kind::Axis,std::clamp(x,-240.0,240.0),std::clamp(y,-240.0,240.0)});
  }}
  double lastX=0,lastY=0;bool havePoint=false;int width=0,height=0;std::set<int> buttons;vr::TrackedDeviceIndex_t owner=vr::k_unTrackedDeviceIndexInvalid;
  bool triggerSeen=false,remoteHeld=false;int64_t remoteAt=0,pressedAt=0,lastValidAt=0,lastTick=0,scrollAt=-1000,steamPressAt=-100000;
};
}

#pragma once
#include <openvr.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include "screens_grip.hpp"

// One action snapshot per helper tick, shared by arrangement and desktop input.
// Never mix GetControllerState with actions: setting a manifest disables legacy input.
class ScreensInput {
 public:
  bool initialize(vr::IVRInput *api,const char *manifest) {
    if(!api)return false;
    error=api->SetActionManifestPath(manifest);
    if(error!=vr::VRInputError_None)return false;
    input=api; // Even a later handle failure must not fall back to disabled legacy input.
    if(!check(input->GetActionSetHandle("/actions/monitors",&set)))return false;
    const char *names[]={"trigger","trigger_value","rotate","squeeze","stick","bumper"};
    for(int i=0;i<6;++i){
      const std::string path=std::string("/actions/monitors/in/")+names[i];
      if(!check(input->GetActionHandle(path.c_str(),&actions[i])))return false;
    }
    if(!check(input->GetInputSourceHandle("/user/hand/left",&sources[0])) ||
       !check(input->GetInputSourceHandle("/user/hand/right",&sources[1])))return false;
    ready=true;return true;
  }
  bool modern()const{return input!=nullptr;}
  int lastError()const{return int(error);}
  struct Hand {
    vr::TrackedDeviceIndex_t device=vr::k_unTrackedDeviceIndexInvalid;
    vr::VRControllerState_t state{};
    bool active=false,grip=false,bumper=false,rotateClick=false,rotateActive=false,squeezeActive=false,bumperActive=false;
    bool headsetKnown=false,headsetGrip=false;ScreensGripRelay::Hand physical;
  };
  std::array<Hand,2> hands{};
  void update(vr::IVRSystem *system,const ScreensGripRelay *relay=nullptr,int64_t now=0) {
    const auto previous=hands;hands={};
    for(int i=0;i<2;++i){
      hands[i].device=system->GetTrackedDeviceIndexForControllerRole(i?vr::TrackedControllerRole_RightHand:vr::TrackedControllerRole_LeftHand);
      if(relay){const auto state=relay->read(i,now);hands[i].headsetKnown=state.known;hands[i].headsetGrip=state.grip;hands[i].physical=state;}
    }
    if(!ready)return;
    vr::VRActiveActionSet_t active{};active.ulActionSet=set;
    if(!check(input->UpdateActionState(&active,sizeof(active),1)))return;
    for(int i=0;i<2;++i){
      auto &hand=hands[i];
      bool trigger=false,rotate=false,bumper=false;
      const bool triggerActive=digital(actions[0],sources[i],trigger);
      float triggerValue=0,squeeze=0,x=0,y=0;
      const bool analogActive=analog(actions[1],sources[i],triggerValue,y);
      hand.rotateActive=digital(actions[2],sources[i],rotate);hand.rotateClick=rotate;
      hand.squeezeActive=analog(actions[3],sources[i],squeeze,y);
      analog(actions[4],sources[i],x,y);
      hand.bumperActive=digital(actions[5],sources[i],bumper);
      hand.active=triggerActive || analogActive;
      const bool same=previous[i].device==hand.device;
      const bool wasTrigger=same && (previous[i].state.ulButtonPressed&vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger));
      const bool wasGrip=same && previous[i].grip;
      hand.grip=rotate || squeeze>=(wasGrip?0.05f:0.10f);hand.bumper=bumper;
      if(trigger || triggerValue>=(wasTrigger?0.15f:0.30f))hand.state.ulButtonPressed|=vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger);
      if(hand.grip || bumper)hand.state.ulButtonPressed|=vr::ButtonMaskFromId(vr::k_EButton_Grip);
      hand.state.rAxis[0]={x,y};hand.state.rAxis[1]={triggerValue,0};hand.state.rAxis[2]={squeeze,0};
    }
  }
  bool read(vr::IVRSystem *system,vr::TrackedDeviceIndex_t device,vr::VRControllerState_t *out)const {
    *out={};if(device>=vr::k_unMaxTrackedDeviceCount)return false;
    for(const auto &hand:hands)if(hand.device==device){
      bool valid=modern()?hand.active:system->GetControllerState(device,out,sizeof(*out));
      if(modern())*out=hand.state;
      const auto &p=hand.physical;
      if(p.triggerKnown){const auto bit=vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger);out->ulButtonPressed&=~bit;if(p.trigger)out->ulButtonPressed|=bit;out->rAxis[1].x=p.trigger?1:0;valid=true;}
      if(p.stickKnown)out->rAxis[0]={p.stickX,p.stickY};
      return valid;
    }
    if(!modern())return system->GetControllerState(device,out,sizeof(*out));
    return false;
  }
  // The compositor can own Trigger while our overlay receives its mouse events.
  // Grip is a separate action: its validity must not depend on Trigger availability.
  float uiDistance(vr::TrackedDeviceIndex_t device)const{for(const auto &hand:hands)if(hand.device==device)return hand.physical.uiDistance;return 0;}
  bool rotationState(vr::TrackedDeviceIndex_t device,bool &pressed)const {
    if(device>=vr::k_unMaxTrackedDeviceCount)return false;
    for(const auto &hand:hands)if(hand.device==device){
      if(hand.headsetKnown){pressed=hand.headsetGrip;return true;}
      if(modern()){pressed=hand.grip || hand.bumper;return true;}
    }
    return false;
  }
  int axisType(vr::IVRSystem *system,vr::TrackedDeviceIndex_t device,int axis)const {
    if(modern())return axis==0?vr::k_eControllerAxis_Joystick:(axis==1 || axis==2)?vr::k_eControllerAxis_Trigger:vr::k_eControllerAxis_None;
    return system->GetInt32TrackedDeviceProperty(device,vr::ETrackedDeviceProperty(int(vr::Prop_Axis0Type_Int32)+axis));
  }
 private:
  bool check(vr::EVRInputError value){error=value;return value==vr::VRInputError_None;}
  bool digital(vr::VRActionHandle_t action,vr::VRInputValueHandle_t source,bool &value){
    vr::InputDigitalActionData_t data{};
    const auto result=input->GetDigitalActionData(action,&data,sizeof(data),source);
    if(result!=vr::VRInputError_None)error=result;
    const bool active=result==vr::VRInputError_None && data.bActive;
    value=active && data.bState;return active;
  }
  bool analog(vr::VRActionHandle_t action,vr::VRInputValueHandle_t source,float &x,float &y){
    vr::InputAnalogActionData_t data{};
    const auto result=input->GetAnalogActionData(action,&data,sizeof(data),source);
    if(result!=vr::VRInputError_None)error=result;
    const bool active=result==vr::VRInputError_None && data.bActive;
    x=active && std::isfinite(data.x)?data.x:0;y=active && std::isfinite(data.y)?data.y:0;return active;
  }
  vr::IVRInput *input=nullptr;bool ready=false;
  vr::EVRInputError error=vr::VRInputError_None;
  vr::VRActionSetHandle_t set=vr::k_ulInvalidActionSetHandle;
  vr::VRActionHandle_t actions[6]{};vr::VRInputValueHandle_t sources[2]{};
};

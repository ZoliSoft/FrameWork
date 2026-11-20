#pragma once
#include <openvr.h>
#include <algorithm>
#include <cmath>

// A temporary ceiling on the existing encoded Steam stream. Never derive Mbps
// from raw screen pixels or add link PHY rates. Restore the user's preferences
// when monitors are disabled or SteamVR exits normally.
class ScreensNetworkBudget {
 public:
  template<class Settings> bool apply(Settings *settings,float ceiling,bool enabled){
    if(!settings)return false;
    if(!enabled || !std::isfinite(ceiling) || ceiling<1 || ceiling>10000){restore(settings);return true;}
    vr::EVRSettingsError error=vr::VRSettingsError_None;
    const bool automatic=settings->GetBool("driver_vrlink","automaticBandwidth",&error);
    if(error!=vr::VRSettingsError_None)return false;
    const float limit=settings->GetFloat("driver_vrlink","targetBandwidth",&error);
    if(error!=vr::VRSettingsError_None || !std::isfinite(limit) || limit<1 || limit>10000)return false;
    if(!saved){originalAutomatic=automatic;originalLimit=limit;saved=true;}
    else if(lastLimit>0 && std::abs(limit-lastLimit)>.1f){originalLimit=limit;originalAutomatic=automatic;}
    const float wanted=originalAutomatic?ceiling:std::min(originalLimit,ceiling);
    if(std::abs(limit-wanted)>.1f)settings->SetFloat("driver_vrlink","targetBandwidth",wanted,&error);
    if(error!=vr::VRSettingsError_None){restore(settings);return false;}
    if(automatic)settings->SetBool("driver_vrlink","automaticBandwidth",false,&error);
    if(error!=vr::VRSettingsError_None){restore(settings);return false;}
    const float checked=settings->GetFloat("driver_vrlink","targetBandwidth",&error);
    if(error!=vr::VRSettingsError_None || std::abs(checked-wanted)>.1f){restore(settings);return false;}
    const bool stillAutomatic=settings->GetBool("driver_vrlink","automaticBandwidth",&error);
    if(error!=vr::VRSettingsError_None || stillAutomatic){restore(settings);return false;}
    applied=wanted;lastLimit=wanted;return true;
  }
  template<class Settings> bool automatic(Settings *settings,bool enabled){
    if(!settings)return false;
    if(!enabled){restore(settings);return true;}
    vr::EVRSettingsError error=vr::VRSettingsError_None;
    const bool mode=settings->GetBool("driver_vrlink","automaticBandwidth",&error);if(error!=vr::VRSettingsError_None)return false;
    const float limit=settings->GetFloat("driver_vrlink","targetBandwidth",&error);if(error!=vr::VRSettingsError_None || !std::isfinite(limit) || limit<1)return false;
    if(!saved){saved=true;originalAutomatic=mode;originalLimit=limit;}
    else if(lastLimit>0 && std::abs(limit-lastLimit)>.1f){originalAutomatic=mode;originalLimit=limit;}
    if(!mode)settings->SetBool("driver_vrlink","automaticBandwidth",true,&error);
    const bool checked=settings->GetBool("driver_vrlink","automaticBandwidth",&error);
    if(error!=vr::VRSettingsError_None || !checked){restore(settings);return false;}
    applied=0;lastLimit=limit;return true;
  }
  template<class Settings> void restore(Settings *settings){
    if(!saved || !settings)return;
    vr::EVRSettingsError error=vr::VRSettingsError_None;
    const float current=settings->GetFloat("driver_vrlink","targetBandwidth",&error);
    // Preserve a preference explicitly changed elsewhere while the guard was active.
    if(error==vr::VRSettingsError_None && (lastLimit<=0 || std::abs(current-lastLimit)<=.1f)){
      settings->SetFloat("driver_vrlink","targetBandwidth",originalLimit,&error);
      settings->SetBool("driver_vrlink","automaticBandwidth",originalAutomatic,&error);
    }
    saved=false;applied=0;lastLimit=0;
  }
  float limit() const{return applied;}
 private:
  bool saved=false,originalAutomatic=true;
  float originalLimit=0,applied=0,lastLimit=0;
};

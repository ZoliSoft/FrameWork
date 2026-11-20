#pragma once
#include <openvr.h>
// SteamVR-for-Linux #1006: the dashboard floor mesh uploads 2,315,040 bytes
// without wrapping the transfer ring and aborts vrcompositor. Use the monitor
// helper's existing connection; never create a transient settings client.
class ScreensCompositorGuard {
 public:
  bool active=false,changed=false;int error=0;
  bool apply(vr::IVRSettings *settings){
    active=false;changed=false;
    if(!settings){error=-1;return false;}
    vr::EVRSettingsError result=vr::VRSettingsError_None;
    const bool reflections=settings->GetBool("dashboard","enableLTCReflections",&result);
    if(result!=vr::VRSettingsError_None){error=int(result);return false;}
    if(reflections){settings->SetBool("dashboard","enableLTCReflections",false,&result);if(result!=vr::VRSettingsError_None){error=int(result);return false;}changed=true;}
    active=!settings->GetBool("dashboard","enableLTCReflections",&result) && result==vr::VRSettingsError_None;
    error=result==vr::VRSettingsError_None && !active?-2:int(result);return active;
  }
};

// Fake two-hand OpenVR: no runtime, GPU, socket or desktop portal.
#include "../pc/native/screens_arrange_vr.hpp"
#include "../pc/native/screens_chrome.hpp"
#include "../pc/native/screens_desktop.hpp"
#include <cassert>
#include <deque>
#include <map>
#include <iostream>
static bool tracking[3]={false,true,true},pressed[3]{},hit=true,failFlag=false;
static int legacyReads=0;
static bool gripped[3]{};static float analog[3]{};static bool blockLock=false,missingStick=false;
static float analogGrip[3]{};
static vr::VROverlayHandle_t hitHandle=10;
static vr::HmdMatrix34_t hands[3]{};
static int reads=0,flagCalls=0,inputCalls=0;
static bool lasers[16]{};
static std::map<vr::VROverlayHandle_t,std::deque<vr::VREvent_t>> events;
static void *systemTable[128]{},*overlayTable[192]{};
struct Object{void **table;};static Object systemObject{systemTable},overlayObject{overlayTable};
static vr::TrackedDeviceIndex_t role(void *,vr::ETrackedControllerRole which){return which==vr::TrackedControllerRole_LeftHand?1:2;}
static void poses(void *,vr::ETrackingUniverseOrigin,float,vr::TrackedDevicePose_t *out,uint32_t count){
  ++reads;for(uint32_t i=0;i<count;++i)out[i]={};
  for(int i=1;i<3;++i){out[i].bPoseIsValid=tracking[i];out[i].bDeviceIsConnected=tracking[i];out[i].mDeviceToAbsoluteTracking=hands[i];}
}
static uint32_t model(void *,vr::TrackedDeviceIndex_t,vr::ETrackedDeviceProperty,char *out,uint32_t,vr::ETrackedPropertyError *){out[0]=0;return 0;}
static bool state(void *,vr::TrackedDeviceIndex_t d,vr::VRControllerState_t *out,uint32_t){++legacyReads;*out={};if(d<3 && pressed[d])out->ulButtonPressed=vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger);if(d<3 && gripped[d])out->ulButtonPressed|=vr::ButtonMaskFromId(vr::k_EButton_Grip);if(d<3){out->rAxis[1].x=analog[d];out->rAxis[2].y=analogGrip[d];}return true;}
static int32_t axis(void *,vr::TrackedDeviceIndex_t,vr::ETrackedDeviceProperty p,vr::ETrackedPropertyError *){return (p==vr::Prop_Axis1Type_Int32 || p==vr::Prop_Axis2Type_Int32)?vr::k_eControllerAxis_Trigger:missingStick?vr::k_eControllerAxis_None:vr::k_eControllerAxis_Joystick;}
static bool intersect(void *,vr::VROverlayHandle_t h,const vr::VROverlayIntersectionParams_t *,vr::VROverlayIntersectionResults_t *out){out->fDistance=1.5f;return hit && h==hitHandle && !(h==12 && blockLock);}
static bool event(void *,vr::VROverlayHandle_t h,vr::VREvent_t *out,uint32_t){if(events[h].empty())return false;*out=events[h].front();events[h].pop_front();return true;}
static vr::EVROverlayError flag(void *,vr::VROverlayHandle_t h,vr::VROverlayFlags f,bool on){
  assert(f==vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible);++flagCalls;
  if(on && failFlag)return vr::VROverlayError_UnknownOverlay;
  lasers[h]=on;return vr::VROverlayError_None;
}
static vr::EVROverlayError input(void *,vr::VROverlayHandle_t,vr::VROverlayInputMethod){++inputCalls;return vr::VROverlayError_None;}
namespace vr{extern "C" uint32_t VR_GetInitToken(){return 1;}extern "C" void *VR_GetGenericInterface(const char *,EVRInitError *){std::abort();}}
static void button(vr::VROverlayHandle_t h,int device,bool down){vr::VREvent_t e{};e.eventType=down?vr::VREvent_MouseButtonDown:vr::VREvent_MouseButtonUp;e.trackedDeviceIndex=device;e.data.mouse.button=vr::VRMouseButton_Left;events[h].push_back(e);}
static bool all(std::initializer_list<int> hs,bool on){for(int h:hs)if(lasers[h]!=on)return false;return true;}

static void arrange() {
  // Monitor surface 1; move 10, resize 11, lock 12.
  ScreensArrange arrange(reinterpret_cast<vr::IVRSystem *>(&systemObject),reinterpret_cast<vr::IVROverlay *>(&overlayObject),1,{10,11,12,13,14});
  screens::Layout layout;arrange.settings(false,0.5625f,0);
  arrange.update(false,layout,0);assert(reads==0 && !arrange.aimed());
  arrange.update(true,layout,1000);assert(arrange.aimed() && arrange.highlighted()==ScreensArrange::Move);
  // The header button the laser is on stays lit between SteamVR's moves (it flashed: lit on each move,
  // the header's own highlight on the frames between), and goes out when the laser leaves the header.
  {ScreensArrange hover(reinterpret_cast<vr::IVRSystem *>(&systemObject),reinterpret_cast<vr::IVROverlay *>(&overlayObject),1,{10,11,12,13,14});
   hover.settings(false,0.5625f,0);hover.update(true,layout,1000);
   vr::VREvent_t over{};over.eventType=vr::VREvent_MouseMove;over.trackedDeviceIndex=vr::k_unTrackedDeviceIndexInvalid;
   over.data.mouse.x=monitor_controls::headerPixelsWidth*(0.5f+monitor_controls::lockOffset/monitor_controls::width(0));
   over.data.mouse.y=monitor_controls::headerPixelsHeight/2;events[10].push_back(over);
   hover.update(true,layout,1001);assert(hover.highlighted()==ScreensArrange::Lock);
   hover.update(true,layout,1002);hover.update(true,layout,1003);assert(hover.highlighted()==ScreensArrange::Lock);
   // On to the gap before the next button: still aimed, nothing lit (the whole header lit there: a flash).
   over.data.mouse.x=monitor_controls::headerPixelsWidth*(0.5f+(monitor_controls::lockOffset-0.07f)/monitor_controls::width(0));
   assert(monitor_controls::headerPart(over.data.mouse.x,over.data.mouse.y,false)<0);
   events[10].push_back(over);hover.update(true,layout,1003);hover.update(true,layout,1003);
   assert(hover.aimed() && hover.highlighted()==-1);
   over.data.mouse.x=monitor_controls::headerPixelsWidth*(0.5f+monitor_controls::lockOffset/monitor_controls::width(0));
   events[10].push_back(over);hover.update(true,layout,1003);assert(hover.highlighted()==ScreensArrange::Lock);
   hit=false;hover.update(true,layout,1004);assert(hover.highlighted()==-1);
   hit=true;hover.update(true,layout,1005);assert(hover.highlighted()==ScreensArrange::Move);}
  // The right hand grabs: the monitor follows the right hand, not the left.
  pressed[1]=pressed[2]=true;button(10,2,true);arrange.update(true,layout,1010);assert(arrange.dragging() && arrange.busy());
  hands[2].m[0][3]=1;hands[1].m[0][3]=-2;
  assert(arrange.update(true,layout,1020));assert(std::abs(layout.x-2.8f)<0.0001f);
  button(10,1,false);pressed[1]=false;arrange.update(true,layout,1030);assert(arrange.dragging()); // Other hand's release.
  button(10,2,false);pressed[2]=false;arrange.update(true,layout,1040);assert(!arrange.dragging() && arrange.released());
  pressed[1]=true;button(10,1,true);arrange.update(true,layout,1500);
  hands[1].m[0][3]+=0.5f;hands[2].m[0][3]+=2;
  arrange.update(true,layout,1510);assert(std::abs(layout.x-4.8f)<0.0001f);
  // The owner's release ends the grab even when its laser has moved onto another surface.
  button(1,1,false);arrange.update(true,layout,1520);assert(!arrange.dragging());pressed[1]=false;
  // Bottom-right resize keeps the top-left fixed and preserves aspect ratio.
  hitHandle=11;pressed[2]=true;button(11,2,true);arrange.update(true,layout,2000);assert(arrange.highlighted()==ScreensArrange::Resize);
  const float left=layout.x-layout.width/2,top=layout.y+layout.width*0.5625f/2;
  hands[2].m[0][3]+=0.4f;hands[2].m[1][3]-=0.2f;
  assert(arrange.update(true,layout,2010));assert(layout.width>2);
  assert(std::abs(layout.x-layout.width/2-left)<0.0001f);
  assert(std::abs(layout.y+layout.width*0.5625f/2-top)<0.0001f);
  pressed[2]=false;arrange.update(true,layout,2020);assert(!arrange.dragging());
  button(11,2,false);arrange.update(true,layout,2030);assert(!arrange.busy());
  for(int side:{13,14}){
    layout.curvature=0;
    hitHandle=side;pressed[2]=true;button(side,2,true);arrange.update(true,layout,2100);
    const float before=layout.curvature;hands[2].m[2][3]+=0.1f;
    assert(arrange.update(true,layout,2110));assert(layout.curvature>before);
    pressed[2]=false;button(side,2,false);arrange.update(true,layout,2120);assert(!arrange.dragging());
  }
  hitHandle=12;button(12,2,true);arrange.update(true,layout,2500);assert(arrange.takeLockRequest());
  button(12,2,false);arrange.update(true,layout,2510);
  // One-shot light taps may have no controller index or raw trigger bit.
  pressed[1]=pressed[2]=false;button(12,0,true);arrange.update(true,layout,2750);assert(arrange.takeLockRequest());
  button(12,0,true);arrange.update(true,layout,2770);assert(!arrange.takeLockRequest());
  button(12,0,false);arrange.update(true,layout,2780);
  // VR Link can omit the padlock's overlay down entirely. A raw trigger
  // rising edge at its tip-ray hit still activates exactly once.
  hitHandle=12;pressed[1]=pressed[2]=false;arrange.update(true,layout,2800);
  pressed[2]=true;arrange.update(true,layout,3050);assert(arrange.takeLockRequest());
  assert(arrange.triggerLockClicks()==1 && arrange.busy());
  button(12,2,true);arrange.update(true,layout,3350);assert(!arrange.takeLockRequest()); // delayed duplicate
  arrange.update(true,layout,3400);assert(!arrange.takeLockRequest()); // held trigger
  pressed[2]=false;button(12,2,false);arrange.update(true,layout,3410);assert(!arrange.busy());
  hitHandle=1;pressed[2]=true;arrange.update(true,layout,3420);
  hitHandle=12;arrange.update(true,layout,3450);assert(!arrange.takeLockRequest()); // held elsewhere then swept over lock
  pressed[2]=false;arrange.update(true,layout,3460);
  // A light analog pull need not reach the driver's digital trigger threshold.
  arrange.update(true,layout,3600);analog[2]=0.4f;arrange.update(true,layout,3700);assert(arrange.takeLockRequest());
  analog[2]=0.2f;arrange.update(true,layout,4000);assert(!arrange.takeLockRequest());
  analog[2]=0;arrange.update(true,layout,4010);
  // Remaining fixture timestamps are independent of the lock debounce.
  // Locked: the monitor shows only its lock, so its move/resize handles are neither aimed nor
  // grabbed (away from the Panel's monitor); the lock button still works.
  arrange.settings(true,0.5625f,0);hitHandle=10;button(10,2,true);arrange.update(true,layout,3000);
  assert(!arrange.dragging() && !arrange.aimed() && arrange.highlighted()==-1);button(10,2,false);arrange.update(true,layout,3005);
  hitHandle=12;arrange.update(true,layout,3010);assert(arrange.aimed() && arrange.highlighted()==ScreensArrange::Lock);
  // The picture is a laser target that never moves the monitor (no desktop clicks yet).
  arrange.settings(false,0.5625f,0);hitHandle=1;pressed[2]=true;button(1,2,true);arrange.update(true,layout,3100);
  assert(arrange.aimed() && arrange.highlighted()==-1 && !arrange.dragging() && arrange.busy());
  button(1,2,false);pressed[2]=false;arrange.update(true,layout,3110);assert(!arrange.busy());
  hitHandle=10;pressed[1]=pressed[2]=true;
  button(10,0,true);arrange.update(true,layout,3500);assert(!arrange.dragging()); // Ambiguous missing source cannot pick left.
  pressed[1]=false;button(10,0,true);arrange.update(true,layout,3510);assert(arrange.dragging());
  tracking[2]=false;arrange.update(true,layout,3520);assert(!arrange.dragging());
  arrange.update(false,layout,4000);assert(!arrange.aimed() && !arrange.busy());
  const int old=reads;arrange.update(false,layout,4010);assert(reads==old);
  tracking[2]=true;pressed[2]=true;hitHandle=10;
  hands[2]={{{1,0,0,0.3f},{0,1,0,1},{0,0,1,0}}};
  screens::Layout rotationLayout;
  button(10,2,true);arrange.update(true,rotationLayout,5000);
  const float c=std::cos(float(M_PI)/3),s=std::sin(float(M_PI)/3);
  hands[2]={{{1,0,0,0.3f},{0,c,-s,1},{0,s,c,0}}};
  arrange.update(true,rotationLayout,5010);assert(rotationLayout.pitch==0); // wrist bend without Grip cannot rotate
  gripped[2]=true;
  hands[2].m[1][1]=hands[2].m[2][2]=0;hands[2].m[1][2]=-1;hands[2].m[2][1]=1;
  assert(arrange.update(true,rotationLayout,5020));assert(std::abs(rotationLayout.pitch-30)<0.001f);
  gripped[2]=false;button(10,2,false);pressed[2]=false;arrange.update(true,rotationLayout,5030);assert(!arrange.dragging());
  // A completely missing compositor lock hit and missing overlay events still
  // work from the physical button plane plus a fresh analog trigger edge.
  layout=screens::Layout{};layout.curvature=0.2f;layout.pitch=25;layout.yaw=-35;
  // Where the arranger draws it: room buttons at roomScale (30% smaller since monitors show only the lock).
  const auto lock=monitor_controls::pose(screens::frame(layout),layout.width,layout.width*0.5625f,layout.curvature,ScreensArrange::Lock,{},monitor_controls::roomScale);
  std::memcpy(hands[2].m,lock.m,sizeof(lock.m));
  for(int r=0;r<3;++r)hands[2].m[r][3]+=lock.m[r][2]*0.8f;
  blockLock=true;hitHandle=12;arrange.settings(false,0.5625f,0.2f);
  arrange.update(true,layout,6000);assert(arrange.highlighted()==ScreensArrange::Lock);
  analog[2]=0.4f;arrange.update(true,layout,6010);assert(arrange.takeLockRequest());
  arrange.update(true,layout,6300);assert(!arrange.takeLockRequest());
  analog[2]=0;arrange.update(true,layout,6310);blockLock=false;
  // Buttons share the working header input surface; no events on the icon
  // overlays and no source controller index are required.
  hit=false;arrange.settings(true,0.5625f,0);vr::VREvent_t header{};
  header.eventType=vr::VREvent_MouseMove;header.trackedDeviceIndex=vr::k_unTrackedDeviceIndexInvalid;
  header.data.mouse.x=monitor_controls::headerPixelsWidth*(0.5f+monitor_controls::lockOffset/monitor_controls::width(0));header.data.mouse.y=monitor_controls::headerPixelsHeight/2;
  events[10].push_back(header);arrange.update(true,layout,7000);
  button(10,vr::k_unTrackedDeviceIndexInvalid,true);arrange.update(true,layout,7010);
  assert(arrange.takeLockRequest() && !arrange.dragging());
  button(10,vr::k_unTrackedDeviceIndexInvalid,false);arrange.update(true,layout,7020);
  arrange.settings(false,0.5625f,0);
  header.data.mouse.x=monitor_controls::headerPixelsWidth*(0.5f+(monitor_controls::lockOffset+0.12f)/monitor_controls::width(0));events[10].push_back(header);
  arrange.update(true,layout,7500);button(10,vr::k_unTrackedDeviceIndexInvalid,true);arrange.update(true,layout,7510);
  assert(arrange.takeLinkRequest() && !arrange.dragging() && arrange.linkClickCount()==1);
  assert(arrange.headerClickCount()>=2 && arrange.headerMoveCount()>=2);
  button(10,vr::k_unTrackedDeviceIndexInvalid,false);arrange.update(true,layout,7520);hit=true;
  // Locked, FrameWork's button works only on the monitor the Panel is docked to, and the header
  // still never moves the monitor.
  for(const bool docked:{false,true}){
    const int64_t t=7800+300*docked;hit=false;
    arrange.settings(true,0.5625f,0,false,false,docked);
    header.data.mouse.x=monitor_controls::headerPixelsWidth*(0.5f+0.63f/monitor_controls::width(0));events[10].push_back(header);
    arrange.update(true,layout,t);button(10,vr::k_unTrackedDeviceIndexInvalid,true);arrange.update(true,layout,t+10);
    assert(arrange.takeFrameworkRequest()==docked && !arrange.dragging());
    button(10,vr::k_unTrackedDeviceIndexInvalid,false);arrange.update(true,layout,t+20);
    header.data.mouse.x=monitor_controls::headerPixelsWidth/2;events[10].push_back(header);
    arrange.update(true,layout,t+30);button(10,vr::k_unTrackedDeviceIndexInvalid,true);arrange.update(true,layout,t+40);
    assert(!arrange.dragging() && arrange.highlighted()!=ScreensArrange::Move);
    button(10,vr::k_unTrackedDeviceIndexInvalid,false);arrange.update(true,layout,t+50);
  }
  hit=true;arrange.settings(false,0.5625f,0);
  // Remove requires a second distinct click, expires, and is cancelled by
  // other controls. Hiding is a separate, immediately reversible eye action.
  ScreensArrange confirmation(reinterpret_cast<vr::IVRSystem *>(&systemObject),reinterpret_cast<vr::IVROverlay *>(&overlayObject),1,{10,11,12,13,14});confirmation.settings(false,0.5625f,0);
  auto tap=[&](float metres,int64_t now){hit=false;header.data.mouse.x=monitor_controls::headerPixelsWidth*(0.5f+metres/monitor_controls::width(0));events[10].push_back(header);
    confirmation.update(true,layout,now);button(10,vr::k_unTrackedDeviceIndexInvalid,true);confirmation.update(true,layout,now+10);button(10,vr::k_unTrackedDeviceIndexInvalid,false);confirmation.update(true,layout,now+20);};
  tap(-0.25f,7600);assert(confirmation.removeArmed(7620) && !confirmation.takeRemoveRequest());
  tap(-0.25f,7900);assert(confirmation.takeRemoveRequest() && !confirmation.removeArmed(7920));
  tap(-0.25f,8300);assert(confirmation.removeArmed(8320));
  tap(-0.37f,8600);assert(confirmation.takeHideRequest() && !confirmation.takeRemoveRequest() && !confirmation.removeArmed(8620));
  tap(-0.25f,8900);assert(confirmation.removeArmed(8920));
  tap(-0.25f,13000);assert(!confirmation.takeRemoveRequest() && confirmation.removeArmed(13020));
  confirmation.cancel();assert(!confirmation.removeArmed(13020));
  // The opacity button, beside the eye: a one-shot press, never a move.
  tap(-monitor_controls::opacityOffset,13400);assert(confirmation.takeOpacityRequest() && !confirmation.takeHideRequest() && !confirmation.dragging());
  hit=true;
  // SteamVR's overlay scroll stream also pushes/pulls when a streamed
  // controller does not expose a legacy joystick axis.
  layout=screens::Layout{};hands[2]={{{1,0,0,0.3f},{0,1,0,1.4f},{0,0,1,0}}};
  missingStick=true;hitHandle=10;pressed[2]=true;button(10,2,true);arrange.update(true,layout,8000);
  assert(arrange.dragging());const float oldDepth=layout.z;
  vr::VREvent_t scroll{};scroll.eventType=vr::VREvent_ScrollSmooth;scroll.data.scroll.ydelta=0.25f;events[10].push_back(scroll);
  arrange.update(true,layout,8010);assert(layout.z<oldDepth-0.19f && layout.yaw==0);
  pressed[2]=false;button(10,2,false);arrange.update(true,layout,8020);missingStick=false;
  // Frame's installed legacy binding exposes Grip as axis 2 value1. It must
  // rotate with no legacy Grip bit, then freeze immediately on release.
  layout=screens::Layout{};hands[2]={{{1,0,0,0.3f},{0,1,0,1.4f},{0,0,1,0}}};
  pressed[2]=true;button(10,2,true);arrange.update(true,layout,9000);analogGrip[2]=0.2f;
  hands[2].m[1][1]=hands[2].m[2][2]=c;hands[2].m[1][2]=-s;hands[2].m[2][1]=s;
  arrange.update(true,layout,9010);assert(layout.pitch>59 && arrange.gripFrameCount()>0);
  analogGrip[2]=0.06f;arrange.update(true,layout,9020);const auto tilted=layout.pitch;
  analogGrip[2]=0;hands[2].m[1][1]=hands[2].m[2][2]=1;hands[2].m[1][2]=hands[2].m[2][1]=0;
  arrange.update(true,layout,9030);assert(std::abs(layout.pitch-tilted)<0.001f);
  pressed[2]=false;button(10,2,false);arrange.update(true,layout,9040);
  // A group's control row can be displaced and rotated relative to the host
  // monitor. Curved-button hit testing must use that same group geometry.
  monitor_controls::Header<screens::Matrix> groupHeader;
  screens::Layout center{1,1.7f,-2,30,3,0.3f,20,8};groupHeader.pose=screens::frame(center);
  groupHeader.width=3;groupHeader.height=0.9f;groupHeader.curvature=0.3f;
  const auto groupLock=monitor_controls::headerPose(groupHeader,ScreensArrange::Lock);  // at the header's own scale
  std::memcpy(hands[2].m,groupLock.m,sizeof(groupLock.m));for(int r=0;r<3;++r)hands[2].m[r][3]+=groupLock.m[r][2]*0.8f;
  arrange.controlHeader(groupHeader);hit=false;analog[2]=0;arrange.update(true,layout,10000);
  analog[2]=0.4f;arrange.update(true,layout,10010);assert(arrange.takeLockRequest());
  analog[2]=0;arrange.update(true,layout,10020);groupHeader.enabled=false;arrange.controlHeader(groupHeader);
  arrange.update(true,layout,10300);analog[2]=0.4f;arrange.update(true,layout,10310);assert(!arrange.takeLockRequest());
  analog[2]=0;hit=true;
  const auto grip=screens_paint::grip();const auto transparent=grip.pixels();
  assert(grip.w==monitor_controls::headerPixelsWidth && grip.h==128 && transparent[3]==0 && transparent.back()==0);
  int lo=grip.w,hi=0,low=grip.h,high=0;
  for(int y=0;y<grip.h;++y)for(int x=0;x<grip.w;++x)if(std::abs(x-grip.w/2)<60 && transparent[(y*grip.w+x)*4+3]){lo=std::min(lo,x);hi=std::max(hi,x);low=std::min(low,y);high=std::max(high,y);}
  assert((hi-lo+1)*monitor_controls::width(0)/grip.w<0.085f); // compact 8 cm mark, broad hit target
  assert((high-low+1)*monitor_controls::height(0)/grip.h<0.015f);
  const auto blank=screens_paint::grip(true).pixels();for(int y=0;y<grip.h;++y)for(int x=grip.w/2-60;x<grip.w/2+60;++x)assert(blank[(y*grip.w+x)*4+3]==0);
  const auto leftPixels=screens_paint::bend(true).pixels(),rightPixels=screens_paint::bend().pixels();
  for(int y=0;y<96;++y)for(int x=0;x<64;++x)for(int c=0;c<4;++c)assert(leftPixels[(y*64+x)*4+c]==rightPixels[(y*64+63-x)*4+c]);
  // No overlay flag or input method is ever changed by a monitor's arranger.
  assert(flagCalls==0 && inputCalls==0);
  tracking[2]=true;pressed[2]=false;
}


// Real action API path, with legacy reads counted to catch accidental mixing.
static void *actionTable[64]{};static Object actionObject{actionTable};
struct ActionHand {bool active=true,triggerAvailable=true,trigger=false,grip=false,bumper=false;float squeeze=0,stick=0;};
static ActionHand actionHands[2];static bool actionFailure=false;
static vr::EVRInputError manifest(void *,const char *){return vr::VRInputError_None;}
static vr::EVRInputError actionSet(void *,const char *,vr::VRActionSetHandle_t *out){*out=50;return vr::VRInputError_None;}
static vr::EVRInputError actionHandle(void *,const char *name,vr::VRActionHandle_t *out){
  const char *names[]={"trigger","trigger_value","rotate","squeeze","stick","bumper"};
  for(int i=0;i<6;++i)if(std::string(name)==std::string("/actions/monitors/in/")+names[i]){*out=i+1;return vr::VRInputError_None;}
  std::abort();
}
static vr::EVRInputError inputSource(void *,const char *name,vr::VRInputValueHandle_t *out){*out=std::strstr(name,"left")?100:101;return vr::VRInputError_None;}
static vr::EVRInputError actionUpdate(void *,vr::VRActiveActionSet_t *set,uint32_t,uint32_t count){assert(count==1 && set->ulActionSet==50 && set->nPriority==0);return actionFailure?vr::VRInputError_NoData:vr::VRInputError_None;}
static vr::EVRInputError digitalAction(void *,vr::VRActionHandle_t action,vr::InputDigitalActionData_t *out,uint32_t,vr::VRInputValueHandle_t source){
  const auto &h=actionHands[source-100];*out={};out->bActive=h.active && (action!=1 || h.triggerAvailable);
  out->bState=action==1?h.trigger:action==3?h.grip:action==6?h.bumper:false;return vr::VRInputError_None;
}
static vr::EVRInputError analogAction(void *,vr::VRActionHandle_t action,vr::InputAnalogActionData_t *out,uint32_t,vr::VRInputValueHandle_t source){
  const auto &h=actionHands[source-100];*out={};out->bActive=h.active && (action!=2 || h.triggerAvailable);out->x=action==2?float(h.trigger):action==4?h.squeeze:0;out->y=action==5?h.stick:0;return vr::VRInputError_None;
}
static void modernInput(){
  actionTable[INPUT_MANIFEST]=reinterpret_cast<void *>(manifest);actionTable[INPUT_SET]=reinterpret_cast<void *>(actionSet);
  actionTable[INPUT_HANDLE]=reinterpret_cast<void *>(actionHandle);actionTable[INPUT_SOURCE]=reinterpret_cast<void *>(inputSource);
  actionTable[INPUT_UPDATE]=reinterpret_cast<void *>(actionUpdate);actionTable[INPUT_DIGITAL]=reinterpret_cast<void *>(digitalAction);
  actionTable[INPUT_ANALOG]=reinterpret_cast<void *>(analogAction);
  auto *system=reinterpret_cast<vr::IVRSystem *>(&systemObject);ScreensInput input;
  assert(input.initialize(reinterpret_cast<vr::IVRInput *>(&actionObject),"/test/actions.json"));
  const int before=legacyReads;
  ScreensArrange arrange(system,reinterpret_cast<vr::IVROverlay *>(&overlayObject),1,{10,11,12,13,14,15,9},&input);
  screens::Layout layout;arrange.settings(false,0.5625f,0);hit=true;hitHandle=10;tracking[2]=true;
  hands[2]={{{1,0,0,0.3f},{0,1,0,1.4f},{0,0,1,0}}};
  auto tick=[&](int64_t now){input.update(system);arrange.update(true,layout,now);};
  actionHands[1].trigger=true;button(10,2,true);tick(20000);assert(arrange.dragging());
  hands[2].m[1][1]=hands[2].m[2][2]=0.8660254f;hands[2].m[1][2]=-0.5f;hands[2].m[2][1]=0.5f;
  tick(20010);assert(std::abs(layout.pitch)<0.001f);
  actionHands[1].squeeze=0.2f;
  hands[2].m[1][1]=hands[2].m[2][2]=0.5f;hands[2].m[1][2]=-0.8660254f;hands[2].m[2][1]=0.8660254f;
  tick(20020);assert(layout.pitch>29 && layout.pitch<31 && arrange.gripFrameCount()>0);
  actionHands[1].squeeze=0;const float pitch=layout.pitch;
  hands[2].m[1][1]=hands[2].m[2][2]=1;hands[2].m[1][2]=hands[2].m[2][1]=0;
  tick(20030);assert(std::abs(layout.pitch-pitch)<0.001f);
  // Bumper is a separate modifier, never an alias of Trigger.
  actionHands[1].bumper=true;tick(20040);assert(input.hands[1].bumper);
  actionHands[1].bumper=false;actionHands[1].grip=true; // native Grip click, zero analog squeeze
  hands[2].m[1][1]=hands[2].m[2][2]=0.8660254f;hands[2].m[1][2]=-0.5f;hands[2].m[2][1]=0.5f;
  tick(20045);assert(input.hands[1].rotateActive && input.hands[1].rotateClick && layout.pitch>pitch+29);
  // Overlay mouse ownership can mask the Trigger action while Grip stays
  // available. This must neither discard Grip nor end the overlay-owned grab.
  actionHands[1].triggerAvailable=false;
  hands[2].m[1][1]=hands[2].m[2][2]=0.5f;hands[2].m[1][2]=-0.8660254f;hands[2].m[2][1]=0.8660254f;
  const auto beforeMask=layout.pitch;tick(20047);
  assert(arrange.dragging() && layout.pitch>beforeMask+29 && input.hands[1].rotateClick);
  actionHands[1].grip=false;tick(20048);const auto releasedPitch=layout.pitch;
  hands[2].m[1][1]=hands[2].m[2][2]=1;hands[2].m[1][2]=hands[2].m[2][1]=0;tick(20049);
  assert(arrange.dragging() && std::abs(layout.pitch-releasedPitch)<0.001f);
  button(10,2,false);tick(20050);assert(!arrange.dragging());
  actionHands[1].triggerAvailable=true;actionHands[1].trigger=false;
  actionHands[1].bumper=false;
  // Desktop scrolling and release use that same snapshot, including input loss.
  monitor_input::Pointer pointer;pointer.input=&input;pointer.geometry(1920,1080);
  int downs=0,ups=0,scroll=0;pointer.send=[&](const monitor_input::Event &e){if(e.kind==monitor_input::Kind::Button){if(e.pressed)++downs;else ++ups;}if(e.kind==monitor_input::Kind::Axis)++scroll;};
  vr::VREvent_t e{};e.eventType=vr::VREvent_MouseButtonDown;e.trackedDeviceIndex=2;e.data.mouse.button=vr::VRMouseButton_Left;
  actionHands[1].trigger=true;input.update(system);pointer.event(e,true,21000);pointer.update(true,true,21000,system,2);assert(downs==1 && ups==0);
  actionHands[1].stick=0.8f;input.update(system);pointer.update(true,true,21020,system,2);assert(scroll>0);
  actionHands[1].active=false;input.update(system);pointer.update(true,true,21040,system,2);assert(ups==0);pointer.release();assert(ups==1);
  actionHands[1].active=true;actionFailure=true;input.update(system);vr::VRControllerState_t state{};assert(!input.read(system,2,&state));actionFailure=false;
  // Recorded failure: the headset sees Grip, while the PC receives zero
  // controller actions and still delivers the overlay mouse drag.
  actionHands[0].active=actionHands[1].active=false;
  ScreensGripRelay relay;std::array<ScreensGripRelay::Hand,2> physical{};
  physical[1]={true,true};relay.update("frame-session",1,physical,22000,22000);
  layout=screens::Layout{};hands[2]={{{1,0,0,0.3f},{0,1,0,1.4f},{0,0,1,0}}};
  auto remoteTick=[&](int64_t now){input.update(system,&relay,now);arrange.update(true,layout,now);};
  button(10,2,true);remoteTick(22000);assert(arrange.dragging() && input.hands[1].headsetGrip && !input.hands[1].grip);
  hands[2].m[1][1]=hands[2].m[2][2]=0.5f;hands[2].m[1][2]=-0.8660254f;hands[2].m[2][1]=0.8660254f;
  remoteTick(22020);assert(layout.pitch>59 && layout.pitch<61);
  physical[1]={true,false};physical[0]={true,true};relay.update("frame-session",2,physical,22030,22030);
  const auto gripPitch=layout.pitch;
  hands[2].m[1][1]=hands[2].m[2][2]=1;hands[2].m[1][2]=hands[2].m[2][1]=0;
  remoteTick(22040);assert(std::abs(layout.pitch-gripPitch)<0.001f); // other hand's Grip cannot rotate this grab
  physical[1]={true,true};relay.update("frame-session",3,physical,22050,22050);remoteTick(22060);
  assert(input.hands[1].headsetKnown);
  hands[2].m[1][1]=hands[2].m[2][2]=0.8660254f;hands[2].m[1][2]=-0.5f;hands[2].m[2][1]=0.5f;
  remoteTick(22551);assert(!input.hands[1].headsetKnown && std::abs(layout.pitch-gripPitch)<0.001f); // no stuck rotation on relay loss
  button(10,2,false);remoteTick(22560);assert(!arrange.dragging());
  assert(legacyReads==before);
}

static void laser() {
  ScreensLaser gate(reinterpret_cast<vr::IVROverlay *>(&overlayObject));
  const std::vector<vr::VROverlayHandle_t> surfaces{1,10,11,12};
  // A sweep across a monitor (aimed for less than the dwell) never takes a game's controllers.
  gate.update(surfaces,true,false,0);gate.update(surfaces,true,false,60);gate.update(surfaces,false,false,80);
  assert(!gate.active() && flagCalls==0);
  // Aimed for the dwell: the laser is offered on every visible surface at once.
  gate.update(surfaces,true,false,1000);assert(!gate.active());
  gate.update(surfaces,true,false,1100);assert(gate.active() && all({1,10,11,12},true) && gate.modeChanges()==1);
  // Moving between the picture and its handles changes nothing in SteamVR.
  const int calls=flagCalls;
  for(int t=1120;t<1400;t+=20)gate.update(surfaces,true,false,t);
  assert(flagCalls==calls && gate.modeChanges()==1);
  // Kept 600 ms after the last aim, then given back everywhere.
  gate.update(surfaces,false,false,1500);gate.update(surfaces,false,false,1900);assert(gate.active());
  gate.update(surfaces,false,false,1981);assert(!gate.active() && all({1,10,11,12},false) && gate.modeChanges()==2);
  // Held (dragging, or a button down) keeps it whatever the aim; release starts the hold.
  gate.update(surfaces,true,false,3000);gate.update(surfaces,true,false,3100);assert(gate.active());
  gate.update(surfaces,false,true,5000);assert(gate.active());
  gate.update(surfaces,false,false,5400);assert(gate.active());
  gate.update(surfaces,false,false,5601);assert(!gate.active());
  // A handle that hides (locking) loses its flag alone; the others keep the laser.
  gate.update(surfaces,true,false,6000);gate.update(surfaces,true,false,6100);assert(gate.active());
  const std::vector<vr::VROverlayHandle_t> locked{1,12};
  gate.update(locked,true,false,6120);assert(gate.active() && all({1,12},true) && all({10,11},false));
  // Nothing visible: no laser. Quit: everything released at once.
  gate.update({},true,true,6140);assert(!gate.active() && all({1,10,11,12},false));
  gate.update(surfaces,true,false,7000);gate.update(surfaces,true,false,7100);assert(gate.active());
  gate.release();assert(!gate.active() && all({1,10,11,12},false));
  // A refused flag is counted, not recorded as taken.
  failFlag=true;gate.update(surfaces,true,false,8000);gate.update(surfaces,true,false,8100);
  assert(gate.flagFailures()==4 && all({1,10,11,12},false));
  failFlag=false;gate.release();
}

int main(){
  systemTable[SYSTEM_ROLE]=reinterpret_cast<void *>(role);systemTable[SYSTEM_POSES]=reinterpret_cast<void *>(poses);
  systemTable[SYSTEM_MODEL]=reinterpret_cast<void *>(model);systemTable[SYSTEM_STATE]=reinterpret_cast<void *>(state);
  systemTable[SYSTEM_AXIS]=reinterpret_cast<void *>(axis);
  overlayTable[OVERLAY_INTERSECT]=reinterpret_cast<void *>(intersect);overlayTable[OVERLAY_EVENT]=reinterpret_cast<void *>(event);
  overlayTable[OVERLAY_FLAG]=reinterpret_cast<void *>(flag);overlayTable[OVERLAY_INPUT]=reinterpret_cast<void *>(input);
  for(int i=1;i<3;++i)hands[i]={{{1,0,0,i==1?-0.3f:0.3f},{0,1,0,1},{0,0,1,0}}};
  arrange();
  modernInput();
  laser();
  std::cout<<"Two-hand ownership, handles, lock, passive picture and shared laser gate passed\n";
}

#pragma once
#include <openvr.h>
#include "../../native/monitor_controls.hpp"
#include "screens_arrange.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include <stdexcept>

// Anti-aliased shapes on a transparent texture: white marks with a dark rim, so they read on any
// desktop. Colour comes from SetOverlayColor (no texture upload per hover), as on the Frame panel:
// grey at rest, the accent when aimed at or held.
namespace screens_paint {
// FrameWork's icon as coverage (0..1), square: loaded by screens_icon.hpp from this PC's copy of
// native/framework.svg. Empty until loaded (and then no mark is drawn).
struct IconMark { int size=0; std::vector<float> cover; };
inline IconMark &frameworkIcon() { static IconMark mark; return mark; }
struct Canvas {
  int w,h;std::vector<float> fill,rim; // coverage 0..1 of the mark and of its outline
  Canvas(int w,int h):w(w),h(h),fill(size_t(w*h)),rim(size_t(w*h)){}
  // `distance(x,y)`: signed distance in pixels from the shape's edge (negative inside).
  void shape(const std::function<float(float,float)> &distance,float outline=2.5f) {
    for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
      const float d=distance(x+0.5f,y+0.5f);
      const size_t i=size_t(y*w+x);
      fill[i]=std::max(fill[i],std::clamp(0.5f-d,0.f,1.f));
      rim[i]=std::max(rim[i],std::clamp(outline+0.5f-d,0.f,1.f));
    }
  }
  // A rendered mark at (ox, oy), with the same dark rim around it as the shapes have.
  void stamp(const IconMark &mark,int ox,int oy,float outline=2.5f) {
    const int r=int(std::ceil(outline));
    auto cover=[&mark](int x,int y){return x<0||y<0||x>=mark.size||y>=mark.size?0.f:mark.cover[size_t(y*mark.size+x)];};
    for(int y=-r;y<mark.size+r;++y)for(int x=-r;x<mark.size+r;++x) {
      const int X=ox+x,Y=oy+y;
      if(X<0||Y<0||X>=w||Y>=h)continue;
      float nearby=0;
      for(int dy=-r;dy<=r;++dy)for(int dx=-r;dx<=r;++dx)
        if(float(dx*dx+dy*dy)<=outline*outline)nearby=std::max(nearby,cover(x+dx,y+dy));
      const size_t i=size_t(Y*w+X);
      fill[i]=std::max(fill[i],cover(x,y));
      rim[i]=std::max(rim[i],nearby);
    }
  }
  // RGBA, premultiplied-looking: the rim is a dark translucent edge, the mark white.
  std::vector<unsigned char> pixels()const {
    std::vector<unsigned char> out(size_t(w*h*4));
    for(size_t i=0;i<fill.size();++i) {
      const float a=std::max(fill[i],rim[i]*0.55f),white=a>0 ? fill[i]/a : 0;
      const float c=24+231*white;
      out[i*4]=out[i*4+1]=out[i*4+2]=(unsigned char)std::lround(c);
      out[i*4+3]=(unsigned char)std::lround(255*a);
    }
    return out;
  }
};
inline float roundedBox(float x,float y,float cx,float cy,float hw,float hh,float r) {
  const float qx=std::abs(x-cx)-(hw-r),qy=std::abs(y-cy)-(hh-r);
  return std::hypot(std::max(qx,0.f),std::max(qy,0.f))+std::min(std::max(qx,qy),0.f)-r;
}
inline float segment(float x,float y,float ax,float ay,float bx,float by,float r) {
  const float px=x-ax,py=y-ay,dx=bx-ax,dy=by-ay;
  const float t=std::clamp((px*dx+py*dy)/(dx*dx+dy*dy),0.f,1.f);
  return std::hypot(px-dx*t,py-dy*t)-r;
}
// The Panel's grip: a pill across the middle of a wide, otherwise empty bar. `frameworkOnly`: a
// locked monitor the Panel is docked to keeps FrameWork's button alone.
inline Canvas grip(bool locked=false,bool carried=false,bool frameworkOnly=false) {
  Canvas c(monitor_controls::headerPixelsWidth,monitor_controls::headerPixelsHeight);
  // New controls share this persistent header texture.
  auto px=[](float metres){return monitor_controls::headerPixelsWidth*(0.5f+metres/monitor_controls::width(0));};
  if(!frameworkOnly){
    if(!locked)c.shape([](float x,float y){return roundedBox(x,y,monitor_controls::headerPixelsWidth/2,64,40,5,5);},2.f);
    // The eye hides a workspace without removing any monitor.
    const float eye=monitor_controls::headerPixelsWidth*(0.5f-0.37f/monitor_controls::width(0));
    c.shape([eye](float u,float v){const float x=(u-eye)/25,y=(v-64)/15;
      return std::min(std::abs(std::hypot(x,y)-1.f)*15-2.f,std::hypot(u-eye,v-64)-4.f);});
    // Opacity (steps through 100, 80, 60 and 40%): a ring, half filled.
    {const float x=px(-monitor_controls::opacityOffset);
      c.shape([x](float u,float v){const float r=std::hypot(u-x,v-64);
        return std::min(std::abs(r-22.f)-3.f,std::max(r-22.f,u-x));});}
    if(!locked){const float x=px(-0.13f);c.shape([x](float u,float v){return std::min(segment(u,v,x-15,64,x+15,64,3),segment(u,v,x,49,x,79,3));});}
    // Carried (docked on the Visor or a Bracer): Undock, beside the lock - an arrow up and away
    // from a base line.
    if(carried){const float x=px(monitor_controls::undockOffset);
      c.shape([x](float u,float v){return std::min({segment(u,v,x-16,80,x+16,80,3),segment(u,v,x,70,x,44,3),
        segment(u,v,x,44,x-10,54,3),segment(u,v,x,44,x+10,54,3)});});}
    // Keyboard (FrameWork's keyboard, typing on the PC): a key cap outline with two rows of keys and
    // a space bar.
    {const float x=px(monitor_controls::keyboardOffset);
      c.shape([x](float u,float v){
        float d=std::abs(roundedBox(u,v,x,64,27,18,5))-2.5f;
        for(int row=0;row<2;++row)for(int k=0;k<4;++k)d=std::min(d,std::hypot(u-(x-15+10*k),v-(56+9*row))-2.6f);
        return std::min(d,segment(u,v,x-10,73,x+10,73,2.4f));});}
  }
  // FrameWork's icon (this PC's framework.svg, screens_icon.hpp), kept distinct from monitor
  // actions by a gap: its octagon as wide as the marks beside it.
  const IconMark &icon=frameworkIcon();
  if(!icon.cover.empty()){const float x=px(0.63f);
    c.stamp(icon,int(std::lround(x-icon.size/2.f)),int(std::lround(64-icon.size/2.f)));}
  return c;
}
// The Panel's resize mark: three diagonal strokes toward the bottom-right corner.
inline Canvas corner() {
  Canvas c(64,64);
  for(int k=0;k<3;++k){const float o=12.f+15.f*k;
    c.shape([o](float x,float y){return segment(x,y,56-o,56,56,56-o,2.8f);},2.f);}
  return c;
}
inline Canvas bend(bool mirrored=false) {
  Canvas c(64,96);
  c.shape([](float x,float y){return std::abs(x-(24+12*std::cos((y-48)*float(M_PI)/80)))-3;});
  c.shape([](float x,float y){return segment(x,y,42,40,51,48,2.5f);});
  c.shape([](float x,float y){return segment(x,y,51,48,42,56,2.5f);});
  if(mirrored)for(int y=0;y<c.h;++y)for(int x=0;x<c.w/2;++x){
    std::swap(c.fill[y*c.w+x],c.fill[y*c.w+c.w-1-x]);
    std::swap(c.rim[y*c.w+x],c.rim[y*c.w+c.w-1-x]);
  }
  return c;
}
// A padlock; unlocked, the shackle is lifted and open on the right.
inline Canvas padlock(bool locked) {
  Canvas c(64,64);
  c.shape([](float x,float y){return roundedBox(x,y,32,42,15,12,4);});
  const float lift=locked ? 0 : 7;
  c.shape([lift,locked](float x,float y) {
    const float cx=32,cy=26-lift,r=10;
    const float arc=y<=cy ? std::abs(std::hypot(x-cx,y-cy)-r)-3.2f : 1e9f;
    const float left=segment(x,y,cx-r,cy,cx-r,32,3.2f);
    const float right=locked ? segment(x,y,cx+r,cy,cx+r,32,3.2f) : segment(x,y,cx+r,cy,cx+r,cy+3,3.2f);
    return std::min({arc,left,right});
  });
  return c;
}
inline Canvas remove(bool armed=false) {
  Canvas c(64,64);
  c.shape([](float x,float y){return std::min(segment(x,y,19,19,45,45,3),segment(x,y,19,45,45,19,3));});
  if(armed)c.shape([](float x,float y){return std::abs(roundedBox(x,y,32,32,27,27,8))-1.5f;},1.f);
  return c;
}
inline Canvas chain() {
  Canvas c(64,64);
  for(float cx:{23.f,41.f})c.shape([cx](float x,float y){return std::abs(roundedBox(x,y,cx,32,13,9,8))-2.5f;});
  return c;
}
}

// Small persistent control overlays; painted once (the lock again only when it changes).
// Draws RGBA pixels into a monitor control. SetOverlayRaw replaces the overlay's texture, and
// SteamVR shows nothing there until the new upload lands: every hover repaint flashed. `upload`
// (the monitors' uploader: two persistent textures in turn, BGRA) is used once it works; raw
// upload only before then, or if it fails.
using ControlUpload=std::function<bool(vr::VROverlayHandle_t,const unsigned char *bgra,int w,int h)>;
inline bool drawControl(vr::IVROverlay *overlay,const ControlUpload &upload,vr::VROverlayHandle_t handle,
                        const std::vector<unsigned char> &rgba,int w,int h,std::vector<unsigned char> &scratch) {
  if(upload){
    scratch.resize(rgba.size());
    for(size_t i=0;i+3<rgba.size();i+=4){scratch[i]=rgba[i+2];scratch[i+1]=rgba[i+1];scratch[i+2]=rgba[i];scratch[i+3]=rgba[i+3];}
    if(upload(handle,scratch.data(),w,h))return true;
  }
  return overlay->SetOverlayRaw(handle,const_cast<unsigned char *>(rgba.data()),uint32_t(w),uint32_t(h),4)==vr::VROverlayError_None;
}

class ScreensChrome {
 public:
  static bool inputSurface(int part){return part!=2 && part!=5 && part!=6;}
  ControlUpload upload;   // set by the helper once its uploader exists (see drawControl)
  // The device a carried monitor rides on (none: in the room), and the room-to-device transform.
  void carriedBy(vr::TrackedDeviceIndex_t device,const screens::Matrix &toDevice){
    carrier=device;std::memcpy(toCarrier.m,toDevice.m,sizeof(toCarrier.m));
  }
  std::array<vr::VROverlayHandle_t,7> handles{};
  void create(vr::IVROverlay *overlay,const std::string &key) {
    static const char *names[]={"move","resize","lock","bend-left","bend-right","remove","link"};
    for(int i=0;i<7;++i) {
      if(overlay->CreateOverlay((key+"."+names[i]).c_str(),names[i],&handles[i])!=vr::VROverlayError_None)
        throw std::runtime_error("could not create monitor controls");
      const vr::HmdVector2_t scale{{i==0?float(monitor_controls::headerPixelsWidth):64.f,(i==3||i==4)?96.f:i==0?float(monitor_controls::headerPixelsHeight):64.f}};
      overlay->SetOverlayWidthInMeters(handles[i],monitor_controls::width(i));
      overlay->SetOverlayMouseScale(handles[i],&scale);
      overlay->SetOverlayFlag(handles[i],vr::VROverlayFlags_VisibleInDashboard,true);
      // Always laser targets; ScreensLaser alone decides when SteamVR offers the laser.
      overlay->SetOverlaySortOrder(handles[i],i==2?12:11);
      overlay->SetOverlayInputMethod(handles[i],inputSurface(i)?vr::VROverlayInputMethod_Mouse:vr::VROverlayInputMethod_None);
      overlay->SetOverlayFlag(handles[i],vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible,false);
      if(i==0)maskHeader(overlay,false);
      tint(overlay,i,false);
    }
    paint(overlay,0,screens_paint::grip());
    paint(overlay,1,screens_paint::corner());
    paint(overlay,2,screens_paint::padlock(false));lastLock=0;
    paint(overlay,3,screens_paint::bend(true));paint(overlay,4,screens_paint::bend());
    paint(overlay,5,screens_paint::remove());paint(overlay,6,screens_paint::chain());
  }
  void update(vr::IVROverlay *overlay,const vr::HmdMatrix34_t &pose,float width,float height,float curvature,
              bool shown,bool locked,int highlight,bool leftLinked=false,bool rightLinked=false,bool linkReady=false,monitor_controls::Insets outside={},
              const monitor_controls::Header<vr::HmdMatrix34_t> *header=nullptr,bool armed=false,bool panelOpen=false,
              bool panelDocked=false) {
    if(frameworkOn!=panelOpen){frameworkOn=panelOpen;headerDirty=true;}
    // Locked, the Panel's monitor keeps its FrameWork button (alone) to open and close it.
    const bool frameworkOnly=locked && panelDocked;
    if(frameworkOnly!=drawnFrameworkOnly){drawnFrameworkOnly=frameworkOnly;headerDirty=true;lastLock=-1;}
    if(armed!=removeConfirmation){removeConfirmation=armed;paint(overlay,5,screens_paint::remove(armed));tinted[5]=-1;}
    if(headerHighlight!=highlight){headerHighlight=highlight;headerDirty=true;}
    const float scale=header?header->scale:monitor_controls::roomScale;const bool above=header && header->above,carried=header && header->carried;
    if(carried!=drawnCarried){drawnCarried=carried;headerDirty=true;lastLock=-1;}
    if(headerDirty){paint(overlay,0,screens_paint::grip(locked,carried,frameworkOnly));headerDirty=false;}
    if(scale!=drawnScale){for(int i=0;i<7;++i)if(handles[i])overlay->SetOverlayWidthInMeters(handles[i],monitor_controls::width(i)*scale);drawnScale=scale;}
    for(int i=0;i<7;++i)if(handles[i]) {
      const bool top=monitor_controls::headerPart(i);
      const auto at=top && header?monitor_controls::headerPose(*header,i):monitor_controls::pose(pose,width,height,curvature,i,outside,scale,above);
      // Carried with the wearer: placed on the device, as the monitor is.
      vr::HmdMatrix34_t placed=at;
      if(carrier!=vr::k_unTrackedDeviceIndexInvalid)
        for(int r=0;r<3;++r){for(int c=0;c<4;++c){placed.m[r][c]=0;for(int k=0;k<3;++k)placed.m[r][c]+=toCarrier.m[r][k]*at.m[k][c];}
          placed.m[r][3]+=toCarrier.m[r][3];}
      if(!haveTransform || placedBy[i]!=carrier || std::memcmp(&placed,&lastAt[i],sizeof(placed))!=0){
        if(carrier!=vr::k_unTrackedDeviceIndexInvalid)overlay->SetOverlayTransformTrackedDeviceRelative(handles[i],carrier,&placed);
        else overlay->SetOverlayTransformAbsolute(handles[i],vr::TrackingUniverseStanding,&placed);
        lastAt[i]=placed;placedBy[i]=carrier;}
      if(i==0){const float curve=monitor_controls::headerCurve(header?header->width:width,header?header->curvature:curvature,scale);
        if(curve!=lastHeaderCurve){overlay->SetOverlayCurvature(handles[0],curve);lastHeaderCurve=curve;}}
      const bool internal=(i==3 && leftLinked)||(i==4 && rightLinked)||(i==1 && rightLinked);
      // Locked: the lock alone, and FrameWork's button on the Panel's monitor.
      const bool visible=shown && (!top || !header || header->enabled) && (i==2 || (!locked && !internal) || (i==0 && frameworkOnly));
      if(visible!=visibleState[i]) {
        if(visible)overlay->ShowOverlay(handles[i]);else overlay->HideOverlay(handles[i]);
        visibleState[i]=visible;
      }
      tint(overlay,i,visible && (highlight==i || (i==2 && locked) || (i==6 && (leftLinked||rightLinked||linkReady))));
    }
    if(lastLock!=int(locked)){paint(overlay,2,screens_paint::padlock(locked));paint(overlay,0,screens_paint::grip(locked,carried,frameworkOnly));maskHeader(overlay,locked);lastLock=int(locked);}
    haveTransform=true;
  }
  void setTheme(uint32_t rest,uint32_t active,uint32_t blue=0x30b9ff) {
    if(rest==restColor && active==activeColor && blue==blueColor)return;
    restColor=rest;activeColor=active;blueColor=blue;headerDirty=true;for(auto &value:tinted)value=-1;
  }
  bool visible(int i)const{return visibleState[i];}
  void hide(vr::IVROverlay *overlay){for(int i=0;i<7;++i)if(handles[i]){overlay->HideOverlay(handles[i]);visibleState[i]=false;}}
  void destroy(vr::IVROverlay *overlay){for(auto &h:handles)if(h){overlay->ClearOverlayTexture(h);overlay->DestroyOverlay(h);h=0;}}
 private:
  void maskHeader(vr::IVROverlay *overlay,bool locked){
    std::vector<vr::VROverlayIntersectionMaskPrimitive_t> masks;
    auto add=[&](float x,float half){vr::VROverlayIntersectionMaskPrimitive_t m{};m.m_nPrimitiveType=vr::OverlayIntersectionPrimitiveType_Rectangle;
      const float scale=monitor_controls::headerPixelsWidth/monitor_controls::width(0);
      m.m_Primitive.m_Rectangle={(0.5f+x/monitor_controls::width(0))*monitor_controls::headerPixelsWidth-half*scale,20,2*half*scale,88};masks.push_back(m);};
    if(drawnFrameworkOnly){add(0.63f,0.05f);overlay->SetOverlayIntersectionMask(handles[0],masks.data(),uint32_t(masks.size()));return;}
    add(monitor_controls::lockOffset,0.06f);add(0.63f,0.05f);add(-0.37f,0.05f);add(-monitor_controls::opacityOffset,0.05f);
    add(monitor_controls::keyboardOffset,0.05f);
    if(drawnCarried)add(monitor_controls::undockOffset,0.045f);
    if(!locked){add(0,0.055f);add(-0.13f,0.045f);add(-monitor_controls::lockOffset,0.06f);add(monitor_controls::lockOffset+0.12f,0.06f);}
    overlay->SetOverlayIntersectionMask(handles[0],masks.data(),uint32_t(masks.size()));
  }
  void tint(vr::IVROverlay *overlay,int i,bool on) {
    if(int(on)==tinted[i])return;
    const uint32_t color=i==5 && removeConfirmation?0xff535d:i==0?0xffffff:on?activeColor:restColor;
    overlay->SetOverlayColor(handles[i],float((color>>16)&255)/255,float((color>>8)&255)/255,float(color&255)/255);
    tinted[i]=int(on);
  }
  void paint(vr::IVROverlay *overlay,int kind,const screens_paint::Canvas &canvas) {
    auto &pixels=images[kind];pixels=canvas.pixels();
    if(kind==0)for(int y=0;y<canvas.h;++y)for(int x=0;x<canvas.w;++x){
      const size_t pixel=size_t(y*canvas.w+x)*4;
      const float local=(float(x)/canvas.w-0.5f)*monitor_controls::width(0);
      // Lit only where the laser aims: the button this pixel belongs to, found as the laser's
      // hits are (headerPart), so Move lights its grip alone and no icon is lit at rest.
      const bool framework=local>0.57f,lit=headerHighlight>=0 && monitor_controls::headerPart(float(x),64,false,drawnCarried)==headerHighlight;
      const float t=std::clamp(float(y)/canvas.h,0.f,1.f);
      for(int channel=0;channel<3;++channel){const int shift=16-8*channel;
        const float color=framework?(frameworkOn?((blueColor>>shift)&255)*(1-t)+((activeColor>>shift)&255)*t:float((restColor>>shift)&255)*.55f):(((lit?activeColor:restColor)>>shift)&255);
        pixels[pixel+channel]=uint8_t(std::lround(pixels[pixel+channel]*color/255));}
    }
    // The explicit intersection mask supplies the button hit areas. Keep the
    // texture transparent outside its grip; no background card is drawn.
    if(!drawControl(overlay,upload,handles[kind],pixels,canvas.w,canvas.h,swizzled))
      throw std::runtime_error("could not draw monitor controls");
  }
  uint32_t restColor=0x8793a2,activeColor=0xa675ff,blueColor=0x30b9ff;bool removeConfirmation=false,headerDirty=false,frameworkOn=false,drawnCarried=false,drawnFrameworkOnly=false;int headerHighlight=-1;
  float drawnScale=1;
  std::array<std::vector<unsigned char>,7> images;std::vector<unsigned char> swizzled;
  bool visibleState[7]{};int lastLock=-1,tinted[7]={-1,-1,-1,-1,-1,-1,-1};
  std::array<vr::HmdMatrix34_t,7> lastAt{};bool haveTransform=false;
  std::array<vr::TrackedDeviceIndex_t,7> placedBy{vr::k_unTrackedDeviceIndexInvalid,vr::k_unTrackedDeviceIndexInvalid,vr::k_unTrackedDeviceIndexInvalid,
      vr::k_unTrackedDeviceIndexInvalid,vr::k_unTrackedDeviceIndexInvalid,vr::k_unTrackedDeviceIndexInvalid,vr::k_unTrackedDeviceIndexInvalid};
  vr::TrackedDeviceIndex_t carrier=vr::k_unTrackedDeviceIndexInvalid;screens::Matrix toCarrier;
  float lastHeaderCurve=-1;
};

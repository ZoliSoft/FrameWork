#pragma once
#include <openvr.h>
#include "screens_chrome.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

// Outlines of where a held monitor can dock on a Bracer (the Frame's dock points, placed on the
// hands): dashed at rest, solid in the accent colour on the one it will dock on if let go now.
class DockOutlines {
 public:
  struct Outline { vr::HmdMatrix34_t pose{}; float width=0.35f,height=0.2f; bool lit=false; };
  static constexpr int kCount=6;
  ControlUpload upload;   // as ScreensChrome's: no flash when an outline lights up
  void colors(uint32_t rest,uint32_t active){if(rest==restColor && active==activeColor)return;restColor=rest;activeColor=active;for(auto &t:tinted)t=-1;}
  // Shows these (at most kCount) and hides the rest.
  void show(vr::IVROverlay *overlay,const std::vector<Outline> &outlines){
    for(int i=0;i<kCount;++i){
      if(i>=int(outlines.size())){hide(overlay,i);continue;}
      if(!create(overlay,i))continue;
      const auto &o=outlines[size_t(i)];
      const int aspect=int(std::lround(std::clamp(o.height/std::max(o.width,0.01f),0.1f,3.f)*100));
      const int look=aspect*2+(o.lit?1:0);
      if(look!=drawn[i]){paint(overlay,i,aspect/100.f,o.lit);drawn[i]=look;}
      if(int(o.lit)!=tinted[i]){
        const uint32_t c=o.lit?activeColor:restColor;
        overlay->SetOverlayColor(handles[i],float((c>>16)&255)/255,float((c>>8)&255)/255,float(c&255)/255);
        tinted[i]=int(o.lit);
      }
      overlay->SetOverlayWidthInMeters(handles[i],o.width);
      overlay->SetOverlayTransformAbsolute(handles[i],vr::TrackingUniverseStanding,&o.pose);
      if(!shown[i]){overlay->ShowOverlay(handles[i]);shown[i]=true;}
    }
  }
  void hide(vr::IVROverlay *overlay){for(int i=0;i<kCount;++i)hide(overlay,i);}
  void destroy(vr::IVROverlay *overlay){for(auto &h:handles)if(h){overlay->DestroyOverlay(h);h=0;}}
 private:
  void hide(vr::IVROverlay *overlay,int i){if(shown[i]){overlay->HideOverlay(handles[i]);shown[i]=false;}}
  bool create(vr::IVROverlay *overlay,int i){
    if(handles[i])return true;
    const std::string key="com.framework.screen.dock."+std::to_string(i);
    if(overlay->CreateOverlay(key.c_str(),"Monitor Dock Point",&handles[i])!=vr::VROverlayError_None){handles[i]=0;return false;}
    overlay->SetOverlaySortOrder(handles[i],5);
    return true;
  }
  // A rounded frame (dashed unless lit) with a dock mark, an arrow down onto a line, in the middle.
  void paint(vr::IVROverlay *overlay,int i,float aspect,bool lit){
    const int w=384,h=std::max(48,int(std::lround(384*aspect)));
    screens_paint::Canvas c(w,h);
    const float half=std::max(4.f,std::min(w,h)*0.5f-8);
    c.shape([=](float x,float y){
      const float edge=std::abs(screens_paint::roundedBox(x,y,w/2.f,h/2.f,w/2.f-8,h/2.f-8,std::min(18.f,half)))-3.f;
      if(lit)return edge;
      const float along=std::fmod(x+y+1000.f,32.f);
      return along<18?edge:std::max(edge,4.f);
    },2.f);
    const float s=std::min(h*0.22f,40.f),x=w/2.f,y=h/2.f;
    c.shape([=](float u,float v){return std::min({screens_paint::segment(u,v,x-s,y+s,x+s,y+s,3),screens_paint::segment(u,v,x,y-s,x,y+s*0.55f,3),
      screens_paint::segment(u,v,x-s*0.5f,y+s*0.05f,x,y+s*0.55f,3),screens_paint::segment(u,v,x+s*0.5f,y+s*0.05f,x,y+s*0.55f,3)});},2.f);
    pixels=c.pixels();
    drawControl(overlay,upload,handles[i],pixels,w,h,swizzled);
  }
  std::array<vr::VROverlayHandle_t,kCount> handles{};
  std::array<bool,kCount> shown{};
  std::array<int,kCount> drawn{-1,-1,-1,-1,-1,-1},tinted{-1,-1,-1,-1,-1,-1};
  std::vector<unsigned char> pixels,swizzled;
  uint32_t restColor=0x30b9ff,activeColor=0xa675ff;
};

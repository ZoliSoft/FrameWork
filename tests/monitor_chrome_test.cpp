#include "../pc/native/screens_chrome.hpp"
#include <cassert>
#include <vector>
#include <iostream>
static std::vector<unsigned char> picture;
static int drawings=0;
static uintptr_t noop(){return 0;}
static vr::EVROverlayError create(void*,const char*,const char*,vr::VROverlayHandle_t *out){static int next=0;*out=++next;return vr::VROverlayError_None;}
static vr::EVROverlayError raw(void*,vr::VROverlayHandle_t handle,void *data,uint32_t w,uint32_t h,uint32_t depth){
  if(handle==1){auto *p=static_cast<unsigned char*>(data);picture.assign(p,p+size_t(w)*h*depth);++drawings;}
  return vr::VROverlayError_None;
}
int main(){
  void *table[256];for(auto &p:table)p=reinterpret_cast<void*>(noop);
  table[OVERLAY_CREATE]=reinterpret_cast<void*>(create);table[OVERLAY_RAW]=reinterpret_cast<void*>(raw);
  struct Fake{void **table;} fake{table};auto *overlay=reinterpret_cast<vr::IVROverlay*>(&fake);
  ScreensChrome chrome;chrome.create(overlay,"test");chrome.setTheme(0x888888,0xaa66ff,0x30bbff);
  vr::HmdMatrix34_t pose{};for(int i=0;i<3;++i)pose.m[i][i]=1;
  auto update=[&](bool open){chrome.update(overlay,pose,2,1.125,0,true,false,9,false,false,false,{},nullptr,false,open);};
  update(false);const auto off=picture;const int before=drawings;
  update(false);assert(drawings==before);
  update(true);assert(picture!=off && drawings==before+1);
  int colored=0;const int w=monitor_controls::headerPixelsWidth,h=monitor_controls::headerPixelsHeight;
  for(int y=0;y<h;++y)for(int x=0;x<w;++x)if((float(x)/w-.5f)*monitor_controls::width(0)>.5f){
    const size_t i=size_t(y*w+x)*4;
    assert(off[i]==off[i+1] && off[i+1]==off[i+2]);
    if(picture[i]!=picture[i+1] || picture[i+1]!=picture[i+2])++colored;
  }
  assert(colored>100);update(false);assert(picture==off);
  std::cout<<"Monitor Framework button tracks panel state, greys out and redraws only on change\n";
}

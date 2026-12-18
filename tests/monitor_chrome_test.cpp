#include "../pc/native/screens_chrome.hpp"
#include <cassert>
#include <vector>
#include <set>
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
  // Once the monitors' uploader works, a hover repaint goes through it (two textures in turn) and
  // never through SetOverlayRaw, which blanks the header until it lands; failed uploads fall back.
  std::vector<unsigned char> uploaded;int uploads=0;bool works=true;
  chrome.upload=[&](vr::VROverlayHandle_t handle,const unsigned char *bgra,int uw,int uh){
    if(!works)return false;
    if(handle==1){uploaded.assign(bgra,bgra+size_t(uw)*uh*4);++uploads;}
    return true;};
  auto hover=[&](int part){chrome.update(overlay,pose,2,1.125,0,true,false,part,false,false,false,{},nullptr,false,false);};
  const int raws=drawings;hover(0);hover(10);hover(-1);hover(12);
  assert(uploads==4 && drawings==raws);
  const auto sent=uploaded;
  works=false;hover(-1);hover(12);assert(drawings==raws+2 && uploads==4);   // the same picture, raw
  bool swapped=false;for(size_t i=0;i+3<picture.size();i+=4){assert(sent[i]==picture[i+2] && sent[i+1]==picture[i+1] && sent[i+2]==picture[i] && sent[i+3]==picture[i+3]);
    swapped=swapped || picture[i]!=picture[i+2];}
  assert(swapped);
  std::cout<<"Monitor controls repaint through the uploader once it works, raw only as a fallback\n";
  // Only the aimed button lights: Move its grip alone, never the icons beside it; none at rest.
  chrome.upload=nullptr;
  auto litParts=[&](int part){
    hover(part);std::set<int> lit;
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
      if((float(x)/w-.5f)*monitor_controls::width(0)>.57f)continue;   // FrameWork's own colours
      const size_t i=size_t(y*w+x)*4;
      if(picture[i+3] && (picture[i]!=picture[i+1] || picture[i+1]!=picture[i+2]))lit.insert(monitor_controls::headerPart(float(x),64,false));
    }
    return lit;};
  assert(litParts(-1).empty());
  for(int part:{0,8,10,12,13})assert(litParts(part)==std::set<int>{part});
  std::cout<<"Only the aimed header button lights\n";
  // Locked, the header goes (the lock alone), except on the monitor the Panel is docked to, where
  // FrameWork's button alone stays: nothing else is drawn on it.
  auto locked=[&](bool docked){chrome.update(overlay,pose,2,1.125,0,true,true,-1,false,false,false,{},nullptr,false,false,docked);};
  locked(false);assert(!chrome.visible(0) && chrome.visible(2));
  locked(true);assert(chrome.visible(0) && chrome.visible(2));
  for(int y=0;y<h;++y)for(int x=0;x<w;++x)
    if((float(x)/w-.5f)*monitor_controls::width(0)<.57f)assert(picture[size_t(y*w+x)*4+3]==0);
  locked(false);assert(!chrome.visible(0));
  chrome.update(overlay,pose,2,1.125,0,true,false,-1,false,false,false,{},nullptr,false,false,true);assert(chrome.visible(0));
  bool marks=false;for(int y=0;y<h;++y)for(int x=0;x<w;++x)
    if((float(x)/w-.5f)*monitor_controls::width(0)<.57f && picture[size_t(y*w+x)*4+3])marks=true;
  assert(marks);   // unlocked, every button again
  std::cout<<"Locked, the Panel's monitor keeps FrameWork's button alone\n";
}

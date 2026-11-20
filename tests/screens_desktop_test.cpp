#include "../pc/native/screens_desktop.hpp"
#include "../pc/native/screens_cursor.hpp"
#include <cassert>
#include <vector>
#include <iostream>
static bool available=true;static bool trigger=false;static float stick=0;
static bool state(void *,vr::TrackedDeviceIndex_t device,vr::VRControllerState_t *out,uint32_t){
  *out={};if(device!=2 || !available)return false;
  if(trigger)out->ulButtonPressed=vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger);
  out->rAxis[0].y=stick;return true;
}
static int32_t axis(void *,vr::TrackedDeviceIndex_t,vr::ETrackedDeviceProperty,vr::ETrackedPropertyError *){return vr::k_eControllerAxis_Joystick;}
int main(){
  void *table[128]{};table[SYSTEM_STATE]=reinterpret_cast<void *>(state);table[SYSTEM_AXIS]=reinterpret_cast<void *>(axis);
  struct Object{void **table;} object{table};auto *system=reinterpret_cast<vr::IVRSystem *>(&object);
  monitor_input::Pointer p;std::vector<monitor_input::Event> sent;p.send=[&](const auto &e){sent.push_back(e);};p.geometry(1001,501);
  vr::VREvent_t e{};e.eventType=vr::VREvent_MouseButtonDown;e.trackedDeviceIndex=2;e.data.mouse={0.25f,0.75f,vr::VRMouseButton_Left};
  p.event(e,true,100);assert(sent.size()==2 && sent[0].x==250 && sent[0].y==125 && sent[1].button==272 && sent[1].pressed);
  e.eventType=vr::VREvent_MouseButtonUp;e.trackedDeviceIndex=1;p.event(e,false,110);assert(sent.size()==2);
  e.trackedDeviceIndex=2;p.event(e,false,120);assert(sent.size()==3 && !sent.back().pressed);
  assert(p.device()==vr::k_unTrackedDeviceIndexInvalid);
  e.eventType=vr::VREvent_MouseButtonDown;p.event(e,false,130);assert(sent.size()==3);
  p.event(e,true,140);trigger=true;p.update(true,true,150,system,2);
  const auto owned=sent.size();e.eventType=vr::VREvent_MouseMove;e.trackedDeviceIndex=1;p.event(e,true,155);assert(sent.size()==owned);
  e.eventType=vr::VREvent_MouseButtonDown;e.trackedDeviceIndex=2;
  trigger=false;p.update(true,false,160,system,2);assert(!sent.back().pressed);
  p.event(e,true,180);p.update(false,true,190,system,2);assert(!sent.back().pressed);
  const auto old=sent.size();stick=1;p.update(true,true,220,system,2);
  assert(sent.size()==old+2 && sent.back().kind==monitor_input::Kind::Axis && sent.back().y>0);
  stick=-1;p.update(true,true,240,system,2);assert(sent.size()==old+4 && sent.back().y<0);
  p.update(true,false,250,system,2);assert(sent.size()==old+4);
  e={};e.eventType=vr::VREvent_ScrollSmooth;e.data.scroll.ydelta=1;p.event(e,true,260);
  assert(sent.back().kind==monitor_input::Kind::Axis && sent.back().y==60);
  // Masked action state must not turn a desktop drag into a click.
  e={};e.eventType=vr::VREvent_MouseButtonDown;e.trackedDeviceIndex=2;e.data.mouse={0.5f,0.5f,vr::VRMouseButton_Left};p.event(e,true,400);
  trigger=true;p.update(true,true,410,system,2);const auto count=sent.size();available=false;p.update(true,true,420,system,2);assert(sent.size()==count);
  e.eventType=vr::VREvent_MouseMove;e.data.mouse.x=0.8f;p.event(e,false,430);assert(sent.back().kind==monitor_input::Kind::Motion);
  available=true;trigger=false;p.update(true,true,440,system,2);assert(sent.back().kind==monitor_input::Kind::Button && !sent.back().pressed);
  const auto released=sent.size();p.event(e,true,450);p.event(e,true,460);assert(sent.size()==released);
  ScreensCursor cursor;
  assert(cursor.allow(100,100,10,20,true,false,1000));cursor.observe(110,120,false,1010);assert(!cursor.hardwareActive());
  assert(cursor.allow(120,100,10,20,true,false,1020));assert(cursor.allow(140,100,10,20,true,false,1040));
  cursor.observe(130,120,false,1050);assert(!cursor.hardwareActive()); // delayed preceding VR injection
  cursor.observe(150,120,false,1070);assert(!cursor.hardwareActive());
  cursor.observe(300,120,true,1400);assert(cursor.hardwareActive());
  assert(!cursor.allow(102,100,10,20,true,false,1410));
  assert(!cursor.allow(140,100,10,20,true,false,1800)); // held physical mouse wins
  cursor.observe(300,120,false,1801);assert(cursor.allow(140,100,10,20,true,false,1802));
  cursor.observe(800,120,false,2200);assert(cursor.hardwareActive());
  assert(cursor.allow(100,100,10,20,true,true,2201));assert(!cursor.hardwareActive());
  monitor_input::LaserOwner laser;
  laser.primary(2);assert(laser.device()==2 && !laser.accept(1) && laser.accept(2));
  assert(laser.accept(1,true));laser.primary(2);assert(laser.device()==1); // stale primary cannot undo a deliberate hand switch
  laser.primary(1);laser.button(1,272,true);laser.primary(2);assert(laser.device()==1 && !laser.accept(2,true));
  laser.button(1,272,false);assert(laser.device()==2);laser.lost(2);assert(laser.device()==vr::k_unTrackedDeviceIndexInvalid);
  laser.primary(vr::k_unTrackedDeviceIndexInvalid);assert(laser.accept(1));assert(!laser.accept(2));

  monitor_input::Arbiter arbiter;int a=1,b=2;
  assert(arbiter.accept(&a,{monitor_input::Kind::Button,0,0,272,true}));
  assert(!arbiter.allows(&b));assert(!arbiter.accept(&b,{monitor_input::Kind::Motion}));
  assert(!arbiter.routeMotion(&b,&b));assert(arbiter.routeMotion(&a,&b));
  assert(arbiter.accept(&b,{monitor_input::Kind::Motion,800,400}));
  assert(!arbiter.accept(&b,{monitor_input::Kind::Axis,0,60}));
  assert(!arbiter.accept(&b,{monitor_input::Kind::Button,0,0,273,true}));
  assert(!arbiter.accept(&b,{monitor_input::Kind::Button,0,0,272,false}));
  assert(arbiter.accept(&a,{monitor_input::Kind::Button,0,0,273,true}));
  assert(arbiter.accept(&a,{monitor_input::Kind::Button,0,0,272,false}));assert(!arbiter.allows(&b));
  assert(arbiter.accept(&a,{monitor_input::Kind::Button,0,0,273,false}));assert(arbiter.allows(&b));
  assert(!arbiter.routeMotion(&a,&b));
  // A single held press crosses physical/virtual and virtual/virtual pictures
  // in either direction, returning to a previously visited coordinate as well.
  monitor_input::Pointer first,second,third;monitor_input::Pointer *pictures[]={&first,&second,&third};
  monitor_input::Arbiter desktop;std::vector<std::pair<int,monitor_input::Event>> events;
  for(int i=0;i<3;++i){pictures[i]->geometry(2560,1440);pictures[i]->send=[&,i](const auto &event){if(desktop.accept(pictures[i],event))events.push_back({i,event});};}
  for(int origin=0;origin<3;++origin){
    events.clear();e={};e.trackedDeviceIndex=2;e.eventType=vr::VREvent_MouseButtonDown;e.data.mouse={.5f,.5f,vr::VRMouseButton_Left};
    pictures[origin]->event(e,true,1000);assert(pictures[origin]->held());
    for(int target:{(origin+1)%3,(origin+2)%3,origin,(origin+2)%3}){
      assert(desktop.routeMotion(pictures[origin],pictures[target]));pictures[target]->forgetPoint();
      e.eventType=vr::VREvent_MouseMove;pictures[target]->event(e,true,1010);
      assert(events.back().first==target && events.back().second.kind==monitor_input::Kind::Motion);
      assert(pictures[origin]->held() && desktop.holder()==pictures[origin]);
    }
    e.eventType=vr::VREvent_MouseButtonUp;pictures[origin]->event(e,false,1020);
    assert(!pictures[origin]->held() && !desktop.holder());
    assert(std::count_if(events.begin(),events.end(),[](const auto &item){return item.second.kind==monitor_input::Kind::Button;})==2);
    assert(events.back().first==origin && !events.back().second.pressed);
  }
  std::cout<<"Pointer mapping, click ownership, lost release, hide and joystick scrolling passed\n";
}

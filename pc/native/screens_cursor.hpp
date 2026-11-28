#pragma once
#include <cmath>
#include <cstdint>
#include <deque>
#include <algorithm>
#ifdef FRAMEWORK_XCB_CURSOR
#include <xcb/xcb.h>
#include <xcb/xcbext.h>
#include <cstdlib>
#elif defined(_WIN32)
#include <windows.h>
#endif
// Read-only observation of the host cursor. Never captures or disables a device.
class ScreensCursor {
 public:
  ScreensCursor(){
#ifdef FRAMEWORK_XCB_CURSOR
    int screen=0;connection=xcb_connect(nullptr,&screen);
    if(!connection || xcb_connection_has_error(connection))return;
    auto it=xcb_setup_roots_iterator(xcb_get_setup(connection));while(screen-- && it.rem)xcb_screen_next(&it);
    if(it.rem)root=it.data->root;
#endif
  }
  ~ScreensCursor(){
#ifdef FRAMEWORK_XCB_CURSOR
    if(connection)xcb_disconnect(connection);
#endif
  }
  void poll(int64_t now){
#ifdef FRAMEWORK_XCB_CURSOR
    if(!root || xcb_connection_has_error(connection))return;
    if(pending){void *raw=nullptr;xcb_generic_error_t *error=nullptr;
      if(!xcb_poll_for_reply(connection,pending,&raw,&error))return;
      pending=0;free(error);
      if(raw){auto *r=static_cast<xcb_query_pointer_reply_t *>(raw);
        observe(r->root_x,r->root_y,bool(r->mask&(XCB_BUTTON_MASK_1|XCB_BUTTON_MASK_2|XCB_BUTTON_MASK_3)),now);free(raw);}

    }
    if(now-lastQuery>=20){pending=xcb_query_pointer(connection,root).sequence;xcb_flush(connection);lastQuery=now;}
#elif defined(_WIN32)
    // Desktop pixels: the helper is per-monitor DPI aware, as its SendInput positions are.
    if(now-lastQuery<20)return;
    lastQuery=now;POINT point{};
    if(!GetCursorPos(&point))return; // The secure desktop (UAC, lock screen) has no readable cursor.
    const bool buttons=(GetAsyncKeyState(VK_LBUTTON)|GetAsyncKeyState(VK_RBUTTON)|GetAsyncKeyState(VK_MBUTTON))&0x8000;
    observe(point.x,point.y,buttons,now);
#else
    (void)now;
#endif
  }
  void observe(double x,double y,bool buttonsHeld,int64_t now){
    if(!std::isfinite(x)||!std::isfinite(y))return;
    const bool moved=have && std::hypot(x-actualX,y-actualY)>1;
    // A query may complete after several later injections. Accept any recent
    // VR target, rather than mistaking portal/query latency for a physical mouse.
    while(!recent.empty() && now-recent.front().at>250)recent.pop_front();
    const bool ours=injected && now-injectedAt<250 && (!expected || std::any_of(recent.begin(),recent.end(),[&](const Position &p){return std::hypot(x-p.x,y-p.y)<5;}));
    const bool physicalPress=buttonsHeld && !held && !vrHeld;
    held=buttonsHeld;
    if((moved && !ours) || physicalPress){hardwareAt=now;yielding=true;}
    actualX=x;actualY=y;have=true;
  }
  bool allow(double x,double y,int originX,int originY,bool mapped,bool deliberate,int64_t now){
    if(yielding && !deliberate){
      if(!candidate){candidate=true;candidateX=x;candidateY=y;}
      if(held || now-hardwareAt<250 || std::hypot(x-candidateX,y-candidateY)<16)return false;
    }
    if(deliberate || yielding){yielding=false;candidate=false;}
    injected=true;injectedAt=now;expected=mapped;
    if(mapped){recent.push_back({x+originX,y+originY,now});while(recent.size()>64)recent.pop_front();}
    return true;
  }
  void button(bool pressed){vrHeld=pressed;}
  bool hardwareActive()const{return yielding;}
 private:
  bool have=false,expected=false,injected=false,yielding=false,held=false,vrHeld=false,candidate=false;
  struct Position {double x,y;int64_t at;};std::deque<Position> recent;
  double actualX=0,actualY=0,candidateX=0,candidateY=0;
  int64_t injectedAt=0,hardwareAt=0,lastQuery=0;
#ifdef FRAMEWORK_XCB_CURSOR
  xcb_connection_t *connection=nullptr;xcb_window_t root=0;unsigned pending=0;
#endif
};

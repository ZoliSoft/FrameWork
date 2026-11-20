#define FRAMEWORK_EIS
#include "../pc/native/screens_eis.hpp"
#include <libeis.h>
#include <cassert>
#include <chrono>
#include <thread>
#include <iostream>

int main(){
  auto *server=eis_new(nullptr);assert(eis_setup_backend_fd(server)==0);
  const int fd=eis_backend_fd_add_client(server);assert(fd>=0);
  ScreensEis client;assert(client.setup(fd));
  eis_seat *seat=nullptr;eis_device *device=nullptr;double x=0,y=0,scroll=0;int motions=0,buttons=0,keys=0;
  auto addDevice=[&](int width,bool duplicate=false){
    auto *d=eis_seat_new_device(seat);eis_device_configure_type(d,EIS_DEVICE_TYPE_VIRTUAL);eis_device_configure_name(d,"test pointer");
    for(auto c:{EIS_DEVICE_CAP_POINTER_ABSOLUTE,EIS_DEVICE_CAP_BUTTON,EIS_DEVICE_CAP_SCROLL})eis_device_configure_capability(d,c);
    auto region=[&](const char *id,int origin,int w,int h){auto *r=eis_device_new_region(d);eis_region_set_offset(r,origin,0);eis_region_set_size(r,w,h);eis_region_set_mapping_id(r,id);eis_region_add(r);eis_region_unref(r);};
    region("virtual-1",0,2560,1440);region("virtual-2",6000,width,width==2560?1440:1080);
    if(duplicate)region("virtual-2",9000,width,1080);
    eis_device_add(d);eis_device_resume(d);return d;
  };
  auto pump=[&](int count=40,bool dispatchClient=true){for(int tick=0;tick<count;++tick){if(dispatchClient)client.poll();eis_dispatch(server);
    while(auto *e=eis_get_event(server)){
      switch(eis_event_get_type(e)){
        case EIS_EVENT_CLIENT_CONNECT:{auto *c=eis_event_get_client(e);eis_client_connect(c);seat=eis_client_new_seat(c,"test");
          for(auto cap:{EIS_DEVICE_CAP_POINTER_ABSOLUTE,EIS_DEVICE_CAP_BUTTON,EIS_DEVICE_CAP_SCROLL,EIS_DEVICE_CAP_TEXT})eis_seat_configure_capability(seat,cap);
          eis_seat_add(seat);break;}
        case EIS_EVENT_SEAT_BIND:if(!device){device=addDevice(2560);auto *keyboard=eis_seat_new_device(seat);eis_device_configure_type(keyboard,EIS_DEVICE_TYPE_VIRTUAL);eis_device_configure_name(keyboard,"text");eis_device_configure_capability(keyboard,EIS_DEVICE_CAP_TEXT);eis_device_add(keyboard);eis_device_resume(keyboard);eis_device_unref(keyboard);}break;
        case EIS_EVENT_POINTER_MOTION_ABSOLUTE:x=eis_event_pointer_get_absolute_x(e);y=eis_event_pointer_get_absolute_y(e);++motions;break;
        case EIS_EVENT_BUTTON_BUTTON:++buttons;break;
        case EIS_EVENT_SCROLL_DELTA:scroll=eis_event_scroll_get_dy(e);break;
        case EIS_EVENT_TEXT_KEYSYM:++keys;break;
        default:break;
      }
      eis_event_unref(e);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }};
  pump();assert(client.region("virtual-2") && client.textReady());
  assert(client.send("virtual-2",{monitor_input::Kind::Motion,1280,720}));pump(10,false);assert(x==7280 && y==720);
  assert(client.send("virtual-1",{monitor_input::Kind::Motion,1280,720}));pump();assert(x==1280 && y==720);
  assert(client.send("virtual-2",{monitor_input::Kind::Button,0,0,272,true}));
  assert(client.send("virtual-2",{monitor_input::Kind::Button,0,0,272,false}));
  assert(client.send("virtual-2",{monitor_input::Kind::Axis,0,60}));
  assert(client.send("virtual-2",{monitor_input::Kind::Key,0,0,0xff0d,true}));pump();assert(buttons==2 && scroll==-60 && keys==1);
  eis_device_remove(device);eis_device_unref(device);device=addDevice(1920);pump();
  assert(client.region("virtual-2")->width==1920 && client.region("virtual-2")->height==1080);
  assert(client.send("virtual-2",{monitor_input::Kind::Motion,1919,1079}));pump();assert(x==7919 && y==1079);
  eis_device_remove(device);eis_device_unref(device);device=addDevice(1920,true);pump();
  const int previous=motions;assert(!client.region("virtual-2"));assert(!client.send("virtual-2",{monitor_input::Kind::Motion,100,100}));pump();assert(motions==previous);
  eis_device_remove(device);eis_device_unref(device);eis_seat_unref(seat);eis_unref(server);
  std::cout<<"Distinct EIS monitor regions, resize, scroll, keys and ambiguous-mapping rejection passed\n";
}

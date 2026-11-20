#pragma once
#include "screens_desktop.hpp"
#include <QString>
#include <mutex>
#include <optional>
#include <vector>
#ifdef FRAMEWORK_EIS
#include <libei.h>
#endif

// The authorized RemoteDesktop portal supplies this connection. Its regions
// carry current logical bounds, unlike the portal Start reply after a resize.
class ScreensEis {
 public:
  struct Region {double x=0,y=0,width=0,height=0;};
  ~ScreensEis(){
#ifdef FRAMEWORK_EIS
    for(auto &d:devices){if(d.active)ei_device_stop_emulating(d.device);ei_device_unref(d.device);}
    if(context)ei_unref(context);
#endif
  }
  bool setup(int fd){
#ifdef FRAMEWORK_EIS
    context=ei_new_sender(nullptr);ei_configure_name(context,"FrameWork monitor input");
    return ei_setup_backend_fd(context,fd)==0;
#else
    (void)fd;return false;
#endif
  }
  void poll(){std::lock_guard<std::mutex> guard(lock);
#ifdef FRAMEWORK_EIS
    if(!context)return;
    ei_dispatch(context);
    while(auto *event=ei_get_event(context)){
      auto *device=ei_event_get_device(event);
      switch(ei_event_get_type(event)){
        case EI_EVENT_SEAT_ADDED:
          ei_seat_bind_capabilities(ei_event_get_seat(event),EI_DEVICE_CAP_POINTER_ABSOLUTE,EI_DEVICE_CAP_BUTTON,EI_DEVICE_CAP_SCROLL,EI_DEVICE_CAP_TEXT,nullptr);break;
        case EI_EVENT_DEVICE_ADDED:devices.push_back({ei_device_ref(device),false});break;
        case EI_EVENT_DEVICE_RESUMED:
          for(auto &d:devices)if(d.device==device){d.active=true;ei_device_start_emulating(device,++sequence);}
          break;
        case EI_EVENT_DEVICE_PAUSED:
          for(auto &d:devices)if(d.device==device){if(d.active)ei_device_stop_emulating(device);d.active=false;}
          break;
        case EI_EVENT_DEVICE_REMOVED:
          for(auto it=devices.begin();it!=devices.end();)if(it->device==device){ei_device_unref(it->device);it=devices.erase(it);}else ++it;
          break;
        case EI_EVENT_DISCONNECT:for(auto &d:devices)d.active=false;break;
        default:break;
      }
      ei_event_unref(event);
    }
#endif
  }
  std::optional<Region> region(const QString &mapping){std::lock_guard<std::mutex> guard(lock);
#ifdef FRAMEWORK_EIS
    auto match=find(mapping);if(match.region)return Region{double(ei_region_get_x(match.region)),double(ei_region_get_y(match.region)),double(ei_region_get_width(match.region)),double(ei_region_get_height(match.region))};
#else
    (void)mapping;
#endif
    return {};
  }
  bool textReady(){std::lock_guard<std::mutex> guard(lock);
#ifdef FRAMEWORK_EIS
    for(auto &d:devices)if(d.active && ei_device_has_capability(d.device,EI_DEVICE_CAP_TEXT))return true;
#endif
    return false;
  }
  bool send(const QString &mapping,const monitor_input::Event &event){std::lock_guard<std::mutex> guard(lock);
#ifdef FRAMEWORK_EIS
    if(!context)return false;
    ei_device *device=nullptr;
    if(event.kind==monitor_input::Kind::Motion){
      const auto match=find(mapping);if(!match.region)return false;device=match.device;
      const double w=ei_region_get_width(match.region),h=ei_region_get_height(match.region);
      ei_device_pointer_motion_absolute(device,ei_region_get_x(match.region)+std::clamp(event.x,0.,w-1),ei_region_get_y(match.region)+std::clamp(event.y,0.,h-1));
    }else{
      const auto cap=event.kind==monitor_input::Kind::Button?EI_DEVICE_CAP_BUTTON:event.kind==monitor_input::Kind::Axis?EI_DEVICE_CAP_SCROLL:EI_DEVICE_CAP_TEXT;
      for(auto &d:devices)if(d.active && ei_device_has_capability(d.device,cap)){device=d.device;break;}
      if(!device)return false;
      if(event.kind==monitor_input::Kind::Button)ei_device_button_button(device,event.button,event.pressed);
      else if(event.kind==monitor_input::Kind::Axis)ei_device_scroll_delta(device,event.x,-event.y);
      else ei_device_text_keysym(device,event.button,event.pressed);
    }
    ei_device_frame(device,ei_now(context));return true;
#else
    (void)mapping;(void)event;return false;
#endif
  }
 private:
  std::mutex lock;
#ifdef FRAMEWORK_EIS
  struct Device{ei_device *device;bool active;};
  struct Match{ei_device *device=nullptr;ei_region *region=nullptr;};
  Match find(const QString &mapping){
    Match match;
    if(mapping.isEmpty())return match;
    for(auto &d:devices)if(d.active && ei_device_has_capability(d.device,EI_DEVICE_CAP_POINTER_ABSOLUTE))
      for(size_t i=0;;++i){auto *region=ei_device_get_region(d.device,i);if(!region)break;
        const auto *id=ei_region_get_mapping_id(region);
        if(id && mapping==QString::fromUtf8(id)){
          // Never choose the first of ambiguous regions during a resize or when
          // the backend gives multiple virtual outputs the same identifier.
          if(match.region)return {};
          match={d.device,region};
        }
      }
    return match;
  }
  ei *context=nullptr;std::vector<Device> devices;uint32_t sequence=0;
#endif
};

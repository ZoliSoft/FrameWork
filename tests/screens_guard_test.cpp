#include "../pc/native/screens_compositor_guard.hpp"
#include <cassert>
#include <cstring>
static bool enabled=true,failRead=false,failWrite=false,ignoreWrite=false;static int writes=0;
static bool get(void *,const char *section,const char *key,vr::EVRSettingsError *error){
  assert(!std::strcmp(section,"dashboard") && !std::strcmp(key,"enableLTCReflections"));
  *error=failRead?vr::VRSettingsError_IPCFailed:vr::VRSettingsError_None;return enabled;
}
static void set(void *,const char *,const char *,bool value,vr::EVRSettingsError *error){
  assert(!value);++writes;*error=failWrite?vr::VRSettingsError_WriteFailed:vr::VRSettingsError_None;
  if(!failWrite && !ignoreWrite)enabled=value;
}
int main(){
  void *table[32]{};table[SETTINGS_GET_BOOL]=reinterpret_cast<void *>(get);table[SETTINGS_SET_BOOL]=reinterpret_cast<void *>(set);
  struct Object{void **table;} object{table};auto *settings=reinterpret_cast<vr::IVRSettings *>(&object);
  ScreensCompositorGuard guard;assert(guard.apply(settings) && guard.active && guard.changed && !enabled && writes==1);
  assert(guard.apply(settings) && !guard.changed && writes==1);
  enabled=true;failWrite=true;assert(!guard.apply(settings) && !guard.active && guard.error==vr::VRSettingsError_WriteFailed);
  failWrite=false;failRead=true;assert(!guard.apply(settings) && !guard.active);
  failRead=false;ignoreWrite=true;assert(!guard.apply(settings));
  assert(!guard.apply(nullptr) && guard.error==-1);
}

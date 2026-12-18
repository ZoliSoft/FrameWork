// Exercise the real uploader with a fake Vulkan driver and OpenVR interfaces.
// No GPU or SteamVR runtime is loaded.
#include "../pc/native/screens_texture.hpp"
#include <cassert>
#include <condition_variable>
#include <thread>

#include "screens_vulkan_fixture.hpp"

static void *systemTable[128]{},*compositorTable[128]{},*overlayTable[192]{};
struct Object{void **table;};
static Object systemObject{systemTable},compositorObject{compositorTable},overlayObject{overlayTable};
static uint32_t extensions(void *,char *out,uint32_t size){if(out && size)out[0]=0;return 1;}
static uint32_t deviceExtensions(void *,VkPhysicalDevice_T *,char *out,uint32_t size){return extensions(nullptr,out,size);}
static void outputDevice(void *,uint64_t *out,vr::ETextureType,VkInstance_T *){*out=1;}
static vr::EVROverlayError texture(void *,vr::VROverlayHandle_t,const vr::Texture_t *value){
  ++submissions;lastTexture=value;
  assert(value->eType==vr::TextureType_Vulkan);
  const auto &data=*static_cast<vr::VRVulkanTextureData_t *>(value->handle);
  assert(data.m_nWidth==2 && data.m_nHeight==2 && data.m_pDevice && data.m_pQueue);
  return vr::VROverlayError_None;
}
namespace vr{
extern "C" uint32_t VR_GetInitToken(){return 1;}
extern "C" void *VR_GetGenericInterface(const char *name,EVRInitError *error){
  *error=VRInitError_None;
  if(!std::strncmp(name,"IVRSystem_",10))return &systemObject;
  if(!std::strncmp(name,"IVRCompositor_",14))return &compositorObject;
  std::abort();
}
}

int main(){
  systemTable[SYSTEM_OUTPUT]=reinterpret_cast<void *>(outputDevice);
  compositorTable[COMPOSITOR_INSTANCE_EXTENSIONS]=reinterpret_cast<void *>(extensions);
  compositorTable[COMPOSITOR_DEVICE_EXTENSIONS]=reinterpret_cast<void *>(deviceExtensions);
  overlayTable[OVERLAY_TEXTURE]=reinterpret_cast<void *>(texture);
  auto *overlay=reinterpret_cast<vr::IVROverlay *>(&overlayObject);
  std::mutex vrMutex;std::atomic<bool> quit{false},wanted{true};
  const unsigned char pixels[16]={1,2,3,255};
  {
    ScreensUploader uploader;uploader.vrLock=&vrMutex;bool deferred=false;
    auto upload=[&](vr::VROverlayHandle_t handle){return uploader.upload(overlay,handle,pixels,2,2,&quit,&wanted,deferred);};
    assert(uploader.init(2,2));
    assert(upload(1));
    assert(submissions==1 && !std::memcmp(imagePixels(static_cast<vr::VRVulkanTextureData_t *>(lastTexture->handle)->m_nImage),pixels,sizeof(pixels)));
    assert(lastTexture->eType==vr::TextureType_Vulkan); // Descriptor outlives the call.
    const auto *first=lastTexture;
    for(int surface=2;surface<=8;++surface){
      assert(uploader.init(2,2));assert(upload(surface));
      assert(lastTexture!=first);
      assert(static_cast<vr::VRVulkanTextureData_t *>(lastTexture->handle)->m_pDevice==
             static_cast<vr::VRVulkanTextureData_t *>(first->handle)->m_pDevice);
    }
    assert(devicesCreated==1);
    // Dashboard/hide and Quit can both arrive while the GPU copy is in flight.
    // Neither waits for the copy, publishes it late or forces Vulkan fallback.
    for(bool stopping:{false,true}) {
      {std::lock_guard<std::mutex> lock(copyMutex);holdCopy=true;copyWaiting=false;finishCopy=false;}
      bool accepted=true;
      const int before=submissions;
      std::thread worker([&]{accepted=upload(1);});
      {
        std::unique_lock<std::mutex> lock(copyMutex);
        assert(copyChanged.wait_for(lock,std::chrono::seconds(2),[]{return copyWaiting;}));
      }
      {std::lock_guard<std::mutex> lock(vrMutex);if(stopping)quit=true;else wanted=false;}
      {std::lock_guard<std::mutex> lock(copyMutex);finishCopy=true;copyChanged.notify_all();}
      worker.join();
      assert(!accepted && submissions==before && devicesDestroyed==0 && uploader.ready && deferred);
      if(!stopping) {
        {std::lock_guard<std::mutex> lock(vrMutex);wanted=true;}
        assert(upload(1));
        assert(submissions==before+1 && !deferred);
      }
    }
    // The monitor controls upload from the event loop, which already holds vrLock: no deadlock.
    {
      std::lock_guard<std::mutex> held(vrMutex);
      const int before=submissions;
      assert(uploader.upload(overlay,9,pixels,2,2,nullptr,nullptr,deferred,true));
      assert(submissions==before+1 && !deferred);
    }
  }
  assert(devicesDestroyed==1);
  std::puts("Vulkan submission, persistent descriptors, hide/resume and Quit during a GPU copy, uploads under a held vrLock passed");
}

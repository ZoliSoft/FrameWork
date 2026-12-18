#pragma once
#include <openvr.h>
#include <vulkan/vulkan.h>
#include <vector>
#include <algorithm>
#include <map>
#include <mutex>
#include <condition_variable>
#include <cstdint>
#include <cstring>
// Memory the uploader maps is its own per allocation, as a driver's is: each monitor uploads from
// its own staging buffer on its own thread, so one shared buffer mixed their pictures up. A copy
// to an image keeps its pixels, which imagePixels() hands to a fake SetOverlayTexture.
static std::mutex memoryMutex;
static uint64_t nextObject=1;
static std::map<uint64_t,std::vector<unsigned char>> memoryBytes,imageBytes;
static std::map<uint64_t,uint64_t> bufferMemory,objectSize;  // objectSize: a buffer's or image's bytes
template<class T> static uint64_t id(T object){return uint64_t(uintptr_t(object));}
template<class T> static T fresh(){std::lock_guard<std::mutex> lock(memoryMutex);return (T)(uintptr_t(++nextObject));}
static const unsigned char *imagePixels(uint64_t image){
  std::lock_guard<std::mutex> lock(memoryMutex);
  const auto found=imageBytes.find(image);
  return found==imageBytes.end()?nullptr:found->second.data();
}
static int devicesCreated=0;
static int submissions=0,devicesDestroyed=0;
static const vr::Texture_t *lastTexture=nullptr;
static std::mutex copyMutex;
static std::condition_variable copyChanged;
static bool holdCopy=false,copyWaiting=false,finishCopy=false;
template<class T> static T handle(){return (T)(uintptr_t(1));}

extern "C" {
VkResult vkCreateInstance(const VkInstanceCreateInfo *,const VkAllocationCallbacks *,VkInstance *out){*out=handle<VkInstance>();return VK_SUCCESS;}
void vkDestroyInstance(VkInstance,const VkAllocationCallbacks *){}
VkResult vkEnumerateDeviceExtensionProperties(VkPhysicalDevice,const char *,uint32_t *count,VkExtensionProperties *){*count=0;return VK_SUCCESS;}
void vkGetPhysicalDeviceQueueFamilyProperties(VkPhysicalDevice,uint32_t *count,VkQueueFamilyProperties *out){*count=1;if(out)out[0].queueFlags=VK_QUEUE_GRAPHICS_BIT;}
VkResult vkCreateDevice(VkPhysicalDevice,const VkDeviceCreateInfo *,const VkAllocationCallbacks *,VkDevice *out){*out=reinterpret_cast<VkDevice>(uintptr_t(++devicesCreated));return VK_SUCCESS;}
void vkDestroyDevice(VkDevice,const VkAllocationCallbacks *){++devicesDestroyed;}
void vkGetDeviceQueue(VkDevice,uint32_t,uint32_t,VkQueue *out){*out=handle<VkQueue>();}
VkResult vkCreateCommandPool(VkDevice,const VkCommandPoolCreateInfo *,const VkAllocationCallbacks *,VkCommandPool *out){*out=handle<VkCommandPool>();return VK_SUCCESS;}
void vkDestroyCommandPool(VkDevice,VkCommandPool,const VkAllocationCallbacks *){}
VkResult vkAllocateCommandBuffers(VkDevice,const VkCommandBufferAllocateInfo *,VkCommandBuffer *out){*out=handle<VkCommandBuffer>();return VK_SUCCESS;}
VkResult vkCreateFence(VkDevice,const VkFenceCreateInfo *,const VkAllocationCallbacks *,VkFence *out){*out=handle<VkFence>();return VK_SUCCESS;}
void vkDestroyFence(VkDevice,VkFence,const VkAllocationCallbacks *){}
VkResult vkCreateBuffer(VkDevice,const VkBufferCreateInfo *info,const VkAllocationCallbacks *,VkBuffer *out){
  *out=fresh<VkBuffer>();std::lock_guard<std::mutex> lock(memoryMutex);objectSize[id(*out)]=info->size;return VK_SUCCESS;
}
void vkDestroyBuffer(VkDevice,VkBuffer buffer,const VkAllocationCallbacks *){std::lock_guard<std::mutex> lock(memoryMutex);bufferMemory.erase(id(buffer));objectSize.erase(id(buffer));}
static VkMemoryRequirements requirements(uint64_t object){
  std::lock_guard<std::mutex> lock(memoryMutex);return {std::max<VkDeviceSize>(64,objectSize[object]),1,1};
}
void vkGetBufferMemoryRequirements(VkDevice,VkBuffer buffer,VkMemoryRequirements *out){*out=requirements(id(buffer));}
void vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice,VkPhysicalDeviceMemoryProperties *out){
  *out={};out->memoryTypeCount=1;
  out->memoryTypes[0].propertyFlags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT|VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
}
VkResult vkAllocateMemory(VkDevice,const VkMemoryAllocateInfo *info,const VkAllocationCallbacks *,VkDeviceMemory *out){
  *out=fresh<VkDeviceMemory>();
  std::lock_guard<std::mutex> lock(memoryMutex);memoryBytes[id(*out)].resize(size_t(info->allocationSize));
  return VK_SUCCESS;
}
void vkFreeMemory(VkDevice,VkDeviceMemory memory,const VkAllocationCallbacks *){std::lock_guard<std::mutex> lock(memoryMutex);memoryBytes.erase(id(memory));}
VkResult vkBindBufferMemory(VkDevice,VkBuffer buffer,VkDeviceMemory memory,VkDeviceSize){
  std::lock_guard<std::mutex> lock(memoryMutex);bufferMemory[id(buffer)]=id(memory);return VK_SUCCESS;
}
VkResult vkMapMemory(VkDevice,VkDeviceMemory memory,VkDeviceSize,VkDeviceSize,VkMemoryMapFlags,void **out){
  std::lock_guard<std::mutex> lock(memoryMutex);*out=memoryBytes[id(memory)].data();return VK_SUCCESS;
}
void vkUnmapMemory(VkDevice,VkDeviceMemory){}
VkResult vkCreateImage(VkDevice,const VkImageCreateInfo *info,const VkAllocationCallbacks *,VkImage *out){
  *out=fresh<VkImage>();std::lock_guard<std::mutex> lock(memoryMutex);
  objectSize[id(*out)]=VkDeviceSize(info->extent.width)*info->extent.height*4;return VK_SUCCESS;
}
void vkDestroyImage(VkDevice,VkImage image,const VkAllocationCallbacks *){std::lock_guard<std::mutex> lock(memoryMutex);imageBytes.erase(id(image));objectSize.erase(id(image));}
void vkGetImageMemoryRequirements(VkDevice,VkImage image,VkMemoryRequirements *out){*out=requirements(id(image));}
VkResult vkBindImageMemory(VkDevice,VkImage,VkDeviceMemory,VkDeviceSize){return VK_SUCCESS;}
VkResult vkResetCommandBuffer(VkCommandBuffer,VkCommandBufferResetFlags){return VK_SUCCESS;}
VkResult vkBeginCommandBuffer(VkCommandBuffer,const VkCommandBufferBeginInfo *){return VK_SUCCESS;}
void vkCmdPipelineBarrier(VkCommandBuffer,VkPipelineStageFlags,VkPipelineStageFlags,VkDependencyFlags,uint32_t,const VkMemoryBarrier *,uint32_t,const VkBufferMemoryBarrier *,uint32_t,const VkImageMemoryBarrier *){}
// The copy lands when it's recorded: the uploader fills its staging buffer before recording it.
void vkCmdCopyBufferToImage(VkCommandBuffer,VkBuffer buffer,VkImage image,VkImageLayout,uint32_t count,const VkBufferImageCopy *regions){
  std::lock_guard<std::mutex> lock(memoryMutex);
  const auto &from=memoryBytes[bufferMemory[id(buffer)]];
  auto &to=imageBytes[id(image)];
  for(uint32_t i=0;i<count;++i){
    const size_t bytes=std::min(from.size(),size_t(regions[i].imageExtent.width)*regions[i].imageExtent.height*4);
    to.assign(from.begin(),from.begin()+bytes);
  }
}
VkResult vkEndCommandBuffer(VkCommandBuffer){return VK_SUCCESS;}
VkResult vkQueueSubmit(VkQueue,uint32_t,const VkSubmitInfo *,VkFence){return VK_SUCCESS;}
VkResult vkWaitForFences(VkDevice,uint32_t,const VkFence *,VkBool32,uint64_t){
  std::unique_lock<std::mutex> lock(copyMutex);
  if(holdCopy){copyWaiting=true;copyChanged.notify_all();copyChanged.wait(lock,[]{return finishCopy;});}
  return VK_SUCCESS;
}
VkResult vkResetFences(VkDevice,uint32_t,const VkFence *){return VK_SUCCESS;}
VkResult vkDeviceWaitIdle(VkDevice){return VK_SUCCESS;}
}


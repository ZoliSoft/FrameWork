#pragma once
#include <openvr.h>
#include <vulkan/vulkan.h>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <cstdint>
static std::vector<unsigned char> mappedPixels(64*1024*1024);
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
VkResult vkCreateBuffer(VkDevice,const VkBufferCreateInfo *,const VkAllocationCallbacks *,VkBuffer *out){*out=handle<VkBuffer>();return VK_SUCCESS;}
void vkDestroyBuffer(VkDevice,VkBuffer,const VkAllocationCallbacks *){}
void vkGetBufferMemoryRequirements(VkDevice,VkBuffer,VkMemoryRequirements *out){*out={64,1,1};}
void vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice,VkPhysicalDeviceMemoryProperties *out){
  *out={};out->memoryTypeCount=1;
  out->memoryTypes[0].propertyFlags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT|VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
}
VkResult vkAllocateMemory(VkDevice,const VkMemoryAllocateInfo *,const VkAllocationCallbacks *,VkDeviceMemory *out){*out=handle<VkDeviceMemory>();return VK_SUCCESS;}
void vkFreeMemory(VkDevice,VkDeviceMemory,const VkAllocationCallbacks *){}
VkResult vkBindBufferMemory(VkDevice,VkBuffer,VkDeviceMemory,VkDeviceSize){return VK_SUCCESS;}
VkResult vkMapMemory(VkDevice,VkDeviceMemory,VkDeviceSize,VkDeviceSize,VkMemoryMapFlags,void **out){*out=mappedPixels.data();return VK_SUCCESS;}
void vkUnmapMemory(VkDevice,VkDeviceMemory){}
VkResult vkCreateImage(VkDevice,const VkImageCreateInfo *,const VkAllocationCallbacks *,VkImage *out){*out=handle<VkImage>();return VK_SUCCESS;}
void vkDestroyImage(VkDevice,VkImage,const VkAllocationCallbacks *){}
void vkGetImageMemoryRequirements(VkDevice,VkImage,VkMemoryRequirements *out){*out={64,1,1};}
VkResult vkBindImageMemory(VkDevice,VkImage,VkDeviceMemory,VkDeviceSize){return VK_SUCCESS;}
VkResult vkResetCommandBuffer(VkCommandBuffer,VkCommandBufferResetFlags){return VK_SUCCESS;}
VkResult vkBeginCommandBuffer(VkCommandBuffer,const VkCommandBufferBeginInfo *){return VK_SUCCESS;}
void vkCmdPipelineBarrier(VkCommandBuffer,VkPipelineStageFlags,VkPipelineStageFlags,VkDependencyFlags,uint32_t,const VkMemoryBarrier *,uint32_t,const VkBufferMemoryBarrier *,uint32_t,const VkImageMemoryBarrier *){}
void vkCmdCopyBufferToImage(VkCommandBuffer,VkBuffer,VkImage,VkImageLayout,uint32_t,const VkBufferImageCopy *){}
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


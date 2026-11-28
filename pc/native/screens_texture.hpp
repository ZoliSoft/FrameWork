#pragma once
// The existing FrameWork panel uploader, adapted for the PC's single M1 surface.
// SHM pixels are BGRA; Vulkan keeps persistent overlay textures to avoid raw-upload flicker.
#include <openvr.h>
#include <vulkan/vulkan.h>
#include <QDateTime>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>
#include <map>

std::vector<std::string> splitWords(const std::string &text) {
  std::istringstream stream(text);
  std::vector<std::string> words;
  for (std::string word; stream >> word;) words.push_back(word);
  return words;
}
class ScreensUploader {
  struct Surface {
    int w = 0, h = 0, next = 0;
    bool written[2] = {false, false};
    VkImage images[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkDeviceMemory imageMemory[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    vr::VRVulkanTextureData_t textureData[2]{};
    vr::Texture_t textures[2]{};
  };
 public:
  static constexpr const char *kind = "vulkan-shm";
  // One context per OpenVR client. SteamVR's Vulkan bridge caches the submitting
  // device for the process; alternating devices rebuilds its renderer each frame.
  std::mutex mutex;
  bool attempted=false;
  ~ScreensUploader() { release(); }
  bool init(int maxWidth, int maxHeight, size_t pixelLimit=0) {
    if(attempted)return ready;
    attempted=true;
    maxW = maxWidth; maxH = maxHeight;
    capacity=pixelLimit?std::min(pixelLimit,size_t(maxW)*maxH):size_t(maxW)*maxH;
    vr::IVRCompositor *compositor = vr::VRCompositor();
    vr::IVRSystem *system = vr::VRSystem();
    if (!compositor || !system) return fail("compositor unavailable");
    std::string text(compositor->GetVulkanInstanceExtensionsRequired(nullptr, 0) + 1, '\0');
    compositor->GetVulkanInstanceExtensionsRequired(text.data(), uint32_t(text.size()));
    const auto instanceWords = splitWords(text.c_str());
    std::vector<const char *> instanceExtensions;
    for (const auto &word : instanceWords) instanceExtensions.push_back(word.c_str());
    VkApplicationInfo appInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    appInfo.pApplicationName = "FrameWork Screens";
    appInfo.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo instanceInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    instanceInfo.pApplicationInfo = &appInfo;
    instanceInfo.enabledExtensionCount = uint32_t(instanceExtensions.size());
    instanceInfo.ppEnabledExtensionNames = instanceExtensions.data();
    if (vkCreateInstance(&instanceInfo, nullptr, &instance) != VK_SUCCESS) return fail("instance");

    uint64_t output = 0;
    system->GetOutputDevice(&output, vr::TextureType_Vulkan, reinterpret_cast<VkInstance_T *>(instance));
    physical = reinterpret_cast<VkPhysicalDevice>(output);
    // A GPU chosen independently of SteamVR can produce an invalid cross-device
    // texture. Use raw upload if the compositor cannot identify its device.
    if (!physical) return fail("physical device");

    text.assign(compositor->GetVulkanDeviceExtensionsRequired(
        reinterpret_cast<VkPhysicalDevice_T *>(physical), nullptr, 0) + 1, '\0');
    compositor->GetVulkanDeviceExtensionsRequired(reinterpret_cast<VkPhysicalDevice_T *>(physical),
                                                  text.data(), uint32_t(text.size()));
    uint32_t available = 0;
    if (vkEnumerateDeviceExtensionProperties(physical, nullptr, &available, nullptr) != VK_SUCCESS)
      return fail("device extensions");
    std::vector<VkExtensionProperties> supported(available);
    if (vkEnumerateDeviceExtensionProperties(physical, nullptr, &available, supported.data()) != VK_SUCCESS)
      return fail("device extensions");
    const auto deviceWords = splitWords(text.c_str());
    std::vector<const char *> deviceExtensions;
    for (const auto &word : deviceWords) {
      if (!std::any_of(supported.begin(), supported.end(),
                      [&](const VkExtensionProperties &p) { return word == p.extensionName; }))
        return fail("required device extension unavailable");
      deviceExtensions.push_back(word.c_str());
    }

    uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &familyCount, families.data());
    family = familyCount;
    for (uint32_t i = 0; i < familyCount; ++i)
      if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) { family = i; break; }
    if (family == familyCount) return fail("queue family");
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queueInfo.queueFamilyIndex = family; queueInfo.queueCount = 1; queueInfo.pQueuePriorities = &priority;
    VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    deviceInfo.queueCreateInfoCount = 1; deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.enabledExtensionCount = uint32_t(deviceExtensions.size());
    deviceInfo.ppEnabledExtensionNames = deviceExtensions.data();
    if (vkCreateDevice(physical, &deviceInfo, nullptr, &device) != VK_SUCCESS) return fail("device");
    vkGetDeviceQueue(device, family, 0, &queue);

    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; poolInfo.queueFamilyIndex = family;
    if (vkCreateCommandPool(device, &poolInfo, nullptr, &pool) != VK_SUCCESS) return fail("pool");
    VkCommandBufferAllocateInfo allocInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    allocInfo.commandPool = pool; allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; allocInfo.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(device, &allocInfo, &command) != VK_SUCCESS) return fail("command buffer");
    VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if (vkCreateFence(device, &fenceInfo, nullptr, &fence) != VK_SUCCESS) return fail("fence");

    const VkDeviceSize size = VkDeviceSize(capacity) * 4;
    VkBufferCreateInfo bufferInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufferInfo.size = size; bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(device, &bufferInfo, nullptr, &staging) != VK_SUCCESS) return fail("buffer");
    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(device, staging, &requirements);
    if (!allocate(requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                  stagingMemory)) return fail("staging memory");
    if (vkBindBufferMemory(device, staging, stagingMemory, 0) != VK_SUCCESS) return fail("bind staging memory");
    if (vkMapMemory(device, stagingMemory, 0, size, 0, &mapped) != VK_SUCCESS) return fail("map");

    ready = true;
    return true;
  }
  bool upload(vr::IVROverlay *overlay, vr::VROverlayHandle_t handle, const uchar *rgba, int pw, int ph) {
    deferred = false;
    if (!ready || pw < 1 || ph < 1 || pw > maxW || ph > maxH || size_t(pw) * ph > capacity) return false;
    Surface &t = surfaces[handle];
    collect();
    if (pw != t.w || ph != t.h) {
      if (!resizeImages(t, pw, ph)) { ready = false; return fail("image resize"); }
    }
    std::memcpy(mapped, rgba, size_t(pw) * ph * 4);
    const int index = t.next;
    if (vkResetCommandBuffer(command, 0) != VK_SUCCESS) return fail("reset commands");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(command, &begin) != VK_SUCCESS) return fail("begin commands");
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = t.images[index];
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    barrier.oldLayout = t.written[index] ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcAccessMask = 0; barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {uint32_t(pw), uint32_t(ph), 1};
    vkCmdCopyBufferToImage(command, staging, t.images[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    if (vkEndCommandBuffer(command) != VK_SUCCESS) return fail("end commands");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1; submit.pCommandBuffers = &command;
    if (vkQueueSubmit(queue, 1, &submit, fence) != VK_SUCCESS) return false;
    const bool done = vkWaitForFences(device, 1, &fence, VK_TRUE, 1000000000ull) == VK_SUCCESS;
    if (!done) return false;
    if (vkResetFences(device, 1, &fence) != VK_SUCCESS) return fail("reset copy fence");
    t.written[index] = true;
    // Keep the descriptor and Texture_t alive for as long as SteamVR may sample
    // this image. A stack descriptor is unsafe when an unchanged page skips uploads.
    auto &data = t.textureData[index];
    data = {};
    data.m_nImage = uint64_t(reinterpret_cast<uintptr_t>(t.images[index]));
    data.m_pDevice = reinterpret_cast<VkDevice_T *>(device);
    data.m_pPhysicalDevice = reinterpret_cast<VkPhysicalDevice_T *>(physical);
    data.m_pInstance = reinterpret_cast<VkInstance_T *>(instance);
    data.m_pQueue = reinterpret_cast<VkQueue_T *>(queue);
    data.m_nQueueFamilyIndex = family;
    data.m_nWidth = uint32_t(t.w); data.m_nHeight = uint32_t(t.h);
    data.m_nFormat = VK_FORMAT_B8G8R8A8_SRGB; data.m_nSampleCount = 1;
    t.textures[index] = {&data, vr::TextureType_Vulkan, vr::ColorSpace_Auto};
    vr::EVROverlayError error;
    {
      // The OpenVR client is shared by every monitor thread and the event loop.
      std::unique_lock<std::mutex> guard;
      if (vrLock) guard = std::unique_lock<std::mutex>(*vrLock);
      // Quit is handled while holding this same lock. A GPU copy may have been in
      // flight then; never publish it after AcknowledgeQuit_Exiting.
      if ((quit && quit->load()) || (wanted && !wanted->load())) { deferred = true; return false; }
      error = overlay->SetOverlayTexture(handle, &t.textures[index]);
    }
    if (error != vr::VROverlayError_None) {
      std::fprintf(stderr, "SetOverlayTexture failed: %d; capture held until normal restart\n", int(error));
      ready = false;
      return false;
    }
    t.next = 1 - index;
    return true;
  }
  // New images for a new size. The old pair may still be on screen in SteamVR, so it
  // is destroyed a little later (collect), never immediately.
  bool resizeImages(Surface &t, int pw, int ph) {
    for (int i = 0; i < 2; ++i) {
      if (t.images[i]) retired.push_back({t.images[i], t.imageMemory[i], QDateTime::currentMSecsSinceEpoch()});
      t.images[i] = VK_NULL_HANDLE; t.imageMemory[i] = VK_NULL_HANDLE; t.written[i] = false;
    }
    t.next = 0;
    VkMemoryRequirements requirements;
    for (int i = 0; i < 2; ++i) {
      VkImageCreateInfo imageInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      imageInfo.imageType = VK_IMAGE_TYPE_2D; imageInfo.format = VK_FORMAT_B8G8R8A8_SRGB;
      imageInfo.extent = {uint32_t(pw), uint32_t(ph), 1}; imageInfo.mipLevels = 1; imageInfo.arrayLayers = 1;
      imageInfo.samples = VK_SAMPLE_COUNT_1_BIT; imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
      imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
      imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE; imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      if (vkCreateImage(device, &imageInfo, nullptr, &t.images[i]) != VK_SUCCESS) return false;
      vkGetImageMemoryRequirements(device, t.images[i], &requirements);
      if (!allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, t.imageMemory[i]) &&
          !allocate(requirements, 0, t.imageMemory[i])) return false;
      if (vkBindImageMemory(device, t.images[i], t.imageMemory[i], 0) != VK_SUCCESS) return false;
    }
    t.w = pw; t.h = ph;
    return true;
  }
  void collect(bool all = false) {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (auto it = retired.begin(); it != retired.end();) {
      if (!all && now - it->since < 2000) { ++it; continue; }
      vkDestroyImage(device, it->image, nullptr);
      if (it->memory) vkFreeMemory(device, it->memory, nullptr);
      it = retired.erase(it);
    }
  }
  void release() {
    if (device) {
      vkDeviceWaitIdle(device);
      collect(true);
      for (auto &entry : surfaces) for (int i = 0; i < 2; ++i) {
        Surface &t=entry.second;
        if (t.images[i]) vkDestroyImage(device, t.images[i], nullptr);
        if (t.imageMemory[i]) vkFreeMemory(device, t.imageMemory[i], nullptr);
      }
      if (mapped) vkUnmapMemory(device, stagingMemory);
      if (staging) vkDestroyBuffer(device, staging, nullptr);
      if (stagingMemory) vkFreeMemory(device, stagingMemory, nullptr);
      if (fence) vkDestroyFence(device, fence, nullptr);
      if (pool) vkDestroyCommandPool(device, pool, nullptr);
      vkDestroyDevice(device, nullptr);
    }
    if (instance) vkDestroyInstance(instance, nullptr);
    ready = false; mapped = nullptr;
    surfaces.clear();
    staging = VK_NULL_HANDLE; stagingMemory = VK_NULL_HANDLE; fence = VK_NULL_HANDLE;
    pool = VK_NULL_HANDLE; command = VK_NULL_HANDLE; queue = VK_NULL_HANDLE;
    device = VK_NULL_HANDLE; physical = VK_NULL_HANDLE; instance = VK_NULL_HANDLE;
  }
  bool ready = false;
  bool deferred = false; // A hidden/quit frame is discarded without selecting raw fallback.
  std::mutex *vrLock = nullptr;
  const std::atomic<bool> *quit = nullptr;
  const std::atomic<bool> *wanted = nullptr;

 private:
  bool fail(const char *what) {
    std::fprintf(stderr, "Vulkan overlay texture unavailable (%s); capture held until normal restart\n", what);
    return false;
  }
  bool allocate(const VkMemoryRequirements &requirements, VkMemoryPropertyFlags flags, VkDeviceMemory &memory) {
    VkPhysicalDeviceMemoryProperties properties;
    vkGetPhysicalDeviceMemoryProperties(physical, &properties);
    for (uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
      if (!(requirements.memoryTypeBits & (1u << i)) ||
          (properties.memoryTypes[i].propertyFlags & flags) != flags) continue;
      VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
      info.allocationSize = requirements.size; info.memoryTypeIndex = i;
      return vkAllocateMemory(device, &info, nullptr, &memory) == VK_SUCCESS;
    }
    return false;
  }
  struct Retired { VkImage image; VkDeviceMemory memory; qint64 since; };
  std::vector<Retired> retired;
  std::map<vr::VROverlayHandle_t,Surface> surfaces;
  size_t capacity=0;
  int maxW = 0, maxH = 0;
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  VkQueue queue = VK_NULL_HANDLE;
  uint32_t family = 0;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkCommandBuffer command = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;
  VkBuffer staging = VK_NULL_HANDLE;
  VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
  void *mapped = nullptr;
};


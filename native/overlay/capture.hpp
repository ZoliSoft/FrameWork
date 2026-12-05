// Capture: records what the wearer sees. SteamVR composites everything in view (the game or
// passthrough, Steam's UI, FrameWork's surfaces) into the `system.HeadsetView` overlay, the image its
// Mono screenshots and VR View come from. The recorder reads that image through IVROverlayView on a
// thread and Vulkan device of its own (so the panel's uploads never wait on it), crops the middle of
// the used area to the recording size, and writes RGBA frames at a steady rate into a FIFO that
// ffmpeg encodes on the Frame's hardware encoder (framework/recorder.py). A frame that comes late is
// covered by repeating the last one, so the video keeps time with its sound.
// Blanked (Block Passthrough, while the room still shows): black frames instead of the view, so
// the room never reaches the file even when SteamVR will not turn passthrough off. With Block
// Passthrough the frames also wait a moment (`delay`) before they go to the encoder, and blanking
// blacks out the ones waiting too: the room is covered from the moment it appeared, not from the
// moment FrameWork noticed.
//
// It shares frame_overlay's one OpenVR connection: a separate OpenVR client would tear down VR Link's
// swap textures when it disconnected.
// (Its standard headers are included at the top of frame_overlay.cpp: this part sits inside its namespace.)

class HeadsetRecorder {
 public:
  struct Settings { int fps = 30, width = 1920, height = 1056; std::string fifo; bool blank = false; int delay = 0; };
  ~HeadsetRecorder() { stop(); }
  bool running() const { return worker.joinable() && !done.load(); }
  long frames() const { return written.load(); }
  long repeated() const { return repeats.load(); }
  void setBlank(bool on) { if (on) wipe = true; blank = on; }
  bool blanked() const { return blank.load(); }
  std::string error() const { std::lock_guard<std::mutex> lock(errorLock); return problem; }

  // `instance` and `physical`: the panel uploader's (the HMD's GPU); the recorder makes its own device.
  bool start(VkInstance instance, VkPhysicalDevice physical, const Settings &wanted) {
    stop();
    setError("");
    if (!instance || !physical) return setError("Vulkan is unavailable"), false;
    if (wanted.fps < 10 || wanted.fps > 60 || wanted.width < 320 || wanted.height < 240 || wanted.width % 16 ||
        wanted.height % 32 || wanted.fifo.empty()) return setError("Invalid recording settings"), false;
    vr::IVROverlay *overlay = vr::VROverlay();
    vr::IVRCompositor *compositor = vr::VRCompositor();
    if (!overlay || !compositor || !vr::VROverlayView()) return setError("SteamVR is unavailable"), false;
    view = vr::k_ulOverlayHandleInvalid;
    if (overlay->FindOverlay("system.HeadsetView", &view) != vr::VROverlayError_None || !view)
      return setError("SteamVR's view of the headset is unavailable"), false;
    std::string text(compositor->GetVulkanDeviceExtensionsRequired(reinterpret_cast<VkPhysicalDevice_T *>(physical), nullptr, 0) + 1, '\0');
    compositor->GetVulkanDeviceExtensionsRequired(reinterpret_cast<VkPhysicalDevice_T *>(physical), text.data(), uint32_t(text.size()));
    extensions.clear();
    for (std::istringstream words(text.c_str()); words;) { std::string word; words >> word; if (!word.empty()) extensions.push_back(word); }
    this->instance = instance; this->physical = physical; settings = wanted;
    if (wanted.delay < 0 || wanted.delay > 40) return setError("Invalid recording settings"), false;
    stopping = false; done = false; written = 0; repeats = 0; blank = wanted.blank; wipe = false;
    worker = std::thread([this] { run(); done = true; });
    return true;
  }
  void stop() {
    stopping = true;
    if (worker.joinable()) worker.join();
  }

 private:
  bool setError(const std::string &text) { std::lock_guard<std::mutex> lock(errorLock); problem = text; return false; }

  bool makeDevice() {
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families.data());
    family = UINT32_MAX;
    for (uint32_t i = 0; i < count; ++i) if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) { family = i; break; }
    if (family == UINT32_MAX) return setError("No graphics queue");
    std::vector<const char *> names;
    for (const auto &name : extensions) names.push_back(name.c_str());
    const float priority = 0.5f;
    VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queueInfo.queueFamilyIndex = family; queueInfo.queueCount = 1; queueInfo.pQueuePriorities = &priority;
    VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    deviceInfo.queueCreateInfoCount = 1; deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.enabledExtensionCount = uint32_t(names.size()); deviceInfo.ppEnabledExtensionNames = names.data();
    if (vkCreateDevice(physical, &deviceInfo, nullptr, &device) != VK_SUCCESS) return setError("Vulkan device");
    vkGetDeviceQueue(device, family, 0, &queue);
    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolInfo.queueFamilyIndex = family; poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    if (vkCreateCommandPool(device, &poolInfo, nullptr, &pool) != VK_SUCCESS) return setError("Vulkan command pool");
    VkCommandBufferAllocateInfo bufferInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    bufferInfo.commandPool = pool; bufferInfo.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(device, &bufferInfo, &commands) != VK_SUCCESS) return setError("Vulkan commands");
    VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if (vkCreateFence(device, &fenceInfo, nullptr, &fence) != VK_SUCCESS) return setError("Vulkan fence");
    size = VkDeviceSize(settings.width) * settings.height * 4;
    VkBufferCreateInfo stagingInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    stagingInfo.size = size; stagingInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (vkCreateBuffer(device, &stagingInfo, nullptr, &staging) != VK_SUCCESS) return setError("Vulkan buffer");
    VkMemoryRequirements needs;
    vkGetBufferMemoryRequirements(device, staging, &needs);
    VkPhysicalDeviceMemoryProperties memory;
    vkGetPhysicalDeviceMemoryProperties(physical, &memory);
    const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                       VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    uint32_t type = UINT32_MAX;
    for (VkMemoryPropertyFlags flags : {want, VkMemoryPropertyFlags(want & ~VK_MEMORY_PROPERTY_HOST_CACHED_BIT)}) {
      for (uint32_t i = 0; i < memory.memoryTypeCount && type == UINT32_MAX; ++i)
        if ((needs.memoryTypeBits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & flags) == flags) type = i;
      if (type != UINT32_MAX) break;
    }
    if (type == UINT32_MAX) return setError("No readable Vulkan memory");
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocation.allocationSize = needs.size; allocation.memoryTypeIndex = type;
    if (vkAllocateMemory(device, &allocation, nullptr, &stagingMemory) != VK_SUCCESS) return setError("Vulkan memory");
    vkBindBufferMemory(device, staging, stagingMemory, 0);
    if (vkMapMemory(device, stagingMemory, 0, size, 0, &mapped) != VK_SUCCESS) return setError("Vulkan map");
    return true;
  }
  void freeDevice() {
    if (!device) return;
    vkDeviceWaitIdle(device);
    if (mapped) vkUnmapMemory(device, stagingMemory);
    if (staging) vkDestroyBuffer(device, staging, nullptr);
    if (stagingMemory) vkFreeMemory(device, stagingMemory, nullptr);
    if (fence) vkDestroyFence(device, fence, nullptr);
    if (pool) vkDestroyCommandPool(device, pool, nullptr);
    vkDestroyDevice(device, nullptr);
    device = VK_NULL_HANDLE; queue = VK_NULL_HANDLE; pool = VK_NULL_HANDLE; commands = VK_NULL_HANDLE;
    fence = VK_NULL_HANDLE; staging = VK_NULL_HANDLE; stagingMemory = VK_NULL_HANDLE; mapped = nullptr;
  }

  // ffmpeg opens the FIFO's other end; until then opening it for writing fails with ENXIO.
  int openFifo() {
    for (int tries = 0; tries < 200 && !stopping; ++tries) {
      const int fd = ::open(settings.fifo.c_str(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
      if (fd >= 0) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK); return fd; }
      if (errno != ENXIO && errno != EINTR) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    setError("The encoder did not start");
    return -1;
  }
  // The image in the staging buffer, after `settings.delay` frames (straight away without a delay).
  bool writeFrame(int fd) {
    if (!settings.delay) return writeData(fd, static_cast<const char *>(mapped));
    if (wipe.exchange(false))
      for (size_t i = 0; i < waiting; ++i) std::memset(held[(first + i) % held.size()].data(), 0, size_t(size));
    std::vector<char> &slot = held[(first + waiting) % held.size()];
    if (slot.size() != size_t(size)) slot.resize(size_t(size));
    std::memcpy(slot.data(), mapped, size_t(size));
    if (++waiting <= size_t(settings.delay)) return true;
    const bool ok = writeData(fd, held[first].data());
    first = (first + 1) % held.size(); --waiting;
    return ok;
  }
  // The frames still waiting, at the end.
  bool flush(int fd) {
    if (wipe.exchange(false))
      for (size_t i = 0; i < waiting; ++i) std::memset(held[(first + i) % held.size()].data(), 0, size_t(size));
    for (; waiting; --waiting, first = (first + 1) % held.size())
      if (!writeData(fd, held[first].data())) return false;
    return true;
  }
  bool writeData(int fd, const char *data) {
    for (size_t sent = 0; sent < size_t(size);) {
      const ssize_t n = ::write(fd, data + sent, size_t(size) - sent);
      if (n > 0) { sent += size_t(n); continue; }
      if (n < 0 && errno == EINTR) continue;
      return setError("The encoder stopped");
    }
    return true;
  }
  // The middle of the used part of the view, at the recording size, into the staging buffer.
  bool copyView(vr::VRNativeDevice_t &native, vr::VROverlayView_t &current) {
    if (vr::VROverlayView()->AcquireOverlayView(view, &native, &current, sizeof current) != vr::VROverlayError_None ||
        !current.texture.handle) return false;
    acquired = true;
    const auto *texture = static_cast<vr::VRVulkanTextureData_t *>(current.texture.handle);
    const int w = int(texture->m_nWidth), h = int(texture->m_nHeight);
    if (w < settings.width || h < settings.height) return setError("SteamVR's view is smaller than the recording");
    const auto &b = current.textureBounds;
    const int cx = int((b.uMin + b.uMax) * 0.5f * w), cy = int((b.vMin + b.vMax) * 0.5f * h);
    const int x0 = std::clamp(cx - settings.width / 2, 0, w - settings.width);
    const int y0 = std::clamp(cy - settings.height / 2, 0, h - settings.height);
    const VkImage image = reinterpret_cast<VkImage>(texture->m_nImage);
    vkResetCommandBuffer(commands, 0);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(commands, &begin);
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT; barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &barrier);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageOffset = {x0, y0, 0};
    region.imageExtent = {uint32_t(settings.width), uint32_t(settings.height), 1};
    vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging, 1, &region);
    std::swap(barrier.oldLayout, barrier.newLayout); std::swap(barrier.srcAccessMask, barrier.dstAccessMask);
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &barrier);
    vkEndCommandBuffer(commands);
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1; submit.pCommandBuffers = &commands;
    if (vkQueueSubmit(queue, 1, &submit, fence) != VK_SUCCESS) return setError("Vulkan submit");
    const bool finished = vkWaitForFences(device, 1, &fence, VK_TRUE, 200'000'000) == VK_SUCCESS;
    vkResetFences(device, 1, &fence);
    return finished;
  }

  void run() {
    // A broken pipe (ffmpeg gone) is an error here, not a signal that ends the panel.
    sigset_t pipe;
    sigemptyset(&pipe); sigaddset(&pipe, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &pipe, nullptr);
    if (!makeDevice()) { freeDevice(); return; }
    const int fd = openFifo();
    if (fd < 0) { freeDevice(); return; }
    vr::VRVulkanDevice_t vulkan{instance, device, physical, queue, family};
    vr::VRNativeDevice_t native{&vulkan, vr::DeviceType_Vulkan};
    vr::VROverlayView_t current{};
    std::memset(mapped, 0, size_t(size));  // black until the first image
    held.assign(size_t(settings.delay) + 1, {});
    first = waiting = 0;
    using clock = std::chrono::steady_clock;
    const auto period = std::chrono::nanoseconds(1'000'000'000LL / settings.fps);
    const auto began = clock::now();
    long frame = 0;
    bool ok = true;
    while (!stopping && ok) {
      if (blank) std::memset(mapped, 0, size_t(size));
      else copyView(native, current);  // keeps the last image when there is no new one
      // (Blanked while copyView ran: the image just read is not written either.)
      if (blank) std::memset(mapped, 0, size_t(size));
      ok = writeFrame(fd);
      if (!ok) break;
      written = ++frame;
      // Behind by more than a frame (a slow read): repeat this image to keep time.
      for (int catchUp = 0; ok && catchUp < 8 && clock::now() - began > period * (frame + 1); ++catchUp) {
        if (blank) std::memset(mapped, 0, size_t(size));
        ok = writeFrame(fd); written = ++frame; ++repeats;
      }
      std::this_thread::sleep_until(began + period * frame);
    }
    if (ok) flush(fd);
    held.clear();
    if (acquired) vr::VROverlayView()->ReleaseOverlayView(&current);
    acquired = false;
    ::close(fd);
    freeDevice();
  }

  Settings settings;
  vr::VROverlayHandle_t view = vr::k_ulOverlayHandleInvalid;
  std::vector<std::string> extensions;
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  VkQueue queue = VK_NULL_HANDLE;
  uint32_t family = 0;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkCommandBuffer commands = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;
  VkBuffer staging = VK_NULL_HANDLE;
  VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
  VkDeviceSize size = 0;
  void *mapped = nullptr;
  bool acquired = false;
  std::thread worker;
  std::vector<std::vector<char>> held;  // frames waiting (a ring: `waiting` of them from `first`)
  size_t first = 0, waiting = 0;
  std::atomic<bool> stopping{false}, done{true}, blank{false}, wipe{false};
  std::atomic<long> written{0}, repeats{0};
  mutable std::mutex errorLock;
  std::string problem;
};

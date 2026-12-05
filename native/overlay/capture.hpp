// Capture: records what the wearer sees. SteamVR composites everything in view (the game or
// passthrough, Steam's UI, FrameWork's surfaces) into the `system.HeadsetView` overlay, the image its
// Mono screenshots and VR View come from. The recorder reads that image through IVROverlayView on a
// thread and Vulkan device of its own (so the panel's uploads never wait on it), crops the middle of
// the used area to the recording size, and hands frames at a steady rate to ffmpeg, which encodes
// them on the Frame's hardware encoder (framework/recorder.py) from a FIFO.
//
// The frames are NV12, the encoder's own input: a compute shader (capture_nv12.comp) converts them on
// the GPU, so the FIFO carries 3 MB a frame instead of 8 and nothing converts them on the CPU (ffmpeg's
// conversion took 77% of a core at 30 fps, 131% at 60). An older service that asks for RGBA gets it.
//
// Two threads: the capture thread reads the view on the beat into a ring of frames, and the writer
// thread feeds them to the FIFO. A slow encoder delays only the writer, so the images are still taken
// on time and the video does not stutter; should the ring fill, the frame before is repeated (the
// video keeps time with its sound) and memory stays the same however far behind it falls.
//
// Blanked (Block Passthrough, while the room still shows): black frames instead of the view, so
// the room never reaches the file even when SteamVR will not turn passthrough off. With Block
// Passthrough the frames also wait a moment (`delay`) before they go to the encoder, and blanking
// blacks out the ones waiting too: the room is covered from the moment it appeared, not from the
// moment FrameWork noticed.
//
// It shares frame_overlay's one OpenVR connection: a separate OpenVR client would tear down VR Link's
// swap textures when it disconnected.
// (Its standard headers are included at the top of frame_overlay.cpp: this part sits inside its namespace.)
#include "capture_nv12.spv.hpp"

class HeadsetRecorder {
 public:
  struct Settings {
    int fps = 30, width = 1920, height = 1056; std::string fifo; bool blank = false; int delay = 0;
    bool nv12 = false;  // RGBA when the service does not ask for NV12 (an older service)
  };
  ~HeadsetRecorder() { stop(); }
  bool running() const { return worker.joinable() && !done.load(); }
  long frames() const { return written.load(); }
  long repeated() const { return repeats.load(); }
  // Black from now on, and the frames still waiting too.
  void setBlank(bool on) {
    blank = on;
    if (!on) return;
    std::lock_guard<std::mutex> lock(queueLock);
    for (auto &entry : pending) entry.black = true;
  }
  bool blanked() const { return blank.load(); }
  std::string error() const { std::lock_guard<std::mutex> lock(errorLock); return problem; }

  // `instance` and `physical`: the panel uploader's (the HMD's GPU); the recorder makes its own device.
  bool start(VkInstance instance, VkPhysicalDevice physical, const Settings &wanted) {
    stop();
    setError("");
    if (!instance || !physical) return setError("Vulkan is unavailable"), false;
    if (wanted.fps < 10 || wanted.fps > 60 || wanted.width < 320 || wanted.height < 240 || wanted.width % 16 ||
        wanted.height % 32 || wanted.fifo.empty() || wanted.delay < 0 || wanted.delay > 40)
      return setError("Invalid recording settings"), false;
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
    stopping = false; done = false; failed = false; written = 0; repeats = 0; blank = wanted.blank;
    worker = std::thread([this] { run(); done = true; });
    return true;
  }
  void stop() {
    stopping = true;
    if (worker.joinable()) worker.join();
  }

 private:
  // One frame for the writer: a ring slot, black, or (slot -1, not black) the frame before again.
  struct Entry { int slot = -1; bool black = false; };

  bool setError(const std::string &text) { std::lock_guard<std::mutex> lock(errorLock); problem = text; return false; }

  uint32_t memoryType(uint32_t allowed, std::initializer_list<VkMemoryPropertyFlags> choices) const {
    VkPhysicalDeviceMemoryProperties memory;
    vkGetPhysicalDeviceMemoryProperties(physical, &memory);
    for (VkMemoryPropertyFlags flags : choices)
      for (uint32_t i = 0; i < memory.memoryTypeCount; ++i)
        if ((allowed & (1u << i)) && (memory.memoryTypes[i].propertyFlags & flags) == flags) return i;
    return UINT32_MAX;
  }
  bool makeBuffer(VkDeviceSize bytes, VkBufferUsageFlags usage, std::initializer_list<VkMemoryPropertyFlags> choices,
                  VkBuffer &buffer, VkDeviceMemory &memory) {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = bytes; info.usage = usage;
    if (vkCreateBuffer(device, &info, nullptr, &buffer) != VK_SUCCESS) return setError("Vulkan buffer");
    VkMemoryRequirements needs;
    vkGetBufferMemoryRequirements(device, buffer, &needs);
    const uint32_t type = memoryType(needs.memoryTypeBits, choices);
    if (type == UINT32_MAX) return setError("No suitable Vulkan memory");
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocation.allocationSize = needs.size; allocation.memoryTypeIndex = type;
    if (vkAllocateMemory(device, &allocation, nullptr, &memory) != VK_SUCCESS) return setError("Vulkan memory");
    vkBindBufferMemory(device, buffer, memory, 0);
    return true;
  }

  bool makeDevice() {
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families.data());
    family = UINT32_MAX;
    const VkQueueFlags needed = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
    for (uint32_t i = 0; i < count; ++i) if ((families[i].queueFlags & needed) == needed) { family = i; break; }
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

    // The ring: every frame waiting for the delay, plus room for the writer to fall a little behind.
    const VkDeviceSize pixels = VkDeviceSize(settings.width) * settings.height;
    frameBytes = settings.nv12 ? pixels * 3 / 2 : pixels * 4;
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(physical, &properties);
    const VkDeviceSize align = std::max<VkDeviceSize>({256, properties.limits.minStorageBufferOffsetAlignment,
                                                       properties.limits.nonCoherentAtomSize});
    stride = (frameBytes + align - 1) / align * align;
    ringSize = settings.delay + 4;
    const VkMemoryPropertyFlags readable = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    if (!makeBuffer(stride * ringSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    {readable | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, readable}, ring, ringMemory)) return false;
    if (vkMapMemory(device, ringMemory, 0, stride * ringSize, 0, &mapped) != VK_SUCCESS) return setError("Vulkan map");
    if (settings.nv12 && !makeConverter()) return false;
    black.assign(size_t(frameBytes), 0);
    if (settings.nv12) {  // Y 16, Cb Cr 128: black in limited range
      std::memset(black.data(), 16, size_t(pixels));
      std::memset(black.data() + pixels, 128, size_t(pixels / 2));
    }
    return true;
  }
  // The RGBA crop (on the GPU only) and the shader that turns it into NV12 in a ring slot.
  bool makeConverter() {
    if (!makeBuffer(VkDeviceSize(settings.width) * settings.height * 4,
                    VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    {VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0}, crop, cropMemory)) return false;
    VkShaderModuleCreateInfo moduleInfo{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    moduleInfo.codeSize = sizeof kCaptureNv12Spirv; moduleInfo.pCode = kCaptureNv12Spirv;
    if (vkCreateShaderModule(device, &moduleInfo, nullptr, &shader) != VK_SUCCESS) return setError("Vulkan shader");
    VkDescriptorSetLayoutBinding bindings[2]{};
    for (uint32_t i = 0; i < 2; ++i) {
      bindings[i].binding = i; bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      bindings[i].descriptorCount = 1; bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setInfo.bindingCount = 2; setInfo.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(device, &setInfo, nullptr, &setLayout) != VK_SUCCESS) return setError("Vulkan layout");
    VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT, 0, 3 * sizeof(uint32_t)};
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layoutInfo.setLayoutCount = 1; layoutInfo.pSetLayouts = &setLayout;
    layoutInfo.pushConstantRangeCount = 1; layoutInfo.pPushConstantRanges = &push;
    if (vkCreatePipelineLayout(device, &layoutInfo, nullptr, &pipelineLayout) != VK_SUCCESS) return setError("Vulkan layout");
    VkComputePipelineCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pipelineInfo.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; pipelineInfo.stage.module = shader; pipelineInfo.stage.pName = "main";
    pipelineInfo.layout = pipelineLayout;
    if (vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline) != VK_SUCCESS)
      return setError("Vulkan pipeline");
    VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2};
    VkDescriptorPoolCreateInfo descriptorPoolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    descriptorPoolInfo.maxSets = 1; descriptorPoolInfo.poolSizeCount = 1; descriptorPoolInfo.pPoolSizes = &poolSize;
    if (vkCreateDescriptorPool(device, &descriptorPoolInfo, nullptr, &descriptorPool) != VK_SUCCESS) return setError("Vulkan descriptors");
    VkDescriptorSetAllocateInfo allocation{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocation.descriptorPool = descriptorPool; allocation.descriptorSetCount = 1; allocation.pSetLayouts = &setLayout;
    if (vkAllocateDescriptorSets(device, &allocation, &descriptors) != VK_SUCCESS) return setError("Vulkan descriptors");
    return true;
  }
  void freeDevice() {
    if (!device) return;
    vkDeviceWaitIdle(device);
    if (mapped) vkUnmapMemory(device, ringMemory);
    if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
    if (pipelineLayout) vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
    if (descriptorPool) vkDestroyDescriptorPool(device, descriptorPool, nullptr);
    if (setLayout) vkDestroyDescriptorSetLayout(device, setLayout, nullptr);
    if (shader) vkDestroyShaderModule(device, shader, nullptr);
    for (VkBuffer buffer : {ring, crop}) if (buffer) vkDestroyBuffer(device, buffer, nullptr);
    for (VkDeviceMemory memory : {ringMemory, cropMemory}) if (memory) vkFreeMemory(device, memory, nullptr);
    if (fence) vkDestroyFence(device, fence, nullptr);
    if (pool) vkDestroyCommandPool(device, pool, nullptr);
    vkDestroyDevice(device, nullptr);
    device = VK_NULL_HANDLE; queue = VK_NULL_HANDLE; pool = VK_NULL_HANDLE; commands = VK_NULL_HANDLE;
    fence = VK_NULL_HANDLE; ring = crop = VK_NULL_HANDLE; ringMemory = cropMemory = VK_NULL_HANDLE; mapped = nullptr;
    shader = VK_NULL_HANDLE; setLayout = VK_NULL_HANDLE; pipelineLayout = VK_NULL_HANDLE; pipeline = VK_NULL_HANDLE;
    descriptorPool = VK_NULL_HANDLE; descriptors = VK_NULL_HANDLE;
  }

  // ffmpeg opens the FIFO's other end; until then opening it for writing fails with ENXIO.
  int openFifo() {
    for (int tries = 0; tries < 200 && !stopping; ++tries) {
      const int fd = ::open(settings.fifo.c_str(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
      if (fd >= 0) {
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
        fcntl(fd, F_SETPIPE_SZ, 1 << 20);  // a frame in a few writes, not ~50 (fine if refused)
        return fd;
      }
      if (errno != ENXIO && errno != EINTR) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    setError("The encoder did not start");
    return -1;
  }
  bool writeData(int fd, const char *data) {
    for (size_t sent = 0; sent < size_t(frameBytes);) {
      const ssize_t n = ::write(fd, data + sent, size_t(frameBytes) - sent);
      if (n > 0) { sent += size_t(n); continue; }
      if (n < 0 && errno == EINTR) continue;
      return setError("The encoder stopped");
    }
    return true;
  }
  const char *slotData(int slot) const { return static_cast<const char *>(mapped) + VkDeviceSize(slot) * stride; }

  // The capture thread's side of the ring.
  int takeSlot() {
    std::lock_guard<std::mutex> lock(queueLock);
    if (freeSlots.empty()) return -1;
    const int slot = freeSlots.back();
    freeSlots.pop_back();
    return slot;
  }
  void giveBack(int slot) { std::lock_guard<std::mutex> lock(queueLock); freeSlots.push_back(slot); }
  void push(Entry entry) {
    {
      std::lock_guard<std::mutex> lock(queueLock);
      // Blanked while the image was read: it goes in black too.
      entry.black = entry.black || blank.load();
      pending.push_back(entry);
    }
    queueReady.notify_one();
  }

  // The writer thread: each frame once `settings.delay` more have come after it (straight away
  // without a delay; all of them at the end), in order, the black and repeated ones included.
  void writeFrames(int fd) {
    int held = -1;          // the slot written last, kept for a repeat
    bool heldBlack = true;  // the frame written last was black (or there was none yet)
    for (;;) {
      Entry entry;
      {
        std::unique_lock<std::mutex> lock(queueLock);
        queueReady.wait(lock, [&] { return pending.size() > size_t(settings.delay) || ending; });
        if (pending.empty()) return;
        entry = pending.front();
        pending.pop_front();
      }
      const bool repeat = entry.slot < 0 && !entry.black;
      const bool asBlack = entry.black || (repeat && (heldBlack || held < 0));
      const char *data = asBlack ? black.data() : repeat ? slotData(held) : slotData(entry.slot);
      const bool ok = writeData(fd, data);
      if (entry.slot >= 0) {
        if (entry.black) giveBack(entry.slot);
        else { if (held >= 0) giveBack(held); held = entry.slot; }
      }
      if (!repeat) heldBlack = entry.black;
      if (!ok) { failed = true; return; }
      ++written;
    }
  }

  // The middle of the used part of the view, at the recording size, into ring slot `slot`.
  bool copyView(vr::VRNativeDevice_t &native, vr::VROverlayView_t &current, int slot) {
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
    const VkDeviceSize offset = VkDeviceSize(slot) * stride;
    if (settings.nv12) {
      VkDescriptorBufferInfo buffers[2] = {{crop, 0, VK_WHOLE_SIZE}, {ring, offset, frameBytes}};
      VkWriteDescriptorSet writes[2]{};
      for (uint32_t i = 0; i < 2; ++i) {
        writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[i].dstSet = descriptors; writes[i].dstBinding = i; writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; writes[i].pBufferInfo = &buffers[i];
      }
      vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);  // the last frame's commands have finished
    }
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
    region.bufferOffset = settings.nv12 ? 0 : offset;
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageOffset = {x0, y0, 0};
    region.imageExtent = {uint32_t(settings.width), uint32_t(settings.height), 1};
    vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, settings.nv12 ? crop : ring, 1, &region);
    std::swap(barrier.oldLayout, barrier.newLayout); std::swap(barrier.srcAccessMask, barrier.dstAccessMask);
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &barrier);
    VkMemoryBarrier toHost{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    if (settings.nv12) {
      VkMemoryBarrier toShader{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
      toShader.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; toShader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
      vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &toShader,
                           0, nullptr, 0, nullptr);
      vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
      vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, 1, &descriptors, 0, nullptr);
      const VkFormat format = VkFormat(texture->m_nFormat);
      const uint32_t frame[3] = {uint32_t(settings.width), uint32_t(settings.height),
                                 uint32_t(format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB)};
      vkCmdPushConstants(commands, pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof frame, frame);
      // A 16 × 8 group of invocations, each 4 × 2 pixels.
      vkCmdDispatch(commands, uint32_t((settings.width / 4 + 15) / 16), uint32_t((settings.height / 2 + 7) / 8), 1);
      toHost.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
      vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &toHost, 0,
                           nullptr, 0, nullptr);
    } else {
      toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &toHost, 0, nullptr,
                           0, nullptr);
    }
    vkEndCommandBuffer(commands);
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1; submit.pCommandBuffers = &commands;
    if (vkQueueSubmit(queue, 1, &submit, fence) != VK_SUCCESS) return setError("Vulkan submit");
    // A few milliseconds: the thread sleeps meanwhile, and the next read must not start before this
    // one has finished with the image it acquired.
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
    {
      std::lock_guard<std::mutex> lock(queueLock);
      pending.clear(); freeSlots.clear(); ending = false;
      for (int i = ringSize - 1; i >= 0; --i) freeSlots.push_back(i);
    }
    std::thread writer([this, fd] {
      sigset_t pipe;
      sigemptyset(&pipe); sigaddset(&pipe, SIGPIPE);
      pthread_sigmask(SIG_BLOCK, &pipe, nullptr);
      writeFrames(fd);
    });
    using clock = std::chrono::steady_clock;
    const auto period = std::chrono::nanoseconds(1'000'000'000LL / settings.fps);
    const auto began = clock::now();
    long frame = 0;
    while (!stopping && !failed) {
      if (blank) push({-1, true});
      else {
        const int slot = takeSlot();
        if (slot < 0) { push({}); ++repeats; }  // the writer is a whole ring behind: the frame before again
        else if (copyView(native, current, slot)) push({slot, false});
        else { giveBack(slot); push({}); }      // no image this time: the one before again (black at first)
      }
      ++frame;
      // Behind by more than a frame (a slow read): the frame before again, to keep time.
      for (int catchUp = 0; catchUp < 8 && clock::now() - began > period * (frame + 1); ++catchUp) {
        push({}); ++frame; ++repeats;
      }
      std::this_thread::sleep_until(began + period * frame);
    }
    {
      std::lock_guard<std::mutex> lock(queueLock);
      ending = true;
    }
    queueReady.notify_one();
    writer.join();  // the frames still waiting go in first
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
  VkBuffer ring = VK_NULL_HANDLE, crop = VK_NULL_HANDLE;
  VkDeviceMemory ringMemory = VK_NULL_HANDLE, cropMemory = VK_NULL_HANDLE;
  VkShaderModule shader = VK_NULL_HANDLE;
  VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
  VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
  VkPipeline pipeline = VK_NULL_HANDLE;
  VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
  VkDescriptorSet descriptors = VK_NULL_HANDLE;
  VkDeviceSize frameBytes = 0, stride = 0;
  int ringSize = 0;
  void *mapped = nullptr;
  std::vector<char> black;
  bool acquired = false;
  std::thread worker;
  std::mutex queueLock;  // pending, freeSlots, ending
  std::condition_variable queueReady;
  std::deque<Entry> pending;  // frames for the writer, in order
  std::vector<int> freeSlots;
  bool ending = false;
  std::atomic<bool> stopping{false}, done{true}, blank{false}, failed{false};
  std::atomic<long> written{0}, repeats{0};
  mutable std::mutex errorLock;
  std::string problem;
};

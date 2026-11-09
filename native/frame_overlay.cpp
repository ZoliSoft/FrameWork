// FrameWork's independent OpenVR panel. Built on the Frame from its installed SDK.
// JSON lines on stdin: state, reply, toggle, hide, placement, stop
//   (test_* only with FRAMEWORK_OVERLAY_TEST_INPUT).
// JSON lines on stdout: ready, rpc, menu, shown, placement. No network listener or root privileges.
#include <openvr.h>
#include <vulkan/vulkan.h>

#include <QApplication>
#include <QByteArray>
#include <QCryptographicHash>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QSocketNotifier>
#include <QTimer>
#include <QUrl>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <functional>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
// Largest page (and texture) in pixels. The texture always matches the page exactly: SteamVR
// maps laser hits over the whole texture, so a partly used texture misplaces every click.
constexpr int kTexW = 1200, kTexH = 1200;
constexpr float kMinWidth = 0.22f, kMaxWidth = 1.40f, kMinHeight = 0.20f, kMaxHeight = 1.40f;
constexpr float kMinRatio = 0.25f, kMaxRatio = 2.5f, kMinZoom = 0.6f, kMaxZoom = 2.0f;
// Free-standing panels keep a constant pixel density, so dragging an edge adds room rather
// than stretching: 1250 px per metre (600 px across the default 0.48 m).
constexpr float kDensity = 1250.0f;
// Attached panels render at Steam's own text scale (its window is 720 CSS px tall at any
// physical size), so the panel magnifies together with the Steam window.
constexpr float kAttachedPx = 1080.0f, kAttachedZoom = 1.5f, kAttachGap = 0.02f;

struct Pixels { int w = 600, h = 720; double zoom = 1.0; };
// `steamHeight` > 0 when attached: sizes are then relative to the Steam window's height.
Pixels pixelsFor(float widthM, float heightM, float zoom, float steamHeight) {
  double pw, ph, z;
  if (steamHeight > 0) {
    pw = kAttachedPx * widthM / steamHeight; ph = kAttachedPx * heightM / steamHeight; z = kAttachedZoom * zoom;
  }
  else { pw = widthM * kDensity; ph = heightM * kDensity; z = zoom; }
  const double fit = std::min({1.0, kTexW / pw, kTexH / ph});
  return {std::max(16, int(std::lround(pw * fit))), std::max(16, int(std::lround(ph * fit))), z * fit};
}

void sendLine(const QJsonObject &object) {
  const QByteArray line = QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
  std::fwrite(line.constData(), 1, line.size(), stdout);
  std::fflush(stdout);
}
QString jsValue(const QJsonValue &value) {
  const QByteArray wrapped = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
  return QString::fromUtf8(wrapped.mid(1, wrapped.size() - 2));
}
bool testMode() { return qEnvironmentVariableIsSet("FRAMEWORK_OVERLAY_TEST_INPUT"); }

class BridgePage : public QWebEnginePage {
 public:
  std::function<void(const QString &)> onConsole;
  using QWebEnginePage::QWebEnginePage;
 protected:
  void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel, const QString &message,
                                int, const QString &) override {
    if (onConsole) onConsole(message);
  }
};

// The overlay's mouse scale: always the size of the texture on screen, which is exactly the
// page (origin bottom-left in OpenVR, top-left in the page).
QSize gMouseSpace(600, 720);
QPoint viewPointOf(const vr::VREvent_Mouse_t &mouse, QSize size) {
  return QPoint(std::clamp(int(mouse.x), 0, size.width() - 1),
                std::clamp(gMouseSpace.height() - 1 - int(mouse.y), 0, size.height() - 1));
}
void mouseEvent(QWebEngineView &view, QEvent::Type type, const vr::VREvent_Mouse_t &mouse,
                Qt::MouseButton button, Qt::MouseButtons buttons) {
  const QPoint viewPoint = viewPointOf(mouse, view.size());
  QWidget *target = view.childAt(viewPoint);
  if (!target) target = &view;
  const QPoint local = target->mapFrom(&view, viewPoint);
  QMouseEvent event(type, QPointF(local), QPointF(viewPoint), QPointF(view.mapToGlobal(viewPoint)),
                    button, buttons, Qt::NoModifier);
  QApplication::sendEvent(target, &event);
}
void wheelEvent(QWebEngineView &view, const QPoint &viewPoint, float xdelta, float ydelta, float scale) {
  QWidget *target = view.childAt(viewPoint);
  if (!target) target = &view;
  const QPoint local = target->mapFrom(&view, viewPoint);
  const QPoint angle(int(std::lround(xdelta * scale)), int(std::lround(ydelta * scale)));
  if (angle.isNull()) return;
  QWheelEvent event(QPointF(local), QPointF(view.mapToGlobal(viewPoint)), QPoint(), angle,
                    Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
  QApplication::sendEvent(target, &event);
}

// ---- small rigid-transform math -------------------------------------------------------
struct V3 { float x = 0, y = 0, z = 0; };
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(V3 a) { return std::sqrt(dot(a, a)); }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 unit(V3 a) { const float l = length(a); return l > 1e-6f ? a * (1.0f / l) : a; }
// Rotates `v` about the unit axis `k` by `angle` radians (Rodrigues).
V3 rotate(V3 v, V3 k, float angle) {
  const float c = std::cos(angle), s = std::sin(angle);
  return v * c + cross(k, v) * s + k * (dot(k, v) * (1 - c));
}
V3 column(const vr::HmdMatrix34_t &m, int c) { return {m.m[0][c], m.m[1][c], m.m[2][c]}; }
V3 apply(const vr::HmdMatrix34_t &m, V3 p) {
  return column(m, 0) * p.x + column(m, 1) * p.y + column(m, 2) * p.z + column(m, 3);
}
V3 applyInverse(const vr::HmdMatrix34_t &m, V3 p) {
  const V3 d = p - column(m, 3);
  return {dot(column(m, 0), d), dot(column(m, 1), d), dot(column(m, 2), d)};
}
vr::HmdMatrix34_t fromAxes(V3 x, V3 y, V3 z, V3 t) {
  return {{{x.x, y.x, z.x, t.x}, {x.y, y.y, z.y, t.y}, {x.z, y.z, z.z, t.z}}};
}
// Upright panel at `center` whose face points (horizontally) toward `viewer`.
vr::HmdMatrix34_t facing(V3 center, V3 viewer) {
  V3 z = viewer - center; z.y = 0;
  float l = length(z);
  if (l < 0.05f) { z = {0, 0, 1}; l = 1; }
  z = z * (1.0f / l);
  return fromAxes({z.z, 0, -z.x}, {0, 1, 0}, z, center);
}

// ---- persistent placement --------------------------------------------------------------
// Offsets are relative to the wearer's gaze (yaw only) at the moment the panel opens, so a
// panel moved "low and to the left" opens low and to the left next time too.
struct Placement {
  float width = 0.48f, height = 0.576f, zoom = 0.81f, right = 0.0f, up = -0.10f, ahead = 0.85f;
  // Attached: placed beside Steam's window, top-aligned and as tall as it; the width is
  // `ratio` times that height, so the panel scales together with the Steam window.
  bool attached = false;
  float ratio = 0.55f;
  QJsonObject json() const {
    return {{"width", width}, {"height", height}, {"zoom", zoom}, {"right", right}, {"up", up},
            {"ahead", ahead}, {"attached", attached}, {"ratio", ratio}};
  }
  static bool finiteIn(const QJsonValue &v, double lo, double hi) {
    return v.isDouble() && std::isfinite(v.toDouble()) && v.toDouble() >= lo && v.toDouble() <= hi;
  }
  bool load(const QJsonObject &o) {
    if (!finiteIn(o.value("width"), kMinWidth, kMaxWidth) || !finiteIn(o.value("right"), -2, 2) ||
        !finiteIn(o.value("up"), -2, 2) || !finiteIn(o.value("ahead"), 0.3, 3)) return false;
    width = float(o.value("width").toDouble()); right = float(o.value("right").toDouble());
    up = float(o.value("up").toDouble()); ahead = float(o.value("ahead").toDouble());
    // Older saves have only a width with the original 600x720 shape.
    height = finiteIn(o.value("height"), kMinHeight, kMaxHeight) ? float(o.value("height").toDouble())
                                                                   : std::clamp(width * 1.2f, kMinHeight, kMaxHeight);
    zoom = finiteIn(o.value("zoom"), kMinZoom, kMaxZoom) ? float(o.value("zoom").toDouble()) : 0.81f;
    // The previous default was 1.0. Apply the new two-step-smaller default to
    // existing untouched placements while preserving other saved text sizes.
    if (std::abs(zoom - 1.0f) < 0.0001f) zoom = 0.81f;
    attached = o.value("attached").toBool(false);
    ratio = finiteIn(o.value("ratio"), kMinRatio, kMaxRatio) ? float(o.value("ratio").toDouble()) : 0.55f;
    return true;
  }
};

// ---- Vulkan texture upload ---------------------------------------------------------------
// SetOverlayRaw replaces the overlay's texture on every call, and SteamVR shows nothing (the
// scene behind) until the new upload lands: a visible flash on every hover/click repaint.
// Two persistent images handed over with SetOverlayTexture avoid that; while SteamVR reads one,
// the next frame is written into the other.
std::vector<std::string> splitWords(const std::string &text) {
  std::istringstream stream(text);
  std::vector<std::string> words;
  for (std::string word; stream >> word;) words.push_back(word);
  return words;
}
class VulkanUploader {
 public:
  ~VulkanUploader() { release(); }
  bool init(int maxWidth, int maxHeight) {
    maxW = maxWidth; maxH = maxHeight;
    vr::IVRCompositor *compositor = vr::VRCompositor();
    vr::IVRSystem *system = vr::VRSystem();
    if (!compositor || !system) return fail("compositor unavailable");
    std::string text(compositor->GetVulkanInstanceExtensionsRequired(nullptr, 0) + 1, '\0');
    compositor->GetVulkanInstanceExtensionsRequired(text.data(), uint32_t(text.size()));
    const auto instanceWords = splitWords(text.c_str());
    std::vector<const char *> instanceExtensions;
    for (const auto &word : instanceWords) instanceExtensions.push_back(word.c_str());
    VkApplicationInfo appInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    appInfo.pApplicationName = "FrameWork panel";
    appInfo.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo instanceInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    instanceInfo.pApplicationInfo = &appInfo;
    instanceInfo.enabledExtensionCount = uint32_t(instanceExtensions.size());
    instanceInfo.ppEnabledExtensionNames = instanceExtensions.data();
    if (vkCreateInstance(&instanceInfo, nullptr, &instance) != VK_SUCCESS) return fail("instance");

    uint64_t output = 0;
    system->GetOutputDevice(&output, vr::TextureType_Vulkan, reinterpret_cast<VkInstance_T *>(instance));
    physical = reinterpret_cast<VkPhysicalDevice>(output);
    if (!physical) {
      uint32_t count = 1;
      VkPhysicalDevice first = VK_NULL_HANDLE;
      vkEnumeratePhysicalDevices(instance, &count, &first);
      physical = first;
    }
    if (!physical) return fail("physical device");

    text.assign(compositor->GetVulkanDeviceExtensionsRequired(
        reinterpret_cast<VkPhysicalDevice_T *>(physical), nullptr, 0) + 1, '\0');
    compositor->GetVulkanDeviceExtensionsRequired(reinterpret_cast<VkPhysicalDevice_T *>(physical),
                                                  text.data(), uint32_t(text.size()));
    uint32_t available = 0;
    vkEnumerateDeviceExtensionProperties(physical, nullptr, &available, nullptr);
    std::vector<VkExtensionProperties> supported(available);
    vkEnumerateDeviceExtensionProperties(physical, nullptr, &available, supported.data());
    const auto deviceWords = splitWords(text.c_str());
    std::vector<const char *> deviceExtensions;
    for (const auto &word : deviceWords)
      if (std::any_of(supported.begin(), supported.end(),
                      [&](const VkExtensionProperties &p) { return word == p.extensionName; }))
        deviceExtensions.push_back(word.c_str());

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

    const VkDeviceSize size = VkDeviceSize(maxW) * maxH * 4;
    VkBufferCreateInfo bufferInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufferInfo.size = size; bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(device, &bufferInfo, nullptr, &staging) != VK_SUCCESS) return fail("buffer");
    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(device, staging, &requirements);
    if (!allocate(requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                  stagingMemory)) return fail("staging memory");
    vkBindBufferMemory(device, staging, stagingMemory, 0);
    if (vkMapMemory(device, stagingMemory, 0, size, 0, &mapped) != VK_SUCCESS) return fail("map");

    ready = true;
    return true;
  }
  bool upload(vr::IVROverlay *overlay, vr::VROverlayHandle_t handle, const uchar *rgba, int pw, int ph) {
    if (!ready || pw < 1 || ph < 1 || pw > maxW || ph > maxH) return false;
    collect();
    if ((pw != w || ph != h) && !resizeImages(pw, ph)) { ready = false; return fail("image resize"); }
    std::memcpy(mapped, rgba, size_t(pw) * ph * 4);
    const int index = next;
    vkResetCommandBuffer(command, 0);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(command, &begin);
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = images[index];
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    barrier.oldLayout = written[index] ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcAccessMask = 0; barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {uint32_t(pw), uint32_t(ph), 1};
    vkCmdCopyBufferToImage(command, staging, images[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    vkEndCommandBuffer(command);
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1; submit.pCommandBuffers = &command;
    if (vkQueueSubmit(queue, 1, &submit, fence) != VK_SUCCESS) return false;
    const bool done = vkWaitForFences(device, 1, &fence, VK_TRUE, 1000000000ull) == VK_SUCCESS;
    vkResetFences(device, 1, &fence);
    if (!done) return false;
    written[index] = true;
    vr::VRVulkanTextureData_t data{};
    data.m_nImage = uint64_t(reinterpret_cast<uintptr_t>(images[index]));
    data.m_pDevice = reinterpret_cast<VkDevice_T *>(device);
    data.m_pPhysicalDevice = reinterpret_cast<VkPhysicalDevice_T *>(physical);
    data.m_pInstance = reinterpret_cast<VkInstance_T *>(instance);
    data.m_pQueue = reinterpret_cast<VkQueue_T *>(queue);
    data.m_nQueueFamilyIndex = family;
    data.m_nWidth = uint32_t(w); data.m_nHeight = uint32_t(h);
    data.m_nFormat = VK_FORMAT_R8G8B8A8_SRGB; data.m_nSampleCount = 1;
    vr::Texture_t texture = {&data, vr::TextureType_Vulkan, vr::ColorSpace_Auto};
    const auto error = overlay->SetOverlayTexture(handle, &texture);
    if (error != vr::VROverlayError_None) {
      std::fprintf(stderr, "SetOverlayTexture failed: %d; using raw uploads\n", int(error));
      ready = false;
      return false;
    }
    next = 1 - index;
    return true;
  }
  // New images for a new page size. The old pair may still be on screen in SteamVR, so it
  // is destroyed a little later (collect), never immediately.
  bool resizeImages(int pw, int ph) {
    for (int i = 0; i < 2; ++i) {
      if (images[i]) retired.push_back({images[i], imageMemory[i], QDateTime::currentMSecsSinceEpoch()});
      images[i] = VK_NULL_HANDLE; imageMemory[i] = VK_NULL_HANDLE; written[i] = false;
    }
    next = 0;
    VkMemoryRequirements requirements;
    for (int i = 0; i < 2; ++i) {
      VkImageCreateInfo imageInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      imageInfo.imageType = VK_IMAGE_TYPE_2D; imageInfo.format = VK_FORMAT_R8G8B8A8_SRGB;
      imageInfo.extent = {uint32_t(pw), uint32_t(ph), 1}; imageInfo.mipLevels = 1; imageInfo.arrayLayers = 1;
      imageInfo.samples = VK_SAMPLE_COUNT_1_BIT; imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
      imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
      imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE; imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      if (vkCreateImage(device, &imageInfo, nullptr, &images[i]) != VK_SUCCESS) return false;
      vkGetImageMemoryRequirements(device, images[i], &requirements);
      if (!allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, imageMemory[i]) &&
          !allocate(requirements, 0, imageMemory[i])) return false;
      vkBindImageMemory(device, images[i], imageMemory[i], 0);
    }
    w = pw; h = ph;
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
      for (int i = 0; i < 2; ++i) {
        if (images[i]) vkDestroyImage(device, images[i], nullptr);
        if (imageMemory[i]) vkFreeMemory(device, imageMemory[i], nullptr);
      }
      if (mapped) vkUnmapMemory(device, stagingMemory);
      if (staging) vkDestroyBuffer(device, staging, nullptr);
      if (stagingMemory) vkFreeMemory(device, stagingMemory, nullptr);
      if (fence) vkDestroyFence(device, fence, nullptr);
      if (pool) vkDestroyCommandPool(device, pool, nullptr);
      vkDestroyDevice(device, nullptr);
    }
    if (instance) vkDestroyInstance(instance, nullptr);
    ready = false; written[0] = written[1] = false; mapped = nullptr;
    images[0] = images[1] = VK_NULL_HANDLE; imageMemory[0] = imageMemory[1] = VK_NULL_HANDLE;
    staging = VK_NULL_HANDLE; stagingMemory = VK_NULL_HANDLE; fence = VK_NULL_HANDLE;
    pool = VK_NULL_HANDLE; command = VK_NULL_HANDLE; queue = VK_NULL_HANDLE;
    device = VK_NULL_HANDLE; physical = VK_NULL_HANDLE; instance = VK_NULL_HANDLE;
  }
  bool ready = false;

 private:
  bool fail(const char *what) {
    std::fprintf(stderr, "Vulkan overlay texture unavailable (%s); using raw uploads\n", what);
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
  int w = 0, h = 0, maxW = 0, maxH = 0, next = 0;
  bool written[2] = {false, false};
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
  VkImage images[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
  VkDeviceMemory imageMemory[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
};

// ---- panel placement and controller grabs ----------------------------------------------
class PanelPose {
  struct SteamRect { V3 edge, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}; float height = 0, radius = 0, turn = 1; };
 public:
  PanelPose(vr::IVROverlay *overlay, vr::VROverlayHandle_t handle) : overlay(overlay), handle(handle) {
    sinceTrack.start();
  }
  Placement placement;
  std::function<void()> resized;  // pixel size or zoom may have changed
  std::function<void()> changed;  // attached state changed (for the page)

  Pixels pixels() const { return pixelsFor(width, height, placement.zoom, attachedNow ? last.height : 0.0f); }
  bool attached() const { return attachedNow; }

  // Opens beside Steam's window when attached, else in front of the wearer's current gaze.
  bool placeFromSaved() {
    // Gaze reference for this open: free placement uses it, and a later detach saves the
    // panel's position relative to it.
    const bool gaze = captureGaze();
    if (placement.attached && attachToSteam()) return true;
    setAttached(false);
    width = placement.width; height = placement.height;
    applySize();
    if (gaze) {
      anchored = true;
      const V3 center = anchorOrigin + anchorRight * placement.right + V3{0, placement.up, 0} +
                        anchorForward * placement.ahead;
      return setTransform(facing(center, anchorOrigin));
    }
    anchored = false;
    vr::HmdMatrix34_t relative = {{{1, 0, 0, placement.right}, {0, 1, 0, placement.up},
                                   {0, 0, 1, -placement.ahead}}};
    return overlay->SetOverlayTransformTrackedDeviceRelative(handle, vr::k_unTrackedDeviceIndex_Hmd, &relative)
        == vr::VROverlayError_None;
  }
  // Snaps to the right edge of Steam's dashboard window, top-aligned and as tall as it,
  // continuing the window's curve so it sits beside it rather than behind its edge.
  bool attachToSteam() {
    SteamRect r;
    if (!steamRect(r)) return false;
    return layoutAttached(r);
  }
  bool layoutAttached(const SteamRect &r) {
    const float h = std::clamp(r.height, kMinHeight, kMaxHeight);
    const float w = std::clamp(placement.ratio * r.height, kMinWidth, kMaxWidth);
    const V3 lift = r.y * (r.height / 2 - h / 2);  // top-aligned (h == height unless clamped)
    V3 center, x = r.x, z = r.z;
    if (r.radius > 0) {
      // Walk on along the same circle to the panel's centre, then bring the flat panel
      // forward by its sagitta so both of its side edges lie on the circle.
      const float along = (kAttachGap + w / 2) / r.radius;
      z = unit(rotate(r.z, r.y, r.turn * along));
      const V3 axis = r.edge + r.z * r.radius;  // the curve's centre line, on the wearer's side
      const float sagitta = r.radius * (1 - std::cos(w / (2 * r.radius)));
      center = axis - z * (r.radius - sagitta);
      x = unit(cross(r.y, z));
      if (dot(x, r.x) < 0) x = x * -1.0f;
    } else {
      center = r.edge + r.x * (kAttachGap + w / 2);
    }
    width = w; height = h;
    current = fromAxes(x, r.y, cross(x, r.y), center + lift);
    setTransform(current);
    anchored = true;
    last = r;
    setAttached(true);
    applySize();
    return true;
  }
  // Page "Attach"/"Detach". Detaching leaves the panel where it is, at its current size.
  bool setAttach(bool on) {
    if (on) {
      placement.attached = true;
      if (attachToSteam()) return true;
      placement.attached = false;
      return false;
    }
    placement.attached = false;
    if (attachedNow) { placement.width = width; placement.height = height; }
    setAttached(false);
    return true;
  }
  // Starts following the controller that pressed a mark at view pixel `point`.
  // `kind`: "move" (top bar) or "resize" (corner: both directions when free, width when attached).
  bool beginGrab(const QString &kind, vr::TrackedDeviceIndex_t device, QPoint point) {
    if (!anchored) return false;
    Mode next = kind == "move" ? Move : Resize;
    // Attached, the height follows the Steam window: the corner changes only the width.
    if (attachedNow && next == Resize) next = ResizeX;
    device = pointerDevice(device);
    vr::TrackedDevicePose_t controller{};
    if (device == vr::k_unTrackedDeviceIndexInvalid || !pose(device, controller)) return false;
    if (next == Move && attachedNow) setAttach(false);  // moving it away detaches
    const Pixels px = pixels();
    hitLocal = {(point.x() + 0.5f) / px.w * width - width / 2,
                height / 2 - (point.y() + 0.5f) / px.h * height, 0};
    const V3 hitWorld = apply(current, hitLocal);
    hitInController = applyInverse(controller.mDeviceToAbsoluteTracking, hitWorld);
    grabDevice = device;
    mode = next;
    startWidth = width; startHeight = height;
    topLeft = apply(current, {-width / 2, height / 2, 0});
    axisX = column(current, 0); axisY = column(current, 1);
    gripFromCorner = {hitLocal.x + width / 2, height / 2 - hitLocal.y, 0};
    sinceGrabEvent.start();
    return true;
  }
  bool grabbing() const { return mode != None; }
  void touch() { sinceGrabEvent.restart(); }
  // Mouse-wheel while moving pushes the panel away or pulls it closer along the laser.
  void push(float ydelta) {
    const float distance = length(hitInController);
    if (mode != Move || distance < 0.01f) return;
    const float next = std::clamp(distance * (1.0f + ydelta * 0.08f), 0.3f, 3.0f);
    hitInController = hitInController * (next / distance);
  }
  void update(bool open) {
    if (mode == None) {
      // Follow the Steam window while attached: it can be moved or resized at any time. If it
      // was not showing when the panel opened, attach as soon as it appears.
      if (open && placement.attached && sinceTrack.elapsed() > 250) {
        sinceTrack.restart();
        SteamRect r;
        if (steamRect(r) && (!attachedNow || length(r.edge - last.edge) > 0.003f ||
                             std::abs(r.height - last.height) > 0.003f || length(r.x - last.x) > 0.01f ||
                             length(r.y - last.y) > 0.01f || length(r.z - last.z) > 0.01f ||
                             std::abs(r.radius - last.radius) > 0.02f || r.turn != last.turn))
          layoutAttached(r);
      }
      return;
    }
    if (sinceGrabEvent.elapsed() > 4000) { endGrab(); return; }
    vr::TrackedDevicePose_t controller{}, hmd{};
    if (!pose(grabDevice, controller)) return;
    const V3 hit = apply(controller.mDeviceToAbsoluteTracking, hitInController);
    if (mode == Move) {
      if (!pose(vr::k_unTrackedDeviceIndex_Hmd, hmd)) return;
      // Keep the grabbed point under the laser while the panel turns to face the wearer.
      const vr::HmdMatrix34_t orientation = facing(hit, column(hmd.mDeviceToAbsoluteTracking, 3));
      const V3 center = hit - column(orientation, 0) * hitLocal.x - column(orientation, 1) * hitLocal.y;
      setTransform(facing(center, column(hmd.mDeviceToAbsoluteTracking, 3)));
      return;
    }
    // The top-left corner stays fixed; each dragged edge follows the controller on its own.
    const V3 v = hit - topLeft;
    float w = startWidth, h = startHeight;
    w = std::clamp(dot(v, axisX) + (startWidth - gripFromCorner.x), kMinWidth, kMaxWidth);
    if (mode != ResizeX) h = std::clamp(-dot(v, axisY) + (startHeight - gripFromCorner.y), kMinHeight, kMaxHeight);
    if (attachedNow) {
      // Recompute the attached pose on every drag frame. Moving a free panel's
      // top-left corner here makes the panel snap back to Steam's edge on release.
      rememberRatio(w);
      layoutAttached(last);
      return;
    }
    setSize(w, h, topLeft + axisX * (w / 2) - axisY * (h / 2));
  }
  bool endGrab() {
    if (mode == None) return false;
    mode = None;
    return true;
  }
  // Settings "Smaller"/"Larger": the panel's size, keeping its top-left corner.
  void scale(float factor) {
    const V3 corner = apply(current, {-width / 2, height / 2, 0});
    const float w = std::clamp(width * factor, kMinWidth, kMaxWidth);
    const float h = attachedNow ? height : std::clamp(height * factor, kMinHeight, kMaxHeight);
    if (attachedNow) rememberRatio(w);
    setSize(w, h, corner + column(current, 0) * (w / 2) - column(current, 1) * (h / 2));
  }
  // Settings "Text smaller"/"Text larger": content magnification only.
  void zoom(float factor) {
    placement.zoom = std::clamp(placement.zoom * factor, kMinZoom, kMaxZoom);
    if (resized) resized();
  }
  // Converts the current panel into saved values for the next open.
  void remember() {
    if (attachedNow) { rememberRatio(width); return; }
    placement.width = width; placement.height = height;
    if (!anchored) return;
    const V3 d = column(current, 3) - anchorOrigin;
    placement.right = std::clamp(dot(d, anchorRight), -2.0f, 2.0f);
    placement.up = std::clamp(d.y, -2.0f, 2.0f);
    placement.ahead = std::clamp(dot(d, anchorForward), 0.3f, 3.0f);
  }

 private:
  enum Mode { None, Move, Resize, ResizeX };
  // Steam's right edge as actually drawn. SteamVR curves dashboard windows around the wearer
  // (while reporting curvature 0), so the edge sits in front of the window's flat plane and
  // turned toward the wearer. `edge` is the middle of that edge on the curved surface; x is
  // the surface direction continuing to the right there, z faces the wearer; `radius` is the
  // curve's radius about the vertical axis y (0 when flat) and `turn` its rotation sense.
  void rememberRatio(float w) {
    if (last.height > 0) placement.ratio = std::clamp(w / last.height, kMinRatio, kMaxRatio);
  }
  bool captureGaze() {
    vr::TrackedDevicePose_t hmd{};
    if (!pose(vr::k_unTrackedDeviceIndex_Hmd, hmd)) return false;
    const auto &m = hmd.mDeviceToAbsoluteTracking;
    V3 forward{-m.m[0][2], 0, -m.m[2][2]};
    const float l = length(forward);
    if (l <= 0.1f) return false;
    forward = forward * (1.0f / l);
    anchorOrigin = column(m, 3); anchorForward = forward; anchorRight = {-forward.z, 0, forward.x};
    return true;
  }
  // Steam's main dashboard window is a dashboard tab that SteamVR places itself; ask
  // SteamVR where its right-hand corners are in the world.
  bool steamRect(SteamRect &r) {
    if (steam == vr::k_ulOverlayHandleInvalid &&
        overlay->FindOverlay("valve.steam.gamepadui.main", &steam) != vr::VROverlayError_None) {
      steam = vr::k_ulOverlayHandleInvalid;
      return false;
    }
    if (!overlay->IsOverlayVisible(steam)) return false;
    vr::HmdVector2_t scale{};
    if (overlay->GetOverlayMouseScale(steam, &scale) != vr::VROverlayError_None ||
        scale.v[0] < 1 || scale.v[1] < 1) { steam = vr::k_ulOverlayHandleInvalid; return false; }
    // Measure the actual top and bottom corners. Steam can change the dashboard's
    // transform while it expands; the panel stays upright beside its visible edge.
    auto flat = [&](float u, float v, vr::HmdMatrix34_t &m) {
      return overlay->GetTransformForOverlayCoordinates(steam, vr::TrackingUniverseStanding,
          {{u * scale.v[0], v * scale.v[1]}}, &m) == vr::VROverlayError_None;
    };
    vr::HmdMatrix34_t top{}, bottom{}, left{}, right{};
    if (!flat(1, 1, top) || !flat(1, 0, bottom) || !flat(0, 0.5f, left) || !flat(1, 0.5f, right)) return false;
    const V3 vertical = column(top, 3) - column(bottom, 3);
    r.height = std::abs(vertical.y);
    const float windowWidth = length(column(right, 3) - column(left, 3));
    r.y = {0, 1, 0};
    const V3 reportedZ = column(top, 2);
    const V3 flatZ = unit(V3{reportedZ.x, 0, reportedZ.z});
    const V3 flatX = unit(cross(r.y, flatZ));
    if (!(r.height > 0.05f && r.height < 5.0f && windowWidth > 0.05f &&
          length(flatX) > 0.5f && length(flatZ) > 0.5f)) return false;
    r.edge = column(right, 3); r.x = flatX; r.z = flatZ; r.radius = 0; r.turn = 1;
    // Where the window really is: cast rays at it from the wearer's side near its right edge.
    struct Hit { V3 point, normal; float u; };
    auto cast = [&](float u, Hit &hit) {
      vr::HmdMatrix34_t m{};
      if (!flat(u, 0.5f, m)) return false;
      vr::VROverlayIntersectionParams_t params{};
      params.eOrigin = vr::TrackingUniverseStanding;
      const V3 from = column(m, 3) + flatZ * 1.0f;
      params.vSource = {{from.x, from.y, from.z}};
      params.vDirection = {{-flatZ.x, -flatZ.y, -flatZ.z}};
      vr::VROverlayIntersectionResults_t result{};
      if (!overlay->ComputeOverlayIntersection(steam, &params, &result)) return false;
      hit.point = {result.vPoint.v[0], result.vPoint.v[1], result.vPoint.v[2]};
      hit.normal = unit(V3{result.vNormal.v[0], result.vNormal.v[1], result.vNormal.v[2]});
      hit.u = result.vUVs.v[0];
      return length(hit.normal) > 0.5f;
    };
    Hit a, b;
    if (!cast(0.80f, a) || !cast(0.92f, b) || b.u <= a.u + 0.02f)
      return fitDashboardToBar(r, windowWidth);  // treat as flat
    // Horizontal parts of the normals give the curve's turn rate along the surface.
    const V3 na = unit(a.normal - r.y * dot(a.normal, r.y)), nb = unit(b.normal - r.y * dot(b.normal, r.y));
    const float angle = std::acos(std::clamp(dot(na, nb), -1.0f, 1.0f));
    const float arc = (b.u - a.u) * windowWidth;
    if (angle < 0.003f || arc <= 0) {  // flat after all: the edge is in the plane
      return fitDashboardToBar(r, windowWidth);
    }
    r.radius = arc / angle;
    r.turn = dot(cross(na, nb), r.y) >= 0 ? 1.0f : -1.0f;
    const V3 axis = b.point - r.y * dot(b.point - column(right, 3), r.y) + nb * r.radius;  // at edge height
    const float rest = std::max(0.0f, 1.0f - b.u) * windowWidth / r.radius;
    r.z = unit(rotate(nb, r.y, r.turn * rest));
    r.edge = axis - r.z * r.radius;
    r.x = unit(cross(r.y, r.z));
    if (dot(r.x, flatX) < 0) r.x = r.x * -1.0f;
    if (!(r.radius > 0.2f && r.radius < 20.0f)) {
      r.radius = 0; r.edge = column(right, 3); r.x = flatX; r.z = flatZ;
    }
    return fitDashboardToBar(r, windowWidth);
  }
  // SteamVR keeps the main texture at a fixed physical size while the Dashboard's visible
  // body stretches between its top and the bar. Track that span rather than the texture's
  // unchanged height; otherwise the panel sticks out when collapsed and overlaps when tall.
  bool fitDashboardToBar(SteamRect &r, float textureWidth) {
    vr::VROverlayHandle_t bar = vr::k_ulOverlayHandleInvalid;
    if (overlay->FindOverlay("valve.steam.gamepadui.bar", &bar) != vr::VROverlayError_None ||
        !overlay->IsOverlayVisible(bar)) return true;
    vr::HmdVector2_t mouse{};
    vr::HmdMatrix34_t barTop{};
    if (overlay->GetOverlayMouseScale(bar, &mouse) != vr::VROverlayError_None ||
        mouse.v[0] < 1 || mouse.v[1] < 1 ||
        overlay->GetTransformForOverlayCoordinates(bar, vr::TrackingUniverseStanding,
            {{mouse.v[0] * 0.5f, mouse.v[1]}}, &barTop) != vr::VROverlayError_None) return true;
    const float topY = r.edge.y + r.height / 2;
    const float barY = column(barTop, 3).y;
    const float displayedHeight = topY - barY;
    if (!(displayedHeight > 0.20f && displayedHeight < 1.40f)) return true;
    const float widthChange = textureWidth * (displayedHeight / r.height - 1.0f) / 2;
    if (r.radius > 0) {
      const V3 previousX = r.x;
      const V3 axis = r.edge + r.z * r.radius;
      r.z = unit(rotate(r.z, r.y, r.turn * widthChange / r.radius));
      r.edge = axis - r.z * r.radius;
      r.x = unit(cross(r.y, r.z));
      if (dot(r.x, previousX) < 0) r.x = r.x * -1.0f;
    } else {
      r.edge = r.edge + r.x * widthChange;
    }
    r.edge.y = barY + displayedHeight / 2;
    r.height = displayedHeight;
    return true;
  }
  void setAttached(bool on) {
    if (on == attachedNow) return;
    attachedNow = on;
    if (changed) changed();
  }
  void applySize() {
    overlay->SetOverlayWidthInMeters(handle, width);
    if (resized) resized();
  }
  static bool pose(vr::TrackedDeviceIndex_t device, vr::TrackedDevicePose_t &out) {
    vr::IVRSystem *system = vr::VRSystem();
    if (!system || device >= vr::k_unMaxTrackedDeviceCount) return false;
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount];
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, poses, vr::k_unMaxTrackedDeviceCount);
    out = poses[device];
    return out.bPoseIsValid;
  }
  vr::TrackedDeviceIndex_t pointerDevice(vr::TrackedDeviceIndex_t device) const {
    vr::IVRSystem *system = vr::VRSystem();
    if (!system) return vr::k_unTrackedDeviceIndexInvalid;
    auto controller = [&](vr::TrackedDeviceIndex_t d) {
      return d < vr::k_unMaxTrackedDeviceCount &&
             system->GetTrackedDeviceClass(d) == vr::TrackedDeviceClass_Controller;
    };
    if (controller(device)) return device;
    if (controller(overlay->GetPrimaryDashboardDevice())) return overlay->GetPrimaryDashboardDevice();
    for (auto role : {vr::TrackedControllerRole_RightHand, vr::TrackedControllerRole_LeftHand}) {
      const auto d = system->GetTrackedDeviceIndexForControllerRole(role);
      if (controller(d)) return d;
    }
    return vr::k_unTrackedDeviceIndexInvalid;
  }
  bool setTransform(const vr::HmdMatrix34_t &transform) {
    current = transform;
    return overlay->SetOverlayTransformAbsolute(handle, vr::TrackingUniverseStanding, &current)
        == vr::VROverlayError_None;
  }
  void setSize(float w, float h, V3 center) {
    width = w; height = h;
    current.m[0][3] = center.x; current.m[1][3] = center.y; current.m[2][3] = center.z;
    if (anchored) setTransform(current);
    applySize();
  }

  vr::IVROverlay *overlay;
  vr::VROverlayHandle_t handle;
  vr::VROverlayHandle_t steam = vr::k_ulOverlayHandleInvalid;
  vr::HmdMatrix34_t current = fromAxes({1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {});
  float width = 0.48f, height = 0.576f, startWidth = 0.48f, startHeight = 0.576f;
  bool anchored = false, attachedNow = false;
  SteamRect last;
  V3 anchorOrigin, anchorForward{0, 0, -1}, anchorRight{1, 0, 0};
  Mode mode = None;
  vr::TrackedDeviceIndex_t grabDevice = vr::k_unTrackedDeviceIndexInvalid;
  V3 hitLocal, hitInController, topLeft, axisX, axisY, gripFromCorner;
  QElapsedTimer sinceGrabEvent, sinceTrack;
};
}

int main(int argc, char **argv) {
  if (argc != 2 || !QFileInfo::exists(QString::fromLocal8Bit(argv[1]))) {
    std::fprintf(stderr, "Usage: frame_overlay /path/to/panel.html\n");
    return 2;
  }
  QApplication app(argc, argv);
  vr::EVRInitError initError = vr::VRInitError_None;
  vr::VR_Init(&initError, vr::VRApplication_Overlay);
  if (initError != vr::VRInitError_None || !vr::VROverlay()) {
    std::fprintf(stderr, "OpenVR init failed: %d\n", int(initError));
    return 1;
  }
  auto *overlay = vr::VROverlay();
  vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid;
  // Test runs use their own key so they can't collide with an installed service's panel.
  auto error = overlay->CreateOverlay(testMode() ? "com.framework.panel.test" : "com.framework.panel",
                                      "FrameWork", &handle);
  if (error != vr::VROverlayError_None) {
    std::fprintf(stderr, "CreateOverlay failed: %d\n", int(error));
    vr::VR_Shutdown();
    return 1;
  }
  vr::HmdVector2_t mouseScale = {{600.0f, 720.0f}};
  PanelPose panelPose(overlay, handle);
  error = overlay->SetOverlayInputMethod(handle, vr::VROverlayInputMethod_Mouse);
  if (error == vr::VROverlayError_None) error = overlay->SetOverlayMouseScale(handle, &mouseScale);
  // Stay visible while Steam's dashboard is open (the toggle lives in its bar), and take the
  // laser pointer when visible over Desktop, games, or other utilities without the dashboard.
  if (error == vr::VROverlayError_None)
    error = overlay->SetOverlayFlag(handle, vr::VROverlayFlags_VisibleInDashboard, true);
  if (error == vr::VROverlayError_None)
    error = overlay->SetOverlayFlag(handle, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, true);
  if (error == vr::VROverlayError_None)
    error = overlay->SetOverlayFlag(handle, vr::VROverlayFlags_SendVRSmoothScrollEvents, true);
  if (error != vr::VROverlayError_None) {
    std::fprintf(stderr, "Overlay setup failed: %d\n", int(error));
    overlay->DestroyOverlay(handle); vr::VR_Shutdown(); return 1;
  }
  panelPose.placeFromSaved();
  VulkanUploader uploader;
  uploader.init(kTexW, kTexH);

  QWebEngineView view;
  view.resize(600, 720);
  view.setAttribute(Qt::WA_TranslucentBackground);
  auto *page = new BridgePage(&view);
  page->setBackgroundColor(Qt::transparent);
  view.setPage(page);
  bool open = false, shown = false, leftDown = false, loaded = false;
  QPoint lastMouse(300, 360);
  vr::TrackedDeviceIndex_t lastPointer = vr::k_unTrackedDeviceIndexInvalid;
  QByteArray previousImageHash;
  QElapsedTimer sinceInput, sinceUpload;
  sinceInput.start(); sinceUpload.start();
  // Matches the page to the panel's physical shape: its pixel size and magnification.
  // While the corner is dragged, re-layout at most every 150 ms; the last size always lands.
  bool pixelsPending = false;
  QElapsedTimer sinceRelayout; sinceRelayout.start();
  auto applyPixelsNow = [&]() {
    pixelsPending = false; sinceRelayout.restart();
    const Pixels px = panelPose.pixels();
    if (px.w != view.width() || px.h != view.height()) {
      view.resize(px.w, px.h);
      previousImageHash.clear();
      sinceInput.restart();  // refresh quickly while the shape changes
    }
    if (std::abs(view.zoomFactor() - px.zoom) > 0.001) { view.setZoomFactor(px.zoom); previousImageHash.clear(); }
  };
  auto applyPixels = [&]() {
    pixelsPending = true;
    if (!panelPose.grabbing() || sinceRelayout.elapsed() > 150) applyPixelsNow();
  };
  auto setMouseSpace = [&](QSize space) {
    if (space == gMouseSpace) return;
    gMouseSpace = space;
    const vr::HmdVector2_t scale = {{float(space.width()), float(space.height())}};
    overlay->SetOverlayMouseScale(handle, &scale);
  };
  { const vr::VRTextureBounds_t full{0.0f, 0.0f, 1.0f, 1.0f}; overlay->SetOverlayTextureBounds(handle, &full); }
  auto pushPanelState = [&]() {
    page->runJavaScript("window.frameworkPanel&&frameworkPanel.setState&&frameworkPanel.setState(" +
        jsValue(QJsonObject{{"attached", panelPose.attached()}}) + ")");
  };
  panelPose.resized = applyPixels;
  panelPose.changed = pushPanelState;
  auto savePlacement = [&]() {
    panelPose.remember();
    sendLine(QJsonObject{{"type", "placement"}, {"placement", panelPose.placement.json()}});
  };
  bool keyboardShown = false;
  auto jsString = [](const QString &text) {
    const QByteArray json = QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1, json.size() - 2));
  };
  auto keyboardText = [&](bool finished) {
    char buffer[512] = {};
    overlay->GetKeyboardText(buffer, sizeof(buffer));
    page->runJavaScript("window.fwKeyboard&&fwKeyboard.text(" + jsString(QString::fromUtf8(buffer)) + ")");
    if (finished) { keyboardShown = false; page->runJavaScript("window.fwKeyboard&&fwKeyboard.done()"); }
  };
  auto setOpen = [&](bool next) {
    if (next && !open) { panelPose.placeFromSaved(); sinceInput.restart(); }
    if (!next && panelPose.endGrab()) savePlacement();
    open = next;
    if (!open && keyboardShown) { overlay->HideKeyboard(); keyboardShown = false; }
    if (!open && shown) { overlay->HideOverlay(handle); shown = false; }
    if (!open) previousImageHash.clear();
    sendLine(QJsonObject{{"type", "menu"}, {"open", open}});
  };
  page->onConsole = [&](const QString &message) {
    if (message.startsWith("FW_RPC:")) {
      const QJsonDocument request = QJsonDocument::fromJson(message.mid(7).toUtf8());
      if (!request.isObject()) return;
      const QJsonObject object = request.object();
      if (object.value("action").toString() == "menu_state") {
        const QJsonValue next = object.value("arg").toObject().value("open");
        if (next.isBool()) setOpen(next.toBool());
      }
      sendLine(QJsonObject{{"type", "rpc"}, {"request", object}});
    } else if (message.startsWith("FW_PANEL:")) {
      const QJsonObject object = QJsonDocument::fromJson(message.mid(9).toUtf8()).object();
      const QString action = object.value("action").toString();
      if (!open) return;
      if (action == "grab" && leftDown) {
        panelPose.beginGrab(object.value("mode").toString(), lastPointer, lastMouse);
      } else if (action == "scale") {
        const double factor = object.value("factor").toDouble();
        if (factor >= 0.5 && factor <= 2.0) { panelPose.scale(float(factor)); savePlacement(); }
      } else if (action == "keyboard") {
        // The SteamOS/SteamVR system keyboard, shown for this overlay; text comes back as events.
        const QByteArray text = object.value("text").toString().left(100).toUtf8();
        const QByteArray description = object.value("description").toString().left(60).toUtf8();
        const int max = std::clamp(object.value("max").toInt(100), 1, 100);
        if (testMode()) {
          sendLine(QJsonObject{{"type", "keyboard"}, {"text", QString::fromUtf8(text)},
                               {"description", QString::fromUtf8(description)}});
          return;
        }
        const vr::EVROverlayError error = overlay->ShowKeyboardForOverlay(
            handle, vr::k_EGamepadTextInputModeNormal, vr::k_EGamepadTextInputLineModeSingleLine, 0,
            description.constData(), uint32_t(max), text.constData(), 0);
        keyboardShown = error == vr::VROverlayError_None;
        if (!keyboardShown) std::fprintf(stderr, "ShowKeyboardForOverlay failed: %d\n", int(error));
      } else if (action == "zoom") {
        const double factor = object.value("factor").toDouble();
        if (factor >= 0.5 && factor <= 2.0) { panelPose.zoom(float(factor)); savePlacement(); }
      } else if (action == "attach") {
        panelPose.setAttach(object.value("on").toBool());
        pushPanelState();
        savePlacement();
      } else if (action == "reset") {
        panelPose.placement = Placement{};
        panelPose.placeFromSaved();
        savePlacement();
      }
    }
  };
  QObject::connect(&view, &QWebEngineView::loadFinished, [&](bool ok) {
    if (!ok) { std::fprintf(stderr, "Panel HTML failed to load\n"); app.quit(); return; }
    loaded = true; sendLine(QJsonObject{{"type", "ready"}});
    applyPixelsNow(); pushPanelState();
  });
  view.load(QUrl::fromLocalFile(QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath()));
  view.show();
  view.activateWindow();
  view.setFocus();

  QByteArray inputBuffer;
  QSocketNotifier inputNotifier(STDIN_FILENO, QSocketNotifier::Read);
  QObject::connect(&inputNotifier, &QSocketNotifier::activated, [&]() {
    char buffer[8192];
    const ssize_t count = ::read(STDIN_FILENO, buffer, sizeof(buffer));
    if (count <= 0) { app.quit(); return; }
    inputBuffer.append(buffer, count);
    if (inputBuffer.size() > 2 * 1024 * 1024) { app.quit(); return; }
    while (true) {
      const int end = inputBuffer.indexOf('\n');
      if (end < 0) break;
      const QByteArray line = inputBuffer.left(end);
      inputBuffer.remove(0, end + 1);
      const QJsonDocument message = QJsonDocument::fromJson(line);
      if (!message.isObject()) continue;
      const QJsonObject object = message.object();
      const QString type = object.value("type").toString();
      if (type == "state") {
        page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.receiveState(" +
                            jsValue(object.value("state")) + ");");
      } else if (type == "reply") {
        page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.receive(" +
                            QString::number(object.value("id").toInt()) + "," +
                            jsValue(object.value("reply")) + ");");
      } else if (type == "placement") {
        if (panelPose.placement.load(object.value("placement").toObject()) && !open)
          panelPose.placeFromSaved();
      } else if (type == "toggle" && loaded) {
        page->runJavaScript("window.FrameWorkUI?FrameWorkUI.toggleMenu():false",
            [&](const QVariant &result) { setOpen(result.toBool()); });
      } else if (type == "hide") {
        if (open) page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.toggleMenu()");
        setOpen(false);
      } else if (type == "test_click" && testMode()) {
        const vr::VREvent_Mouse_t mouse = {float(object.value("x").toDouble()),
            float(gMouseSpace.height() - 1 - object.value("y").toDouble()), vr::VRMouseButton_Left};
        mouseEvent(view, QEvent::MouseButtonPress, mouse, Qt::LeftButton, Qt::LeftButton);
        mouseEvent(view, QEvent::MouseButtonRelease, mouse, Qt::LeftButton, Qt::NoButton);
      } else if (type == "test_mouse" && testMode()) {
        // Drives the same path as controller events: down/move/up with OpenVR's bottom-left origin.
        const QString phase = object.value("phase").toString();
        const vr::VREvent_Mouse_t mouse = {float(object.value("x").toDouble()),
            float(gMouseSpace.height() - 1 - object.value("y").toDouble()), vr::VRMouseButton_Left};
        sinceInput.restart();
        lastMouse = viewPointOf(mouse, view.size());
        if (phase == "down") { leftDown = true;
          mouseEvent(view, QEvent::MouseButtonPress, mouse, Qt::LeftButton, Qt::LeftButton); }
        else if (phase == "move") mouseEvent(view, QEvent::MouseMove, mouse, Qt::NoButton,
                                             leftDown ? Qt::LeftButton : Qt::NoButton);
        else if (phase == "up") { leftDown = false;
          if (panelPose.endGrab()) savePlacement();
          mouseEvent(view, QEvent::MouseButtonRelease, mouse, Qt::LeftButton, Qt::NoButton); }
      } else if (type == "test_snapshot" && testMode()) {
        const QString path = object.value("path").toString();
        if (path.startsWith("/tmp/")) view.grab().save(path, "PNG");
      } else if (type == "test_eval" && testMode()) {
        page->runJavaScript(object.value("expression").toString(), [&](const QVariant &value) {
          sendLine(QJsonObject{{"type", "test_eval"}, {"value", QJsonValue::fromVariant(value)}});
        });
      } else if (type == "stop") {
        app.quit(); return;
      }
    }
  });

  QTimer imageTimer;
  imageTimer.setInterval(50);
  QObject::connect(&imageTimer, &QTimer::timeout, [&]() {
    if (!open || !loaded) return;
    // ~20 fps for 1.5 s after controller input (drag feedback), otherwise ~4 fps.
    if (shown && sinceInput.elapsed() > 1500 && sinceUpload.elapsed() < 250) return;
    sinceUpload.restart();
    const QImage image = view.grab().toImage().convertToFormat(QImage::Format_RGBA8888);
    const int pw = view.width(), ph = view.height();
    if (image.width() != pw || image.height() != ph || image.bytesPerLine() != pw * 4) return;
    // The rounded corners are transparent; require the centre to be fully painted before
    // showing a new frame so a partially rendered page cannot flash through the panel.
    const uchar *pixels = image.constBits();
    for (int y = std::min(32, ph / 4); y < ph - std::min(32, ph / 4); y += 79)
      for (int x = std::min(32, pw / 4); x < pw - std::min(32, pw / 4); x += 73)
        if (pixels[(y * pw + x) * 4 + 3] != 255) return;
    const QByteArray bytes(reinterpret_cast<const char *>(pixels), image.sizeInBytes());
    const QByteArray hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha1);
    if (hash == previousImageHash && shown) return;
    if (!uploader.upload(overlay, handle, pixels, pw, ph) &&
        overlay->SetOverlayRaw(handle, const_cast<uchar *>(pixels), pw, ph, 4) != vr::VROverlayError_None)
      return;
    setMouseSpace(QSize(pw, ph));  // the texture now on screen is exactly the page
    previousImageHash = hash;
    if (!shown && overlay->ShowOverlay(handle) == vr::VROverlayError_None) {
      shown = true;
      sendLine(QJsonObject{{"type", "shown"}, {"width", pw}, {"height", ph},
                           {"texture", uploader.ready ? "vulkan" : "raw"}});
    }
  });
  imageTimer.start();

  QTimer heartbeatTimer;
  heartbeatTimer.setInterval(4000);
  QObject::connect(&heartbeatTimer, &QTimer::timeout, [&]() {
    if (loaded) page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.heartbeat()");
  });
  heartbeatTimer.start();

  QTimer eventTimer;
  eventTimer.setInterval(16);
  QObject::connect(&eventTimer, &QTimer::timeout, [&]() {
    vr::VREvent_t event;
    if (vr::IVRSystem *system = vr::VRSystem()) {
      while (system->PollNextEvent(&event, sizeof(event))) {
        if (event.eventType == vr::VREvent_Quit) {
          system->AcknowledgeQuit_Exiting();
          app.quit();
          return;
        }
      }
    }
    while (overlay->PollNextOverlayEvent(handle, &event, sizeof(event))) {
      if (!open) continue;  // Discard input queued while hidden.
      const bool mouse = event.eventType == vr::VREvent_MouseMove ||
          event.eventType == vr::VREvent_MouseButtonDown || event.eventType == vr::VREvent_MouseButtonUp;
      if (mouse) {
        sinceInput.restart();
        panelPose.touch();
        lastMouse = viewPointOf(event.data.mouse, view.size());
      }
      switch (event.eventType) {
        case vr::VREvent_MouseMove:
          mouseEvent(view, QEvent::MouseMove, event.data.mouse, Qt::NoButton,
                     leftDown ? Qt::LeftButton : Qt::NoButton);
          break;
        case vr::VREvent_MouseButtonDown:
          if (event.data.mouse.button != vr::VRMouseButton_Left) break;
          if (panelPose.endGrab()) savePlacement();  // A lost release ends a stuck grab.
          leftDown = true;
          lastPointer = event.trackedDeviceIndex;
          mouseEvent(view, QEvent::MouseButtonPress, event.data.mouse,
                     Qt::LeftButton, Qt::LeftButton);
          break;
        case vr::VREvent_MouseButtonUp:
          if (event.data.mouse.button != vr::VRMouseButton_Left) break;
          leftDown = false;
          if (panelPose.endGrab()) savePlacement();
          mouseEvent(view, QEvent::MouseButtonRelease, event.data.mouse,
                     Qt::LeftButton, Qt::NoButton);
          break;
        case vr::VREvent_FocusLeave:
          if (panelPose.endGrab()) savePlacement();
          break;
        case vr::VREvent_KeyboardCharInput:
          if (keyboardShown) keyboardText(false);
          break;
        case vr::VREvent_KeyboardDone:
          if (keyboardShown) keyboardText(true);
          break;
        case vr::VREvent_KeyboardClosed:
          if (keyboardShown) {
            keyboardShown = false;
            page->runJavaScript("window.fwKeyboard&&fwKeyboard.done()");
          }
          break;
        case vr::VREvent_ScrollSmooth:
          sinceInput.restart();
          if (panelPose.grabbing()) { panelPose.touch(); panelPose.push(event.data.scroll.ydelta); break; }
          wheelEvent(view, lastMouse, event.data.scroll.xdelta, event.data.scroll.ydelta, 240.0f);
          break;
        case vr::VREvent_ScrollDiscrete:
          sinceInput.restart();
          if (panelPose.grabbing()) { panelPose.touch(); panelPose.push(event.data.scroll.ydelta); break; }
          wheelEvent(view, lastMouse, event.data.scroll.xdelta, event.data.scroll.ydelta, 120.0f);
          break;
        default: break;
      }
    }
    panelPose.update(open);
    if (pixelsPending && (!panelPose.grabbing() || sinceRelayout.elapsed() > 150)) applyPixelsNow();
  });
  eventTimer.start();

  const int result = app.exec();
  if (shown) overlay->HideOverlay(handle);
  overlay->DestroyOverlay(handle);
  // SteamVR's client owns objects created on our Vulkan device; shut it down first.
  vr::VR_Shutdown();
  uploader.release();
  return result;
}

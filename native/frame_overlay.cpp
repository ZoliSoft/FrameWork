// FrameWork's independent OpenVR panel. Built on the Frame from its installed SDK.
// JSON lines on stdin: state, reply, toggle, hide, placement, stop
//   (test_* only with FRAMEWORK_OVERLAY_TEST_INPUT).
// JSON lines on stdout: ready, rpc, menu, shown, placement, log. No network listener or root privileges.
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
// A Control Bar docked across the window's top is as wide as the window, so the page (and the
// bar's texture) may be wider than any panel.
constexpr int kPageW = 2048;
constexpr float kMinWidth = 0.22f, kMaxWidth = 1.40f, kMinHeight = 0.20f, kMaxHeight = 1.40f;
constexpr float kMinRatio = 0.25f, kMaxRatio = 2.5f, kMinZoom = 0.6f, kMaxZoom = 2.0f;
// Free-standing panels keep a constant pixel density, so dragging an edge adds room rather
// than stretching: 1250 px per metre (600 px across the default 0.48 m).
constexpr float kDensity = 1250.0f;
// Attached panels render at Steam's own text scale (its window is 720 CSS px tall at any
// physical size), so the panel magnifies together with the Steam window.
constexpr float kAttachedPx = 1080.0f, kAttachedZoom = 1.5f;
constexpr float kPi = 3.14159265f;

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
// A surface may show only a horizontal band of the page (a detached Control Bar and the panel
// below it share one page): `offsetY` is where that band starts in the page.
struct MouseMap { int w = 600, h = 720, offsetY = 0; };
MouseMap gMainMap, gStripMap;
const MouseMap *gMap = &gMainMap;
QPoint viewPointOf(const vr::VREvent_Mouse_t &mouse, QSize size) {
  return QPoint(std::clamp(int(mouse.x), 0, size.width() - 1),
                std::clamp(gMap->offsetY + gMap->h - 1 - int(mouse.y), 0, size.height() - 1));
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
V3 column(const vr::HmdMatrix34_t &m, int c) { return {m.m[0][c], m.m[1][c], m.m[2][c]}; }
V3 apply(const vr::HmdMatrix34_t &m, V3 p) {
  return column(m, 0) * p.x + column(m, 1) * p.y + column(m, 2) * p.z + column(m, 3);
}
// Inverse of a rotation with per-axis scale. Steam's overlay coordinate transforms
// are scaled (metres per unit width), so a plain transpose would shrink the result.
V3 applyInverse(const vr::HmdMatrix34_t &m, V3 p) {
  const V3 d = p - column(m, 3);
  auto along = [&](int c) {
    const V3 axis = column(m, c);
    const float squared = dot(axis, axis);
    return squared > 1e-12f ? dot(axis, d) / squared : 0.0f;
  };
  return {along(0), along(1), along(2)};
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
  int side = 1;  // docked on the window's right (1) or left (-1)
  QJsonObject json() const {
    return {{"width", width}, {"height", height}, {"zoom", zoom}, {"right", right}, {"up", up},
            {"ahead", ahead}, {"attached", attached}, {"ratio", ratio}, {"side", side}};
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
    side = o.value("side").toInt(1) < 0 ? -1 : 1;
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
  struct Surface {
    int w = 0, h = 0, next = 0;
    bool written[2] = {false, false};
    VkImage images[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkDeviceMemory imageMemory[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    vr::VRVulkanTextureData_t textureData[2]{};
    vr::Texture_t textures[2]{};
  };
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
  // `slot` 0 is the panel, 1 the detached Control Bar: each surface needs images of its own,
  // because SteamVR does not draw one Vulkan image on two surfaces.
  bool upload(vr::IVROverlay *overlay, vr::VROverlayHandle_t handle, const uchar *rgba, int pw, int ph, int slot = 0) {
    Surface &t = surfaces[slot];
    if (!ready || pw < 1 || ph < 1 || pw > maxW || ph > maxH) return false;
    collect();
    if ((pw != t.w || ph != t.h) && !resizeImages(t, pw, ph)) { ready = false; return fail("image resize"); }
    std::memcpy(mapped, rgba, size_t(pw) * ph * 4);
    const int index = t.next;
    vkResetCommandBuffer(command, 0);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(command, &begin);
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
    vkEndCommandBuffer(command);
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1; submit.pCommandBuffers = &command;
    if (vkQueueSubmit(queue, 1, &submit, fence) != VK_SUCCESS) return false;
    const bool done = vkWaitForFences(device, 1, &fence, VK_TRUE, 1000000000ull) == VK_SUCCESS;
    vkResetFences(device, 1, &fence);
    if (!done) return false;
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
    data.m_nFormat = VK_FORMAT_R8G8B8A8_SRGB; data.m_nSampleCount = 1;
    t.textures[index] = {&data, vr::TextureType_Vulkan, vr::ColorSpace_Auto};
    const auto error = overlay->SetOverlayTexture(handle, &t.textures[index]);
    if (error != vr::VROverlayError_None) {
      std::fprintf(stderr, "SetOverlayTexture failed: %d; using raw uploads\n", int(error));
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
      imageInfo.imageType = VK_IMAGE_TYPE_2D; imageInfo.format = VK_FORMAT_R8G8B8A8_SRGB;
      imageInfo.extent = {uint32_t(pw), uint32_t(ph), 1}; imageInfo.mipLevels = 1; imageInfo.arrayLayers = 1;
      imageInfo.samples = VK_SAMPLE_COUNT_1_BIT; imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
      imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
      imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE; imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      if (vkCreateImage(device, &imageInfo, nullptr, &t.images[i]) != VK_SUCCESS) return false;
      vkGetImageMemoryRequirements(device, t.images[i], &requirements);
      if (!allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, t.imageMemory[i]) &&
          !allocate(requirements, 0, t.imageMemory[i])) return false;
      vkBindImageMemory(device, t.images[i], t.imageMemory[i], 0);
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
      for (Surface &t : surfaces) for (int i = 0; i < 2; ++i) {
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
    surfaces[0] = Surface{}; surfaces[1] = Surface{};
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
  Surface surfaces[2];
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

// ---- panel placement and controller grabs ----------------------------------------------
class PanelPose {
  // `axis`/`radius` describe the vertical cylinder SteamVR renders the window on
  // (radius 0: flat). `edge` is the rendered edge on the docked side at the window's
  // mid-height, `x` points away from the window along its surface there, and `y` is the
  // window's own up (it tilts with the window). `side`: +1 docks on the right, -1 on the left.
  struct SteamRect {
    V3 edge, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, axis;
    float height = 0, radius = 0;
    float span = 0;  // distance along the surface between the window's two rendered edges
    int side = 1;
    bool overBar = false;  // no window to measure: standing on Steam's taskbar instead
    vr::VROverlayHandle_t target = vr::k_ulOverlayHandleInvalid;
    vr::HmdVector2_t scale{};
    vr::HmdMatrix34_t reference{};
  };
 public:
  PanelPose(vr::IVROverlay *overlay, vr::VROverlayHandle_t handle) : overlay(overlay), handle(handle) {
    sinceTrack.start(); sinceMotion.start();
  }
  Placement placement;
  std::function<void()> resized;  // pixel size or zoom may have changed
  std::function<void()> changed;  // attached state changed (for the page)

  // The page is laid out for the size being dragged to; the surface shows the size last drawn.
  Pixels pixels() const {
    return pixelsFor(targetWidthMeters(), targetHeightMeters(), placement.zoom, attachedNow ? last.height : 0.0f);
  }
  float targetWidthMeters() const { return lagging ? targetW : width; }
  float targetHeightMeters() const { return lagging ? targetH : height; }
  // While a free edge is dragged (and until a frame drawn for the final size is up) the surface
  // follows the controller every frame, its top-left corner fixed; the owner shows the matching
  // part of a larger texture, so the content keeps its scale and nothing stretches or steps.
  bool sizing() const { return lagging; }
  // The largest size the texture now on the surface can show (0: no limit).
  void setShowLimit(float w, float h) {
    limitW = w; limitH = h; onCanvas = true;
    if (lagging) showSize(targetW, targetH);
  }
  void endSizing() {
    if (!lagging) return;
    limitW = limitH = 0; onCanvas = false;
    showSize(targetW, targetH);
    lagging = false;
  }
  bool attached() const { return attachedNow; }
  float widthMeters() const { return width; }
  // The docked window's width along its surface (0 when not docked beside a window).
  float windowSpan() const { return attachedNow && !last.overBar ? last.span : 0.0f; }
  float heightMeters() const { return height; }
  V3 localPoint(V3 p) const { return apply(current, p); }
  const vr::HmdMatrix34_t &transform() const { return current; }
  // Leaves the top `metres` of the page undrawn on this surface: a detached Control Bar is
  // shown on its own surface, and the rest of the panel must stay where it was.
  void setCrop(float metres) {
    if (std::abs(metres - cropTop) < 0.0002f) return;
    cropTop = metres;
    if (anchored) setTransform(current);
  }
  // Free placement at an explicit pose and size (a Control Bar that was just detached).
  void placeAt(const vr::HmdMatrix34_t &m, float w, float h) {
    captureGaze(); setAttached(false);
    width = w; height = h; placement.width = w; placement.height = h;
    overlay->SetOverlayWidthInMeters(handle, width);
    anchored = true;
    if (!setTransform(m)) std::fprintf(stderr, "Control Bar surface refused its position\n");
  }
  // Sends the current pose again. SteamVR can drop a pose given to a surface that has not
  // been shown yet, which left a freshly detached Control Bar at the room's origin.
  void reapply() { if (anchored) setTransform(current); }
  // New size around the same centre.
  void setDimensions(float w, float h) {
    if (std::abs(w - width) < 0.0002f && std::abs(h - height) < 0.0002f) return;
    keepRadius(width, w);
    width = w; height = h; placement.width = w; placement.height = h;
    overlay->SetOverlayWidthInMeters(handle, width);
  }
  // Where a Control Bar `w` x `h` metres sits just above the docked window: over its left end
  // (0), its middle (1) or its right end (2). False unless the panel is docked.
  bool aboveWindow(int place, float w, float h, vr::HmdMatrix34_t &pose, float &curvature) const {
    const SteamRect &r = last;
    if (!attachedNow || r.span < w * 0.5f) return false;
    const float s = float(r.side);
    // Distance from the measured edge, inward along the surface, to the bar's centre.
    const float fromRight = place == 2 ? w / 2 : place == 0 ? r.span - w / 2 : r.span / 2;
    const float inward = std::clamp(s > 0 ? fromRight : r.span - fromRight, w / 2, std::max(w / 2, r.span - w / 2));
    const V3 lift = r.y * (r.height / 2 + barGap + h / 2);
    if (r.radius > 0) {
      const V3 fromAxis = r.edge - r.axis;
      const float along = dot(fromAxis, r.y);
      const V3 out = unit(fromAxis - r.y * along);
      const float angle = -inward / r.radius;
      const V3 normal = out * std::cos(angle) + r.x * std::sin(angle);
      const V3 x = unit(r.x * std::cos(angle) - out * std::sin(angle)) * s;
      pose = fromAxes(x, r.y, cross(x, r.y), r.axis + r.y * along + normal * r.radius + lift);
      curvature = std::clamp(w / (2 * kPi * r.radius), 0.0f, 1.0f);
    } else {
      const V3 x = r.x * s;
      pose = fromAxes(x, r.y, cross(x, r.y), r.edge - r.x * inward + lift);
      curvature = 0;
    }
    return true;
  }
  // Holds a surface at a computed pose (a Control Bar docked above the window).
  void hold(const vr::HmdMatrix34_t &pose, float w, float h, float curvature) {
    const bool sized = std::abs(w - width) > 0.0002f || std::abs(h - height) > 0.0002f;
    width = w; height = h; placement.width = w; placement.height = h;
    if (sized) overlay->SetOverlayWidthInMeters(handle, width);
    if (std::abs(curvature - appliedCurvature) > 0.001f) { overlay->SetOverlayCurvature(handle, curvature); appliedCurvature = curvature; }
    bool same = anchored;
    for (int row = 0; row < 3 && same; ++row) for (int col = 0; col < 4; ++col)
      if (std::abs(pose.m[row][col] - current.m[row][col]) > 0.0004f) { same = false; break; }
    anchored = true;
    if (!same) setTransform(pose);
  }
  void flatten() { if (appliedCurvature != 0.0f) { overlay->SetOverlayCurvature(handle, 0.0f); appliedCurvature = 0.0f; } }
  V3 centre() const { return column(current, 3); }
  // Space left between the window and the docked panel, and between it and a bar docked above.
  void setGaps(float panelGap, float aboveGap) {
    panelGap = std::clamp(panelGap, 0.0f, 0.15f); aboveGap = std::clamp(aboveGap, 0.0f, 0.15f);
    if (std::abs(panelGap - gap) > 0.0001f) { gap = panelGap; targetDirty = true; }
    barGap = aboveGap;
  }
  // Page rows above the part of the page this surface shows (a docked panel whose Control Bar
  // has its own surface shows the page from below the bar, at the window's full height).
  void setRowOffset(int rows) { rowOffset = rows; }
  // Which edge of the active window the panel docks to.
  void setSide(int side) {
    side = side < 0 ? -1 : 1;
    placement.side = side;
    if (side != dockSide) { dockSide = side; targetDirty = true; }
  }
  void setTargets(std::vector<std::string> keys) {
    if (targetKeys != keys) { targetKeys = std::move(keys); targetDirty = true; }
  }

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
  // Snaps to the visible right edge of the selected Steam window, top-aligned and
  // as tall as its displayed body.
  bool attachToSteam() {
    SteamRect r;
    if (!steamRect(r)) return false;
    return layoutAttached(r);
  }
  bool layoutAttached(const SteamRect &r) {
    const float h = std::clamp(r.height, kMinHeight, kMaxHeight);
    const float w = std::clamp(placement.ratio * r.height, kMinWidth, kMaxWidth);
    const V3 lift = r.y * (r.height / 2 - h / 2);  // top-aligned (h == height unless clamped)
    const bool sizeChanged = !attachedNow || std::abs(width - w) > 0.0005f || std::abs(height - h) > 0.0005f;
    width = w; height = h;
    const float s = float(r.side);
    if (r.radius > 0) {
      // Continue Steam's cylinder: same axis and radius, starting one gap past its
      // rendered edge, curved like it so the top and bottom edges stay one arc.
      const V3 fromAxis = r.edge - r.axis;
      const float along = dot(fromAxis, r.y);
      const V3 out = unit(fromAxis - r.y * along);
      const float angle = (gap + w / 2) / r.radius;
      const V3 normal = out * std::cos(angle) + r.x * std::sin(angle);
      const V3 x = unit(r.x * std::cos(angle) - out * std::sin(angle)) * s;
      const V3 center = r.axis + r.y * along + normal * r.radius;
      current = fromAxes(x, r.y, cross(x, r.y), center + lift);
      const float curvature = std::clamp(w / (2 * kPi * r.radius), 0.0f, 1.0f);
      if (std::abs(curvature - appliedCurvature) > 0.001f) {
        overlay->SetOverlayCurvature(handle, curvature); appliedCurvature = curvature;
      }
    } else {
      // The measured edge is on the rendered surface, not SteamVR's flat reported plane.
      const V3 center = r.edge + r.x * (gap + w / 2);
      const V3 x = r.x * s;
      current = fromAxes(x, r.y, cross(x, r.y), center + lift);
      if (appliedCurvature != 0.0f) { overlay->SetOverlayCurvature(handle, 0.0f); appliedCurvature = 0.0f; }
    }
    setTransform(current);
    anchored = true;
    last = r;
    targetDirty = false;
    setAttached(true);
    if (sizeChanged) applySize();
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
  // `kind`: "move" (top bar), "resize" (corner: both directions when free, width when attached)
  // or "resizeX" (an end: the width only, the left end staying put).
  bool beginGrab(const QString &kind, vr::TrackedDeviceIndex_t device, QPoint point) {
    if (!anchored) return false;
    Mode next = kind == "move" ? Move : kind == "resizeX" ? ResizeX : Resize;
    // Attached, the height follows the Steam window: the corner changes only the width.
    if (attachedNow && next == Resize) next = ResizeX;
    device = pointerDevice(device);
    vr::TrackedDevicePose_t controller{};
    if (device == vr::k_unTrackedDeviceIndexInvalid || !pose(device, controller)) return false;
    if (next == Move && attachedNow) setAttach(false);  // moving it away detaches
    const Pixels px = pixels();
    hitLocal = {(point.x() + 0.5f) / px.w * width - width / 2,
                height / 2 - (point.y() - rowOffset + 0.5f) / px.h * height, 0};
    const V3 hitWorld = apply(current, hitLocal);
    hitInController = applyInverse(controller.mDeviceToAbsoluteTracking, hitWorld);
    grabDevice = device;
    mode = next;
    startWidth = targetWidthMeters(); startHeight = targetHeightMeters();
    topLeft = apply(current, {-width / 2, height / 2, 0});
    axisX = column(current, 0); axisY = column(current, 1);
    gripFromCorner = {hitLocal.x + width / 2, height / 2 - hitLocal.y, 0};
    sinceGrabEvent.start();
    return true;
  }
  bool grabbing() const { return mode != None; }
  bool moving() const { return mode == Move; }
  bool resizing() const { return mode == Resize || mode == ResizeX; }
  void touch() { sinceGrabEvent.restart(); }
  // Mouse-wheel while moving pushes the panel away or pulls it closer along the laser.
  void push(float ydelta) {
    const float distance = length(hitInController);
    if (mode != Move || distance < 0.01f) return;
    const float next = std::clamp(distance * (1.0f + ydelta * 0.08f), 0.3f, 3.0f);
    hitInController = hitInController * (next / distance);
  }
  void update(bool open) {
    // A frame for the final size never came (the page did not lay out again): take it anyway.
    if (mode == None && lagging && sinceGrabEvent.elapsed() > 2500) endSizing();
    if (mode == None) {
      // Reproject the measured edge from Steam's current pose every event frame. Full surface
      // scans are expensive and wait until movement settles or the source size changes.
      if (open && placement.attached) {
        bool needMeasure = !attachedNow || targetDirty;
        if (attachedNow && !targetDirty) {
          const int fast = followFast();
          if (fast < 0) needMeasure = true;
          if (fast > 0) sinceMotion.restart();
        }
        if (!needMeasure && sinceMotion.elapsed() > 500 && sinceTrack.elapsed() > 1000)
          needMeasure = true;
        if (!needMeasure) return;
        sinceTrack.restart();
        SteamRect r;
        if (steamRect(r) && (!attachedNow || targetDirty || length(r.edge - last.edge) > 0.003f ||
                             std::abs(r.height - last.height) > 0.003f || std::abs(r.radius - last.radius) > 0.01f ||
                             length(r.x - last.x) > 0.01f ||
                             length(r.y - last.y) > 0.01f || length(r.z - last.z) > 0.01f))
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
    // Docked on the left, the panel grows away from the window: leftwards.
    if (attachedNow && last.side < 0)
      w = std::clamp(startWidth - (dot(v, axisX) - gripFromCorner.x), kMinWidth, kMaxWidth);
    else w = std::clamp(dot(v, axisX) + (startWidth - gripFromCorner.x), kMinWidth, kMaxWidth);
    if (mode != ResizeX) h = std::clamp(-dot(v, axisY) + (startHeight - gripFromCorner.y), kMinHeight, kMaxHeight);
    if (attachedNow) {
      // Recompute the attached pose on every drag frame. Moving a free panel's
      // top-left corner here makes the panel snap back to Steam's edge on release.
      rememberRatio(w);
      layoutAttached(last);
      return;
    }
    // Free: the surface follows the controller now; the page is laid out again for it.
    if (!lagging || std::abs(w - targetW) > 0.0002f || std::abs(h - targetH) > 0.0002f) {
      targetW = w; targetH = h; lagging = true;
      // (Until the page is on its larger texture the surface keeps its size: the texture it
      // has would stretch.)
      if (onCanvas) showSize(w, h);
      if (resized) resized();
    }
  }
  bool endGrab() {
    if (mode == None) return false;
    if (lagging) sinceGrabEvent.restart();  // the last size's frame is still to come
    const bool moved = mode == Move;
    mode = None;
    if (moved && snaps) snapToWindow();
    return true;
  }
  // Released beside the active window, a moved panel docks to that side of it.
  bool snaps = false;
  bool snapToWindow() {
    const V3 at = column(current, 3);
    const int before = dockSide;
    int best = 0;
    float nearest = 0.35f;
    for (const int side : {1, -1}) {
      dockSide = side;
      SteamRect r;
      if (!steamRect(r)) continue;
      const float w = std::clamp(placement.ratio * r.height, kMinWidth, kMaxWidth);
      const float distance = length(r.edge + r.x * (gap + w / 2) - at);
      if (distance < nearest) { nearest = distance; best = side; }
    }
    dockSide = best ? best : before;
    targetDirty = true;
    if (!best) return false;
    placement.side = best;
    placement.attached = true;
    if (attachToSteam()) return true;
    placement.attached = false;
    return false;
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
  void zoom(float factor) { zoomTo(placement.zoom * factor); }
  // Settings "Text Size" S/M/L: a set magnification.
  void zoomTo(float value) {
    placement.zoom = std::clamp(value, kMinZoom, kMaxZoom);
    if (resized) resized();
  }
  float zoomLevel() const { return placement.zoom; }
  // Converts the current panel into saved values for the next open.
  void remember() {
    if (attachedNow) { rememberRatio(width); return; }
    placement.width = targetWidthMeters(); placement.height = targetHeightMeters();
    if (!anchored) return;
    const V3 d = column(current, 3) - anchorOrigin;
    placement.right = std::clamp(dot(d, anchorRight), -2.0f, 2.0f);
    placement.up = std::clamp(d.y, -2.0f, 2.0f);
    placement.ahead = std::clamp(dot(d, anchorForward), 0.3f, 3.0f);
  }

 private:
  enum Mode { None, Move, Resize, ResizeX };
  // The dragged size, within what the texture can show, around a fixed top-left corner.
  void showSize(float w, float h) {
    if (limitW > 0) w = std::min(w, limitW);
    if (limitH > 0) h = std::min(h, limitH);
    if (std::abs(w - width) < 0.0002f && std::abs(h - height) < 0.0002f) return;
    keepRadius(width, w);
    width = w; height = h;
    const V3 c = topLeft + axisX * (w / 2) - axisY * (h / 2);
    current.m[0][3] = c.x; current.m[1][3] = c.y; current.m[2][3] = c.z;
    if (anchored) setTransform(current);
    overlay->SetOverlayWidthInMeters(handle, width);
  }
  // SteamVR's curvature is a share of a full circle across the surface's width: a surface that
  // changes width keeps the same bend (radius) only if the share changes with it.
  void keepRadius(float from, float to) {
    if (appliedCurvature <= 0.0f || from <= 0.0f) return;
    appliedCurvature = std::clamp(appliedCurvature * to / from, 0.0f, 1.0f);
    overlay->SetOverlayCurvature(handle, appliedCurvature);
  }
  // SteamVR reports a flat transform for Dashboard surfaces even when it draws them
  // curved and changes their visible width. `edge` is the rendered right edge, not
  // the transform's nominal right-hand coordinate.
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
  // Steam's selected dashboard frame may be Steam, Desktop, or another app. Use
  // the first visible surface belonging to that frame, then measure its edge.
  // -1: source changed or unavailable; 0: unchanged; 1: panel moved this frame.
  int followFast() {
    if (last.target == vr::k_ulOverlayHandleInvalid || !overlay->IsOverlayVisible(last.target)) return -1;
    if (last.overBar) {
      // Steam re-places (and re-tilts) its taskbar each time it is summoned: measure afresh.
      vr::HmdVector2_t barScale{};
      vr::HmdMatrix34_t barReference{};
      vr::VROverlayHandle_t bar = vr::k_ulOverlayHandleInvalid;
      if (!taskbar(bar, barScale, barReference) || bar != last.target) return -1;
      for (int row = 0; row < 3; ++row) for (int col = 0; col < 4; ++col)
        if (std::abs(barReference.m[row][col] - last.reference.m[row][col]) > 0.0005f) return -1;
      return 0;
    }
    vr::HmdVector2_t scale{};
    if (overlay->GetOverlayMouseScale(last.target, &scale) != vr::VROverlayError_None ||
        std::abs(scale.v[0] - last.scale.v[0]) > 0.5f ||
        std::abs(scale.v[1] - last.scale.v[1]) > 0.5f) return -1;
    vr::HmdMatrix34_t reference{};
    if (overlay->GetTransformForOverlayCoordinates(last.target, vr::TrackingUniverseStanding,
          {{0.5f * scale.v[0], 0.5f * scale.v[1]}}, &reference) != vr::VROverlayError_None) return -1;
    const SteamRect r = moved(last, last.reference, reference);
    const bool changed = length(r.edge - last.edge) > 0.0005f ||
                         length(r.x - last.x) > 0.0005f || length(r.y - last.y) > 0.0005f;
    if (changed) layoutAttached(r);
    return changed ? 1 : 0;
  }
  // `from`, measured while its window's reference pose was `was`, carried to the pose `now`.
  static SteamRect moved(const SteamRect &from, const vr::HmdMatrix34_t &was, const vr::HmdMatrix34_t &now) {
    auto point = [&](V3 p) { return apply(now, applyInverse(was, p)); };
    auto axis = [&](V3 a) { return unit(apply(now, applyInverse(was, column(was, 3) + a)) - column(now, 3)); };
    SteamRect r = from;
    r.edge = point(from.edge); r.axis = point(from.axis);
    r.x = axis(from.x); r.y = axis(from.y); r.z = axis(from.z);
    r.reference = now;
    return r;
  }
  // Steam's taskbar, which stays in place under whatever the Frame is showing.
  bool taskbar(vr::VROverlayHandle_t &bar, vr::HmdVector2_t &scale, vr::HmdMatrix34_t &reference) {
    if (overlay->FindOverlay("valve.steam.gamepadui.bar", &bar) != vr::VROverlayError_None ||
        !overlay->IsOverlayVisible(bar)) return false;
    return overlay->GetOverlayMouseScale(bar, &scale) == vr::VROverlayError_None && scale.v[0] >= 1 && scale.v[1] >= 1 &&
        overlay->GetTransformForOverlayCoordinates(bar, vr::TrackingUniverseStanding,
            {{0.5f * scale.v[0], 0.5f * scale.v[1]}}, &reference) == vr::VROverlayError_None;
  }
  // The window to dock beside. During a PC stream there is no window on this Frame to measure,
  // only Steam's taskbar, which Steam re-places in front of the wearer each time it is summoned.
  // The panel then stands on the taskbar's end. (Docking beside where Steam's window last was
  // put the panel far off to the side, further each time the taskbar was summoned again.)
  bool steamRect(SteamRect &r) {
    if (measureWindow(r)) {
      reportTarget(measuredKey);
      return true;
    }
    vr::VROverlayHandle_t bar = vr::k_ulOverlayHandleInvalid;
    vr::HmdVector2_t barScale{};
    vr::HmdMatrix34_t barReference{};
    if (taskbar(bar, barScale, barReference) && overTaskbar(bar, barScale, barReference, r)) {
      reportTarget("valve.steam.gamepadui.bar (standing on the taskbar)");
      return true;
    }
    reportTarget("");
    return false;
  }
  // Upright, facing the way the taskbar faces, its bottom one gap above the taskbar's top edge
  // and its outer edge over the taskbar's end on the docked side; at the free panel's height.
  bool overTaskbar(vr::VROverlayHandle_t bar, vr::HmdVector2_t scale, const vr::HmdMatrix34_t &reference, SteamRect &r) {
    auto at = [&](float u, float v, V3 &p) {
      vr::HmdMatrix34_t m{};
      if (overlay->GetTransformForOverlayCoordinates(bar, vr::TrackingUniverseStanding,
            {{u * scale.v[0], v * scale.v[1]}}, &m) != vr::VROverlayError_None) return false;
      p = column(m, 3);
      return true;
    };
    const float s = float(dockSide);
    V3 left, right, topEnd;
    if (!at(0, 0.5f, left) || !at(1, 0.5f, right) || !at(s > 0 ? 1.0f : 0.0f, 1, topEnd)) return false;
    if (length(right - left) < 0.05f) return false;
    const V3 across = unit(right - left);
    V3 up = V3{0, 1, 0} - across * across.y;  // world up, square to the taskbar
    if (length(up) < 0.5f) return false;
    up = unit(up);
    const float h = std::clamp(placement.height, kMinHeight, kMaxHeight);
    const float w = std::clamp(placement.ratio * h, kMinWidth, kMaxWidth);
    r = SteamRect{};
    r.overBar = true; r.side = dockSide; r.height = h; r.radius = 0; r.span = 0;
    r.y = up; r.x = across * s; r.z = cross(across, up);
    // layoutAttached centres the panel at edge + x * (gap + w / 2).
    r.edge = topEnd - r.x * (gap + w) + up * (gap + h / 2);
    r.target = bar; r.scale = scale; r.reference = reference;
    return true;
  }
  bool measureWindow(SteamRect &r) {
    vr::VROverlayHandle_t target = vr::k_ulOverlayHandleInvalid;
    std::string key;
    for (const auto &candidate : targetKeys) {
      vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid;
      if (overlay->FindOverlay(candidate.c_str(), &handle) == vr::VROverlayError_None &&
          overlay->IsOverlayVisible(handle)) { target = handle; key = candidate; break; }
    }
    if (target == vr::k_ulOverlayHandleInvalid) {
      key = "valve.steam.gamepadui.main";
      if (overlay->FindOverlay(key.c_str(), &target) != vr::VROverlayError_None ||
          !overlay->IsOverlayVisible(target)) {
        // Streamed and desktop frames are not Steam pages, and Steam's key for them is not
        // an OpenVR surface. Dock beside the largest window-like surface on screen instead.
        target = largestVisibleWindow(key);
        if (target == vr::k_ulOverlayHandleInvalid) return false;
      }
    }
    measuredKey = key;
    vr::HmdVector2_t scale{};
    if (overlay->GetOverlayMouseScale(target, &scale) != vr::VROverlayError_None ||
        scale.v[0] < 1 || scale.v[1] < 1) return false;
    r.target = target; r.scale = scale;
    auto flat = [&](float u, float v, vr::HmdMatrix34_t &m) {
      return overlay->GetTransformForOverlayCoordinates(target, vr::TrackingUniverseStanding,
          {{u * scale.v[0], v * scale.v[1]}}, &m) == vr::VROverlayError_None;
    };
    vr::HmdMatrix34_t top{}, bottom{}, left{}, right{};
    if (!flat(0.5f, 0.5f, r.reference)) return false;
    if (!flat(1, 1, top) || !flat(1, 0, bottom) || !flat(0, 0.5f, left) || !flat(1, 0.5f, right)) return false;
    // Everything below is measured in the window's own frame, so a window tilted up or down
    // (or rolled) gets a panel tilted the same way.
    V3 vertical = column(top, 3) - column(bottom, 3);
    if (vertical.y < 0) vertical = vertical * -1.0f;  // the panel never hangs upside down
    r.height = length(vertical);
    const float windowWidth = length(column(right, 3) - column(left, 3));
    if (!(r.height > 0.05f && r.height < 5.0f && windowWidth > 0.05f)) return false;
    r.y = unit(vertical);
    auto level = [&](V3 v) { return v - r.y * dot(v, r.y); };  // the part of v across the window's up
    const V3 flatZ = unit(level(column(top, 2)));
    const V3 flatX = unit(cross(r.y, flatZ));
    if (!(length(flatX) > 0.5f && length(flatZ) > 0.5f)) return false;
    const float s = float(dockSide);
    r.side = dockSide;
    r.edge = column(s > 0 ? right : left, 3); r.x = flatX * s; r.z = flatZ;
    // GetTransformForOverlayCoordinates describes Steam's nominal flat plane. At a
    // small Dashboard size its edge coordinate can be well past the visible edge;
    // at a large size it can be inside the visible Dashboard. Find the last ray
    // which intersects the rendered surface instead of assuming u=0 or u=1 is the edge.
    const V3 flatLeft = column(left, 3), flatSpan = column(right, 3) - flatLeft;
    auto intersectFrom = [&](V3 from, vr::VROverlayIntersectionResults_t &result) {
      vr::VROverlayIntersectionParams_t params{};
      params.eOrigin = vr::TrackingUniverseStanding;
      from = from + flatZ * 1.0f;
      params.vSource = {{from.x, from.y, from.z}};
      params.vDirection = {{-flatZ.x, -flatZ.y, -flatZ.z}};
      return overlay->ComputeOverlayIntersection(target, &params, &result);
    };
    auto intersect = [&](float u, vr::VROverlayIntersectionResults_t &result) {
      return intersectFrom(flatLeft + flatSpan * u, result);
    };
    vr::VROverlayIntersectionResults_t edgeHit{}, middleHit{};
    if (!intersect(0.5f, middleHit)) return true;  // nominal plane only
    edgeHit = middleHit;
    float inside = 0.5f, outside = 0.5f;
    for (int i = 1; i <= 20; ++i) {
      const float u = 0.5f + s * i * 0.1f;
      vr::VROverlayIntersectionResults_t hit{};
      if (!intersect(u, hit)) { outside = u; break; }
      inside = u;
      edgeHit = hit;
    }
    if (outside != inside) {
      for (int i = 0; i < 12; ++i) {
        const float middle = (inside + outside) * 0.5f;
        vr::VROverlayIntersectionResults_t hit{};
        if (intersect(middle, hit)) { inside = middle; edgeHit = hit; }
        else outside = middle;
      }
    }
    auto point = [](const vr::VROverlayIntersectionResults_t &hit) {
      return V3{hit.vPoint.v[0], hit.vPoint.v[1], hit.vPoint.v[2]};
    };
    r.edge = point(edgeHit);
    // The opposite rendered edge, for the window's width along its surface.
    V3 otherEdge = column(s > 0 ? left : right, 3);
    {
      float in = 0.5f, out = 0.5f;
      vr::VROverlayIntersectionResults_t otherHit = middleHit;
      for (int i = 1; i <= 20; ++i) {
        const float u = 0.5f - s * i * 0.1f;
        vr::VROverlayIntersectionResults_t hit{};
        if (!intersect(u, hit)) { out = u; break; }
        in = u; otherHit = hit;
      }
      if (out != in) for (int i = 0; i < 10; ++i) {
        const float middle = (in + out) * 0.5f;
        vr::VROverlayIntersectionResults_t hit{};
        if (intersect(middle, hit)) { in = middle; otherHit = hit; } else out = middle;
      }
      otherEdge = point(otherHit);
    }
    r.span = length(level(otherEdge - r.edge));
    // Rendered top and bottom, just inside the edge. The flat transform understates
    // the rendered height, and Steam's floating footer sits below the window.
    {
      const float inward = s > 0 ? std::max(0.5f, inside - 0.01f) : std::min(0.5f, inside + 0.01f);
      const V3 base = flatLeft + flatSpan * inward;
      auto hitsAt = [&](float offset) {
        vr::VROverlayIntersectionResults_t result{};
        return intersectFrom(base + r.y * offset, result);
      };
      float bounds[2] = {0, 0};
      bool measured = true;
      for (int side = 0; side < 2; ++side) {
        const float sign = side == 0 ? 1.0f : -1.0f;
        float in = 0, out = 0;
        for (int i = 1; i <= 80; ++i) {
          const float offset = sign * i * 0.025f;
          if (!hitsAt(offset)) { out = offset; break; }
          in = offset;
        }
        if (out == 0) { measured = false; break; }  // never left the surface: keep nominal height
        for (int i = 0; i < 12; ++i) {
          const float middle = (in + out) * 0.5f;
          if (hitsAt(middle)) in = middle; else out = middle;
        }
        bounds[side] = in;
      }
      const float rendered = bounds[0] - bounds[1];
      if (measured && rendered > 0.05f && rendered < 5.0f) {
        r.height = rendered;
        // Move the edge point to the rendered mid-height.
        r.edge = r.edge + r.y * ((bounds[0] + bounds[1]) / 2 - dot(r.edge - base, r.y));
      }
    }
    // Fit the cylinder (its axis along the window's up) through the middle, three-quarter
    // and edge hits, working in the plane across that axis.
    vr::VROverlayIntersectionResults_t quarterHit{};
    if (std::abs(inside - 0.5f) > 0.1f && intersect((0.5f + inside) / 2, quarterHit)) {
      const V3 a = point(middleHit), b = point(quarterHit), c = r.edge;
      const float ax = dot(a, flatX), az = dot(a, flatZ), bx = dot(b, flatX), bz = dot(b, flatZ),
                  cx = dot(c, flatX), cz = dot(c, flatZ);
      const float d = 2 * (ax * (bz - cz) + bx * (cz - az) + cx * (az - bz));
      if (std::abs(d) > 1e-6f) {
        const float a2 = ax * ax + az * az, b2 = bx * bx + bz * bz, c2 = cx * cx + cz * cz;
        const float centreX = (a2 * (bz - cz) + b2 * (cz - az) + c2 * (az - bz)) / d;
        const float centreZ = (a2 * (cx - bx) + b2 * (ax - cx) + c2 * (bx - ax)) / d;
        const V3 axis = flatX * centreX + flatZ * centreZ + r.y * dot(c, r.y);
        const V3 out = c - axis;
        const float radius = length(out);
        const V3 tangent = unit(cross(r.y, unit(out)));
        // Concave toward the viewer, and curved enough to matter (< 20 m radius).
        if (radius > 0.3f && radius < 20.0f && dot(unit(out), flatZ) < 0) {
          r.axis = axis;
          r.radius = radius;
          r.x = dot(tangent, flatX * s) > 0 ? tangent : tangent * -1.0f;
          r.z = cross(r.x * s, r.y);
          const float between = std::clamp(dot(unit(out), unit(level(otherEdge - axis))), -1.0f, 1.0f);
          r.span = std::acos(between) * radius;
          return true;
        }
      }
    }
    // Flat (or unmeasurable) surface: face the same way as Steam's plane.
    const V3 surfaceZ = unit(level(V3{edgeHit.vNormal.v[0], edgeHit.vNormal.v[1], edgeHit.vNormal.v[2]}));
    if (dot(surfaceZ, flatZ) > 0.3f) {
      r.x = unit(cross(r.y, surfaceZ)) * s;
      r.z = cross(r.x * s, r.y);
    }
    return true;
  }
  // OpenVR has no call that lists surfaces, but handles are an index plus a small counter,
  // so nearby handles can be asked for their keys. Scanned at most every two seconds.
  vr::VROverlayHandle_t largestVisibleWindow(std::string &key) {
    if (sinceScan.isValid() && sinceScan.elapsed() < 2000) {
      if (scanned != vr::k_ulOverlayHandleInvalid && overlay->IsOverlayVisible(scanned)) { key = scannedKey; return scanned; }
      return vr::k_ulOverlayHandleInvalid;
    }
    sinceScan.start();
    scanned = vr::k_ulOverlayHandleInvalid; scannedKey.clear(); visibleKeys.clear();
    static const char *accessories[] = {"com.framework.", ".thumb", ".layer", "gamepadui.bar", "floatingfooter",
      "tooltip", "keyboard", "notifications", "volumelevel", "frame.menu", "system.pointer", "cursor", "toast",
      "XRService", "HeadsetView", "system."};
    float best = 0;
    for (uint64_t index = 0; index < 192; ++index)
      for (uint64_t counter = index; counter < index + 48; ++counter) {
        const vr::VROverlayHandle_t candidate = (counter << 32) | index;
        char name[vr::k_unVROverlayMaxKeyLength] = {};
        vr::EVROverlayError error = vr::VROverlayError_None;
        if (!overlay->GetOverlayKey(candidate, name, sizeof(name), &error) || error != vr::VROverlayError_None) continue;
        if (!overlay->IsOverlayVisible(candidate)) break;
        const std::string found(name);
        if (visibleKeys.size() < 600) visibleKeys += (visibleKeys.empty() ? "" : ", ") + found;
        if (std::any_of(std::begin(accessories), std::end(accessories),
                        [&](const char *part) { return found.find(part) != std::string::npos; })) break;
        float metres = 0;
        overlay->GetOverlayWidthInMeters(candidate, &metres);
        if (metres > best && metres >= 0.5f) { best = metres; scanned = candidate; scannedKey = found; }
        break;
      }
    key = scannedKey;
    return scanned;
  }
  // One line in the service log whenever the dock target changes, with what was on screen.
  void reportTarget(const std::string &key) {
    if (key == reportedKey) return;
    reportedKey = key;
    sendLine(QJsonObject{{"type", "log"}, {"text", QString::fromStdString(
        (key.empty() ? std::string("Dock found no window to attach to") : "Dock target: " + key) +
        (visibleKeys.empty() ? "" : " (visible: " + visibleKeys + ")"))}});
  }
  void setAttached(bool on) {
    if (!on && appliedCurvature != 0.0f) {
      overlay->SetOverlayCurvature(handle, 0.0f); appliedCurvature = 0.0f;
    }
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
    vr::HmdMatrix34_t shown = current;
    if (cropTop > 0) {
      const V3 centre = column(current, 3) - column(current, 1) * (cropTop / 2);
      shown.m[0][3] = centre.x; shown.m[1][3] = centre.y; shown.m[2][3] = centre.z;
    }
    return overlay->SetOverlayTransformAbsolute(handle, vr::TrackingUniverseStanding, &shown)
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
  std::vector<std::string> targetKeys;
  bool targetDirty = false;
  int dockSide = 1, rowOffset = 0;
  float gap = 0.03f, barGap = 0.03f;
  std::string measuredKey;
  vr::HmdMatrix34_t current = fromAxes({1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {});
  float width = 0.48f, height = 0.576f, startWidth = 0.48f, startHeight = 0.576f;
  // `lagging`: a free edge is (or was just) dragged and the surface still shows an earlier size;
  // `target*`: the size dragged to.
  bool lagging = false;
  float targetW = 0.48f, targetH = 0.576f, limitW = 0.0f, limitH = 0.0f;
  bool anchored = false, attachedNow = false;
  float appliedCurvature = -1.0f, cropTop = 0.0f;
  bool onCanvas = false;
  SteamRect last;
  V3 anchorOrigin, anchorForward{0, 0, -1}, anchorRight{1, 0, 0};
  Mode mode = None;
  vr::TrackedDeviceIndex_t grabDevice = vr::k_unTrackedDeviceIndexInvalid;
  V3 hitLocal, hitInController, topLeft, axisX, axisY, gripFromCorner;
  QElapsedTimer sinceGrabEvent, sinceTrack, sinceMotion, sinceScan;
  vr::VROverlayHandle_t scanned = vr::k_ulOverlayHandleInvalid;
  std::string scannedKey, visibleKeys, reportedKey;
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
  panelPose.snaps = true;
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
  // A second surface that can show the Control Bar on its own. Without it the bar simply
  // stays on the panel.
  vr::VROverlayHandle_t stripHandle = vr::k_ulOverlayHandleInvalid;
  if (overlay->CreateOverlay(testMode() ? "com.framework.bar.test" : "com.framework.bar",
                             "FrameWork Control Bar", &stripHandle) == vr::VROverlayError_None) {
    overlay->SetOverlayInputMethod(stripHandle, vr::VROverlayInputMethod_Mouse);
    overlay->SetOverlayFlag(stripHandle, vr::VROverlayFlags_VisibleInDashboard, true);
    overlay->SetOverlayFlag(stripHandle, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, true);
  } else {
    stripHandle = vr::k_ulOverlayHandleInvalid;
  }
  PanelPose stripPose(overlay, stripHandle);
  stripPose.placement.up = 0.25f;
  // `split*`: page rows (pixels) where the bar ends and the panel body begins, reported by
  // the page. `splitActive`: the two surfaces currently show separate bands of the page.
  bool stripDetached = false, stripShown = false, stripNeedsPlace = false, splitActive = false, sparsePage = false;
  int splitStrip = 0, splitBody = 0;
  // Where a detached bar is docked above the window: -1 free, 0 left, 1 middle, 2 right, or
  // 3 across the window's whole width.
  int stripDock = -1;
  // A detached bar's own width in metres (its end is dragged); 0 keeps the panel's width.
  float stripWidth = 0.0f;
  // `stripPagePx`: the bar's width in page pixels when it is narrower than the page, else 0.
  // `stripFraction`: that width as a part of the page, for the page.
  int stripPagePx = 0;
  double stripFraction = 1.0;
  // Where the bar was before it went back onto the panel, so detaching it again returns it
  // there: its pose this session (`lastStripPose`), else its saved place; and its dock.
  vr::HmdMatrix34_t lastStripPose{};
  bool haveLastStrip = false, stripSaved = false;
  int lastStripDock = -1;
  bool pushPanelStateLater = false;
  // `pagePanelW`: the panel's width in page pixels when the page is wider than the panel (a bar
  // across the window), else 0. `panelFraction`: that width as a part of the page, for the page.
  int pagePanelW = 0;
  double panelFraction = 1.0;
  // After the page is resized or zoomed, the bar/panel split it reported is stale until it
  // reports again; frames wait briefly for that so the panel never shows a misplaced band.
  bool awaitLayout = false;
  QElapsedTimer sinceResize; sinceResize.start();
  VulkanUploader uploader;
  uploader.init(kPageW, kTexH);
  QByteArray previousStripHash;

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
  struct LaidOut { int w, h; float wm, hm; };
  std::vector<LaidOut> laidOut;
  // While a surface is resized it shows part of a larger texture: its size (pixels) and the
  // page's pixels per metre in it. w == 0: the surface shows its exact texture as usual.
  struct SizingTexture { int w = 0, h = 0; float d = 0; };
  SizingTexture panelTex, barTex;
  // A detached bar's own width in page pixels (the panel being `panelPx` wide), or 0 when it
  // simply takes the page's width.
  auto barColumns = [&](int panelPx) {
    if (!stripDetached || stripDock == 3 || stripWidth <= 0 || panelPose.targetWidthMeters() <= 0) return 0;
    return std::max(120, int(std::lround(panelPx * stripWidth / panelPose.targetWidthMeters())));
  };
  // The bar's part of a page `pageW` wide, for the next upload and for the page's layout.
  auto updateBarColumns = [&](int panelPx, int pageW) {
    const int cols = barColumns(panelPx);
    stripPagePx = cols > 0 && cols < pageW - 4 ? cols : 0;
    const double barFraction = stripPagePx > 0 ? double(stripPagePx) / pageW : 1.0;
    if (std::abs(barFraction - stripFraction) > 0.0005) { stripFraction = barFraction; pushPanelStateLater = true; }
  };
  auto applyPixelsNow = [&]() {
    pixelsPending = false; sinceRelayout.restart();
    Pixels px = panelPose.pixels();
    // Docked with the Control Bar on its own surface, the panel keeps the window's full height:
    // the page grows by the rows the bar takes, and the panel shows the page from below them.
    if (stripDetached && splitBody > 0 && panelPose.attached()) px.h = std::min(kTexH, px.h + splitBody);
    // A bar docked across the window is as wide as the window: the page widens to it and the
    // panel shows only its own width, from the left of the page.
    // A detached bar with a width of its own does the same when wider than the panel, and
    // when narrower shows only its own width of the page, from the left.
    // While the bar's end is dragged the page is laid out once, as wide as the bar may grow,
    // and each step only changes how much of it the bar shows: no re-layout per step.
    int pageW = px.w;
    const float span = panelPose.windowSpan();
    if (stripDetached && stripDock == 3 && span > 0 && panelPose.widthMeters() > 0) {
      pageW = std::clamp(int(std::lround(px.w * span / panelPose.widthMeters())), px.w, kPageW);
      // The window's measured width wavers by a few pixels; don't re-lay the page out for that.
      if (view.width() > px.w && std::abs(pageW - view.width()) <= 8) pageW = view.width();
    } else if (stripDetached && stripPose.resizing() && panelPose.widthMeters() > 0) {
      pageW = std::clamp(int(std::lround(px.w * kMaxWidth / panelPose.widthMeters())), px.w, kPageW);
    } else {
      pageW = std::clamp(std::max(px.w, barColumns(px.w)), px.w, kPageW);
    }
    pagePanelW = pageW > px.w ? px.w : 0;
    const double fraction = pageW > px.w ? double(px.w) / pageW : 1.0;
    if (std::abs(fraction - panelFraction) > 0.0005) { panelFraction = fraction; pushPanelStateLater = true; }
    updateBarColumns(px.w, pageW);
    // What each laid-out size is in metres, for the surface to take when its frame is shown.
    laidOut.push_back({px.w, px.h, panelPose.targetWidthMeters(), panelPose.targetHeightMeters()});
    if (laidOut.size() > 16) laidOut.erase(laidOut.begin());
    bool relayout = false;
    if (pageW != view.width() || px.h != view.height()) {
      view.resize(pageW, px.h);
      previousImageHash.clear();
      sinceInput.restart();  // refresh quickly while the shape changes
      relayout = true;
    }
    if (std::abs(view.zoomFactor() - px.zoom) > 0.001) { view.setZoomFactor(px.zoom); previousImageHash.clear(); relayout = true; }
    if (relayout && stripDetached) {
      awaitLayout = true; sinceResize.restart();
      page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.relayout&&FrameWorkUI.relayout()");
    }
  };
  auto applyPixels = [&]() {
    pixelsPending = true;
    if (!(panelPose.grabbing() || stripPose.resizing()) || sinceRelayout.elapsed() > 60) applyPixelsNow();
  };
  // Page pixels per metre in a frame `panelW` x `ph` (from the size it was laid out for).
  auto drawnDensity = [&](int panelW, int ph) -> float {
    for (auto it = laidOut.rbegin(); it != laidOut.rend(); ++it)
      if (it->w == panelW && it->h == ph && it->wm > 0) return panelW / it->wm;
    return panelPose.widthMeters() > 0 ? panelW / panelPose.widthMeters() : kDensity;
  };
  // While a surface is resized: the part of its texture that matches its size right now, set
  // every frame so the edge follows the controller while the page catches up.
  auto applySizingBounds = [&]() {
    if (panelPose.sizing() && panelTex.w > 0) {
      const float top = splitActive ? float(splitBody) / panelTex.h : 0.0f;
      const vr::VRTextureBounds_t b{0.0f, top, std::min(1.0f, panelPose.widthMeters() * panelTex.d / panelTex.w),
                                    std::min(1.0f, panelPose.heightMeters() * panelTex.d / panelTex.h)};
      overlay->SetOverlayTextureBounds(handle, &b);
    }
    if (stripPose.sizing() && barTex.w > 0 && splitActive) {
      const vr::VRTextureBounds_t b{0.0f, 0.0f, std::min(1.0f, stripPose.widthMeters() * barTex.d / barTex.w), 1.0f};
      overlay->SetOverlayTextureBounds(stripHandle, &b);
    }
  };
  // Matches both surfaces to the texture now on screen: which band of the page each shows,
  // its mouse space, and where the panel body sits once the bar has its own surface.
  auto applySplit = [&](int pw, int ph) {
    const bool split = stripDetached && stripHandle != vr::k_ulOverlayHandleInvalid &&
        splitStrip > 8 && splitBody >= splitStrip && splitBody < ph - 32;
    const float top = split ? float(splitBody) / ph : 0.0f;
    const bool panelSizing = panelPose.sizing() && panelTex.w > 0;
    const vr::VRTextureBounds_t mainBounds{0.0f, top, 1.0f, 1.0f};
    if (!panelSizing) overlay->SetOverlayTextureBounds(handle, &mainBounds);
    // `fill`: the page already has the extra rows (see applyPixelsNow), so what shows below the
    // bar is the panel's whole height. Otherwise the panel is simply shorter by the bar's rows.
    const bool fill = split && panelPose.attached() && ph > panelPose.pixels().h;
    const int rows = fill ? ph - splitBody : ph;  // page rows across the panel's height in metres
    const int panelW = pagePanelW > 0 && pagePanelW < pw ? pagePanelW : pw;
    const float density = drawnDensity(panelW, ph);  // page pixels per metre in this frame
    panelPose.setCrop(!split || fill ? 0.0f : panelSizing ? splitBody / density : panelPose.heightMeters() * top);
    panelPose.setRowOffset(fill ? splitBody : 0);
    // SteamVR reports laser positions across the whole texture even when only the part below
    // the bar is shown, so the mouse space is always the panel's whole texture: the full page,
    // or its left part when the page is wider for a bar across the window.
    const MouseMap mainMap = panelSizing ? MouseMap{panelTex.w, panelTex.h, 0} : MouseMap{panelW, ph, 0};
    if (mainMap.w != gMainMap.w || mainMap.h != gMainMap.h) {
      const vr::HmdVector2_t scale = {{float(mainMap.w), float(mainMap.h)}};
      overlay->SetOverlayMouseScale(handle, &scale);
    }
    gMainMap = mainMap;
    if (split) {
      // The bar's own columns of the page: all of it, or its own narrower width.
      const int barCols = stripPagePx > 0 && stripPagePx < pw ? stripPagePx : pw;
      // The bar's size comes from the page's pixels, never from the panel's size of the moment,
      // so resizing either surface leaves the other alone.
      (void)rows;
      const float barHeight = splitStrip / density;
      const float barWidth = barCols / density;
      if (stripNeedsPlace && haveLastStrip) {
        // Detached again: back where it was before it went onto the panel.
        stripPose.placeAt(lastStripPose, barWidth, barHeight);
        stripNeedsPlace = false;
      } else if (stripNeedsPlace) {
        // First detach: leave the bar exactly where it was, on top of the panel.
        vr::HmdMatrix34_t pose = panelPose.transform();
        // A docked panel then grows to the window's full height, so the bar goes just above it.
        const V3 centre = panelPose.attached()
            ? panelPose.localPoint({0, panelPose.heightMeters() / 2 + 0.012f + barHeight / 2, 0})
            : panelPose.localPoint({0, panelPose.heightMeters() / 2 - barHeight / 2, 0});
        pose.m[0][3] = centre.x; pose.m[1][3] = centre.y; pose.m[2][3] = centre.z;
        stripPose.placeAt(pose, barWidth, barHeight);
        stripNeedsPlace = false;
        sendLine(QJsonObject{{"type", "log"}, {"text", QString("Control Bar detached at %1 %2 %3, %4 x %5 m")
            .arg(centre.x, 0, 'f', 2).arg(centre.y, 0, 'f', 2).arg(centre.z, 0, 'f', 2)
            .arg(barWidth, 0, 'f', 2).arg(barHeight, 0, 'f', 3)}});
      } else if (!stripPose.sizing()) {
        // (While its end is dragged the bar follows the controller instead.)
        stripPose.setDimensions(barWidth, barHeight);
      }
      const int mapCols = stripPose.sizing() && barTex.w > 0 ? barTex.w : barCols;
      if (gStripMap.w != mapCols || gStripMap.h != splitStrip) {
        const vr::HmdVector2_t scale = {{float(mapCols), float(splitStrip)}};
        overlay->SetOverlayMouseScale(stripHandle, &scale);
      }
      gStripMap = {mapCols, splitStrip, 0};
    }
    splitActive = split;
    applySizingBounds();
    applyPixels();  // the page height depends on whether the bar has left the panel
  };
  { const vr::VRTextureBounds_t full{0.0f, 0.0f, 1.0f, 1.0f}; overlay->SetOverlayTextureBounds(handle, &full); }
  auto pushPanelState = [&]() {
    page->runJavaScript("window.frameworkPanel&&frameworkPanel.setState&&frameworkPanel.setState(" +
        jsValue(QJsonObject{{"attached", panelPose.attached()}, {"stripDetached", stripDetached},
                            {"stripDock", stripDock}, {"panelFraction", panelFraction},
                            {"stripFraction", stripFraction}, {"stripSized", stripWidth > 0},
                            {"zoom", double(panelPose.zoomLevel())}}) + ")");
  };
  panelPose.resized = applyPixels;
  // Dragging the detached bar's end: the page is laid out again for its new width.
  stripPose.resized = [&]() {
    if (!stripPose.resizing()) return;
    const bool first = stripWidth <= 0;
    stripWidth = std::clamp(stripPose.targetWidthMeters(), kMinWidth, kMaxWidth);
    if (first) pushPanelStateLater = true;  // Settings: the bar now has a width of its own
    // The first step widens the page (once); every step shows the bar's new part of it at once.
    const Pixels px = panelPose.pixels();
    if (view.width() < std::clamp(int(std::lround(px.w * kMaxWidth / std::max(0.01f, panelPose.targetWidthMeters()))), px.w, kPageW))
      applyPixels();
    updateBarColumns(px.w, view.width());
    sinceInput.restart();
  };
  panelPose.changed = pushPanelState;
  auto savePlacement = [&]() {
    panelPose.remember();
    if (splitActive) stripPose.remember();
    QJsonObject saved = panelPose.placement.json();
    saved.insert("strip", QJsonObject{{"detached", stripDetached}, {"right", stripPose.placement.right},
                                      {"up", stripPose.placement.up}, {"ahead", stripPose.placement.ahead},
                                      {"dock", stripDock}, {"width", stripWidth},
                                      {"lastDock", stripDetached ? stripDock : lastStripDock},
                                      {"placed", stripSaved || splitActive}});
    sendLine(QJsonObject{{"type", "placement"}, {"placement", saved}});
  };
  auto loadStrip = [&](const QJsonObject &saved) {
    const QJsonObject bar = saved.value("strip").toObject();
    if (!Placement::finiteIn(bar.value("right"), -2, 2) || !Placement::finiteIn(bar.value("up"), -2, 2) ||
        !Placement::finiteIn(bar.value("ahead"), 0.3, 3)) return;
    stripPose.placement.right = float(bar.value("right").toDouble());
    stripPose.placement.up = float(bar.value("up").toDouble());
    stripPose.placement.ahead = float(bar.value("ahead").toDouble());
    stripDetached = bar.value("detached").toBool(false) && stripHandle != vr::k_ulOverlayHandleInvalid;
    stripDock = std::clamp(bar.value("dock").toInt(-1), -1, 3);
    stripWidth = Placement::finiteIn(bar.value("width"), kMinWidth, kMaxWidth) ? float(bar.value("width").toDouble()) : 0.0f;
    lastStripDock = std::clamp(bar.value("lastDock").toInt(stripDock), -1, 3);
    stripSaved = bar.value("placed").toBool(false) || stripDetached;  // it has had a place of its own
    stripNeedsPlace = false;
  };
  auto hideStrip = [&]() {
    if (stripShown) { overlay->HideOverlay(stripHandle); stripShown = false; previousStripHash.clear(); }
  };
  auto endGrabs = [&]() {
    const bool stripMoved = stripPose.moving(), stripResized = stripPose.resizing();
    const bool a = panelPose.endGrab(), b = stripPose.endGrab();
    if (stripResized) {
      stripWidth = std::clamp(stripPose.targetWidthMeters(), kMinWidth, kMaxWidth);
      applyPixelsNow();
    }
    if (b && stripMoved) {
      // Released just above the docked window's left end, middle or right end, the bar docks
      // there and follows the window; released anywhere else it stays where it was put. A bar
      // across the window stays across it when dropped back over the middle.
      const bool across = stripDock == 3;
      stripDock = -1;
      float nearest = 0.18f;
      for (int place : {0, across ? 3 : 1, 2}) {
        vr::HmdMatrix34_t pose{}; float curvature = 0;
        if (!panelPose.aboveWindow(place, stripPose.widthMeters(), stripPose.heightMeters(), pose, curvature)) break;
        const float distance = length(column(pose, 3) - stripPose.centre());
        if (distance < nearest) { nearest = distance; stripDock = place; }
      }
      if (stripDock < 0) stripPose.flatten();
      pushPanelStateLater = true;
    }
    return a || b;
  };
  bool keyboardShown = false;
  QString keyboardField;
  uint64_t keyboardGeneration = 0;
  int keyboardTraceCount = 0;
  QString lastKeyboardText;
  QElapsedTimer keyboardOpened;
  auto jsString = [](const QString &text) {
    const QByteArray json = QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1, json.size() - 2));
  };
  auto keyboardText = [&](bool finished) {
    char buffer[512] = {};
    overlay->GetKeyboardText(buffer, sizeof(buffer));
    const QString value = QString::fromUtf8(buffer);
    // Buffered keyboards can change without a per-key overlay event. Also avoid applying a
    // transient empty buffer immediately after opening an existing, nonempty field.
    const bool initialEmpty = value.isEmpty() && !lastKeyboardText.isEmpty() &&
        keyboardOpened.isValid() && keyboardOpened.elapsed() < 250;
    if ((finished || !initialEmpty) && value != lastKeyboardText) {
      lastKeyboardText = value;
      page->runJavaScript("window.fwKeyboard&&fwKeyboard.text(" + jsString(value) + ")",
                          [](const QVariant &result) {
        if (!result.toBool()) std::fprintf(stderr, "SteamVR keyboard field is no longer available\n");
      });
    }
    if (finished) {
      keyboardShown = false;
      keyboardField.clear();
      page->runJavaScript("window.fwKeyboard&&fwKeyboard.done()");
    }
  };
  auto keyboardEvent = [&](const vr::VREvent_t &event, bool global) {
    switch (event.eventType) {
      case vr::VREvent_KeyboardCharInput:
      case vr::VREvent_KeyboardDone:
      case vr::VREvent_KeyboardClosed:
      case vr::VREvent_KeyboardClosed_Global: break;
      default: return;
    }
    if (keyboardTraceCount < 24) {
      ++keyboardTraceCount;
      std::fprintf(stderr, "FrameWork keyboard event type=%u queue=%s owner=%llu self=%llu token=%llu current=%llu shown=%d\n",
                   event.eventType, global ? "global" : "overlay",
                   static_cast<unsigned long long>(event.data.keyboard.overlayHandle),
                   static_cast<unsigned long long>(handle),
                   static_cast<unsigned long long>(event.data.keyboard.uUserValue),
                   static_cast<unsigned long long>(keyboardGeneration), keyboardShown);
    }
    if (!open || !keyboardShown || (global && event.data.keyboard.overlayHandle != handle) ||
        (event.data.keyboard.uUserValue && event.data.keyboard.uUserValue != keyboardGeneration)) return;
    switch (event.eventType) {
      case vr::VREvent_KeyboardCharInput: keyboardText(false); break;
      case vr::VREvent_KeyboardDone: keyboardText(true); break;
      case vr::VREvent_KeyboardClosed:
      case vr::VREvent_KeyboardClosed_Global:
        keyboardShown = false;
        keyboardField.clear();
        page->runJavaScript("window.fwKeyboard&&fwKeyboard.done()");
        break;
      default: break;
    }
  };
  auto setOpen = [&](bool next) {
    if (next && !open) {
      panelPose.placeFromSaved();
      if (stripDetached && !stripNeedsPlace) stripPose.placeFromSaved();
      sinceInput.restart();
    }
    if (!next && endGrabs()) savePlacement();
    open = next;
    if (!open) hideStrip();
    if (!open && keyboardShown) { overlay->HideKeyboard(); keyboardShown = false; keyboardField.clear(); }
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
      if (action == "layout") {
        // What the page looks like now; the next upload applies it to the surfaces.
        sparsePage = object.value("sparse").toBool();
        splitStrip = std::clamp(object.value("strip").toInt(), 0, kTexH);
        splitBody = std::clamp(object.value("body").toInt(), 0, kTexH);
        awaitLayout = false;
        previousImageHash.clear(); sinceInput.restart();
      } else if (action == "strip") {
        const bool on = object.value("on").toBool() && stripHandle != vr::k_ulOverlayHandleInvalid;
        if (on != stripDetached) {
          if (!on && splitActive) {
            lastStripPose = stripPose.transform(); haveLastStrip = stripSaved = true; lastStripDock = stripDock;
          }
          stripDetached = on; stripNeedsPlace = on; if (!on) stripDock = -1;
          if (on) {
            // Back where it was before it went onto the panel: this session's pose, else its
            // saved place; docked again if it was docked.
            stripDock = lastStripDock;
            if (!haveLastStrip && stripSaved) { stripNeedsPlace = false; stripPose.placeFromSaved(); }
          }
          if (!on) { stripPose.endGrab(); hideStrip(); }
          previousImageHash.clear(); sinceInput.restart();
          pushPanelState(); savePlacement();
        }
      } else if (action == "stripPlace") {
        // Settings: dock the bar above the window's left end (0), middle (1), right end (2) or
        // across its whole width (3), or leave it free (-1). Docking takes it off the panel first.
        const int place = std::clamp(object.value("place").toInt(-1), -1, 3);
        if (stripHandle == vr::k_ulOverlayHandleInvalid) return;
        if (!stripDetached) { stripDetached = true; stripNeedsPlace = true; }
        stripDock = place;
        stripWidth = 0.0f;  // a width chosen in Settings replaces one dragged by hand
        applyPixels();
        if (place < 0) stripPose.flatten();
        previousImageHash.clear(); sinceInput.restart();
        pushPanelState(); savePlacement();
      } else if (action == "grab" && leftDown && object.value("mode").toString() == "strip") {
        if (splitActive) {
          const Pixels px = stripPose.pixels();
          stripPose.beginGrab("move", lastPointer,
              QPoint(int(double(lastMouse.x()) * px.w / std::max(1, gStripMap.w)),
                     int(double(lastMouse.y()) * px.h / std::max(1, gStripMap.h))));
        }
      } else if (action == "grab" && leftDown && object.value("mode").toString() == "stripResize") {
        // The detached bar's end: its width alone (a bar across the window keeps the window's).
        if (splitActive && stripDock != 3) {
          const Pixels px = stripPose.pixels();
          stripPose.beginGrab("resizeX", lastPointer,
              QPoint(int(double(lastMouse.x()) * px.w / std::max(1, gStripMap.w)),
                     int(double(lastMouse.y()) * px.h / std::max(1, gStripMap.h))));
        }
      } else if (action == "grab" && leftDown) {
        panelPose.beginGrab(object.value("mode").toString(), lastPointer, lastMouse);
      } else if (action == "scale") {
        const double factor = object.value("factor").toDouble();
        if (factor >= 0.5 && factor <= 2.0) { panelPose.scale(float(factor)); savePlacement(); }
      } else if (action == "keyboard") {
        // The SteamOS/SteamVR system keyboard, shown for this overlay; text comes back as events.
        const QString field = object.value("id").toString();
        if (field.isEmpty() || field.size() > 240) return;
        const QByteArray text = object.value("text").toString().left(100).toUtf8();
        const QByteArray description = object.value("description").toString().left(60).toUtf8();
        const int max = std::clamp(object.value("max").toInt(100), 1, 100);
        if (testMode()) {
          sendLine(QJsonObject{{"type", "keyboard"}, {"text", QString::fromUtf8(text)},
                               {"description", QString::fromUtf8(description)}});
          return;
        }
        if (keyboardShown && field == keyboardField) {
          std::fprintf(stderr, "FrameWork keyboard reused for current field\n");
          return;
        }
        if (keyboardShown) { overlay->HideKeyboard(); keyboardShown = false; }
        ++keyboardGeneration;
        const vr::EVROverlayError error = overlay->ShowKeyboardForOverlay(
            handle, vr::k_EGamepadTextInputModeNormal, vr::k_EGamepadTextInputLineModeSingleLine,
            0,
            description.constData(), uint32_t(max), text.constData(), keyboardGeneration);
        keyboardShown = error == vr::VROverlayError_None;
        keyboardTraceCount = 0;
        std::fprintf(stderr, "FrameWork keyboard opened result=%d token=%llu\n", int(error),
                     static_cast<unsigned long long>(keyboardGeneration));
        if (keyboardShown) {
          keyboardField = field;
          lastKeyboardText = QString::fromUtf8(text);
          keyboardOpened.restart();
          page->runJavaScript("window.fwKeyboard&&fwKeyboard.sync(" + jsString(lastKeyboardText) + ")");
        }
        if (!keyboardShown) std::fprintf(stderr, "ShowKeyboardForOverlay failed: %d\n", int(error));
      } else if (action == "zoom") {
        const double factor = object.value("factor").toDouble();
        if (factor >= 0.5 && factor <= 2.0) { panelPose.zoom(float(factor)); savePlacement(); pushPanelState(); }
      } else if (action == "zoomTo") {
        const double value = object.value("value").toDouble();
        if (value >= kMinZoom && value <= kMaxZoom) { panelPose.zoomTo(float(value)); savePlacement(); pushPanelState(); }
      } else if (action == "attach") {
        panelPose.setAttach(object.value("on").toBool());
        pushPanelState();
        savePlacement();
      } else if (action == "reset") {
        panelPose.placement = Placement{};
        stripWidth = 0.0f;
        if (stripDetached) { stripDetached = false; stripDock = -1; hideStrip(); previousImageHash.clear(); pushPanelState(); }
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

  auto setTargetKeys = [&](const QJsonValue &value) {
    std::vector<std::string> keys;
    const QJsonArray input = value.toArray();
    for (const QJsonValue &item : input) {
      if (keys.size() >= 8) break;
      const QByteArray bytes = item.toString().toUtf8();
      if (bytes.isEmpty() || bytes.size() > 200) continue;
      const bool valid = std::all_of(bytes.begin(), bytes.end(), [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
               (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
      });
      if (valid) keys.emplace_back(bytes.constData(), bytes.size());
    }
    panelPose.setTargets(std::move(keys));
  };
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
        setTargetKeys(object.value("state").toObject().value("active_window_keys"));
        const QJsonObject dockConfig = object.value("state").toObject().value("config").toObject()
            .value("modules").toObject().value("dock_folders").toObject();
        // Gaps are saved in centimetres.
        panelPose.setGaps(float(dockConfig.value("dock_gap").toDouble(3.0)) / 100.0f,
                          float(dockConfig.value("bar_gap").toDouble(3.0)) / 100.0f);
        page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.receiveState(" +
                            jsValue(object.value("state")) + ");");
      } else if (type == "target") {
        setTargetKeys(object.value("keys"));
      } else if (type == "reply") {
        page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.receive(" +
                            QString::number(object.value("id").toInt()) + "," +
                            jsValue(object.value("reply")) + ");");
      } else if (type == "placement") {
        const QJsonObject saved = object.value("placement").toObject();
        if (panelPose.placement.load(saved)) {
          panelPose.setSide(panelPose.placement.side);
          loadStrip(saved);
          if (loaded) pushPanelState();
          if (!open) panelPose.placeFromSaved();
        }
      } else if (type == "attach") {
        if (panelPose.setAttach(object.value("attached").toBool())) {
          savePlacement();
          pushPanelState();
        }
      } else if (type == "toggle" && loaded) {
        page->runJavaScript("window.FrameWorkUI?FrameWorkUI.toggleMenu():false",
            [&](const QVariant &result) { setOpen(result.toBool()); });
      } else if (type == "hide") {
        if (open) page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.toggleMenu()");
        setOpen(false);
      } else if (type == "test_click" && testMode()) {
        const vr::VREvent_Mouse_t mouse = {float(object.value("x").toDouble()),
            float(gMainMap.offsetY + gMainMap.h - 1 - object.value("y").toDouble()), vr::VRMouseButton_Left};
        mouseEvent(view, QEvent::MouseButtonPress, mouse, Qt::LeftButton, Qt::LeftButton);
        mouseEvent(view, QEvent::MouseButtonRelease, mouse, Qt::LeftButton, Qt::NoButton);
      } else if (type == "test_mouse" && testMode()) {
        // Drives the same path as controller events: down/move/up with OpenVR's bottom-left origin.
        const QString phase = object.value("phase").toString();
        const vr::VREvent_Mouse_t mouse = {float(object.value("x").toDouble()),
            float(gMainMap.offsetY + gMainMap.h - 1 - object.value("y").toDouble()), vr::VRMouseButton_Left};
        sinceInput.restart();
        lastMouse = viewPointOf(mouse, view.size());
        if (phase == "down") { leftDown = true;
          mouseEvent(view, QEvent::MouseButtonPress, mouse, Qt::LeftButton, Qt::LeftButton); }
        else if (phase == "move") mouseEvent(view, QEvent::MouseMove, mouse, Qt::NoButton,
                                             leftDown ? Qt::LeftButton : Qt::NoButton);
        else if (phase == "up") { leftDown = false;
          if (endGrabs()) savePlacement();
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
    if (awaitLayout && sinceResize.elapsed() < 400) return;
    awaitLayout = false;
    // ~20 fps for 1.5 s after controller input (drag feedback), otherwise ~4 fps.
    if (shown && sinceInput.elapsed() > 1500 && sinceUpload.elapsed() < 250) return;
    sinceUpload.restart();
    const QImage image = view.grab().toImage().convertToFormat(QImage::Format_RGBA8888);
    const int pw = view.width(), ph = view.height();
    if (image.width() != pw || image.height() != ph || image.bytesPerLine() != pw * 4) return;
    // The rounded corners are transparent; require the centre to be fully painted before
    // showing a new frame so a partially rendered page cannot flash through the panel.
    // A page with a closed module is mostly empty on purpose; the gap between the Control Bar
    // and the panel is always transparent, so a few clear samples are expected.
    const uchar *pixels = image.constBits();
    // The panel's own width of the page; the rest (a bar across the window) is clear below the bar.
    const int panelW = pagePanelW > 0 && pagePanelW < pw ? pagePanelW : pw;
    if (!sparsePage) {
      int samples = 0, clear = 0;
      for (int y = std::min(32, ph / 4); y < ph - std::min(32, ph / 4); y += 79)
        for (int x = std::min(32, panelW / 4); x < panelW - std::min(32, panelW / 4); x += 73) {
          ++samples;
          if (pixels[(y * pw + x) * 4 + 3] != 255) ++clear;
        }
      if (clear * 5 > samples) return;
    }
    // Resizing ends once the page is drawn for the final size: the surfaces go back to their
    // exact textures.
    if (panelPose.sizing() && !panelPose.grabbing()) {
      for (auto it = laidOut.rbegin(); it != laidOut.rend(); ++it)
        if (it->w == panelW && it->h == ph) {
          if (std::abs(it->wm - panelPose.targetWidthMeters()) < 0.002f &&
              std::abs(it->hm - panelPose.targetHeightMeters()) < 0.002f) panelPose.endSizing();
          break;
        }
    }
    if (stripPose.sizing() && !stripPose.grabbing() && !pixelsPending) stripPose.endSizing();
    if (!panelPose.sizing() && panelTex.w > 0) { panelTex = {}; previousImageHash.clear(); }
    if (!stripPose.sizing() && barTex.w > 0) {
      barTex = {}; previousStripHash.clear(); previousImageHash.clear();
      const vr::VRTextureBounds_t full{0.0f, 0.0f, 1.0f, 1.0f};
      overlay->SetOverlayTextureBounds(stripHandle, &full);
    }
    const QByteArray bytes(reinterpret_cast<const char *>(pixels), image.sizeInBytes());
    const QByteArray hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha1);
    static int uploadedBarCols = -1;
    const bool needCanvas = (panelPose.sizing() && panelTex.w == 0) || (stripPose.sizing() && barTex.w == 0);
    if (hash == previousImageHash && shown && stripPagePx == uploadedBarCols && !needCanvas) return;
    uploadedBarCols = stripPagePx;
    // The panel's texture is exactly what it shows across: its own columns of the page.
    const QImage panelImage = panelW < pw ? image.copy(0, 0, panelW, ph) : QImage();
    const uchar *panelPixels = panelW < pw ? panelImage.constBits() : pixels;
    if (panelW < pw && panelImage.bytesPerLine() != panelW * 4) return;
    const float density = drawnDensity(panelW, ph);
    if (panelPose.sizing() && panelW <= kTexW && ph <= kTexH) {
      // Being resized: the page on a fixed transparent canvas, of which the surface shows the
      // part matching its size of the moment (applySizingBounds).
      QImage canvas(kTexW, kTexH, QImage::Format_RGBA8888);
      canvas.fill(Qt::transparent);
      for (int y = 0; y < ph; ++y)
        std::memcpy(canvas.scanLine(y), panelPixels + size_t(y) * panelW * 4, size_t(panelW) * 4);
      if (!uploader.upload(overlay, handle, canvas.constBits(), kTexW, kTexH) &&
          overlay->SetOverlayRaw(handle, canvas.bits(), kTexW, kTexH, 4) != vr::VROverlayError_None)
        return;
      panelTex = {kTexW, kTexH, density};
      panelPose.setShowLimit(kTexW / density, kTexH / density);
    } else {
      if (!uploader.upload(overlay, handle, panelPixels, panelW, ph) &&
          overlay->SetOverlayRaw(handle, const_cast<uchar *>(panelPixels), panelW, ph, 4) != vr::VROverlayError_None)
        return;
      panelTex = {};
    }
    applySplit(pw, ph);  // the texture now on screen is exactly the page
    if (splitActive) {
      // The bar is the top `splitStrip` rows of the page: all its columns, or the bar's own
      // narrower width of them.
      // While its end is dragged, all the page's columns: the bar shows the part matching its
      // width of the moment (applySizingBounds), and the page is wide enough for it to grow.
      const bool barSizing = stripPose.sizing();
      const int barCols = barSizing ? pw : stripPagePx > 0 && stripPagePx < pw ? stripPagePx : pw;
      const QImage barImage = barCols < pw ? image.copy(0, 0, barCols, splitStrip) : QImage();
      const uchar *barPixels = barCols < pw ? barImage.constBits() : pixels;
      const bool barOk = barCols == pw || barImage.bytesPerLine() == barCols * 4;
      const QByteArray band = QByteArray::fromRawData(reinterpret_cast<const char *>(barPixels), barCols * splitStrip * 4);
      const QByteArray bandHash = QCryptographicHash::hash(band, QCryptographicHash::Sha1) + QByteArray::number(barCols);
      if (barOk && (bandHash != previousStripHash || !stripShown)) {
        if (uploader.upload(overlay, stripHandle, barPixels, barCols, splitStrip, 1) ||
            overlay->SetOverlayRaw(stripHandle, const_cast<uchar *>(barPixels), barCols, splitStrip, 4) == vr::VROverlayError_None)
          previousStripHash = bandHash;
      }
      if (barSizing) {
        barTex = {pw, splitStrip, density};
        stripPose.setShowLimit(pw / density, 0.0f);
        applySizingBounds();
      }
      if (!stripShown && overlay->ShowOverlay(stripHandle) == vr::VROverlayError_None) stripShown = true;
      stripPose.reapply();
    } else {
      hideStrip();
    }
    previousImageHash = hash;
    if (!shown && overlay->ShowOverlay(handle) == vr::VROverlayError_None) {
      shown = true;
      sendLine(QJsonObject{{"type", "shown"}, {"width", panelW}, {"height", ph},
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
        if (event.eventType == vr::VREvent_KeyboardOpened_Global) {
          std::fprintf(stderr, "FrameWork keyboard opened globally owner=%llu self=%llu shown=%d\n",
                       static_cast<unsigned long long>(event.data.keyboard.overlayHandle),
                       static_cast<unsigned long long>(handle), keyboardShown);
          if (keyboardShown && event.data.keyboard.overlayHandle != handle) {
            keyboardShown = false;
            keyboardField.clear();
            page->runJavaScript("window.fwKeyboard&&fwKeyboard.done()");
          }
        }
        // Keyboard events may be delivered globally, as overlay events, or both.
        keyboardEvent(event, true);
      }
    }
    for (const auto surface : {handle, stripHandle}) {
    if (surface == vr::k_ulOverlayHandleInvalid) continue;
    gMap = surface == handle ? &gMainMap : &gStripMap;
    while (overlay->PollNextOverlayEvent(surface, &event, sizeof(event))) {
      if (!open) continue;  // Discard input queued while hidden.
      const bool mouse = event.eventType == vr::VREvent_MouseMove ||
          event.eventType == vr::VREvent_MouseButtonDown || event.eventType == vr::VREvent_MouseButtonUp;
      if (mouse) {
        sinceInput.restart();
        panelPose.touch(); stripPose.touch();
        lastMouse = viewPointOf(event.data.mouse, view.size());
      }
      switch (event.eventType) {
        case vr::VREvent_MouseMove:
          mouseEvent(view, QEvent::MouseMove, event.data.mouse, Qt::NoButton,
                     leftDown ? Qt::LeftButton : Qt::NoButton);
          break;
        case vr::VREvent_MouseButtonDown:
          if (event.data.mouse.button != vr::VRMouseButton_Left) break;
          if (endGrabs()) savePlacement();  // A lost release ends a stuck grab.
          leftDown = true;
          lastPointer = event.trackedDeviceIndex;
          mouseEvent(view, QEvent::MouseButtonPress, event.data.mouse,
                     Qt::LeftButton, Qt::LeftButton);
          break;
        case vr::VREvent_MouseButtonUp:
          if (event.data.mouse.button != vr::VRMouseButton_Left) break;
          leftDown = false;
          if (endGrabs()) savePlacement();
          mouseEvent(view, QEvent::MouseButtonRelease, event.data.mouse,
                     Qt::LeftButton, Qt::NoButton);
          break;
        case vr::VREvent_FocusLeave:
          // The laser crosses from one surface to the other while a grip is held (the panel's
          // grip sits right under a detached bar): the release, or four quiet seconds, ends it.
          if (!leftDown && endGrabs()) savePlacement();
          break;
        case vr::VREvent_KeyboardCharInput:
        case vr::VREvent_KeyboardDone:
        case vr::VREvent_KeyboardClosed:
        case vr::VREvent_KeyboardClosed_Global:
          keyboardEvent(event, false);
          break;
        case vr::VREvent_ScrollSmooth:
          sinceInput.restart();
          if (panelPose.grabbing() || stripPose.grabbing()) {
            panelPose.touch(); stripPose.touch();
            panelPose.push(event.data.scroll.ydelta); stripPose.push(event.data.scroll.ydelta); break;
          }
          wheelEvent(view, lastMouse, event.data.scroll.xdelta, event.data.scroll.ydelta, 240.0f);
          break;
        case vr::VREvent_ScrollDiscrete:
          sinceInput.restart();
          if (panelPose.grabbing() || stripPose.grabbing()) {
            panelPose.touch(); stripPose.touch();
            panelPose.push(event.data.scroll.ydelta); stripPose.push(event.data.scroll.ydelta); break;
          }
          wheelEvent(view, lastMouse, event.data.scroll.xdelta, event.data.scroll.ydelta, 120.0f);
          break;
        default: break;
      }
    }
    }
    gMap = &gMainMap;
    panelPose.update(open);
    if (splitActive) stripPose.update(open);
    if (panelPose.sizing() || stripPose.sizing()) applySizingBounds();
    if (pushPanelStateLater) { pushPanelStateLater = false; pushPanelState(); }
    if (open && splitActive && stripDock >= 0 && !stripPose.grabbing()) {
      vr::HmdMatrix34_t pose{}; float curvature = 0;
      if (panelPose.aboveWindow(stripDock, stripPose.widthMeters(), stripPose.heightMeters(), pose, curvature))
        stripPose.hold(pose, stripPose.widthMeters(), stripPose.heightMeters(), curvature);
    }
    if (pixelsPending && (!(panelPose.grabbing() || stripPose.resizing()) || sinceRelayout.elapsed() > 60)) applyPixelsNow();
  });
  eventTimer.start();

  // Buffered SteamVR keyboards do not always send a character event for each edit. Polling
  // their current text also catches Delete while the keyboard remains open.
  QTimer keyboardTimer;
  keyboardTimer.setInterval(100);
  QObject::connect(&keyboardTimer, &QTimer::timeout, [&]() {
    if (open && keyboardShown) keyboardText(false);
  });
  keyboardTimer.start();

  const int result = app.exec();
  if (shown) overlay->HideOverlay(handle);
  overlay->DestroyOverlay(handle);
  if (stripHandle != vr::k_ulOverlayHandleInvalid) overlay->DestroyOverlay(stripHandle);
  // SteamVR's client owns objects created on our Vulkan device; shut it down first.
  vr::VR_Shutdown();
  uploader.release();
  return result;
}

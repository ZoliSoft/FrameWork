// FrameWork's independent OpenVR panel. Built on the Frame from its installed SDK.
// JSON lines on stdin: state, reply, toggle, hide, placement, attach, panel, stop
//   (test_* only with FRAMEWORK_OVERLAY_TEST_INPUT).
// JSON lines on stdout: ready, rpc, menu, shown, placement, log. No network listener or root privileges.
#include <openvr.h>
#include <vulkan/vulkan.h>
#include "monitor_tracking.hpp"
#include "monitor_controls.hpp"
#include "monitor_follow.hpp"
#include "bar_docking.hpp"
#include "bracer_layout.hpp"
#include "overlay_coordinates.hpp"
#include <QUuid>

#include <QApplication>
#include <QByteArray>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEvent>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSvgRenderer>
#include <QSocketNotifier>
#include <QTimer>
#include <QUrl>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <unordered_map>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
// Largest page (and texture) in pixels. The texture always matches the page exactly: SteamVR
// maps laser hits over the whole texture, so a partly used texture misplaces every click.
constexpr int kTexW = 1200, kTexH = 1200;
// A Command Bar docked across the window's top is as wide as the window, so the page (and the
// bar's texture) may be wider than any panel.
constexpr int kPageW = 2048;
// The Command Bar's own page (docked to the window) may be wider than the panel's: as wide as
// the largest Steam window at the panel's text size.
constexpr int kBarPageW = 8192;
// A docked bar's width meaning "the window's whole width", whatever that becomes.
constexpr float kBarFull = 8.0f;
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
// Logs a step of the helper's main thread that took long enough to hold up following the window.
struct SlowLog {
  const char *name; QElapsedTimer timer; qint64 limit;
  explicit SlowLog(const char *step, qint64 ms = 40) : name(step), limit(ms) { timer.start(); }
  ~SlowLog() {
    const qint64 ms = timer.elapsed();
    if (ms >= limit) sendLine(QJsonObject{{"type", "log"}, {"text", QString("Slow step: %1 took %2 ms").arg(name).arg(ms)}});
  }
};
QString jsValue(const QJsonValue &value) {
  const QByteArray wrapped = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
  return QString::fromUtf8(wrapped.mid(1, wrapped.size() - 2));
}
bool testMode() { return qEnvironmentVariableIsSet("FRAMEWORK_OVERLAY_TEST_INPUT"); }
// The page's pixels as the textures take them: Qt's premultiplied ARGB, which is BGRA in memory
// (the textures are B8G8R8A8 and the overlays are flagged premultiplied).
QImage asTexture(const QImage &image) {
  return image.format() == QImage::Format_ARGB32_Premultiplied ? image
                                                               : image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
// A fast 64-bit fingerprint of a frame's pixels, to skip uploading an unchanged frame.
// (SHA-1 over every 4-8 MB frame took most of the helper's CPU time.) Four independent lanes
// keep the multiplier busy; a collision only delays one frame until the next change.
QByteArray frameHash(const uchar *data, size_t size) {
  constexpr uint64_t k = 0x9E3779B97F4A7C15ull;
  uint64_t a = 0x243F6A8885A308D3ull ^ size, b = 0x13198A2E03707344ull, c = 0xA4093822299F31D0ull,
           d = 0x082EFA98EC4E6C89ull;
  const auto mix = [](uint64_t h, uint64_t w) { h = (h ^ w) * 0xFF51AFD7ED558CCDull; return (h << 29) | (h >> 35); };
  size_t i = 0;
  for (; i + 32 <= size; i += 32) {
    uint64_t w[4]; std::memcpy(w, data + i, 32);
    a = mix(a, w[0]); b = mix(b, w[1]); c = mix(c, w[2]); d = mix(d, w[3]);
  }
  for (; i < size; ++i) a = mix(a, data[i]);
  uint64_t h = a ^ (b * k) ^ ((c << 17) | (c >> 47)) ^ (d * 0xC4CEB9FE1A85EC53ull);
  h ^= h >> 33; h *= 0xFF51AFD7ED558CCDull; h ^= h >> 33;
  return QByteArray(reinterpret_cast<const char *>(&h), sizeof h);
}

// A surface being resized shows the page at its own scale on a larger canvas, of which it shows
// the part matching its size of the moment (a SteamVR surface keeps its picture's proportions,
// so a stretched picture would grow both ways). Canvas the page does not cover yet takes the
// page's background (the most common colour down its right edge) as one block: beside the
// panel's rows (its painted right edge, widened over its rounded corners) and below the page
// when the panel reaches its bottom. Premultiplied BGRA pixels, `w` x `h`, at the top left.
void fillCanvas(QImage &canvas, int cw, int ch, const uchar *pixels, int w, int h) {
  if (canvas.width() != cw || canvas.height() != ch) canvas = QImage(cw, ch, QImage::Format_ARGB32_Premultiplied);
  const int rows = std::min(h, ch), cols = std::min(w, cw);
  const auto *source = reinterpret_cast<const uint32_t *>(pixels);
  auto opaque = [&](int x, int y) { return w > 0 && (source[size_t(y) * w + std::max(0, x)] >> 24) == 255; };
  // The longest run of rows with a painted right edge: the panel (or the bar), not a tab above it.
  int runStart = 0, runLength = 0;
  for (int y = 0, start = -1; y < rows; ++y) {
    if (!opaque(w - 1, y)) { start = -1; continue; }
    if (start < 0) start = y;
    if (y - start + 1 > runLength) { runLength = y - start + 1; runStart = start; }
  }
  constexpr int kCorner = 24;  // a little more than the cards' 18 px corner radius
  int top = runStart, bottom = runStart + runLength;
  while (top > 0 && runStart - top < kCorner && opaque(w - 1 - kCorner, top - 1)) --top;
  while (bottom < rows && bottom - (runStart + runLength) < kCorner && opaque(w - 1 - kCorner, bottom)) ++bottom;
  std::unordered_map<uint32_t, int> counts;
  uint32_t background = 0; int best = 0;
  for (int y = runStart; y < runStart + runLength && w >= 2; ++y) {
    const uint32_t pixel = source[size_t(y) * w + w - 2];
    if ((pixel >> 24) == 255 && ++counts[pixel] > best) { best = counts[pixel]; background = pixel; }
  }
  const bool reachesBottom = runLength > 0 && bottom >= rows;
  for (int y = 0; y < ch; ++y) {
    auto *line = reinterpret_cast<uint32_t *>(canvas.scanLine(y));
    if (y < rows) {
      std::memcpy(line, source + size_t(y) * w, size_t(cols) * 4);
      std::fill(line + cols, line + cw, y >= top && y < bottom ? background : 0u);
    } else {
      std::fill(line, line + cw, reachesBottom ? background : 0u);
    }
  }
}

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
// A surface may show only a horizontal band of the page (a detached Command Bar and the panel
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
// A pointer event at `viewPoint` (view pixels; outside the view, it leaves the page).
void pageMouse(QWebEngineView &view, QEvent::Type type, QPoint viewPoint, Qt::MouseButton button,
               Qt::MouseButtons buttons) {
  const QPoint inside(std::clamp(viewPoint.x(), 0, std::max(0, view.width() - 1)),
                      std::clamp(viewPoint.y(), 0, std::max(0, view.height() - 1)));
  QWidget *target = view.childAt(inside);
  if (!target) target = &view;
  const QPoint local = target->mapFrom(&view, viewPoint);
  QMouseEvent event(type, QPointF(local), QPointF(viewPoint), QPointF(view.mapToGlobal(viewPoint)),
                    button, buttons, Qt::NoModifier);
  QApplication::sendEvent(target, &event);
}
void wheelAngle(QWebEngineView &view, const QPoint &viewPoint, const QPoint &angle) {
  QWidget *target = view.childAt(viewPoint);
  if (!target) target = &view;
  const QPoint local = target->mapFrom(&view, viewPoint);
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
  int top = -1;  // -1 side docking; 0/1/2 above left/center/right
  int side = 1;  // docked on the window's right (1) or left (-1)
  QJsonObject json() const {
    QJsonObject out{{"width", width}, {"height", height}, {"zoom", zoom}, {"right", right}, {"up", up},
            {"ahead", ahead}, {"attached", attached}, {"ratio", ratio}, {"side", side}};
    if(top>=0)out.insert("top",top);return out;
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
    top=std::clamp(o.value("top").toInt(-1),-1,2);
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
  // `slot` 0 is the panel, 1 the detached Command Bar, 2 the wrist's module panel: each surface
  // needs images of its own (slot 3 is the docking preview),
  // because SteamVR does not draw one Vulkan image on two surfaces.
  bool upload(vr::IVROverlay *overlay, vr::VROverlayHandle_t handle, const uchar *rgba, int pw, int ph, int slot = 0) {
    if(slot<0 || size_t(slot)>=std::size(surfaces))return false;
    Surface &t = surfaces[slot];
    // The staging buffer holds maxW x maxH pixels; a wide, short texture (the bar) fits as well.
    if (!ready || pw < 1 || ph < 1 || pw > kBarPageW || ph > maxH || size_t(pw) * ph > size_t(maxW) * maxH) return false;
    collect();
    if (pw != t.w || ph != t.h) {
      SlowLog slow("texture images", 15);
      if (!resizeImages(t, pw, ph)) { ready = false; return fail("image resize"); }
    }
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
    SlowLog slowWait("texture copy wait", 15);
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
    data.m_nFormat = VK_FORMAT_B8G8R8A8_SRGB; data.m_nSampleCount = 1;
    t.textures[index] = {&data, vr::TextureType_Vulkan, vr::ColorSpace_Auto};
    SlowLog slowSet("texture hand-over to SteamVR", 15);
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
      imageInfo.imageType = VK_IMAGE_TYPE_2D; imageInfo.format = VK_FORMAT_B8G8R8A8_SRGB;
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
    for (Surface &t : surfaces) t = Surface{};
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
  Surface surfaces[5];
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
 public:
  // `axis`/`radius` describe the vertical cylinder SteamVR renders the window on
  // (radius 0: flat). `edge` is the rendered edge on the docked side at the window's
  // mid-height, `x` points away from the window along its surface there, and `y` is the
  // window's own up (it tilts with the window). `side`: +1 docks on the right, -1 on the left.
  struct SteamRect {
    V3 edge, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, axis;
    float height = 0, radius = 0;
    float minimumGap=0,minimumAboveGap=0;
    float span = 0;  // distance along the surface between the window's two rendered edges
    int side = 1;
    bool overBar = false;  // no window to measure: standing on Steam's taskbar instead
    vr::VROverlayHandle_t target = vr::k_ulOverlayHandleInvalid;
    vr::HmdVector2_t scale{};
    vr::HmdMatrix34_t reference{};
    // Steam reports neither a size nor a scale change while its window is resized (only its
    // centre moves), so a resize is noticed on the rendered surface itself: just inside the
    // measured edge and top must hit it, just outside must not. `look` is the direction the
    // measuring rays came from; `probe`: the checks held right after measuring.
    V3 look{0, 0, 1};
    bool probe = false;
  };
 public:
  PanelPose(vr::IVROverlay *overlay, vr::VROverlayHandle_t handle) : overlay(overlay), handle(handle) {
    sinceTrack.start(); sinceMotion.start();
  }
  Placement placement;
  // The widest a dragged edge may take the surface (a Command Bar docked above the window: the
  // window's width).
  float maxWidth = kMaxWidth;
  // Which end a dragged width moves: 0 the right end (the left end stays), 1 both ends evenly
  // (a Command Bar centred over the window), -1 the left end (a bar held at the window's right end).
  int growth = 0;
  std::function<void()> resized;  // pixel size or zoom may have changed
  std::function<void()> changed;  // attached state changed (for the page)

  // The page is laid out for the size being dragged to; the surface shows the size last drawn.
  Pixels pixels() const {
    // Docked at the window's height, the page's size depends only on the panel's proportions:
    // worked out from them exactly, so a resized window never changes it by a rounding pixel.
    if (attachedNow && !lagging && last.height > 0 && std::abs(height - last.height) < 0.0001f &&
        std::abs(width - placement.ratio * height) < 0.0001f)
      return pixelsFor(placement.ratio, 1.0f, placement.zoom, 1.0f);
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
  // Steam's window is being resized (its size changed in the last quarter second). The panel's
  // picture then simply scales with it, as Steam's own does; its page is laid out again once
  // the window holds still (each new layout needs new textures, which can stall SteamVR).
  bool windowResizing() const { return sinceWindowSized.isValid() && sinceWindowSized.elapsed() < 250; }
  // Docked, but the window it docks to has closed (the Steam UI was closed, for a game or the
  // streamed desktop): the owner hides the panel and a docked bar until a window is back.
  bool away() const { return awayNow; }
  // The FrameWork button was pressed with the panel away: stand on Steam's taskbar.
  void standOnTaskbar() {
    if(monitorOn){setMonitor(false,{});if(monitorSnapped)monitorSnapped({},dockSide<0?"left":"right");}
    placement.attached=true;placement.top=-1;allowBar=true;awayNow=false;targetDirty=true;
  }
  // A Dashboard button press summons a panel left on a monitor or in free space.
  // A second press, once it is already beside this Steam window, still toggles it.
  bool summonDashboard() {
    if(moving())return false;
    SteamRect r;if(!localSteamRect(r,dockSide))return false;
    if(!monitorOn && attachedNow && !awayNow && last.target==r.target)return false;
    DockDrop drop;drop.valid=true;drop.steam=true;drop.side=dockSide;drop.rect=r;
    allowBar=true;return applyDrop(drop);
  }
  float heightMeters() const { return height; }
  V3 localPoint(V3 p) const { return apply(current, p); }
  const vr::HmdMatrix34_t &transform() const { return current; }
  bool mousePoint(const vr::HmdVector3_t &point,const MouseMap &map,const vr::VRTextureBounds_t &bounds,vr::VREvent_Mouse_t &mouse)const{
    auto shown=current;for(int r=0;r<3;++r)shown.m[r][3]-=shown.m[r][1]*cropTop/2;
    float u=0,v=0;
    if(!overlay_coordinates::uv(shown,width,height-cropTop,appliedCurvature,point.v[0],point.v[1],point.v[2],u,v))return false;
    overlay_coordinates::mouse(u,v,bounds,map.w,map.h,mouse.x,mouse.y);return true;
  }
  // Leaves the top `metres` of the page undrawn on this surface: a detached Command Bar is
  // shown on its own surface, and the rest of the panel must stay where it was.
  void setCrop(float metres) {
    if (std::abs(metres - cropTop) < 0.0002f) return;
    cropTop = metres;
    if (anchored) setTransform(current);
  }
  // Free placement at an explicit pose and size (a Command Bar that was just detached).
  void placeAt(const vr::HmdMatrix34_t &m, float w, float h) {
    captureGaze(); setAttached(false);
    width = w; height = h; placement.width = w; placement.height = h;
    overlay->SetOverlayWidthInMeters(handle, width);
    anchored = true;
    if (!setTransform(m)) std::fprintf(stderr, "Command Bar surface refused its position\n");
  }
  // Sends the current pose again. SteamVR can drop a pose given to a surface that has not
  // been shown yet, which left a freshly detached Command Bar at the room's origin.
  void reapply() { if (anchored) setTransform(current); }
  // New size around the same centre.
  void setDimensions(float w, float h) {
    if (std::abs(w - width) < 0.0002f && std::abs(h - height) < 0.0002f) return;
    keepRadius(width, w);
    width = w; height = h; placement.width = w; placement.height = h;
    overlay->SetOverlayWidthInMeters(handle, width);
  }
  // Where a Command Bar `w` x `h` metres sits just above the docked window: over its left end
  // (0), its middle (1) or its right end (2). False unless the panel is docked.
  bool aboveWindow(int place, float w, float h, vr::HmdMatrix34_t &pose, float &curvature) const {
    if(!attachedNow)return false;
    return aboveRect(last,place,w,h,pose,curvature);
  }
  bool aboveRect(const SteamRect &r,int place,float w,float h,vr::HmdMatrix34_t &pose,float &curvature)const {
    if(r.span < w*0.5f)return false;
    const float s = float(r.side);
    // Distance from the measured edge, inward along the surface, to the bar's centre.
    const float fromRight = place == 2 ? w / 2 : place == 0 ? r.span - w / 2 : r.span / 2;
    const float inward = std::clamp(s > 0 ? fromRight : r.span - fromRight, w / 2, std::max(w / 2, r.span - w / 2));
    const V3 lift = r.y * (r.height / 2 + std::max(barGap,r.minimumAboveGap) + h / 2);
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
  // Holds a surface at a computed pose (a Command Bar docked above the window).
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
  float sideGap()const{return gap;}
  float aboveGap()const{return barGap;}
  // Page rows above the part of the page this surface shows (a docked panel whose Command Bar
  // has its own surface shows the page from below the bar, at the window's full height).
  void setRowOffset(int rows) { rowOffset = rows; }
  // Which edge of the active window the panel docks to.
  void setSide(int side) {
    side = side < 0 ? -1 : 1;
    placement.side = side;
    if (side != dockSide) { dockSide = side; targetDirty = true; }
  }
  void setTargets(std::vector<std::string> keys) {
    if (targetKeys != keys) { targetKeys = std::move(keys); targetDirty = true;for(auto &cache:localCache)cache.timer.invalidate(); }
  }
  std::function<void(const QString &,const QString &)> monitorSnapped;
  void setMonitorCandidates(const QJsonArray &targets){monitorCandidates=targets;sinceCandidates.restart();}
  bool monitorRequested()const{return monitorOn;}
  QString monitorId()const{return monitorTarget.value("id").toString();}
  static bool targetRect(const QJsonObject &target,int side,SteamRect &r) {
    MonitorSurface surface;if(!monitorSurface(target,side,surface))return false;
    const auto vec=[](const vr::HmdVector3_t &v){return V3{v.v[0],v.v[1],v.v[2]};};
    r.minimumGap=target.value("external_controls").toBool()?0:0.14f;
    r.minimumAboveGap=target.value("external_controls").toBool()?0:0.19f;
    r.side=side;r.span=surface.width;r.height=surface.height;r.reference=surface.pose;
    r.radius=surface.radius;r.axis=vec(surface.axis);r.edge=vec(surface.edge);
    r.x=vec(surface.outward);r.y=vec(surface.up);r.z=cross(r.x*float(side),r.y);return true;
  }
  bool monitorAbove(const QJsonObject &target,int place,float w,float h,vr::HmdMatrix34_t &pose,float &curve)const {
    SteamRect r;if(!targetRect(target,1,r))return false;
    return aboveRect(r,place,w,h,pose,curve);
  }
  struct DockDrop {
    bool valid=false,steam=false;int side=1,top=-1;
    float score=1,width=0,height=0,curvature=0;
    QJsonObject monitor;SteamRect rect;vr::HmdMatrix34_t pose{};
    QString position()const{return top<0?(side<0?"left":"right"):top==0?"top-left":top==1?"top-center":"top-right";}
    QString caption(bool bar)const {
      const QString at=top<0?(side<0?"Left":"Right"):top==0?"Above Left":top==1?"Above Center":"Above Right";
      return QString(bar?"Command Bar · %1 · %2":"Panel · %1 · %2").arg(steam?"Steam Dashboard":"Monitor",at);
    }
  };
  static vr::HmdMatrix34_t beside(const SteamRect &r,float w,float h,float gap,float &curve) {
    const V3 lift=r.y*(r.height/2-h/2);const float s=float(r.side);
    if(r.radius>0) {
      const V3 fromAxis=r.edge-r.axis;const float along=dot(fromAxis,r.y);
      const V3 out=unit(fromAxis-r.y*along);const float angle=(gap+w/2)/r.radius;
      const V3 normal=out*std::cos(angle)+r.x*std::sin(angle);
      const V3 x=unit(r.x*std::cos(angle)-out*std::sin(angle))*s;
      curve=std::clamp(w/(2*kPi*r.radius),0.0f,1.0f);
      return fromAxes(x,r.y,cross(x,r.y),r.axis+r.y*along+normal*r.radius+lift);
    }
    curve=0;const V3 x=r.x*s;
    return fromAxes(x,r.y,cross(x,r.y),r.edge+r.x*(gap+w/2)+lift);
  }
  DockDrop findDrop(const PanelPose &surface,bool bar,bool fromGrab=false) {
    DockDrop best;
    auto offer=[&](const SteamRect &r,const QJsonObject &monitor,bool steam) {
      auto score=[&](V3 point,V3 anchor,float upAllowance,float xTolerance,float yTolerance) {
        const auto d=point-anchor;
        const float x=dot(d,r.x)/xTolerance,z=dot(d,r.z)/0.35f;
        const float y=std::max(0.0f,std::abs(dot(d,r.y))-upAllowance)/yTolerance;
        return std::sqrt(x*x+y*y+z*z);
      };
      if(!bar) {
        // Any overlapping part of the side is a target, not one exact centre.
        const V3 inner=apply(surface.current,{-r.side*surface.width/2,0,0});
        const V3 edge=r.edge+r.x*std::max(gap,r.minimumGap);
        float distance=score(inner,edge,std::max(0.0f,(r.height+surface.height)/2-0.08f),0.30f,0.25f);
        if(fromGrab)distance=std::min(distance,0.06f+score(apply(surface.current,surface.hitLocal),edge,r.height/2,0.25f,0.2f));
        if(distance<best.score) {
          DockDrop next;next.valid=true;next.steam=steam;next.side=r.side;next.score=distance;next.rect=r;next.monitor=monitor;
          next.height=std::clamp(r.height,kMinHeight,kMaxHeight);
          next.width=std::clamp(surface.placement.ratio*next.height,0.05f,kMaxWidth);
          next.pose=beside(r,next.width,next.height,std::max(gap,r.minimumGap),next.curvature);best=next;
        }
      }
      if(r.side<0 || r.span<=0)return;
      for(int top:{1,0,2}) {
        DockDrop next;next.width=std::min(surface.width,std::max(kMinWidth,r.span));next.height=surface.height;
        if(!aboveRect(r,top,next.width,next.height,next.pose,next.curvature))continue;
        // The bottom edge (or held grip) meets the window's top. Broad thirds
        // choose left/centre/right; the preview shows the exact resulting pose.
        const V3 bottom=apply(surface.current,{0,-surface.height/2,0});
        const V3 edge=column(next.pose,3)-r.y*(next.height/2);
        float distance=score(bottom,edge,0,std::max(0.32f,r.span/3),0.28f);
        if(fromGrab)distance=std::min(distance,0.06f+score(apply(surface.current,surface.hitLocal),edge,0,std::max(0.32f,r.span/3),0.25f));
        if(distance<best.score) {
          next.valid=true;next.steam=steam;next.score=distance;next.rect=r;next.monitor=monitor;next.top=top;best=next;
        }
      }
    };
    for(const auto &value:freshMonitorCandidates())for(int side:{1,-1}) {
      SteamRect r;const auto monitor=value.toObject();if(targetRect(monitor,side,r))offer(r,monitor,false);
    }
    for(int side:{1,-1}){SteamRect r;if(localSteamRect(r,side))offer(r,{},true);}
    return best;
  }
  bool applyDrop(const DockDrop &drop) {
    if(!drop.valid)return false;
    if(drop.steam){monitorOn=false;monitorTarget={};}
    else setMonitor(true,drop.monitor);
    setDockPosition(drop.position());placement.attached=true;awayNow=false;
    if(!layoutAttached(drop.rect))return false;
    sendLine(QJsonObject{{"type","log"},{"text",QString("Docked %1").arg(drop.caption(false))}});
    if(monitorSnapped)monitorSnapped(drop.steam?QString{}:drop.monitor.value("id").toString(),drop.position());
    return true;
  }
  const QJsonArray &freshMonitorCandidates()const {
    static const QJsonArray empty;
    return sinceCandidates.isValid() && sinceCandidates.elapsed()<750?monitorCandidates:empty;
  }
  Placement savedPlacement()const {
    auto saved=placement;
    if(monitorOn){saved.attached=monitorSavedAttach;saved.side=monitorSavedSide;saved.top=monitorSavedTop;}
    return saved;
  }
  void setMonitor(bool requested,const QJsonObject &target) {
    if(moving())return;
    if(requested && !monitorOn){monitorSavedAttach=placement.attached;monitorSavedSide=placement.side;monitorSavedTop=placement.top;placement.attached=true;}
    const bool ended=monitorOn && !requested;
    targetDirty=targetDirty || monitorOn!=requested || monitorTarget!=target;
    monitorOn=requested;monitorTarget=target;monitorFollow.receive(target,QDateTime::currentMSecsSinceEpoch());sinceMonitor.restart();
    if(ended){placement.attached=false;awayNow=false;setAttached(false);remember();}
  }

  // Opens beside Steam's window when attached, else in front of the wearer's current gaze.
  bool placeFromSaved() {
    // Gaze reference for this open: free placement uses it, and a later detach saves the
    // panel's position relative to it.
    const bool gaze = captureGaze();
    allowBar = true; awayNow = false;  // opened without a window: Steam's taskbar will do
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
    if(placement.top>=0) {
      vr::HmdMatrix34_t pose{};float curve=0;
      const float w=std::clamp(placement.width,kMinWidth,std::min(kMaxWidth,std::max(kMinWidth,r.span)));
      const float h=std::clamp(placement.height,kMinHeight,kMaxHeight);
      if(!aboveRect(r,placement.top,w,h,pose,curve))return false;
      const bool sized=!attachedNow || std::abs(width-w)>0.0005f || std::abs(height-h)>0.0005f;
      if(sized && attachedNow && mode==None)sinceWindowSized.restart();
      hold(pose,w,h,curve);last=r;targetDirty=false;setAttached(true);
      if(sized)applySize();return true;
    }
    return layoutSide(r);
  }
  bool layoutSide(const SteamRect &r) {
    const float panelGap=std::max(gap,r.minimumGap);
    const float h = std::clamp(r.height, kMinHeight, kMaxHeight);
    // In proportion to the window at any size (no minimum width), so its page keeps the same
    // pixel size as the window is resized: nothing is laid out again and no new textures are
    // needed (handing SteamVR a new texture can stall for a fifth of a second).
    const float w = std::clamp(placement.ratio * h, 0.05f, kMaxWidth);
    const V3 lift = r.y * (r.height / 2 - h / 2);  // top-aligned (h == height unless clamped)
    const bool sizeChanged = !attachedNow || std::abs(width - w) > 0.0005f || std::abs(height - h) > 0.0005f;
    if (sizeChanged && attachedNow && mode == None) sinceWindowSized.restart();
    width = w; height = h;
    const float s = float(r.side);
    if (r.radius > 0) {
      // Continue Steam's cylinder: same axis and radius, starting one gap past its
      // rendered edge, curved like it so the top and bottom edges stay one arc.
      const V3 fromAxis = r.edge - r.axis;
      const float along = dot(fromAxis, r.y);
      const V3 out = unit(fromAxis - r.y * along);
      const float angle = (panelGap + w / 2) / r.radius;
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
      const V3 center = r.edge + r.x * (panelGap + w / 2);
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
    if(!on && monitorOn){
      monitorOn=false;monitorTarget={};awayNow=false;
      if(monitorSnapped)monitorSnapped({},dockSide<0?"left":"right");
    }
    if (on) {
      placement.attached = true;
      if (attachToSteam()) return true;
      placement.attached = false;
      return false;
    }
    placement.attached = false;
    // (A docked panel follows a small window below the free panel's smallest size.)
    if (attachedNow) {
      placement.width = std::clamp(width, kMinWidth, kMaxWidth);
      placement.height = std::clamp(height, kMinHeight, kMaxHeight);
    }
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
    if(next==Move && monitorOn){
      monitorOn=false;monitorTarget={};placement.attached=false;awayNow=false;
      if(monitorSnapped)monitorSnapped({},dockSide<0?"left":"right");
    }
    if (next == Move && attachedNow) setAttach(false);  // moving it away detaches
    if(next==Move)placement.top=-1;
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
    triggerSeen=false;
    vr::VRControllerState_t state{};
    if(auto *system=vr::VRSystem();system && system->GetControllerState(device,&state,sizeof(state)))
      triggerSeen=(state.ulButtonPressed&vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger));
    sinceGrabEvent.start();
    return true;
  }
  bool grabReleased() {
    if(!grabbing())return false;
    vr::TrackedDevicePose_t tracked{};if(!pose(grabDevice,tracked))return true;
    vr::VRControllerState_t state{};
    if(auto *system=vr::VRSystem();system && system->GetControllerState(grabDevice,&state,sizeof(state))) {
      const bool pressed=(state.ulButtonPressed&vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger));
      if(pressed){triggerSeen=true;sinceGrabEvent.restart();}
      else if(triggerSeen)return true;
    }
    return sinceGrabEvent.elapsed()>4000;
  }
  vr::TrackedDeviceIndex_t grabOwner()const{return grabDevice;}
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
      if(monitorOn) {
        SteamRect r;
        if(!monitorRect(r)){awayNow=true;return;}
        awayNow=false;
        if(open && (targetDirty || !attachedNow || length(r.edge-last.edge)>0.0005f ||
            length(r.x-last.x)>0.001f || length(r.y-last.y)>0.001f || std::abs(r.height-last.height)>0.0005f ||
            std::abs(r.span-last.span)>0.0005f || std::abs(r.radius-last.radius)>0.001f))layoutAttached(r);
        return;
      }
      // Reproject the measured edge from Steam's current pose every event frame. Full surface
      // scans are expensive and wait until movement settles or the source size changes.
      if (open && placement.attached) {
        bool needMeasure = !attachedNow || targetDirty;
        if (attachedNow && !targetDirty && !awayNow) {
          const int fast = followFast();
          if (fast == -1) needMeasure = true;
          // The window is being resized: measured again every frame while it changes (a
          // measure is about 150 rays, under 2 ms).
          if (fast == -2) { sinceMotion.restart(); needMeasure = true; }
          if (fast > 0) sinceMotion.restart();
        }
        if (!needMeasure && sinceMotion.elapsed() > 500 && sinceTrack.elapsed() > 1000)
          needMeasure = true;
        // Away, the window is looked for five times a second.
        if (awayNow && !targetDirty && sinceTrack.elapsed() < 200) needMeasure = false;
        if (!needMeasure) return;
        sinceTrack.restart();
        SteamRect r;
        if (!steamRect(r)) {
          // Its window closed while docked: hidden until one is back (opened with none, it
          // stays where it was put).
          if (attachedNow && !awayNow) awayNow = true;
          return;
        }
        if (!r.overBar) allowBar = false;  // docked to a window again: its closing hides the panel
        r.probe = !r.overBar && fits(r);
        if (awayNow || !attachedNow || targetDirty || length(r.edge - last.edge) > 0.003f ||
            std::abs(r.height - last.height) > 0.003f || std::abs(r.radius - last.radius) > 0.01f ||
            std::abs(r.span - last.span) > 0.003f || length(r.x - last.x) > 0.01f ||
            length(r.y - last.y) > 0.01f || length(r.z - last.z) > 0.01f) {
          awayNow = false;
          layoutAttached(r);
        } else {
          // Placement unchanged: keep the new readings so the change is not seen again.
          last.scale = r.scale; last.reference = r.reference; last.target = r.target; last.span = r.span;
          last.look = r.look; last.probe = r.probe;
        }
      }
      return;
    }
    // Release and timeout handling runs through the owner so Bar drops use the
    // same finalization path even after the laser leaves Framework.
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
    if ((attachedNow && last.side < 0) || growth < 0) w = startWidth - (dot(v, axisX) - gripFromCorner.x);
    else w = dot(v, axisX) + (startWidth - gripFromCorner.x);
    // Centred, both ends move: the held end stays under the controller.
    if (growth > 0) w = startWidth + 2 * (w - startWidth);
    w = std::clamp(w, kMinWidth, std::max(kMinWidth, maxWidth));
    if (mode != ResizeX) h = std::clamp(-dot(v, axisY) + (startHeight - gripFromCorner.y), kMinHeight, kMaxHeight);
    if (attachedNow) {
      // Recompute the attached pose on every drag frame. Moving a free panel's
      // top-left corner here makes the panel snap back to Steam's edge on release.
      if(placement.top>=0){placement.width=w;placement.height=h;}else rememberRatio(w);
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
    if (moved && snaps) applyDrop(findDrop(*this,false,true));
    return true;
  }
  // Released beside the active window, a moved panel docks to that side of it.
  bool snaps = false;
  bool snapToWindow() {
    return applyDrop(findDrop(*this,false,moving()));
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
    vr::TrackedDevicePose_t head{};
    if (appliedCurvature > 0.001f && width > 0.0f && pose(vr::k_unTrackedDeviceIndex_Hmd, head)) {
      // Curved: the surface lies on a cylinder whose axis is on the wearer's side. Its left edge
      // stays where it is on that cylinder and the centre moves along the arc (not the straight
      // line, which took the surface off the curve it shares with the window).
      const float radius = width / (2 * kPi * appliedCurvature);
      const V3 x = unit(column(current, 0)), y = unit(column(current, 1)), c = column(current, 3);
      V3 toward = unit(column(current, 2));
      if (dot(toward, column(head.mDeviceToAbsoluteTracking, 3) - c) < 0) toward = toward * -1.0f;
      const V3 axis = c + toward * radius, out = toward * -1.0f;
      const float turn = (dot(axisX, x) >= 0 ? 1.0f : -1.0f) * (w - width) / 2 / radius;
      const V3 nextOut = out * std::cos(turn) + x * std::sin(turn);
      const V3 nextX = unit(x * std::cos(turn) - out * std::sin(turn));
      current = fromAxes(nextX, y, cross(nextX, y), axis + nextOut * radius - y * ((h - height) / 2));
    } else {
      const V3 c = topLeft + axisX * (w / 2) - axisY * (h / 2);
      current.m[0][3] = c.x; current.m[1][3] = c.y; current.m[2][3] = c.z;
    }
    keepRadius(width, w);
    width = w; height = h;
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
    if (overlay->GetOverlayMouseScale(last.target, &scale) != vr::VROverlayError_None) return -1;
    vr::HmdMatrix34_t reference{};
    if (overlay->GetTransformForOverlayCoordinates(last.target, vr::TrackingUniverseStanding,
          {{0.5f * scale.v[0], 0.5f * scale.v[1]}}, &reference) != vr::VROverlayError_None) return -1;
    if (std::abs(scale.v[0] - last.scale.v[0]) > 0.5f || std::abs(scale.v[1] - last.scale.v[1]) > 0.5f) return -2;
    // Moved: carried along at once.
    const SteamRect r = moved(last, last.reference, reference);
    const bool changed = length(r.edge - last.edge) > 0.0005f ||
                         length(r.x - last.x) > 0.0005f || length(r.y - last.y) > 0.0005f;
    if (changed) layoutAttached(r);
    if (last.probe && !fits(last)) return -2;
    return changed ? 1 : 0;
  }
  // The rendered window still ends where `r` says: four rays, about 10 µs each.
  bool fits(const SteamRect &r) const {
    auto hits = [&](V3 p) {
      vr::VROverlayIntersectionParams_t params{};
      params.eOrigin = vr::TrackingUniverseStanding;
      const V3 from = p + r.look * 1.0f;
      params.vSource = {{from.x, from.y, from.z}};
      params.vDirection = {{-r.look.x, -r.look.y, -r.look.z}};
      vr::VROverlayIntersectionResults_t result{};
      return overlay->ComputeOverlayIntersection(r.target, &params, &result);
    };
    const float d = 0.008f;
    const V3 top = r.edge - r.x * 0.03f + r.y * (r.height / 2);
    return hits(r.edge - r.x * d) && !hits(r.edge + r.x * d) && hits(top - r.y * d) && !hits(top + r.y * d);
  }
  // `from`, measured while its window's reference pose was `was`, carried to the pose `now`.
  static SteamRect moved(const SteamRect &from, const vr::HmdMatrix34_t &was, const vr::HmdMatrix34_t &now) {
    auto point = [&](V3 p) { return apply(now, applyInverse(was, p)); };
    auto axis = [&](V3 a) { return unit(apply(now, applyInverse(was, column(was, 3) + a)) - column(now, 3)); };
    SteamRect r = from;
    r.edge = point(from.edge); r.axis = point(from.axis);
    r.x = axis(from.x); r.y = axis(from.y); r.z = axis(from.z);
    r.look = axis(from.look);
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
 public:
  struct LocalCache {SteamRect rect;QElapsedTimer timer;bool valid=false;};
  LocalCache localCache[2];
  bool localSteamRect(SteamRect &r,int side=1) {
    auto &cache=localCache[side<0?0:1];
    if(cache.timer.isValid() && cache.timer.elapsed()<160) {
      if(cache.valid && overlay->IsOverlayVisible(cache.rect.target)) {
        vr::HmdMatrix34_t pose{};
        if(overlay->GetTransformForOverlayCoordinates(cache.rect.target,vr::TrackingUniverseStanding,
            {{cache.rect.scale.v[0]/2,cache.rect.scale.v[1]/2}},&pose)!=vr::VROverlayError_None)return false;
        r=moved(cache.rect,cache.rect.reference,pose);return true;
      }
      return false;
    }
    const int saved=dockSide;dockSide=side;
    cache.valid=measureWindow(r,false);dockSide=saved;cache.timer.restart();
    if(cache.valid)cache.rect=r;
    return cache.valid;
  }
  bool steamAbove(int place,float w,float h,vr::HmdMatrix34_t &pose,float &curve) {
    SteamRect r;return localSteamRect(r) && aboveRect(r,place,w,h,pose,curve);
  }
  float steamSpan(){SteamRect r;return localSteamRect(r)?r.span:0;}
  void invalidateSteamCandidates(){for(auto &cache:localCache){cache.valid=false;cache.timer.invalidate();}}
  void setDockPosition(const QString &position) {
    const int top=position=="top-left"?0:position=="top-center"?1:position=="top-right"?2:-1;
    if(placement.top!=top){placement.top=top;targetDirty=true;}
    setSide(position=="left"?-1:1);
  }
 private:
  bool steamRect(SteamRect &r) {
    if(monitorOn)return monitorRect(r);
    if (measureWindow(r)) {
      reportTarget(measuredKey);
      return true;
    }
    vr::VROverlayHandle_t bar = vr::k_ulOverlayHandleInvalid;
    vr::HmdVector2_t barScale{};
    vr::HmdMatrix34_t barReference{};
    if (allowBar && taskbar(bar, barScale, barReference) && overTaskbar(bar, barScale, barReference, r)) {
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
  bool measureWindow(SteamRect &r,bool scan=true) {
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
        if(!scan)return false;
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
    r.look = flatZ;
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
  bool monitorRect(SteamRect &r) {
    if(!monitorOn || !sinceMonitor.isValid() || sinceMonitor.elapsed()>750)return false;
    return targetRect(monitorFollow.sample(QDateTime::currentMSecsSinceEpoch()),dockSide,r);
  }
  QJsonArray monitorCandidates;QElapsedTimer sinceCandidates;
  bool monitorOn=false,monitorSavedAttach=false;
  int monitorSavedSide=1,monitorSavedTop=-1;
  QJsonObject monitorTarget;QElapsedTimer sinceMonitor;
  MonitorFollow monitorFollow;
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
  // `awayNow`: see away(). `allowBar`: with no window, the panel may stand on Steam's taskbar
  // (true from opening until it docks to a window).
  bool awayNow = false, allowBar = true;
  float appliedCurvature = -1.0f, cropTop = 0.0f;
  bool onCanvas = false;
  SteamRect last;
  V3 anchorOrigin, anchorForward{0, 0, -1}, anchorRight{1, 0, 0};
  bool triggerSeen=false;
  Mode mode = None;
  vr::TrackedDeviceIndex_t grabDevice = vr::k_unTrackedDeviceIndexInvalid;
  V3 hitLocal, hitInController, topLeft, axisX, axisY, gripFromCorner;
  QElapsedTimer sinceGrabEvent, sinceTrack, sinceMotion, sinceScan, sinceWindowSized;
  vr::VROverlayHandle_t scanned = vr::k_ulOverlayHandleInvalid;
  std::string scannedKey, visibleKeys, reportedKey;
};
}

// ---- the Bracer -----------------------------------------------------------------------
// FrameWork's button on one controller, like a watch face. It shows only while its face is
// turned toward the wearer's head (within `angle` degrees) and is pressed by touching it with
// the other controller's tip: no laser, so it never takes a running game's input. A touch counts
// only while the button is showing, and only after the other controller has been away from it.
// Pressed, it extends a row of module buttons down the arm; a module opens in a panel rising
// from the arm, used by touch or (a setting) SteamVR's laser.
// Every motion comes from moving and cropping the surfaces here, not from the page.

// Modules the arm can hold, by the page's names (main_ui.js openPage), in the order offered.
const QStringList kQuickActions={"bracer_lock","bracer_home","panel_toggle"};
const QStringList kRailPages = QStringList{"home", "cooling", "diagnostics", "devices", "controls", "screens", "customization", "tweaks", "manage", "accessibility"}+kQuickActions;

vr::HmdMatrix34_t compose(const vr::HmdMatrix34_t &a, const vr::HmdMatrix34_t &b) {
  vr::HmdMatrix34_t r{};
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 4; ++j)
      r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + (j == 3 ? a.m[i][3] : 0.0f);
  return r;
}
// Turns `a` towards `b` (and `b` away from `a`) by `degrees`: a rotation in their plane.
void turnAxes(V3 &a, V3 &b, float degrees) {
  const float r = degrees * kPi / 180.0f, c = std::cos(r), s = std::sin(r);
  const V3 na = a * c + b * s, nb = b * c - a * s;
  a = na; b = nb;
}
float smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); }
// The inverse of a rigid transform (unit axes): what `m` maps to, back into `m`'s own space.
vr::HmdMatrix34_t invertRigid(const vr::HmdMatrix34_t &m) {
  const V3 x = column(m, 0), y = column(m, 1), z = column(m, 2), t = column(m, 3);
  return {{{x.x, x.y, x.z, -dot(x, t)}, {y.x, y.y, y.z, -dot(y, t)}, {z.x, z.y, z.z, -dot(z, t)}}};
}
float wrapDegrees(float d) { while (d > 180.0f) d -= 360.0f; while (d <= -180.0f) d += 360.0f; return d; }
// The turns (degrees) that give axes `x, y, z` from base axes `bx, by, bz`, undoing
// turnAxes(y, z, a); turnAxes(z, x, b); turnAxes(x, y, c): `a` about x, then `b` about the new y,
// then `c` about the new z. `b` comes out within ±90°.
void axesToTurns(V3 x, V3 y, V3 z, V3 bx, V3 by, V3 bz, float &a, float &b, float &c) {
  const float deg = 180.0f / kPi;
  b = std::asin(std::clamp(dot(z, bx), -1.0f, 1.0f)) * deg;
  a = std::atan2(-dot(z, by), dot(z, bz)) * deg;
  c = std::atan2(-dot(y, bx), dot(x, bx)) * deg;
}

struct WristSettings {
  bool on = true, left = true, frameworkButton = true;
  float bracerRadius=.065f,bracerLength=.36f,bracerScale=1.f,bracerFlare=0.f,shellOpacity=.045f;
  std::map<QString,bracer::Spot> placements;
  float buttonRotation=0;
  std::map<QString,float> buttonRotations;
  int handleFace=0;bool handleGuide=true;
  float handleAlong=.5f,handleOffset=.025f,handleRotation=0;
  float rotation(const QString &key)const{const auto found=buttonRotations.find(key);return buttonRotation+(found==buttonRotations.end()?0:found->second);}
  bracer::Shape shape() const {return {bracerRadius,bracerLength,bracerScale,bracerFlare,std::max(double(railStep),std::max(double(size),double(railSize))*1.08)};}
  bracer::Spot spot(const QString &page) const {
    const double size=page=="framework"?this->size:railSize;
    const auto found=placements.find(page);
    if(found!=placements.end())return bracer::clamp(found->second,shape(),size);
    if(page=="framework")return bracer::defaultSpot(0,shape());
    if(page=="accessibility")return {2,bracer::slotAlong(shape(),1),0};
    return bracer::defaultSpot(std::max(0,int(rail.indexOf(page)))+1,shape());
  }
  bool packSlots(){
    auto keys=rail;if(frameworkButton)keys.prepend("framework");
    std::vector<bracer::Button> buttons;for(const auto &key:keys)buttons.push_back({spot(key),key=="framework"?size:railSize});
    const auto fitted=bracer::pack(buttons,shape());if(!fitted)return false;
    for(int i=0;i<keys.size();++i)placements[keys[i]]=(*fitted)[i];return true;
  }
  bool layoutFree() const {
    std::vector<bracer::Button> previous;
    auto keys=rail;if(frameworkButton)keys.prepend("framework");
    for(const auto &key:keys){const double width=key=="framework"?size:railSize;
      if(!bracer::free(spot(key),width,shape(),previous))return false;previous.push_back({spot(key),width});}
    return true;
  }
  // The button: size (m) and viewing angle (degrees); its place on the controller (m: `side`
  // towards the thumb of a left hand, `lift` up from the controller, `along` back towards the
  // wrist) and turn (degrees: `tilt` about its left-right line, `roll` about its length,
  // `spin` about its face); `touch`: how near (m) the other controller's tip must come.
  // The defaults put it on the inner wrist (the settings' "Inner Wrist" starting place).
  float size = 0.045f, angle = 45.0f, side = -0.035f, lift = 0.055f, along = 0.19f;
  float tilt = 0.0f, roll = 65.0f, spin = 60.0f, touch = 0.015f;
  // Which side of the wrist it is on (the inner wrist, or the back like a watch), and the other
  // side's own placement (`placeKeys`), kept for switching back. Settings does the switching.
  bool watch = false;
  QJsonObject otherSide, homes;
  // The arm's buttons: which modules, in order; their size and spacing (m); and `railTurn`,
  // degrees turning their route from straight down the arm.
  QStringList rail{"home", "cooling", "diagnostics", "screens", "manage", "accessibility"};
  bool screensKnown = false;
  float railSize = 0.045f, railStep = 0.04f, railTurn = 0.0f;
  // The module panel: size (m) and text size; where it stands from the arm's buttons (m: along
  // them, up from them, out of the arm) and its turn (degrees about each of those lines).
  float panelWidth = 0.22f, panelHeight = 0.16f, panelZoom = 1.0f;
  float panelX = 0.0f, panelY = 0.01f, panelZ = 0.0f, panelTilt = 0.0f, panelTurn = 0.0f, panelRoll = 0.0f;
  // `anim`: how long each motion takes (ms; 0 for none). `panelInput`: how the module panel is
  // used: touch with the other controller's tip, SteamVR's laser, or both.
  float anim = 220.0f;
  enum Input { Touch, Laser, Both };
  Input panelInput = Both;
  // How the Bracer button and arm buttons are pressed (touch by default: with the laser on them,
  // it points at them whenever the button shows). `locked`: unlocked, the button, the arm's
  // buttons and the panel can be picked up and moved (see WristMenu's Grab).
  Input buttonInput = Touch;
  bool locked = true;
  // Retracting by itself (otherwise only the Bracer button retracts the arm): `retractAway`, once
  // the wrist has been turned away for a moment; `retractAfter`, seconds with no module open and
  // nothing pressed (0: never).
  bool retractAway = false;
  float retractAfter = 0.0f;
  static Input inputFrom(const QString &text, Input fallback) {
    return text == "touch" ? Touch : text == "laser" ? Laser : text == "both" ? Both : fallback;
  }
  static QString inputName(Input input) { return input == Touch ? "touch" : input == Laser ? "laser" : "both"; }
  // Kept for the left hand; on the right hand the button is placed as its mirror image.
  struct Field { const char *key; float WristSettings::*value; double lo, hi; };
  static const std::vector<Field> &fields() {
    static const std::vector<Field> all = {
      {"size", &WristSettings::size, 0.025, 0.08}, {"angle", &WristSettings::angle, 15, 80},
      {"side", &WristSettings::side, -0.30, 0.30}, {"lift", &WristSettings::lift, -0.20, 0.30},
      {"along", &WristSettings::along, -0.15, 0.60}, {"tilt", &WristSettings::tilt, -90, 90},
      {"roll", &WristSettings::roll, -180, 180}, {"spin", &WristSettings::spin, -180, 180},
      {"touch", &WristSettings::touch, 0.005, 0.06},
      {"railSize", &WristSettings::railSize, 0.02, 0.06}, {"railStep", &WristSettings::railStep, 0.025, 0.10},
      {"railTurn", &WristSettings::railTurn, -180, 180},
      {"panelWidth", &WristSettings::panelWidth, 0.10, 0.50}, {"panelHeight", &WristSettings::panelHeight, 0.08, 0.40},
      {"panelZoom", &WristSettings::panelZoom, 0.5, 2.0}, {"panelX", &WristSettings::panelX, -0.30, 0.30},
      {"panelY", &WristSettings::panelY, -0.20, 0.30}, {"panelZ", &WristSettings::panelZ, -0.10, 0.20},
      {"panelTilt", &WristSettings::panelTilt, -90, 90}, {"panelTurn", &WristSettings::panelTurn, -90, 90},
      {"panelRoll", &WristSettings::panelRoll, -180, 180},
      {"bracerRadius", &WristSettings::bracerRadius, .03, .12}, {"bracerLength", &WristSettings::bracerLength, .12, .60},
      {"bracerScale", &WristSettings::bracerScale, .5, 2}, {"shellOpacity", &WristSettings::shellOpacity, 0, .35},
      {"bracerFlare", &WristSettings::bracerFlare, 0, .10},
      {"buttonRotation", &WristSettings::buttonRotation, -180, 180},
      {"handleAlong", &WristSettings::handleAlong, 0, 1},{"handleOffset", &WristSettings::handleOffset, 0, .15},
      {"handleRotation", &WristSettings::handleRotation, -180, 180},
      {"anim", &WristSettings::anim, 0, 800}, {"retractAfter", &WristSettings::retractAfter, 0, 600}};
    return all;
  }
  // The settings that place the button, its arm buttons and panel on one side of the wrist.
  static const QStringList &placeKeys() {
    static const QStringList keys{"side", "lift", "along", "tilt", "roll", "spin", "railTurn", "panelX", "panelY",
                                  "panelZ", "panelTilt", "panelTurn", "panelRoll"};
    return keys;
  }
  // A placement for one side: only `placeKeys`, each within its limits.
  static bool validPlace(const QJsonObject &place) {
    for (auto it = place.begin(); it != place.end(); ++it) {
      bool valid = false;
      for (const Field &f : fields())
        valid = valid || (it.key() == f.key && placeKeys().contains(it.key()) && it.value().isDouble() &&
                          std::isfinite(it.value().toDouble()) && it.value().toDouble() >= f.lo && it.value().toDouble() <= f.hi);
      if (!valid) return false;
    }
    return true;
  }
  // Fields present and valid in `o` replace the current ones.
  void load(const QJsonObject &o) {
    const double handleRail=o.value("handleFace").toDouble(-1);
    if(std::isfinite(handleRail) && handleRail==std::floor(handleRail) && handleRail>=0 && handleRail<8)handleFace=int(handleRail);
    if(o.value("handleGuide").isBool())handleGuide=o.value("handleGuide").toBool();
    if(o.value("buttonRotations").isObject()){
      std::map<QString,float> next;bool valid=true;const auto rotations=o.value("buttonRotations").toObject();
      for(auto it=rotations.begin();it!=rotations.end();++it){const double angle=it.value().toDouble(NAN);
        if(it.key()=="bracer_move")continue;
        if((it.key()!="framework" && !kRailPages.contains(it.key())) || !std::isfinite(angle) || std::abs(angle)>180){valid=false;break;}
        next[it.key()]=float(angle);
      }if(valid)buttonRotations=next;
    }
    if (o.value("on").isBool()) on = o.value("on").toBool();
    if(o.value("frameworkButton").isBool())frameworkButton=o.value("frameworkButton").toBool();
    if(o.value("placements").isObject()){
      std::map<QString,bracer::Spot> next;bool valid=true;
      const auto spots=o.value("placements").toObject();
      for(auto it=spots.begin();it!=spots.end();++it){
        if(it.key()=="bracer_move")continue;
        const auto v=it.value().toObject();const double face=v.value("face").toDouble(-1),along=v.value("along").toDouble(-1),across=v.value("across").toDouble(NAN);
        if((it.key()!="framework" && !kRailPages.contains(it.key())) || v.size()!=3 || !std::isfinite(face) || face!=std::floor(face) || face<0 || face>7 ||
           !std::isfinite(along) || along<0 || along>.6 || !std::isfinite(across) || std::abs(across)>.12){valid=false;break;}
        next[it.key()]={int(face),along,across};
      }
      if(valid)placements=next;
    }
    if (o.value("place").toString() == "inner") watch = false;
    else if (o.value("place").toString() == "watch") watch = true;
    if (o.value("otherSide").isObject() && validPlace(o.value("otherSide").toObject())) otherSide = o.value("otherSide").toObject();
    // `homes`: each side's Default Location, as the user set it.
    if (o.value("homes").isObject()) {
      const QJsonObject list = o.value("homes").toObject();
      bool valid = true;
      for (auto it = list.begin(); it != list.end(); ++it)
        valid = valid && (it.key() == "inner" || it.key() == "watch") && it.value().isObject() &&
                validPlace(it.value().toObject());
      if (valid) homes = list;
    }
    if (o.value("hand").toString() == "left") left = true;
    else if (o.value("hand").toString() == "right") left = false;
    for (const Field &f : fields()) {
      const QJsonValue v = o.value(f.key);
      if (v.isDouble() && std::isfinite(v.toDouble()) && v.toDouble() >= f.lo && v.toDouble() <= f.hi)
        this->*f.value = float(v.toDouble());
    }
    panelInput = inputFrom(o.value("panelInput").toString(), panelInput);
    buttonInput = inputFrom(o.value("buttonInput").toString(), buttonInput);
    if (o.value("locked").isBool()) locked = o.value("locked").toBool();
    if (o.value("retractAway").isBool()) retractAway = o.value("retractAway").toBool();
    if (o.value("rail").isArray()) {
      QStringList pages;
      for (const QJsonValue &v : o.value("rail").toArray()) {
        const QString page = v.toString();
        if(page=="bracer_move")continue;
        if (!kRailPages.contains(page) || pages.contains(page)) return;
        pages << page;
      }
      rail = pages;
    }
    if(o.contains("rail") && o.contains("size") && !o.value("buttonSizingKnown").toBool()){
      for(const auto &[before,after]:std::array<std::pair<float,float>,3>{{{.025f,.035f},{.03f,.045f},{.04f,.06f}}})
        if(std::abs(railSize-before)<1e-5f){railSize=after;break;}
    }
    // Offer the new Screens module once without rearranging existing arm buttons.
    // Later explicit removal is respected by the persisted migration marker.
    if(o.value("screensKnown").toBool())screensKnown=true;
    if(!o.contains("bracerRadius") && !rail.contains("accessibility"))rail<<"accessibility";
    if(!screensKnown) {
      if(!rail.contains("screens")){const int at=rail.indexOf("manage");rail.insert(at<0?rail.size():at,"screens");}
      screensKnown=true;
    }
    // Saved free positions migrate to centered slots. Body/button-size changes
    // safely re-slot conflicting buttons rather than rejecting the Large preset.
    bool refit=false;for(const auto &key:{"bracerRadius","bracerLength","bracerFlare","size","railSize","railStep","rail","frameworkButton"})refit|=o.contains(key);
    if(refit)packSlots();
  }
  QJsonObject json() const {
    QJsonObject o{{"on", on}, {"frameworkButton",frameworkButton}, {"hand", left ? "left" : "right"}, {"rail", QJsonArray::fromStringList(rail)}, {"screensKnown",true},
                  {"panelInput", inputName(panelInput)}, {"buttonInput", inputName(buttonInput)}, {"locked", locked},
                  {"retractAway", retractAway},
                  {"place", watch ? "watch" : "inner"}};
    QJsonObject spots;for(const auto &[key,p]:placements)spots[key]=QJsonObject{{"face",p.face},{"along",p.along},{"across",p.across}};
    o["placements"]=spots;
    o["handleFace"]=handleFace;o["handleGuide"]=handleGuide;o["buttonSizingKnown"]=true;
    QJsonObject rotations;for(const auto &[key,angle]:buttonRotations)rotations[key]=angle;o["buttonRotations"]=rotations;
    if (!otherSide.isEmpty()) o.insert("otherSide", otherSide);
    if (!homes.isEmpty()) o.insert("homes", homes);
    for (const Field &f : fields()) o.insert(f.key, std::round(double(this->*f.value) * 10000.0) / 10000.0);
    return o;
  }
  float mirror() const { return left ? 1.0f : -1.0f; }
  // Where the button sits in the controller's own space: x across its face, y towards the
  // top of its picture, z out of its face.
  vr::HmdMatrix34_t offset() const {
    // At rest: face up out of the controller (+y), its top towards the fingers (-z).
    V3 x{1, 0, 0}, y{0, 0, -1}, z{0, 1, 0};
    turnAxes(y, z, tilt);               // about its left-right line: the top tips up or down
    turnAxes(z, x, roll * mirror());    // about its length: the face tips sideways
    turnAxes(x, y, spin * mirror());    // about its face: the picture turns
    return fromAxes(x, y, z, {side * mirror(), lift, along});
  }
  // The arm buttons' route across the button's face, in the controller's space: straight down
  // the arm (the controller's back, +z, laid onto the face), whatever way the picture is
  // turned, then turned by `railTurn`.
  V3 railDirection() const {
    const vr::HmdMatrix34_t b = offset();
    const V3 face = column(b, 2);
    // The cuff's longitudinal axis follows its complete rigid pose. The fixed
    // 60-degree picture offset preserves the old default forearm alignment.
    V3 d=column(b,0)*(-std::sin(kPi/3)*mirror())-column(b,1)*std::cos(kPi/3);
    d = unit(d);
    const float r = railTurn * mirror() * kPi / 180.0f;
    d=unit(d * std::cos(r) + cross(face, d) * std::sin(r));
    // +Z is the controller's back, toward the elbow. Icon orientation never
    // chooses which end of the cuff extends away from the wrist.
    if(d.z < -1e-6f || (std::abs(d.z)<=1e-6f && d.y<0))d=d*-1.f;
    return d;
  }
};

// SteamVR's laser takes the controllers away from the game whenever a visible overlay has
// MakeOverlaysInteractiveIfVisible. FrameWork's surfaces always take the laser's mouse input,
// but ask for the laser only while a controller points at one of them (or the laser is in use
// on one), so a game keeps its input until the user aims at FrameWork.
class LaserGate {
 public:
  static int64_t clockMs(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
  void physicalInput(const QJsonObject &input){
    const auto sequence=input.value("sample_id").toDouble(-1),clock=input.value("frame_clock_ms").toDouble(-1);const auto now=clockMs();
    if(!std::isfinite(sequence)||sequence<0||sequence!=std::floor(sequence)||sequence>9007199254740992.0||sequence<=physicalSequence || !std::isfinite(clock)||clock<0||clock>now||now-clock>500)return;
    const auto values=input.value("hands").toObject();if(values.size()!=2)return;
    bool known[2]{},pressed[2]{};
    for(int i=0;i<2;++i){const auto h=values.value(i?"right":"left").toObject();if(!h.value("trigger_known").isBool() || !h.value("trigger").isBool())return;
      known[i]=h.value("trigger_known").toBool();pressed[i]=h.value("trigger").toBool();if(pressed[i]&&!known[i])return;}
    physicalSequence=sequence;physicalExpires=int64_t(clock)+500;
    for(int i=0;i<2;++i){physicalKnown[i]=known[i];physicalPressed[i]=pressed[i];}
  }
  std::vector<vr::HmdVector3_t> hitPoints(vr::VROverlayHandle_t surface,vr::TrackedDeviceIndex_t preferred){
    std::vector<vr::HmdVector3_t> out;auto *system=vr::VRSystem();if(!system)return out;
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding,0,poses,vr::k_unMaxTrackedDeviceCount);
    const bool specific=preferred!=vr::k_unTrackedDeviceIndexInvalid && std::any_of(std::begin(hands),std::end(hands),[&](const auto &h){return h.device==preferred;});
    for(const auto &h:hands){
      if((specific && h.device!=preferred) || h.device>=vr::k_unMaxTrackedDeviceCount || !poses[h.device].bPoseIsValid || !poses[h.device].bDeviceIsConnected)continue;
      const auto &m=poses[h.device].mDeviceToAbsoluteTracking;const V3 from=apply(m,h.at),direction=unit(apply(m,h.at+h.forward)-from);
      vr::VROverlayIntersectionParams_t p{};p.eOrigin=vr::TrackingUniverseStanding;p.vSource={{from.x,from.y,from.z}};p.vDirection={{direction.x,direction.y,direction.z}};
      vr::VROverlayIntersectionResults_t hit{};
      if(overlay->ComputeOverlayIntersection(surface,&p,&hit) && hit.fDistance>0 && hit.fDistance<6)
        out.push_back({{from.x+direction.x*hit.fDistance,from.y+direction.y*hit.fDistance,from.z+direction.z*hit.fDistance}});
    }
    return out;
  }
  QJsonObject pointerDistances(const std::vector<vr::VROverlayHandle_t> &surfaces){
    QJsonObject result;auto *system=vr::VRSystem();if(!system)return result;
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding,0,poses,vr::k_unMaxTrackedDeviceCount);
    for(int i=0;i<2;++i){const auto &h=hands[i];float distance=6;
      if(h.device>=vr::k_unMaxTrackedDeviceCount || !poses[h.device].bPoseIsValid || !poses[h.device].bDeviceIsConnected)continue;
      const auto &m=poses[h.device].mDeviceToAbsoluteTracking;const V3 from=apply(m,h.at),direction=unit(apply(m,h.at+h.forward)-from);
      vr::VROverlayIntersectionParams_t p{};p.eOrigin=vr::TrackingUniverseStanding;p.vSource={{from.x,from.y,from.z}};p.vDirection={{direction.x,direction.y,direction.z}};
      for(auto surface:surfaces)if(surface && overlay->IsOverlayVisible(surface)){
        vr::VROverlayIntersectionResults_t hit{};if(overlay->ComputeOverlayIntersection(surface,&p,&hit) && hit.fDistance>0 && hit.fDistance<distance)distance=hit.fDistance;
      }
      result.insert(i?"right":"left",distance<6?QJsonValue(distance):QJsonValue());
    }
    return result;
  }
  struct TriggerRay {vr::TrackedDeviceIndex_t device;bool known=false,pressed=false,rising=false;vr::HmdVector3_t point{};vr::VROverlayHandle_t surface=0;vr::VREvent_Mouse_t mouse{};};
  // Fresh trigger edges use the same model-tip ray as laser focus. This covers
  // streamed runtimes that omit MouseButtonDown on a docked Command Bar.
  std::array<TriggerRay,2> triggerRays(vr::VROverlayHandle_t surface,const MouseMap &map) {
    std::array<TriggerRay,2> out{};auto *system=vr::VRSystem();if(!system)return out;
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding,0,poses,vr::k_unMaxTrackedDeviceCount);
    for(int i=0;i<2;++i){auto &h=hands[i];auto &r=out[i];r.device=h.device;
      if(triggerDevices[i]!=h.device){triggerKnown[i]=false;triggerDevices[i]=h.device;}
      vr::VRControllerState_t state{};
      r.known=h.device<vr::k_unMaxTrackedDeviceCount && poses[h.device].bPoseIsValid && poses[h.device].bDeviceIsConnected && system->GetControllerState(h.device,&state,sizeof(state));
      const int physicalHand=i;
      const bool physical=physicalHand>=0 && clockMs()<=physicalExpires && physicalKnown[physicalHand] && h.device<vr::k_unMaxTrackedDeviceCount && poses[h.device].bPoseIsValid && poses[h.device].bDeviceIsConnected;
      if(physical)r.known=true;
      if(r.known){r.pressed=state.ulButtonPressed&vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger);
        for(int axis=0;axis<5;++axis)if(system->GetInt32TrackedDeviceProperty(h.device,vr::ETrackedDeviceProperty(int(vr::Prop_Axis0Type_Int32)+axis))==vr::k_eControllerAxis_Trigger)
          r.pressed|=state.rAxis[axis].x>=(triggerHeld[i]?0.15f:0.30f);
        if(physical)r.pressed=physicalPressed[physicalHand];
        const auto &m=poses[h.device].mDeviceToAbsoluteTracking;
        const V3 from=apply(m,h.at),direction=unit(apply(m,h.at+h.forward)-from);
        vr::VROverlayIntersectionParams_t p{};p.eOrigin=vr::TrackingUniverseStanding;p.vSource={{from.x,from.y,from.z}};p.vDirection={{direction.x,direction.y,direction.z}};
        vr::VROverlayIntersectionResults_t hit{};
        if(surface && overlay->ComputeOverlayIntersection(surface,&p,&hit) && hit.fDistance>0 && hit.fDistance<6 && hit.vUVs.v[0]>=0 && hit.vUVs.v[0]<=1 && hit.vUVs.v[1]>=0 && hit.vUVs.v[1]<=1){
          r.surface=surface;r.point={{from.x+direction.x*hit.fDistance,from.y+direction.y*hit.fDistance,from.z+direction.z*hit.fDistance}};r.mouse.x=hit.vUVs.v[0]*map.w;r.mouse.y=hit.vUVs.v[1]*map.h;r.mouse.button=vr::VRMouseButton_Left;}
      }
      r.rising=r.known && triggerKnown[i] && r.pressed && !triggerHeld[i];triggerKnown[i]=r.known;triggerHeld[i]=r.pressed;
    }
    return out;
  }
  // A visible surface that takes the laser, and what to call it in the log.
  struct Surface { vr::VROverlayHandle_t handle; const char *name; };
  explicit LaserGate(vr::IVROverlay *overlay) : overlay(overlay) {
    sinceAim.start(); sinceEvent.start(); sinceDevices.start(); sinceCheck.start(); sinceStats.start();
  }
  bool active() const { return on; }
  std::optional<bool> physicalTrigger(vr::TrackedDeviceIndex_t device)const{
    if(clockMs()>physicalExpires)return {};
    for(int i=0;i<2;++i)if(hands[i].device==device && physicalKnown[i])return physicalPressed[i];
    return {};
  }
  // An event SteamVR's laser sent to one of the surfaces: it is in use there.
  void note(vr::VROverlayHandle_t surface, const vr::VREvent_t &event) {
    switch (event.eventType) {
      case vr::VREvent_MouseMove:
        ++moves;
        if (surface == aimed) ++agreed;
        break;
      case vr::VREvent_MouseButtonDown: down = true; break;
      case vr::VREvent_MouseButtonUp: down = false; break;
      case vr::VREvent_ScrollSmooth: case vr::VREvent_ScrollDiscrete: break;
      default: return;
    }
    sinceEvent.restart(); used = true;
  }
  // Every frame. `busy`: something is held by the laser, or typed with SteamVR's keyboard.
  void update(const std::vector<Surface> &surfaces, bool busy) {
    bool want = false;
    const char *why = "";
    if (surfaces.empty()) {
      down = false; aimed = vr::k_ulOverlayHandleInvalid;
    } else {
      // About 30 looks a second: a few rays per controller, ~10 µs each.
      if (sinceCheck.elapsed() >= 30) {
        sinceCheck.restart();
        aimed = aim(surfaces);
        if (aimed != vr::k_ulOverlayHandleInvalid) { sinceAim.restart(); aimSeen = true; }
      }
      // A press whose release never came (the surface went away mid-press) stops counting.
      if (down && sinceEvent.elapsed() > 5000) down = false;
      if (busy) { want = true; why = "held"; }
      else if (down) { want = true; why = "pressed"; }
      else if (aimSeen && sinceAim.elapsed() < kHoldMs) { want = true; why = "aimed"; }
      else if (used && sinceEvent.elapsed() < kHoldMs) { want = true; why = "in use"; }
    }
    std::vector<vr::VROverlayHandle_t> next;
    if (want) for (const Surface &s : surfaces) next.push_back(s.handle);
    for (vr::VROverlayHandle_t h : flagged)
      if (std::find(next.begin(), next.end(), h) == next.end())
        overlay->SetOverlayFlag(h, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, false);
    for (vr::VROverlayHandle_t h : next)
      if (std::find(flagged.begin(), flagged.end(), h) == flagged.end())
        overlay->SetOverlayFlag(h, vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible, true);
    flagged = std::move(next);
    if (want != on) {
      on = want;
      if (on) {
        QString target = "FrameWork";
        for (const Surface &s : surfaces) if (s.handle == aimed) target = s.name;
        log(QString("Laser on (%1: %2)").arg(why, aimed != vr::k_ulOverlayHandleInvalid ? target : QString("FrameWork")));
        moves = agreed = 0; sinceStats.restart();
      } else {
        log("Laser off: the controllers are back with the game");
      }
    }
    // How often SteamVR's own laser was on the surface this aims at: a check of the aim.
    if (on && moves >= 30 && sinceStats.elapsed() > 10000) {
      log(QString("Laser aim check: %1 of %2 laser moves were on the surface aimed at").arg(agreed).arg(moves));
      moves = agreed = 0; sinceStats.restart();
    }
  }

 private:
  static constexpr qint64 kHoldMs = 600;
  struct Hand {
    vr::TrackedDeviceIndex_t device = vr::k_unTrackedDeviceIndexInvalid;
    std::string model;
    V3 at, forward{0, 0, -1};  // where the laser starts and goes, in the controller's space
  };
  static void log(const QString &text) { sendLine(QJsonObject{{"type", "log"}, {"text", text}}); }
  // The laser starts at the controller's tip (from SteamVR's model of it) and goes along its -Z;
  // without a tip, from the controller itself.
  void findTip(vr::IVRSystem *system, Hand &hand) {
    hand.at = {}; hand.forward = {0, 0, -1};
    char model[vr::k_unMaxPropertyStringSize] = {};
    system->GetStringTrackedDeviceProperty(hand.device, vr::Prop_RenderModelName_String, model, sizeof(model));
    hand.model = model;
    vr::IVRRenderModels *models = vr::VRRenderModels();
    vr::VRControllerState_t state{};
    vr::RenderModel_ControllerMode_State_t mode{};
    vr::RenderModel_ComponentState_t component{};
    if (models && model[0] && models->GetComponentState(model, "tip", &state, &mode, &component)) {
      const vr::HmdMatrix34_t &m = component.mTrackingToComponentLocal;
      const V3 forward = column(m, 2) * -1.0f;
      if (length(forward) > 0.5f) { hand.at = column(m, 3); hand.forward = unit(forward); }
    }
    log(QString("Laser aim: controller %1 ('%2') from %3, %4, %5 cm towards %6, %7, %8")
        .arg(hand.device).arg(model)
        .arg(hand.at.x * 100, 0, 'f', 1).arg(hand.at.y * 100, 0, 'f', 1).arg(hand.at.z * 100, 0, 'f', 1)
        .arg(hand.forward.x, 0, 'f', 2).arg(hand.forward.y, 0, 'f', 2).arg(hand.forward.z, 0, 'f', 2));
  }
  vr::VROverlayHandle_t cast(V3 from, V3 direction, const std::vector<Surface> &surfaces) {
    vr::VROverlayIntersectionParams_t params{};
    params.eOrigin = vr::TrackingUniverseStanding;
    params.vSource = {{from.x, from.y, from.z}};
    params.vDirection = {{direction.x, direction.y, direction.z}};
    for (const Surface &s : surfaces) {
      vr::VROverlayIntersectionResults_t result{};
      if (overlay->ComputeOverlayIntersection(s.handle, &params, &result) &&
          result.fDistance > 0.0f && result.fDistance < kReach) return s.handle;
    }
    return vr::k_ulOverlayHandleInvalid;
  }
  // The surface either controller points at, if any: its laser's line first, then a narrow cone
  // round it so an aim at an edge or small button still counts.
  vr::VROverlayHandle_t aim(const std::vector<Surface> &surfaces) {
    vr::IVRSystem *system = vr::VRSystem();
    if (!system) return vr::k_ulOverlayHandleInvalid;
    if (sinceDevices.elapsed() > 1000 || !looked) {
      sinceDevices.restart(); looked = true;
      const vr::ETrackedControllerRole roles[2] = {vr::TrackedControllerRole_LeftHand, vr::TrackedControllerRole_RightHand};
      for (int i = 0; i < 2; ++i) {
        const auto device = system->GetTrackedDeviceIndexForControllerRole(roles[i]);
        char model[vr::k_unMaxPropertyStringSize] = {};
        if (device < vr::k_unMaxTrackedDeviceCount)
          system->GetStringTrackedDeviceProperty(device, vr::Prop_RenderModelName_String, model, sizeof(model));
        if (device != hands[i].device || model != hands[i].model) {
          hands[i].device = device;
          if (device < vr::k_unMaxTrackedDeviceCount) findTip(system, hands[i]);
        }
      }
    }
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount];
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, poses, vr::k_unMaxTrackedDeviceCount);
    V3 from[2], along[2];
    bool valid[2] = {false, false};
    for (int i = 0; i < 2; ++i) {
      const Hand &hand = hands[i];
      if (hand.device >= vr::k_unMaxTrackedDeviceCount || !poses[hand.device].bPoseIsValid) continue;
      const vr::HmdMatrix34_t &m = poses[hand.device].mDeviceToAbsoluteTracking;
      from[i] = apply(m, hand.at);
      along[i] = unit(apply(m, hand.at + hand.forward) - from[i]);
      valid[i] = true;
      const vr::VROverlayHandle_t hit = cast(from[i], along[i], surfaces);
      if (hit != vr::k_ulOverlayHandleInvalid) return hit;
    }
    const float spread = std::tan(kConeDegrees * kPi / 180.0f);
    for (int i = 0; i < 2; ++i) {
      if (!valid[i]) continue;
      V3 side = cross(along[i], V3{0, 1, 0});
      if (length(side) < 0.1f) side = cross(along[i], V3{1, 0, 0});
      side = unit(side);
      const V3 up = cross(side, along[i]);
      for (const V3 offset : {side, side * -1.0f, up, up * -1.0f}) {
        const vr::VROverlayHandle_t hit = cast(from[i], unit(along[i] + offset * spread), surfaces);
        if (hit != vr::k_ulOverlayHandleInvalid) return hit;
      }
    }
    return vr::k_ulOverlayHandleInvalid;
  }
  static constexpr float kReach = 6.0f, kConeDegrees = 3.0f;
  vr::IVROverlay *overlay;
  Hand hands[2];
  double physicalSequence=-1;int64_t physicalExpires=-1;bool physicalKnown[2]{},physicalPressed[2]{};
  bool triggerKnown[2]{},triggerHeld[2]{};
  vr::TrackedDeviceIndex_t triggerDevices[2]{vr::k_unTrackedDeviceIndexInvalid,vr::k_unTrackedDeviceIndexInvalid};
  bool looked = false, on = false, down = false, used = false, aimSeen = false;
  vr::VROverlayHandle_t aimed = vr::k_ulOverlayHandleInvalid;
  std::vector<vr::VROverlayHandle_t> flagged;
  int moves = 0, agreed = 0;
  QElapsedTimer sinceAim, sinceEvent, sinceDevices, sinceCheck, sinceStats;
};

class WristMenu {
 public:
  // What a touch on the module panel does to its page (`uv`: where, 0-1 from its top left).
  enum Pointer { Hover, Leave, Press, Drag, Release, Click, Scroll };
  WristMenu(vr::IVROverlay *overlay, const QString &iconPath, const QString &instance="primary") : overlay(overlay) {
    id=instance;
    if(id=="secondary"){settings.on=false;settings.left=false;settings.frameworkButton=false;settings.rail={"home","manage"};settings.screensKnown=true;}
    QFile file(iconPath);
    if (file.open(QIODevice::ReadOnly)) icon = QString::fromUtf8(file.readAll());
    handle = make(key("").c_str(), "FrameWork Bracer Button", 10);
    panel = make(key(".panel").c_str(), "FrameWork Bracer Panel", 8);
    if (panel != vr::k_ulOverlayHandleInvalid) overlay->SetOverlayFlag(panel, vr::VROverlayFlags_SendVRSmoothScrollEvents, true);
    grip = make(key(".grip").c_str(), "FrameWork Bracer Panel Handle", 8);
    lockButton = make(key(".lock").c_str(), "FrameWork Bracer Lock", 10);
    hint = make(key(".hint").c_str(), "FrameWork Bracer Hint", 9);
    sinceDevices.start(); sincePress.start(); sinceMissLog.start(); clock.start(); touchSince.start(); sinceHover.start();
    sinceActive.start(); sinceViewed.start();
    uptime.start();
  }
  QString id;
  WristSettings settings;
  // A module to show on the panel (its size in metres), or none ("") once the panel has gone.
  std::function<void(const QString &page, float widthM, float heightM)> openPage;
  // A sound for a press: "tab" opening, "close" closing (the panel's own cues).
  std::function<void(const QString &kind)> cue;
  // The panel takes SteamVR's laser: its mouse events go to the page.
  bool laserLive() const { return laserOn; }
  // Asks for SteamVR's laser while it is aimed at the wrist's surfaces (see LaserGate).
  LaserGate *gate = nullptr;
  // The wrist's visible surfaces that take the laser now.
  void laserSurfaces(std::vector<LaserGate::Surface> &out) const {
    if (buttonLaser && shown) out.push_back({handle, "the Bracer button"});
    for (const Item &item : items)
      if (item.laser && item.shown && item.handle != vr::k_ulOverlayHandleInvalid) out.push_back({item.handle, "an arm button"});
    if (laserOn && panelShown) out.push_back({panel, "the Bracer panel"});
    if(bodyShown)out.push_back({bodyGrip,"the Bracer body handle"});
    if (gripLaser && gripShown) out.push_back({grip, "the Bracer panel's handle"});
    if (lockLaser && lockShown) out.push_back({lockButton, "the Bracer lock"});
  }
  // Something is being carried by the laser.
  bool laserBusy() const { return grab != Grab::None && grabByLaser; }
  std::function<void(Pointer, QPointF uv, QPointF moved)> pointer;
  vr::VROverlayHandle_t panelHandle() const { return panel; }
  // The page needs drawing: a module is (or is about to be) on the panel.
  bool panelWanted() const { return !module.isEmpty(); }
  // The page for the module asked for is on the panel's texture: it may rise.
  void panelReady() { ready = !module.isEmpty(); }
  // The page's own close button.
  void closeModule() { wanted.clear(); }
  // From the PC's Bracer preview, as if pressed: `open` extends or retracts the arm, `page` shows
  // a module on the panel (none: closes the module; the arm stays out, as when its button is
  // pressed again), and `buzz` buzzes the hand it is on so the wearer can find it. It all shows
  // once the wrist turns up.
  void test(const QJsonObject &request) {
    if (!settings.on) return;
    if (request.contains("open")) {
      expanded = request.value("open").toBool();
      if (!expanded) wanted.clear();
    }
    if (request.contains("page")) {
      const QString page = request.value("page").toString();
      if (page.isEmpty()) wanted.clear();
      else if (settings.rail.contains(page)) {
        if(kQuickActions.contains(page) || page=="accessibility"){
          for(size_t i=0;i<items.size();++i)if(items[i].page==page){pressItem(vr::VRSystem(),i,vr::k_unTrackedDeviceIndexInvalid,"preview");break;}
        }else{expanded = true; wanted = page;}
      }
      log(page.isEmpty() ? QString("Bracer module closed from the PC") : QString("Bracer test from the PC: %1").arg(page));
    }
    if (request.value("buzz").toBool()) buzzPending = true;
  }
  // What the Bracer is doing now, for the PC's Bracer panel (sent when it changes).
  std::function<void(const QJsonObject &)> report;
  // Settings changed here (something was moved, or the handle locked them): save them.
  std::function<void()> changed;
  std::function<void()> togglePanel;
  std::function<void()> showKeyboard;
  // Theme colours: the button's face, its edge (gradient from `blue` to `accent`), and the
  // face when touched or open.
  void setColors(QColor face, QColor accent, QColor blue, QColor soft) {
    if (face == colors[0] && accent == colors[1] && blue == colors[2] && soft == colors[3]) return;
    colors[0] = face; colors[1] = accent; colors[2] = blue; colors[3] = soft;
    drawn = -1; gripDrawn = -1; lockDrawn = -1; hintDrawn = -1;
    shellDirty=true;
    for (Item &item : items) item.drawn = -1;
  }
  // The arm's modules from the page: [{page, enabled, svg}] in the order chosen.
  void setRail(const QJsonArray &list) {
    const QString carried=grab==Grab::Rail && grabItem<items.size()?items[grabItem].page:QString();
    const QString held=holding==Hold::Item && holdItem<items.size()?items[holdItem].page:QString();
    std::vector<Item> next;
    for (const QJsonValue &value : list) {
      const QJsonObject o = value.toObject();
      if (!o.value("enabled").toBool() || !kRailPages.contains(o.value("page").toString())) continue;
      Item item;
      item.page = o.value("page").toString();
      item.svg = o.value("svg").toString();
      for (Item &old : items)
        if (old.page == item.page) {
          item.handle = old.handle; old.handle = vr::k_ulOverlayHandleInvalid;
          item.shown = old.shown; item.armed = old.armed; item.laser = old.laser;
          item.hover=old.hover;item.pressedAt=old.pressedAt;
          if (old.svg == item.svg) item.drawn = old.drawn;
        }
      if (item.handle == vr::k_ulOverlayHandleInvalid)
        item.handle = make(key("."+item.page).c_str(),
                           "FrameWork Bracer " + item.page.toStdString(), 9);
      next.push_back(item);
    }
    for (Item &old : items) if (old.handle != vr::k_ulOverlayHandleInvalid) overlay->DestroyOverlay(old.handle);
    items = std::move(next);
    const auto index=[&](const QString &key){for(size_t i=0;i<items.size();++i)if(items[i].page==key)return int(i);return -1;};
    if(!carried.isEmpty()){const int i=index(carried);if(i>=0)grabItem=size_t(i);else{grab=Grab::None;dropSpot.reset();dropAllowed=false;}}
    if(!held.isEmpty()){const int i=index(held);if(i>=0)holdItem=size_t(i);else holding=Hold::None;}
    if (!wanted.isEmpty() && std::none_of(items.begin(), items.end(), [&](const Item &i) { return i.page == wanted; }))
      wanted.clear();
  }
  // Settings changed: placed and sized again (the open module's page too).
  void apply() {
    cancelGrab();
    placedDevice = vr::k_unTrackedDeviceIndexInvalid; drawn = -1; shellDirty=true;
    if (!module.isEmpty()) resizePage = true;
  }
  void update() {
    if (handle == vr::k_ulOverlayHandleInvalid) return;
    vr::IVRSystem *system = vr::VRSystem();
    if (!system) return;
    const float dt = float(std::clamp<qint64>(clock.restart(), 0, 100));
    if (sinceDevices.elapsed() > 1000 || hand == vr::k_unTrackedDeviceIndexInvalid) {
      sinceDevices.restart();
      hand = system->GetTrackedDeviceIndexForControllerRole(settings.left ? vr::TrackedControllerRole_LeftHand
                                                                          : vr::TrackedControllerRole_RightHand);
      const auto next = system->GetTrackedDeviceIndexForControllerRole(settings.left ? vr::TrackedControllerRole_RightHand
                                                                                     : vr::TrackedControllerRole_LeftHand);
      if (next != other) { other = next; findTip(system); }
    }
    if (!settings.on) { expanded = false; wanted.clear(); }
    else if(!settings.frameworkButton)expanded=true;
    if (buzzPending && hand < vr::k_unMaxTrackedDeviceCount) {
      buzzPending = false;
      for (int pulse = 0; pulse < 3; ++pulse) system->TriggerHapticPulse(hand, 0, 3999);
    }
    bool show = false, auxShow = false, menuShow = false, hover = false, poseOk = false;
    vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
    vr::HmdMatrix34_t wristPose{}, headPose{};
    V3 point;
    bool havePoint = false;touchTarget=-99;nearestTouchDistance=1e9f;
    const vr::HmdMatrix34_t offset = buttonPose("framework");
    if (settings.on && hand < vr::k_unMaxTrackedDeviceCount) {
      // Placed again when the hand or the place changes (every frame while it is carried).
      if (placedDevice != hand || std::memcmp(&offset, &placedOffset, sizeof offset) != 0) {
        if (overlay->SetOverlayTransformTrackedDeviceRelative(handle, hand, &offset) == vr::VROverlayError_None) {
          if (placedDevice != hand) {
            for (Item &item : items) item.placed = false;
            panelPlaced = false;
          }
          placedDevice = hand; placedOffset = offset;
          overlay->SetOverlayWidthInMeters(handle, settings.size*settings.bracerScale);
        }
      }
      system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, poses, vr::k_unMaxTrackedDeviceCount);
      const auto &wrist = poses[hand], &head = poses[vr::k_unTrackedDeviceIndex_Hmd];
      poseOk = placedDevice == hand && wrist.bPoseIsValid && wrist.bDeviceIsConnected && head.bPoseIsValid;
      if (poseOk) {
        wristPose = wrist.mDeviceToAbsoluteTracking; headPose = head.mDeviceToAbsoluteTracking;
        const V3 centre = ::apply(wristPose, column(offset, 3));
        const V3 face = unit(::apply(wristPose, column(offset, 3) + column(offset, 2)) - centre);
        const float facing = dot(face, unit(column(headPose, 3) - centre));
        show = facing >= std::cos((settings.angle + (shown ? 4.0f : 0.0f)) * kPi / 180.0f);
        // Open, the panel stays up over a wider turn of the wrist, for reading.
        menuShow = (expanded || railT > 0) && facing >= std::cos(std::min(85.0f, settings.angle + 25.0f) * kPi / 180.0f);
        const Frame auxiliary=frame(true);
        const V3 auxFace=unit(::apply(wristPose,auxiliary.origin+auxiliary.face)-::apply(wristPose,auxiliary.origin));
        float auxFacing=dot(auxFace,unit(column(headPose,3)-centre));
        if(auxFacing<0){auxRailSign=-auxRailSign;auxFacing=-auxFacing;}
        auxShow=auxFacing>=std::cos((settings.angle+(auxShown?4.f:0.f))*kPi/180.f) && auxFacing>facing;
        auxShown=auxShow;
        menuShow=menuShow || ((expanded || railT>0) && auxFacing>=std::cos(std::min(85.f,settings.angle+25.f)*kPi/180.f));
        if (other < vr::k_unMaxTrackedDeviceCount && poses[other].bPoseIsValid) {
          const auto &o = poses[other].mDeviceToAbsoluteTracking;
          // The other controller's tip (from SteamVR's model of it), else nearest its front 15 cm.
          if (haveTip) point = ::apply(o, tip);
          else {
            const V3 start = column(o, 3), forward = unit(column(o, 2) * -1.0f);
            point = start + forward * std::clamp(dot(centre - start, forward), 0.0f, 0.15f);
          }
          havePoint = true;
        }
        if(!havePoint)watchGrabTracking(false,uptime.elapsed());
        if(havePoint)pickTouch(wristPose,headPose,point);
        float depth = 1.0f, distance = 1.0f;
        if (show && settings.frameworkButton && havePoint) distance = discDistance(point, centre, face, settings.size*settings.bracerScale / 2, depth);
        const bool inReach = settings.frameworkButton && touchTarget==kTargetButton && depth > -0.03f && distance <= settings.touch;
        hover = depth > -0.03f && distance <= settings.touch + 0.03f;
        if (distance < 0.08f) closest = std::min(closest, distance);
        // Locked, a touch presses at once; unlocked, letting go presses and holding picks it up.
        // Picking up (unlocked) is by touch whatever Button Input is; pressing by touch needs it.
        if (grab != Grab::None || (settings.locked && !touchButtons())) armed = false;
        else if (armed && inReach && holding==Hold::None && sincePress.elapsed() > 400) {
          armed = false;
          if (settings.locked) pressButton(system, other, wristPose, headPose, tipText(distance));
          else { holding = Hold::Button; holdSince = uptime.elapsed(); }
        }
        if (holding == Hold::Button) {
          if (distance > settings.touch + 0.01f) {
            holding = Hold::None;
            if (touchButtons()) pressButton(system, other, wristPose, headPose, "tap");
          }
          else if (uptime.elapsed() - holdSince > 500) {
            holding = Hold::None; startGrab(system, Grab::Button, other, false, poses, wristPose, point);
          }
        }
        // A touch counts only once the other controller has been away from the showing button.
        if (!show) armed = false;
        else if (distance > settings.touch + 0.025f) {
          if (armed && !expanded && touchButtons() && closest < 0.08f && sinceMissLog.elapsed() > 1000) {
            sinceMissLog.restart();
            log(QString("Bracer button not pressed: the tip came within %1 cm (a press is within %2 cm)")
                .arg(closest * 100, 0, 'f', 1).arg(settings.touch * 100, 0, 'f', 1));
          }
          armed = true; closest = 1.0f;
        }
      }
    }
    // SteamVR's laser on the Bracer button, arm buttons and the panel's handle.
    std::vector<LaserHit> hits = drainLaser();
    if (poseOk) {
      if(expanded || railT>0)for(const auto &item:items)
        menuShow=menuShow || faceViewed(buttonFrame(item.page),wristPose,headPose,std::min(85.f,settings.angle+25.f));
      for (const LaserHit &hit : hits) laserHit(system, hit, poses, wristPose, headPose, point);

      // Carried, the button keeps showing whichever way it turns, and the menu with it.
      if (grab == Grab::Button || holding == Hold::Button) show = true;
      if (grab != Grab::None && (expanded || railT > 0)) menuShow = true;
    } else {
      dropSpot.reset();dropAllowed=false;
      // Tracking lost: a laser carry still ends when the trigger is let go.
      for (const LaserHit &hit : hits) if (hit.type == vr::VREvent_MouseButtonUp && grabByLaser) drop(system);
    }
    if (!poseOk) { show = false; menuShow = false; dropSpot.reset();dropAllowed=false;watchGrabTracking(false,uptime.elapsed()); }
    // Retracting by itself, if chosen in Settings → Bracer: out of view (past the panel's reading
    // angle, or untracked) for 1.5 s; or, with no module open, nothing touched or pressed for
    // `retractAfter` seconds.
    if (!expanded || grab != Grab::None || holding != Hold::None || !wanted.isEmpty() || railNear) sinceActive.restart();
    if (!expanded || menuShow) sinceViewed.restart();
    const bool canRetract=settings.frameworkButton && settings.locked && grab==Grab::None && holding==Hold::None;
    if(canRetract)retractIfIdle(sinceViewed.elapsed(),sinceActive.elapsed());
    // The rail follows the button out; it goes back in once the panel is down.
    step(railT, expanded || panelT > 0, dt);
    // A new module: the panel goes down first, then rises with the new page once it is drawn.
    if (wanted != module) {
      endTouch();
      if (panelT <= 0) {
        module = wanted; ready = false; resizePage = false;
        if (!module.isEmpty()) log("Bracer: " + module);
        if (openPage) openPage(module, settings.panelWidth, settings.panelHeight);
      }
    } else if (resizePage && !module.isEmpty()) {
      resizePage = false;
      if (openPage) openPage(module, settings.panelWidth, settings.panelHeight);
    }
    step(panelT, wanted == module && !module.isEmpty() && ready && railT >= 1, dt);
    const float railE = smooth(railT), panelE = smooth(panelT);
    // The arm's buttons, along the route down the arm.
    const Frame f = panelFrame();
    const bool railShow = poseOk && railT > 0.001f && settings.on;
    railNear = false;
    for (size_t i = 0; i < items.size(); ++i) {
      Item &item = items[i];
      if (item.handle == vr::k_ulOverlayHandleInvalid) continue;
      // The arm's buttons follow the Bracer button's own viewing angle (the panel, for reading,
      // stays up over a wider turn: `menuShow`).
      const Frame f=buttonFrame(item.page,railE);
      const V3 worldCentre=poseOk?::apply(wristPose,f.origin):V3{};
      const V3 worldFace=poseOk?unit(::apply(wristPose,f.origin+f.face)-worldCentre):V3{};
      const bool facing=poseOk && dot(worldFace,unit(column(headPose,3)-worldCentre))>=std::cos(std::min(85.f,settings.angle+10.f)*kPi/180.f);
      const bool visible = railShow && facing;
      if (visible) {
        // Out from under the button, all together, the farthest moving fastest.
        const V3 c = f.origin + f.face * (.002f*settings.bracerScale);
        const vr::HmdMatrix34_t m = fromAxes(f.across, f.up, f.face, c);
        const float width = settings.railSize * settings.bracerScale * (0.4f + 0.6f * railE);
        if (!item.placed || std::memcmp(&m, &item.pose, sizeof m) != 0 || width != item.width) {
          overlay->SetOverlayTransformTrackedDeviceRelative(item.handle, hand, &m);
          overlay->SetOverlayWidthInMeters(item.handle, width);
          item.pose = m; item.width = width; item.placed = true;
        }
        // Pressed: its module opens (or, open, goes down).
        float depth = 1.0f, distance = 1.0f;
        const bool live = railT >= 1 && havePoint;
        if (live) {
          const V3 centre = ::apply(wristPose, c);
          const V3 face = unit(::apply(wristPose, c + f.face) - centre);
          distance = discDistance(point, centre, face, settings.railSize*settings.bracerScale / 2, depth);
        }
        const bool reach = live && touchTarget==int(i) && depth > -0.03f && distance <= settings.touch;
        item.hover = live && depth > -0.03f && distance <= settings.touch + 0.03f;
        if (live && depth > -0.03f && touchButtons()) railClosest = std::min(railClosest, distance);
        if (grab != Grab::None || (settings.locked && !touchButtons())) item.armed = false;
        else if (item.armed && reach && holding==Hold::None && uptime.elapsed() - item.pressedAt > 400) {
          item.armed = false;
          if (settings.locked) pressItem(system, i, other, tipText(distance));
          else { holding = Hold::Item; holdItem = i; holdSince = uptime.elapsed(); }
        }
        if (holding == Hold::Item && holdItem == i) {
          // Unlocked: letting go presses; holding swings the arm's buttons round the button.
          if (!live || distance > settings.touch + 0.01f) {
            holding = Hold::None;
            if (touchButtons()) pressItem(system, i, other, "tap");
          }
          else if (uptime.elapsed() - holdSince > 500) {
            holding = Hold::None; grabItem = i; startGrab(system, Grab::Rail, other, false, poses, wristPose, point);
          }
        }
        if (!live) item.armed = false;
        else if (distance > settings.touch + 0.025f) item.armed = true;
        else railNear = true;
      } else {
        item.armed = false; item.hover = false;
        if(holding==Hold::Item && holdItem==i)holding=Hold::None;
      }
      const bool active = item.page=="bracer_lock"?!settings.locked:item.page == wanted && !wanted.isEmpty();
      const int look = (!item.armed && uptime.elapsed() - item.pressedAt < 300) ? 3
                       : item.hover ? 1 : active ? 2 : 0;
      if (visible && look != item.drawn) drawItem(item, look);
      if (visible != item.shown) {
        if (visible) overlay->ShowOverlay(item.handle); else overlay->HideOverlay(item.handle);
        item.shown = visible;
      }
    }
    // A touch on the arm's buttons that came close without pressing, once the tip is away again.
    if (!railNear) {
      if (!railPressed && railClosest < 0.06f && uptime.elapsed() - railMissLogged > 1000) {
        railMissLogged = uptime.elapsed();
        log(QString("Arm button not pressed: the tip came within %1 cm (a press is within %2 cm)")
            .arg(railClosest * 100, 0, 'f', 1).arg(settings.touch * 100, 0, 'f', 1));
      }
      railClosest = 1.0f; railPressed = false;
    }
    // The module panel: up out of the arm.
    const bool panelShow = panel != vr::k_ulOverlayHandleInvalid && !module.isEmpty() && ready && panelT > 0.001f &&
                           railShow && poseOk && faceViewed(f,wristPose,headPose,85.f);
    if (panelShow) {
      const float w = settings.panelWidth, h = settings.panelHeight * panelE;
      const vr::HmdMatrix34_t m = armPanel(f, h);
      const vr::VRTextureBounds_t bounds{0.0f, 0.0f, 1.0f, std::max(0.001f, panelE)};
      if (!panelPlaced || std::memcmp(&m, &panelPose, sizeof m) != 0 || panelBound != panelE) {
        overlay->SetOverlayTransformTrackedDeviceRelative(panel, hand, &m);
        overlay->SetOverlayWidthInMeters(panel, w);
        overlay->SetOverlayTextureBounds(panel, &bounds);
        panelPose = m; panelBound = panelE; panelPlaced = true;
      }
      // Touch, once it is all the way up (not while something is being moved).
      if (panelT >= 1 && havePoint && nearestTouchDistance>settings.touch && settings.panelInput != WristSettings::Laser && grab == Grab::None &&
          holding != Hold::Grip)
        touchPanel(system, compose(wristPose, m), w, h, point);
      else endTouch();
    } else {
      endTouch();
    }
    // Unlocked, a tab on top of the panel with the panels' usual handle: hold it to move the panel.
    const bool gripShow = grip != vr::k_ulOverlayHandleInvalid && panelShow && panelT >= 1 &&
                          (!settings.locked || grab == Grab::Panel);
    if (gripShow) {
      const vr::HmdMatrix34_t pm = armPanel(f, settings.panelHeight);
      const V3 x = column(pm, 0), y = column(pm, 1), z = column(pm, 2);
      const vr::HmdMatrix34_t gm = fromAxes(x, y, z, column(pm, 3) + y * (settings.panelHeight / 2 + kGripH / 2 - 0.0005f));
      if (!gripPlaced || std::memcmp(&gm, &gripPose, sizeof gm) != 0) {
        overlay->SetOverlayTransformTrackedDeviceRelative(grip, hand, &gm);
        gripPose = gm; gripPlaced = true;
      }
      gripHover = false;
      if (havePoint && grab == Grab::None) {
        const vr::HmdMatrix34_t world = compose(wristPose, gm);
        const V3 rel = point - column(world, 3);
        const float lx = dot(rel, column(world, 0)), ly = dot(rel, column(world, 1)), lz = dot(rel, column(world, 2));
        const bool inside = std::abs(lx) <= kGripW / 2 + 0.012f && std::abs(ly) <= kGripH / 2 + 0.012f;
        const bool contact = inside && lz >= -0.03f && lz <= settings.touch;
        const bool held = inside && lz >= -0.05f && lz <= settings.touch + 0.01f;
        gripHover = inside && lz >= -0.03f && lz <= settings.touch + 0.03f;
        if (holding == Hold::Grip) {
          if (!held) holding = Hold::None;
          else if (uptime.elapsed() - holdSince > 500) {
            holding = Hold::None; startGrab(system, Grab::Panel, other, false, poses, wristPose, point);
          }
        } else if (gripArmed && contact && holding == Hold::None) {
          gripArmed = false; holding = Hold::Grip; holdSince = uptime.elapsed();
          system->TriggerHapticPulse(other, 0, 1000);
        } else if (!gripHover) {
          gripArmed = true;
        }
      }
      const int look = grab == Grab::Panel || holding == Hold::Grip ? 2 : gripHover ? 1 : 0;
      if (look != gripDrawn) drawGrip(look);
    } else {
      if (holding == Hold::Grip) holding = Hold::None;
      gripArmed = false;
    }
    if (gripShow != gripShown) {
      if (gripShow) overlay->ShowOverlay(grip); else overlay->HideOverlay(grip);
      gripShown = gripShow;
    }
    // Unlocked: a Lock button beside the Bracer button, and a card under the arm saying how to
    // move things; the button and arm buttons wear a dashed ring (see picture).
    if (settings.locked != drawnLocked) {
      drawnLocked = settings.locked; drawn = -1;
      for (Item &item : items) item.drawn = -1;
    }
    const bool arranging = settings.on && !settings.locked && poseOk;
    const Frame g = handleFrame();
    const bool lockShow = arranging && lockButton != vr::k_ulOverlayHandleInvalid;
    lockHover = false;
    if (lockShow) {
      const V3 c = g.origin + g.up*(.014f*settings.bracerScale+.012f+kLockH/2);
      const vr::HmdMatrix34_t lm = fromAxes(g.across, g.up, g.face, c);
      if (!lockPlaced || std::memcmp(&lm, &lockPose, sizeof lm) != 0) {
        overlay->SetOverlayTransformTrackedDeviceRelative(lockButton, hand, &lm);
        lockPose = lm; lockPlaced = true;
      }
      if (havePoint && holding == Hold::None) {
        const vr::HmdMatrix34_t world = compose(wristPose, lm);
        const V3 rel = point - column(world, 3);
        const float lx = dot(rel, column(world, 0)), ly = dot(rel, column(world, 1)), lz = dot(rel, column(world, 2));
        const bool inside = std::abs(lx) <= kLockW / 2 + 0.008f && std::abs(ly) <= kLockH / 2 + 0.008f;
        lockHover = inside && lz >= -0.03f && lz <= settings.touch + 0.03f;
        if (lockArmed && inside && lz >= -0.03f && lz <= settings.touch) { lockArmed = false; lock(system, other); }
        else if (!lockHover) lockArmed = true;
      }
      if ((lockHover ? 1 : 0) != lockDrawn) drawLock(lockHover ? 1 : 0);
    } else {
      lockArmed = false;
    }
    if (lockShow != lockShown) {
      if (lockShow) overlay->ShowOverlay(lockButton); else overlay->HideOverlay(lockButton);
      lockShown = lockShow;
    }
    const bool hintShow = arranging && settings.handleGuide && hint != vr::k_ulOverlayHandleInvalid;
    if (hintShow) {
      const float below=.014f*settings.bracerScale+.015f+kHintW*kHintRows/1280.f;
      const vr::HmdMatrix34_t hm = fromAxes(g.across, g.up, g.face, g.origin-g.up*below);
      if (!hintPlaced || std::memcmp(&hm, &hintPose, sizeof hm) != 0) {
        overlay->SetOverlayTransformTrackedDeviceRelative(hint, hand, &hm);
        hintPose = hm; hintPlaced = true;
      }
      const int look = settings.buttonInput != WristSettings::Touch ? 1 : 0;
      if (look != hintDrawn) drawHint(look);
    }
    if (hintShow != hintShown) {
      if (hintShow) overlay->ShowOverlay(hint); else overlay->HideOverlay(hint);
      hintShown = hintShow;
    }
    // Something carried follows the hand that holds it.
    if (poseOk && grab != Grab::None) carry(system, poses, wristPose, point);
    syncLaser();
    // SteamVR's laser on the panel (a setting), once it is all the way up. The laser itself comes
    // on only while it is aimed at (LaserGate), so the game keeps its input otherwise.
    const bool laser = panelShow && panelT >= 1 && settings.panelInput != WristSettings::Touch;
    if (laser != laserOn) {
      overlay->SetOverlayInputMethod(panel, laser ? vr::VROverlayInputMethod_Mouse : vr::VROverlayInputMethod_None);
      laserOn = laser;
    }
    if (panelShow != panelShown) {
      if (panelShow) overlay->ShowOverlay(panel); else overlay->HideOverlay(panel);
      panelShown = panelShow;
    }
    show=show && settings.frameworkButton;
    updateCuff(poseOk,wristPose,headPose,havePoint,point,poses,system);
    const int look = !show ? 0 : (!armed && sincePress.elapsed() < 300) ? 3 : hover ? 2 : expanded ? 4 : 1;
    if (show && look != drawn) draw(look);
    if (show != shown) {
      if (show) overlay->ShowOverlay(handle); else overlay->HideOverlay(handle);
      shown = show;
    }
    if (report) {
      // `module`: the one asked for (shown on the panel once the wrist turns up: `panel`).
      const QJsonObject now{{"on", settings.on}, {"tracked", poseOk}, {"shown", shown}, {"open", expanded},
                            {"module", wanted}, {"panel", panelShown}};
      if (now != reported) { reported = now; report(now); }
    }
  }

 private:
  void retractIfIdle(qint64 unseen,qint64 idle){
    if(!expanded || !settings.frameworkButton || !settings.locked || grab!=Grab::None || holding!=Hold::None)return;
    if((settings.retractAway && unseen>1500) || (settings.retractAfter>0 && idle>qint64(settings.retractAfter*1000.f))){
      expanded=false;wanted.clear();endTouch();log("Bracer retracted (out of view or idle)");
    }
  }
  QJsonObject reported;
  bool buzzPending = false;
  struct Item {
    QString page, svg;
    vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid;
    vr::HmdMatrix34_t pose{};
    float width = 0;
    bool placed = false, shown = false, armed = false, hover = false, laser = false;
    int drawn = -1;
    qint64 pressedAt = -100000;  // on the menu's `uptime` (ms)
  };
  // The arm's layout in the controller's space: from the button (`origin`, `face`), `down` the
  // arm; `up` and `across` keep the module buttons and panel upright for reading.
  struct Frame {
    V3 origin, face, down, up, across;
    float first = 0, spacing = 0;
    int count = 0;
    float slot(size_t i) const { return first + spacing * float(i); }
  };
  Frame frame(bool auxiliary=false) const {
    const vr::HmdMatrix34_t b = settings.offset();
    Frame f;
    f.origin = column(b, 3); f.face = column(b, 2); f.down = settings.railDirection();
    if(auxiliary)f.face=unit(cross(f.down,f.face))*(settings.mirror()*auxRailSign);
    f.up = unit(cross(f.face, f.down));
    f.across = cross(f.up, f.face);
    f.spacing = std::max(settings.railStep, settings.railSize * 1.05f);
    f.first = settings.size / 2 + f.spacing - settings.railSize / 2;
    f.count = auxiliary?1:int(std::count_if(items.begin(),items.end(),[](const Item &item){return item.page!="accessibility";}));
    return f;
  }
  std::string key(const QString &suffix) const {return (QString("com.framework.wrist")+(id=="secondary"?".secondary":"")+suffix+(testMode()?".test":"")).toStdString();}
  Frame cuffFrame() const {
    Frame f=frame();const float scale=settings.bracerScale;
    f.origin=column(settings.offset(),3)-f.face*(settings.bracerRadius*scale)-f.down*(settings.size*.5f*scale);
    return f;
  }
  V3 fromCuff(bracer::Vec p) const {const auto f=cuffFrame();const V3 circum=unit(cross(f.face,f.down));return f.origin+circum*float(p.x)+f.down*float(p.y)+f.face*float(p.z);}
  bracer::Vec toCuff(V3 p) const {const auto f=cuffFrame();const auto d=p-f.origin;return {dot(d,unit(cross(f.face,f.down))),dot(d,f.down),dot(d,f.face)};}
  Frame spotFrame(bracer::Spot spot) const {
    Frame f=frame();const auto n=bracer::normal(spot.face);const V3 circum=unit(cross(f.face,f.down));
    f.origin=fromCuff(bracer::position(spot,settings.shape()));const V3 radial=unit(circum*float(n.x)+f.face*float(n.z));
    const float slope=settings.bracerFlare/settings.bracerLength;
    f.face=unit(radial-f.down*slope);f.down=unit(f.down+radial*slope);
    f.up=unit(cross(f.face,f.down));f.across=cross(f.up,f.face);return f;
  }
  Frame buttonFrame(const QString &name,float reveal=1) const {
    auto spot=settings.spot(name);spot.along*=std::clamp(reveal,0.f,1.f);
    auto f=spotFrame(spot);turnAxes(f.across,f.up,settings.rotation(name));return f;
  }
  Frame panelFrame()const{return spotFrame(settings.spot(module.isEmpty()?"framework":module));}
  Frame handleFrame()const{
    auto f=spotFrame({settings.handleFace,settings.handleAlong*settings.bracerLength,0});
    f.origin=f.origin+f.face*(settings.handleOffset*settings.bracerScale);turnAxes(f.across,f.up,settings.handleRotation);return f;
  }
  vr::HmdMatrix34_t buttonPose(const QString &name) const {const auto f=buttonFrame(name);return fromAxes(f.across,f.up,f.face,f.origin);}
  static bool faceViewed(const Frame &f,const vr::HmdMatrix34_t &wrist,const vr::HmdMatrix34_t &head,float angle){
    const auto at=::apply(wrist,f.origin),normal=unit(::apply(wrist,f.origin+f.face)-at);
    return dot(normal,unit(column(head,3)-at))>=std::cos(angle*kPi/180.f);
  }
  std::vector<bracer::Button> occupied(const QString &except) const {
    std::vector<bracer::Button> out;
    if(settings.frameworkButton && except!="framework")out.push_back({settings.spot("framework"),settings.size});
    for(const auto &page:settings.rail)if(page!=except)out.push_back({settings.spot(page),settings.railSize});
    return out;
  }
  int touchTarget=-99;float nearestTouchDistance=1e9f;
  void pickTouch(const vr::HmdMatrix34_t &wrist,const vr::HmdMatrix34_t &head,V3 point){
    auto test=[&](const Frame &f,float radius,int target){
      if(!faceViewed(f,wrist,head,std::min(85.f,settings.angle+10.f)))return;
      const V3 centre=::apply(wrist,f.origin),normal=unit(::apply(wrist,f.origin+f.face)-centre);
      float depth=1;const float distance=discDistance(point,centre,normal,radius,depth);
      if(depth>-.03f && distance<nearestTouchDistance){nearestTouchDistance=distance;touchTarget=target;}
    };
    if(settings.frameworkButton)test(buttonFrame("framework"),settings.size*settings.bracerScale/2,kTargetButton);
    if(railT>=1)for(size_t i=0;i<items.size();++i)test(buttonFrame(items[i].page),settings.railSize*settings.bracerScale/2,int(i));
    if(!settings.locked)test(handleFrame(),.014f*settings.bracerScale,kTargetBody);
  }
  std::array<vr::VROverlayHandle_t,8> shell{};
  struct ShellPlacement{vr::HmdMatrix34_t pose{};vr::TrackedDeviceIndex_t device=vr::k_unTrackedDeviceIndexInvalid;float width=0;bool placed=false,shown=false;};
  std::array<ShellPlacement,8> shellPlacement{};
  void showShell(int side,bool visible){
    auto &state=shellPlacement[side];if(!shell[side] || state.shown==visible)return;
    if(visible)overlay->ShowOverlay(shell[side]);else overlay->HideOverlay(shell[side]);state.shown=visible;
  }
  vr::VROverlayHandle_t landing=0,bodyGrip=0;
  bool shellDirty=true,bodyShown=false,bodyLaser=false,bodyArmed=false;
  int landingLook=-1;
  std::optional<bracer::Spot> dropSpot;
  bool dropAllowed=false;
  void updateCuff(bool valid,const vr::HmdMatrix34_t &wrist,const vr::HmdMatrix34_t &head,bool havePoint,V3 point,
                  const vr::TrackedDevicePose_t *poses,vr::IVRSystem *system){
    if(!settings.on || !valid){
      for(int side=0;side<8;++side)showShell(side,false);
      if(landing)overlay->HideOverlay(landing);
      if(bodyGrip)overlay->HideOverlay(bodyGrip);
      bodyShown=false;return;
    }
    const auto shape=settings.shape();
    const float w=float(2*bracer::radiusAt(shape,shape.length)*std::tan(bracer::pi/8)*shape.scale);
    const float h=std::hypot(settings.bracerLength,settings.bracerFlare)*settings.bracerScale;
    for(int side=0;side<8;++side){
      if(!shell[side]){shell[side]=make(key(".cuff."+QString::number(side)).c_str(),"FrameWork octagonal cuff",7);shellDirty=true;}
      if(!shell[side])continue;
      if(shellDirty){
        QImage image(128,std::max(16,int(std::lround(128*h/w))),QImage::Format_RGBA8888_Premultiplied);image.fill(Qt::transparent);
        QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);QColor fill=colors[1];fill.setAlphaF(settings.shellOpacity);
        QColor edge=colors[1];edge.setAlphaF(std::min(.65f,settings.locked?settings.shellOpacity*3:settings.shellOpacity+.35f));
        const double inset=64*(1-settings.bracerRadius/(settings.bracerRadius+settings.bracerFlare));
        painter.setBrush(fill);painter.setPen(QPen(edge,2));
        painter.drawPolygon(QPolygonF{QPointF(inset+1,1),QPointF(127-inset,1),QPointF(127,image.height()-1),QPointF(1,image.height()-1)});
        painter.end();upload(shell[side],image,w);
      }
      const Frame f=spotFrame({side,settings.bracerLength/2,0});
      const auto pose=fromAxes(unit(cross(f.face,f.down)),f.down*-1.f,f.face,f.origin);
      auto &state=shellPlacement[side];
      // These transforms are relative to the tracked controller. SteamVR moves
      // them with the arm; unchanged geometry needs no per-frame IPC updates.
      if(!state.placed || state.device!=hand || std::memcmp(&state.pose,&pose,sizeof(pose))){
        overlay->SetOverlayTransformTrackedDeviceRelative(shell[side],hand,&pose);state.pose=pose;state.device=hand;
      }
      if(!state.placed || state.width!=w){overlay->SetOverlayWidthInMeters(shell[side],w);state.width=w;}
      state.placed=true;showShell(side,expanded || !settings.locked || panelT>0);
    }
    if(!bodyGrip){bodyGrip=make(key(".body-grip").c_str(),"Move Bracer body",10);shellDirty=true;}
    bodyShown=bodyGrip && !settings.locked;
    if(bodyShown){
      const Frame f=handleFrame();
      const auto pose=fromAxes(f.across,f.up,f.face,f.origin);
      if(shellDirty){QImage image(96,96,QImage::Format_RGBA8888_Premultiplied);image.fill(Qt::transparent);QPainter p(&image);p.setPen(QPen(colors[1],5));p.setBrush(colors[0]);p.drawRoundedRect(3,3,90,90,15,15);p.drawLine(22,48,74,48);p.drawLine(48,22,48,74);p.drawLine(22,48,32,38);p.drawLine(22,48,32,58);p.drawLine(74,48,64,38);p.drawLine(74,48,64,58);p.drawLine(48,22,38,32);p.drawLine(48,22,58,32);p.drawLine(48,74,38,64);p.drawLine(48,74,58,64);p.end();upload(bodyGrip,image,.028f*settings.bracerScale);}
      overlay->SetOverlayTransformTrackedDeviceRelative(bodyGrip,hand,&pose);
      float depth=1,distance=1;if(havePoint)distance=discDistance(point,::apply(wrist,f.origin),unit(::apply(wrist,f.origin+f.face)-::apply(wrist,f.origin)),.014f*settings.bracerScale,depth);
      const bool near=touchTarget==kTargetBody && depth>-.03f && distance<=settings.touch;
      if(!near)bodyArmed=true;
      if(bodyArmed && near && holding==Hold::None && grab==Grab::None){bodyArmed=false;holding=Hold::Body;holdSince=uptime.elapsed();}
      if(holding==Hold::Body){if(!near)holding=Hold::None;else if(uptime.elapsed()-holdSince>500){holding=Hold::None;startGrab(system, Grab::Apparatus,other,false,poses,wrist,point);}}
      overlay->ShowOverlay(bodyGrip);
    }else if(bodyGrip)overlay->HideOverlay(bodyGrip);
    shellDirty=false;
    if((grab==Grab::Rail || grab==Grab::Button) && dropSpot){
      if(!landing)landing=make(key(".landing").c_str(),"Bracer button landing",11);
      const int look=dropAllowed?1:0;
      if(landing && landingLook!=look){landingLook=look;QImage image(128,128,QImage::Format_RGBA8888_Premultiplied);image.fill(Qt::transparent);QPainter p(&image);const QColor color=look?QColor("#5aeba4"):QColor("#ff7878");QColor fill=color;fill.setAlpha(35);p.setBrush(fill);p.setPen(QPen(color,7));p.drawRoundedRect(5,5,118,118,20,20);p.end();upload(landing,image,.03f);}
      const Frame f=spotFrame(*dropSpot);const auto pose=fromAxes(f.across,f.up,f.face,f.origin+f.face*.003f);
      overlay->SetOverlayTransformTrackedDeviceRelative(landing,hand,&pose);overlay->SetOverlayWidthInMeters(landing,(grab==Grab::Button?settings.size:settings.railSize)*settings.bracerScale);overlay->ShowOverlay(landing);
    }else if(landing)overlay->HideOverlay(landing);
  }
  // The panel standing on the arm's buttons, `h` metres of it showing.
  // Where the panel's foot is measured from: beside the middle of the arm's buttons.
  V3 panelBase(const Frame &f) const {
    return f.origin + f.up*(settings.railSize*settings.bracerScale/2);
  }
  vr::HmdMatrix34_t armPanel(const Frame &f, float h) const {
    const V3 foot = panelBase(f) + f.across * settings.panelX + f.up * settings.panelY + f.face * settings.panelZ;
    V3 x = f.across, y = f.up, z = f.face;
    turnAxes(y, z, settings.panelTilt);   // about its foot: leans towards or away from the wearer
    turnAxes(z, x, settings.panelTurn);   // about its upright: turns left or right
    turnAxes(x, y, settings.panelRoll);   // about its face
    return fromAxes(x, y, z, foot + y * (h / 2));
  }
  void step(float &t, bool up, float dt) const {
    if (settings.anim <= 0) { t = up ? 1.0f : 0.0f; return; }
    t = std::clamp(t + (up ? dt : -dt) / settings.anim, 0.0f, 1.0f);
  }
  // Distance from `point` to a disc (its nearest point); `depth`: how far in front of its face.
  static float discDistance(V3 point, V3 centre, V3 face, float radius, float &depth) {
    const V3 rel = point - centre;
    depth = dot(rel, face);
    const float across = std::max(0.0f, length(rel - face * depth) - radius);
    return std::sqrt(depth * depth + across * across);
  }
  // Touching the panel: a short touch is a tap; moving while touching scrolls the page under
  // it; holding still for half a second presses and drags (sliders). Nearby, the tip hovers.
  void touchPanel(vr::IVRSystem *system, const vr::HmdMatrix34_t &world, float w, float h, V3 point) {
    if (!pointer || h <= 0) return;
    const V3 x = unit(column(world, 0)), y = unit(column(world, 1)), z = unit(column(world, 2));
    const V3 rel = point - column(world, 3);
    const float lx = dot(rel, x), ly = dot(rel, y), lz = dot(rel, z);
    const bool inside = std::abs(lx) <= w / 2 && std::abs(ly) <= h / 2;
    const QPointF uv(lx / w + 0.5, 0.5 - ly / h);
    const bool contact = inside && lz >= -0.03f && lz <= settings.touch;
    const bool held = inside && lz >= -0.05f && lz <= settings.touch + 0.008f;  // let go a little farther out
    const bool near = inside && lz >= -0.03f && lz <= settings.touch + 0.04f;
    switch (touch) {
      case Touch::None:
        if (contact) {
          touch = Touch::Touching; touchStart = touchLast = uv; touchSince.restart();
          pointer(Hover, uv, {}); hovering = true;
          system->TriggerHapticPulse(other, 0, 1000);
        } else if (near) {
          if (sinceHover.elapsed() >= 33) { sinceHover.restart(); pointer(Hover, uv, {}); hovering = true; }
        } else if (hovering) {
          pointer(Leave, uv, {}); hovering = false;
        }
        break;
      case Touch::Touching: {
        const QPointF moved = uv - touchStart;
        if (!held) {
          pointer(Click, touchStart, {}); touch = Touch::None;
          system->TriggerHapticPulse(other, 0, 2500);
        } else if (std::hypot(moved.x() * w, moved.y() * h) > 0.006) {
          touch = Touch::Scrolling; pointer(Scroll, uv, uv - touchLast); touchLast = uv;
        } else if (touchSince.elapsed() > 500) {
          touch = Touch::Pressed; pointer(Press, touchStart, {}); touchLast = uv;
          system->TriggerHapticPulse(other, 0, 2500);
        }
        break;
      }
      case Touch::Scrolling:
        if (!held) { touch = Touch::None; break; }
        if (uv != touchLast) { pointer(Scroll, uv, uv - touchLast); touchLast = uv; }
        break;
      case Touch::Pressed:
        if (!held) { pointer(Release, touchLast, {}); touch = Touch::None; break; }
        if (uv != touchLast && sinceHover.elapsed() >= 33) { sinceHover.restart(); pointer(Drag, uv, {}); touchLast = uv; }
        break;
    }
  }
  void endTouch() {
    if (!pointer) return;
    if (touch == Touch::Pressed) pointer(Release, touchLast, {});
    if (touch != Touch::None || hovering) pointer(Leave, touchLast, {});
    touch = Touch::None; hovering = false;
  }
  vr::VROverlayHandle_t make(const char *key, const std::string &name, uint32_t order) {
    vr::VROverlayHandle_t h = vr::k_ulOverlayHandleInvalid;
    if (overlay->CreateOverlay(key, name.c_str(), &h) != vr::VROverlayError_None) return vr::k_ulOverlayHandleInvalid;
    overlay->SetOverlayFlag(h, vr::VROverlayFlags_IsPremultiplied, true);
    overlay->SetOverlayFlag(h, vr::VROverlayFlags_VisibleInDashboard, true);
    overlay->SetOverlaySortOrder(h, order);
    return h;
  }
  static void log(const QString &text) { sendLine(QJsonObject{{"type", "log"}, {"text", text}}); }
  // The pressing controller's tip, in its own space, from SteamVR's model of the controller.
  void findTip(vr::IVRSystem *system) {
    haveTip = false;
    laserTip={};laserForward={0,0,-1};
    vr::IVRRenderModels *models = vr::VRRenderModels();
    if (!models || other >= vr::k_unMaxTrackedDeviceCount) return;
    char model[vr::k_unMaxPropertyStringSize] = {};
    system->GetStringTrackedDeviceProperty(other, vr::Prop_RenderModelName_String, model, sizeof(model));
    QStringList names;
    for (uint32_t i = 0, n = models->GetComponentCount(model); i < n && i < 64; ++i) {
      char name[128] = {};
      if (models->GetComponentName(model, i, name, sizeof(name))) names << name;
    }
    vr::VRControllerState_t state{};
    vr::RenderModel_ControllerMode_State_t mode{};
    vr::RenderModel_ComponentState_t component{};
    if (models->GetComponentState(model, "tip", &state, &mode, &component)) {
      tip = column(component.mTrackingToComponentLocal, 3);
      haveTip = true;
      const auto forward=column(component.mTrackingToComponentLocal,2)*-1.f;
      if(length(forward)>.5f){laserTip=tip;laserForward=unit(forward);}
    }
    log(QString("Bracer button: pressing controller model '%1'; %2").arg(model,
        haveTip ? QString("its tip is at %1, %2, %3 cm").arg(tip.x * 100, 0, 'f', 1).arg(tip.y * 100, 0, 'f', 1).arg(tip.z * 100, 0, 'f', 1)
                : "no tip in its model (parts: " + names.join(", ") + "), using its front 15 cm"));
  }
  // A picture onto a small surface (`width` m), from SVG text.
  // Unlocked, a dashed ring round it says it can be picked up.
  void picture(vr::VROverlayHandle_t surface, const QString &svg, int pixels, float width) {
    QSvgRenderer renderer(svg.toUtf8());
    QImage image(pixels, pixels, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal pad = pixels / 32.0;
    renderer.render(&painter, QRectF(pad, pad, pixels - 2 * pad, pixels - 2 * pad));
    if (!settings.locked) {
      QPen ring(colors[1], pixels / 28.0);
      ring.setStyle(Qt::DashLine);
      painter.setPen(ring); painter.setBrush(Qt::NoBrush);
      const qreal inset = pixels / 50.0;
      painter.drawEllipse(QRectF(inset, inset, pixels - 2 * inset, pixels - 2 * inset));
    }
    painter.end();
    overlay->SetOverlayRaw(surface, image.bits(), uint32_t(image.width()), uint32_t(image.height()), 4);
    overlay->SetOverlayWidthInMeters(surface, width);
  }
  // Looks: 1 at rest, 2 the tip near, 3 just pressed, 4 open (its arm buttons out).
  void draw(int look) {
    drawn = look;
    if (icon.isEmpty()) return;
    QString svg = icon;
    const QColor face = look >= 3 ? colors[3] : look == 2 ? colors[0].lighter(160) : colors[0];
    svg.replace("#17283b", face.name()).replace("#30b9ff", colors[2].name()).replace("#9d66ff", colors[1].name());
    picture(handle, svg, 192, settings.size*settings.bracerScale);
  }
  // Looks: 0 at rest, 1 the tip near, 2 its module open, 3 just pressed.
  void drawItem(Item &item, int look) {
    item.drawn = look;
    if (item.svg.isEmpty()) return;
    const QColor face = look == 3 ? colors[3].lighter(130) : look == 2 ? colors[3] : look == 1 ? colors[0].lighter(160) : colors[0];
    QString svg = item.svg;
    svg.replace("FWSURFACE", face.name());
    picture(item.handle, svg, 128, item.width > 0 ? item.width : settings.railSize*settings.bracerScale);
  }
  // ---- pressing, and (unlocked) picking things up -------------------------------------
  // Picked up: the button (and the arm's buttons and panel with it), the arm's buttons (they
  // swing round the button towards the hand), or the panel (by its handle). By touch: hold the
  // tip on it for half a second, move it, then hold still for most of a second to let go. By
  // laser: press on it, move, release.
  enum class Grab { None, Button, Rail, Panel, Apparatus };
  // Touching, unlocked: letting go soon is a press (on the handle, nothing); held, it picks up.
  enum class Hold { None, Button, Item, Grip, Body };
  // The panel's tab (as the panels' own grips: a pill on a tab), the Lock button, and the hint
  // card (`kHintRows` of its 640 pixels' width tall, in pixels at 640 wide).
  static constexpr float kGripW = 0.07f, kGripH = kGripW * 96.0f / 528.0f;
  static constexpr float kLockW = 0.05f, kLockH = kLockW * 96.0f / 260.0f;
  static constexpr float kHintW = 0.16f;
  static constexpr int kHintRows = 300;
  static constexpr int kTargetButton = -1, kTargetGrip = -2, kTargetLock = -3, kTargetBody=-4;
  struct LaserHit { int target; uint32_t type; vr::TrackedDeviceIndex_t device; };
  bool touchButtons() const { return settings.buttonInput != WristSettings::Laser; }
  static QString tipText(float distance) { return QString("tip %1 cm from it").arg(distance * 100, 0, 'f', 1); }
  void pressButton(vr::IVRSystem *system, vr::TrackedDeviceIndex_t by, const vr::HmdMatrix34_t &wristPose,
                   const vr::HmdMatrix34_t &headPose, const QString &how) {
    sincePress.restart(); closest = 1.0f;
    if (by < vr::k_unMaxTrackedDeviceCount) system->TriggerHapticPulse(by, 0, 3000);
    log("Bracer button pressed (" + how + ")");
    // Open, the arm's buttons extend; pressed again, everything goes back into the button.
    expanded = !expanded;
    if (cue) cue(expanded ? "tab" : "close");
    if (!expanded) wanted.clear();
  }
  void pressItem(vr::IVRSystem *system, size_t i, vr::TrackedDeviceIndex_t by, const QString &how) {
    if (i >= items.size()) return;
    Item &item = items[i];
    item.armed = false; item.pressedAt = uptime.elapsed();
    if (by < vr::k_unMaxTrackedDeviceCount) system->TriggerHapticPulse(by, 0, 3000);
    log(QString("Arm button %1 pressed (%2)").arg(item.page, how));
    railClosest = 1.0f; railPressed = true;
    if(item.page=="accessibility"){
      if(showKeyboard)showKeyboard();if(cue)cue("tap");return;
    }
    if(kQuickActions.contains(item.page)){
      if(item.page=="bracer_lock")settings.locked=!settings.locked;
      else if(item.page=="bracer_home"){
        const auto home=settings.homes.value(settings.watch?"watch":"inner").toObject();
        WristSettings defaults;if(settings.watch){defaults.side=-.08f;defaults.roll=-65.f;}const auto start=defaults.json();
        QJsonObject position;for(const auto &key:WristSettings::placeKeys())position[key]=home.contains(key)?home.value(key):start.value(key);
        settings.load(position);apply();
      }else if(item.page=="panel_toggle" && togglePanel){togglePanel();return;}
      if(cue)cue(item.page=="bracer_lock" && settings.locked?"close":"tab");
      if(changed)changed();return;
    }
    wanted = wanted == item.page ? QString() : item.page;
    if (cue) cue(wanted.isEmpty() ? "close" : "tab");
  }
  void startGrab(vr::IVRSystem *system, Grab what, vr::TrackedDeviceIndex_t by, bool laser, const vr::TrackedDevicePose_t *poses,
                 const vr::HmdMatrix34_t &wristPose, V3 tipAt) {
    if (by >= vr::k_unMaxTrackedDeviceCount || !poses[by].bPoseIsValid) return;
    const vr::HmdMatrix34_t dev = poses[by].mDeviceToAbsoluteTracking;
    grab = what; grabDevice = by; grabByLaser = laser; grabMoved = false; focusLost = false; triggerSeen = false;
    grabSince = uptime.elapsed(); grabUndo = settings; dropSpot.reset();dropAllowed=false;
    grabStartAt = column(dev, 3);stillAt=applyInverse(wristPose,tipAt);
    stillAxis=unit(column(compose(invertRigid(wristPose),dev),2));
    stillSince=settleSince=lastGrabTracked=uptime.elapsed();settledSpot.reset();settledValid=false;
    if (what == Grab::Apparatus) grabRel = compose(invertRigid(dev), compose(wristPose, settings.offset()));
    if (what == Grab::Panel) grabRel = compose(invertRigid(dev), compose(wristPose, armPanel(panelFrame(), settings.panelHeight)));
    system->TriggerHapticPulse(by, 0, 2000);
    endTouch();
  }
  void drop(vr::IVRSystem *system) {
    if (grab == Grab::None) return;
    const char *what = grab == Grab::Button ? "the button" : grab == Grab::Rail ? "the arm buttons" : "the panel";
    if(grab==Grab::Button || grab==Grab::Rail){
      if(dropAllowed && dropSpot)settings.placements[grab==Grab::Button?"framework":items[grabItem].page]=*dropSpot;
      else settings=grabUndo;
    }
    const auto by=grabDevice;cancelGrab();
    if (by < vr::k_unMaxTrackedDeviceCount) system->TriggerHapticPulse(by, 0, 3000);
    log(QString("Bracer: moved %1").arg(what));
    if (changed) changed();
  }
  void cancelGrab(bool restore=false){
    if(restore && grab!=Grab::None)settings=grabUndo;
    grab=Grab::None;holding=Hold::None;grabDevice=vr::k_unTrackedDeviceIndexInvalid;
    dropSpot.reset();dropAllowed=false;settledSpot.reset();settledValid=false;
    armed=false;bodyArmed=false;gripArmed=false;for(auto &item:items)item.armed=false;
    endTouch();
  }
  void watchGrabTracking(bool tracked,qint64 now){
    if(!tracked){holding=Hold::None;endTouch();}
    if(grab==Grab::None)return;
    if(tracked)lastGrabTracked=now;else if(now-lastGrabTracked>=500)cancelGrab(true);
  }
  void settleTouch(vr::IVRSystem *system,qint64 now,V3 localTip,V3 axis){
    if(grab==Grab::None || grabByLaser)return;
    const qint64 age=now-grabSince;
    if(grab==Grab::Button || grab==Grab::Rail){
      if(dropAllowed && dropSpot){
        if(!settledValid || !settledSpot || settledSpot->face!=dropSpot->face || std::abs(settledSpot->along-dropSpot->along)>1e-5){
          settledSpot=dropSpot;settleSince=now;settledValid=true;
        }
        if((now-settleSince>=800 && (grabMoved || age>=1500)) || age>=14000)drop(system);
      }else{
        if(settledValid){settledValid=false;settledSpot.reset();settleSince=now;}
        if(now-settleSince>=1200 || age>=14000)cancelGrab(true);
      }
    }else{
      if(length(localTip-stillAt)>.012f || dot(axis,stillAxis)<std::cos(8*kPi/180.f)){stillAt=localTip;stillAxis=axis;stillSince=now;}
      if((now-stillSince>=800 && (grabMoved || age>=1500)) || age>=20000)drop(system);
    }
  }
  void projectDrop(const vr::HmdMatrix34_t &dev,const vr::HmdMatrix34_t &wristPose,V3 tipAt){
    if(grab!=Grab::Rail && grab!=Grab::Button)return;
    if(grab==Grab::Rail && grabItem>=items.size()){dropSpot.reset();dropAllowed=false;return;}
    const QString name=grab==Grab::Button?"framework":items[grabItem].page;
    const double size=grab==Grab::Button?settings.size:settings.railSize;
    if(grabByLaser){
      const auto from=toCuff(applyInverse(wristPose,::apply(dev,laserTip)));
      const auto end=toCuff(applyInverse(wristPose,::apply(dev,laserTip+laserForward)));
      dropSpot=bracer::intersect(from,end-from,settings.shape(),size);
    }else dropSpot=bracer::project(toCuff(applyInverse(wristPose,tipAt)),settings.shape(),size);
    if(dropSpot){
      const auto before=grabUndo.spot(name);
      if(dropSpot->face!=before.face || std::hypot(dropSpot->along-before.along,dropSpot->across-before.across)>.01)grabMoved=true;
    }
    dropAllowed=dropSpot && bracer::free(*dropSpot,size,settings.shape(),occupied(name));
    if(!grabByLaser && bracer::surfaceDistance(toCuff(applyInverse(wristPose,tipAt)),settings.shape())>settings.touch+.035)dropAllowed=false;
  }
  // Each frame while carried: the thing follows the hand, and its settings with it.
  void carry(vr::IVRSystem *system, const vr::TrackedDevicePose_t *poses, const vr::HmdMatrix34_t &wristPose, V3 tipAt) {
    const bool tracked=grabDevice<vr::k_unMaxTrackedDeviceCount && poses[grabDevice].bPoseIsValid;
    watchGrabTracking(tracked,uptime.elapsed());if(!tracked || grab==Grab::None)return;
    const vr::HmdMatrix34_t dev = poses[grabDevice].mDeviceToAbsoluteTracking;
    if (length(column(dev, 3) - grabStartAt) > 0.015f) grabMoved = true;
    const vr::HmdMatrix34_t toWrist = invertRigid(wristPose);
    if (grab == Grab::Apparatus) {
      const vr::HmdMatrix34_t local = compose(toWrist, compose(dev, grabRel));
      const float m = settings.mirror();
      float a, b, c;
      axesToTurns(column(local, 0), column(local, 1), column(local, 2), {1, 0, 0}, {0, 0, -1}, {0, 1, 0}, a, b, c);
      // Tipped past upright: the same turn, the other way round.
      if (std::abs(a) > 90.0f) { a = wrapDegrees(a + 180.0f); b = wrapDegrees(180.0f - b); c = wrapDegrees(c + 180.0f); }
      const V3 t = column(local, 3);
      settings.tilt = std::clamp(a, -90.0f, 90.0f); settings.roll = wrapDegrees(b * m); settings.spin = wrapDegrees(c * m);
      settings.side = std::clamp(t.x * m, -0.30f, 0.30f);
      settings.lift = std::clamp(t.y, -0.20f, 0.30f);
      settings.along = std::clamp(t.z, -0.15f, 0.60f);
    } else if (grab == Grab::Panel) {
      const vr::HmdMatrix34_t local = compose(toWrist, compose(dev, grabRel));
      const Frame f = panelFrame();
      const V3 y = column(local, 1);
      float a, b, c;
      axesToTurns(column(local, 0), y, column(local, 2), f.across, f.up, f.face, a, b, c);
      settings.panelTilt = std::clamp(a, -90.0f, 90.0f); settings.panelTurn = std::clamp(b, -90.0f, 90.0f);
      settings.panelRoll = wrapDegrees(c);
      const V3 foot = column(local, 3) - y * (settings.panelHeight / 2) - panelBase(f);
      settings.panelX = std::clamp(dot(foot, f.across), -0.30f, 0.30f);
      settings.panelY = std::clamp(dot(foot, f.up), -0.20f, 0.30f);
      settings.panelZ = std::clamp(dot(foot, f.face), -0.10f, 0.20f);
    } else projectDrop(dev,wristPose,tipAt);

    // By laser, letting go of the trigger lets go: told by the release on the overlay, or by the
    // controller's trigger where SteamVR reports it; without either, 5 s after the laser left it.
    if (grabByLaser) {
      vr::VRControllerState_t state{};
      const auto physical=gate?gate->physicalTrigger(grabDevice):std::optional<bool>{};
      if (physical || system->GetControllerState(grabDevice, &state, sizeof state)) {
        const bool held = physical?*physical:(state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger)) != 0 ||
                          state.rAxis[1].x > 0.5f;
        if (held && !triggerSeen) { triggerSeen = true; log("Bracer: carrying by laser (trigger state available)"); }
        else if (!held && triggerSeen) { drop(system); return; }
      }
      if (focusLost && !triggerSeen && uptime.elapsed() - focusLostAt > 5000) { drop(system); return; }
    }
    // Touch lands when its snapped slot settles, ignoring hand jitter. Body and
    // panel movement settle relative to the wrist, with a finite release bound.
    if (!grabByLaser) {
      settleTouch(system,uptime.elapsed(),applyInverse(wristPose,tipAt),unit(column(compose(toWrist,dev),2)));
    }
  }
  std::vector<LaserHit> drainLaser() {
    std::vector<LaserHit> hits;
    auto drain = [&](vr::VROverlayHandle_t h, int target) {
      if (h == vr::k_ulOverlayHandleInvalid) return;
      vr::VREvent_t e;
      while (overlay->PollNextOverlayEvent(h, &e, sizeof e)) {
        if (gate) gate->note(h, e);
        const bool button = (e.eventType == vr::VREvent_MouseButtonDown || e.eventType == vr::VREvent_MouseButtonUp) &&
                            e.data.mouse.button == vr::VRMouseButton_Left;
        if (button || e.eventType == vr::VREvent_FocusLeave) hits.push_back({target, e.eventType, e.trackedDeviceIndex});
      }
    };
    drain(handle, kTargetButton);
    for (size_t i = 0; i < items.size(); ++i) drain(items[i].handle, int(i));
    drain(grip, kTargetGrip);
    drain(lockButton, kTargetLock);
    drain(bodyGrip,kTargetBody);
    return hits;
  }
  // Locked, the laser presses; unlocked, pressing picks up, and a quick click still presses.
  void laserHit(vr::IVRSystem *system, LaserHit hit, const vr::TrackedDevicePose_t *poses,
                const vr::HmdMatrix34_t &wristPose, const vr::HmdMatrix34_t &headPose, V3 tipAt) {
    // VR Link can omit a source device. On an arm, the opposite controller is
    // the only editing hand; once picked up it stays the owner across facets.
    if(hit.device==hand)return;
    if(hit.device>=vr::k_unMaxTrackedDeviceCount || hit.device==vr::k_unTrackedDeviceIndex_Hmd)
      hit.device=grab!=Grab::None && grabByLaser?grabDevice:other;
    if(hit.device>=vr::k_unMaxTrackedDeviceCount || !poses[hit.device].bPoseIsValid)return;
    if (hit.type == vr::VREvent_MouseButtonDown) {
      if(hit.target==kTargetLock && lockShown){lock(system,hit.device);return;}
      if (grab != Grab::None || holding != Hold::None) return;
      if(hit.target==kTargetBody){if(bodyShown)startGrab(system, Grab::Apparatus,hit.device,true,poses,wristPose,tipAt);return;}
      if (hit.target == kTargetGrip) {
        if (gripShown) startGrab(system, Grab::Panel, hit.device, true, poses, wristPose, tipAt);
        return;
      }
      if (hit.target == kTargetLock) {
        if (lockShown) lock(system, hit.device);
        return;
      }
      if (settings.locked && settings.buttonInput == WristSettings::Touch) return;
      if (hit.target == kTargetButton) {
        if (!shown) return;
        if (settings.locked) pressButton(system, hit.device, wristPose, headPose, "laser");
        else startGrab(system, Grab::Button, hit.device, true, poses, wristPose, tipAt);
      } else if (hit.target >= 0 && size_t(hit.target) < items.size() && items[size_t(hit.target)].shown && railT >= 1) {
        if (settings.locked) pressItem(system, size_t(hit.target), hit.device, "laser");
        else { grabItem = size_t(hit.target); startGrab(system, Grab::Rail, hit.device, true, poses, wristPose, tipAt); }
      }
      return;
    }
    if (grab == Grab::None || !grabByLaser) return;
    if(hit.device!=grabDevice)return;
    // The laser slipping off what it carries (the arm's buttons swing away from it) doesn't let go.
    if (hit.type == vr::VREvent_FocusLeave) {
      if (!focusLost) { focusLost = true; focusLostAt = uptime.elapsed(); }
      return;
    }
    if(hit.type!=vr::VREvent_MouseButtonUp)return;
    // Use the release ray, not the last frame's landing, when crossing a seam.
    projectDrop(poses[grabDevice].mDeviceToAbsoluteTracking,wristPose,tipAt);
    // Released: a quick click without moving is a press.
    const Grab was = grab;
    if (hit.type == vr::VREvent_MouseButtonUp && !grabMoved && uptime.elapsed() - grabSince < 400 &&
        (settings.buttonInput != WristSettings::Touch || (was==Grab::Rail && kQuickActions.contains(items[grabItem].page)))) {
      settings = grabUndo; grab = Grab::None;
      if (was == Grab::Button) pressButton(system, grabDevice, wristPose, headPose, "laser");
      else if (was == Grab::Rail) pressItem(system, grabItem, grabDevice, "laser");
      return;
    }
    drop(system);
  }
  // The laser is offered on the wrist and arm buttons as Button Input says, and on the panel's
  // handle whenever either input uses it. Offered, it still comes on only while aimed at (LaserGate).
  void setLaser(vr::VROverlayHandle_t h, bool on, bool &state) {
    if (h == vr::k_ulOverlayHandleInvalid || on == state) return;
    overlay->SetOverlayInputMethod(h, on ? vr::VROverlayInputMethod_Mouse : vr::VROverlayInputMethod_None);
    state = on;
  }
  void syncLaser() {
    const bool buttons = settings.on && (!settings.locked || settings.buttonInput != WristSettings::Touch);
    setLaser(handle, buttons && settings.frameworkButton, buttonLaser);
    setLaser(bodyGrip,settings.on && !settings.locked,bodyLaser);
    for (Item &item : items) setLaser(item.handle, buttons, item.laser);
    const bool anyLaser = settings.on && (buttons || settings.panelInput != WristSettings::Touch);
    setLaser(grip, anyLaser, gripLaser);
    setLaser(lockButton, anyLaser, lockLaser);
  }
  void lock(vr::IVRSystem *system, vr::TrackedDeviceIndex_t by) {
    if(grab!=Grab::None)drop(system);
    holding=Hold::None;endTouch();
    settings.locked = true;
    if (by < vr::k_unMaxTrackedDeviceCount) system->TriggerHapticPulse(by, 0, 3000);
    if (cue) cue("close");
    log("Bracer locked");
    if (changed) changed();
  }
  void upload(vr::VROverlayHandle_t surface, const QImage &image, float width) {
    overlay->SetOverlayRaw(surface, const_cast<uchar *>(image.constBits()), uint32_t(image.width()),
                           uint32_t(image.height()), 4);
    overlay->SetOverlayWidthInMeters(surface, width);
  }
  // The panel's tab: rounded on top, with the pill the panels' grips have (the accent, and
  // wider, when touched or held). Looks: 0 at rest, 1 the tip near, 2 held.
  void drawGrip(int look) {
    gripDrawn = look;
    QImage image(528, 96, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath tab;
    tab.moveTo(0, 96); tab.lineTo(0, 30); tab.quadTo(0, 0, 30, 0); tab.lineTo(498, 0); tab.quadTo(528, 0, 528, 30);
    tab.lineTo(528, 96); tab.closeSubpath();
    painter.fillPath(tab, colors[0]);
    const float pill = look ? 240.0f : 192.0f;
    painter.setPen(Qt::NoPen);
    painter.setBrush(look ? colors[1] : QColor(150, 156, 168));
    painter.drawRoundedRect(QRectF(264 - pill / 2, 36, pill, 24), 12, 12);
    painter.end();
    upload(grip, image, kGripW);
  }
  // Looks: 0 at rest, 1 the tip near.
  void drawLock(int look) {
    lockDrawn = look;
    QImage image(260, 96, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(look ? colors[3] : colors[0]);
    painter.setPen(QPen(colors[1], 5));
    painter.drawRoundedRect(QRectF(3, 3, 254, 90), 45, 45);
    // A padlock, then the word.
    painter.setPen(QPen(Qt::white, 7));
    painter.setBrush(Qt::NoBrush);
    painter.drawArc(QRectF(38, 18, 30, 34), 0, 180 * 16);
    painter.drawLine(QPointF(38, 35), QPointF(38, 44)); painter.drawLine(QPointF(68, 35), QPointF(68, 44));
    painter.setPen(Qt::NoPen); painter.setBrush(Qt::white);
    painter.drawRoundedRect(QRectF(28, 42, 50, 36), 6, 6);
    QFont font; font.setPixelSize(44); font.setBold(true);
    painter.setFont(font); painter.setPen(Qt::white);
    painter.drawText(QRectF(92, 0, 150, 96), Qt::AlignVCenter | Qt::AlignLeft, "Lock");
    painter.end();
    upload(lockButton, image, kLockW);
  }
  // How to arrange things by hand. Looks: 1 the laser is offered on the buttons too.
  void drawHint(int look) {
    hintDrawn = look;
    QImage image(640, kHintRows, QImage::Format_RGBA8888_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor back = colors[0]; back.setAlpha(235);
    painter.setBrush(back); painter.setPen(QPen(colors[1], 4));
    painter.drawRoundedRect(QRectF(2, 2, 636, kHintRows - 4), 26, 26);
    QFont title; title.setPixelSize(34); title.setBold(true);
    QFont body; body.setPixelSize(29);
    painter.setPen(Qt::white); painter.setFont(title);
    painter.drawText(QRectF(28, 16, 584, 46), Qt::AlignVCenter | Qt::AlignLeft, "Arrange by hand");
    painter.setFont(body); painter.setPen(QColor(225, 228, 236));
    const QStringList lines{
        "Unlocked: use the four-arrow handle",
        "Hold a button; pause on a free slot",
        "Hold the tab on the panel: move the panel",
        look ? "Laser: drag and release the trigger" : "Pull away from the cuff to cancel",
        "Touch Lock when finished"};
    for (int i = 0; i < lines.size(); ++i)
      painter.drawText(QRectF(28, 70 + i * 44, 584, 42), Qt::AlignVCenter | Qt::AlignLeft, lines[i]);
    painter.end();
    upload(hint, image, kHintW);
  }
  enum class Touch { None, Touching, Scrolling, Pressed };
  vr::IVROverlay *overlay;
  vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid, panel = vr::k_ulOverlayHandleInvalid;
  QString icon;
  QColor colors[4] = {QColor("#17283b"), QColor("#9d66ff"), QColor("#30b9ff"), QColor("#7050b8")};
  vr::TrackedDeviceIndex_t hand = vr::k_unTrackedDeviceIndexInvalid, other = vr::k_unTrackedDeviceIndexInvalid,
                           placedDevice = vr::k_unTrackedDeviceIndexInvalid;
  vr::HmdMatrix34_t placedOffset{};
  // The panel's handle (unlocked), and what is held or carried.
  vr::VROverlayHandle_t grip = vr::k_ulOverlayHandleInvalid;
  vr::HmdMatrix34_t gripPose{};
  bool gripPlaced = false, gripShown = false, gripHover = false, gripArmed = false, gripLaser = false, buttonLaser = false;
  int gripDrawn = -1;
  vr::VROverlayHandle_t lockButton = vr::k_ulOverlayHandleInvalid, hint = vr::k_ulOverlayHandleInvalid;
  vr::HmdMatrix34_t lockPose{}, hintPose{};
  bool lockPlaced = false, lockShown = false, lockHover = false, lockArmed = false, lockLaser = false;
  bool hintPlaced = false, hintShown = false, drawnLocked = true;
  int lockDrawn = -1, hintDrawn = -1;
  Hold holding = Hold::None;
  size_t holdItem = 0, grabItem = 0;
  qint64 holdSince = 0;
  Grab grab = Grab::None;
  vr::TrackedDeviceIndex_t grabDevice = vr::k_unTrackedDeviceIndexInvalid;
  bool grabByLaser = false, grabMoved = false, focusLost = false, triggerSeen = false;
  qint64 focusLostAt = 0;
  vr::HmdMatrix34_t grabRel{};
  WristSettings grabUndo;
  V3 grabStartAt, stillAt,stillAxis;
  qint64 grabSince = 0, stillSince = 0,settleSince=0,lastGrabTracked=0;
  std::optional<bracer::Spot> settledSpot;
  bool settledValid=false;
  V3 tip,laserTip{},laserForward{0,0,-1};
  bool haveTip = false, shown = false, armed = false, expanded = false;
  float closest = 1.0f, railClosest = 1.0f;
  bool railNear = false, railPressed = false;
  qint64 railMissLogged = -100000;
  QElapsedTimer uptime;
  int drawn = -1;
  std::vector<Item> items;
  // `module`: on the panel (or going down); `wanted`: asked for. `ready`: its page is drawn.
  QString module, wanted;
  bool ready = false, resizePage = false, laserOn = false;
  float auxRailSign=1;bool auxShown=false;
  float railT = 0.0f, panelT = 0.0f;
  vr::HmdMatrix34_t panelPose{};
  float panelBound = -1.0f;
  bool panelPlaced = false, panelShown = false;
  Touch touch = Touch::None;
  bool hovering = false;
  QPointF touchStart, touchLast;
  QElapsedTimer sinceDevices, sincePress, sinceMissLog, clock, touchSince, sinceHover, sinceActive, sinceViewed;
};

struct BracerPageState {
  std::unique_ptr<QWebEngineView> view;
  BridgePage *page=nullptr;
  bool loaded=false,await=false,keyboardNoted=false,laserDown=false,captureQueued=false,viewportReady=false;
  int layoutEpoch=0;
  double zoom=1.;
  QString showing,railJson;
  QByteArray previousHash;
  QElapsedTimer dirty,input,upload,show,used,scrollClock;
  QPointF scroll,scrollAt;
  QPoint laserAt;
  std::function<void()> showModule,ensureView,grabNow,flushScroll,pollLaser,refreshRail;
  std::function<void(bool)> copy;
  std::unique_ptr<QTimer> timer;
};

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
  // Stay visible while Steam's dashboard is open (the toggle lives in its bar). Over Desktop, games
  // or other utilities it takes the laser only while it is aimed at (LaserGate).
  if (error == vr::VROverlayError_None)
    error = overlay->SetOverlayFlag(handle, vr::VROverlayFlags_VisibleInDashboard, true);
  if (error == vr::VROverlayError_None)
    error = overlay->SetOverlayFlag(handle, vr::VROverlayFlags_SendVRSmoothScrollEvents, true);
  overlay->SetOverlayFlag(handle, vr::VROverlayFlags_IsPremultiplied, true);
  if (error != vr::VROverlayError_None) {
    std::fprintf(stderr, "Overlay setup failed: %d\n", int(error));
    overlay->DestroyOverlay(handle); vr::VR_Shutdown(); return 1;
  }
  panelPose.placeFromSaved();
  overlay->SetOverlaySortOrder(handle,4);
  // A second surface that can show the Command Bar on its own. Without it the bar simply
  // stays on the panel.
  vr::VROverlayHandle_t stripHandle = vr::k_ulOverlayHandleInvalid;
  if (overlay->CreateOverlay(testMode() ? "com.framework.bar.test" : "com.framework.bar",
                             "FrameWork Command Bar", &stripHandle) == vr::VROverlayError_None) {
    overlay->SetOverlayInputMethod(stripHandle, vr::VROverlayInputMethod_Mouse);
    overlay->SetOverlaySortOrder(stripHandle,5);
    overlay->SetOverlayFlag(stripHandle, vr::VROverlayFlags_VisibleInDashboard, true);
    overlay->SetOverlayFlag(stripHandle, vr::VROverlayFlags_IsPremultiplied, true);
  } else {
    stripHandle = vr::k_ulOverlayHandleInvalid;
  }
  PanelPose stripPose(overlay, stripHandle);
  stripPose.placement.up = 0.25f;
  // The Bracer button (the icon sits beside the panel page).
  WristMenu wrist(overlay, QFileInfo(QString::fromLocal8Bit(argv[1])).absolutePath() + "/framework.svg");
  WristMenu secondaryWrist(overlay,QFileInfo(QString::fromLocal8Bit(argv[1])).absolutePath()+"/framework.svg","secondary");
  LaserGate laserGate(overlay);
  wrist.gate = &laserGate;secondaryWrist.gate=&laserGate;
  // `split*`: page rows (pixels) where the bar ends and the panel body begins, reported by
  // the page. `splitActive`: the two surfaces currently show separate bands of the page.
  BarPanelRelease barRelease;
  bool saveBarRelease=false;
  bool &stripNeedsPlace=barRelease.pending;
  bool stripDetached = false, stripShown = false, splitActive = false, sparsePage = false;
  int splitStrip = 0, splitBody = 0;
  // Where a detached bar is docked above the window: -1 free, 0 left, 1 middle, 2 right, or
  // 3 across the window's whole width.
  BarDockBinding barBinding;
  int &stripDock=barBinding.position;
  // A detached bar's own width in metres (its end is dragged); 0 keeps the panel's width.
  float stripWidth = 0.0f;
  QJsonObject &barMonitorTarget=barBinding.target;QElapsedTimer sinceBarMonitor;MonitorFollow barMonitorFollow;
  bool &barMonitorOn=barBinding.monitor,&barSteamOn=barBinding.steam;
  auto barMonitorFresh=[&](){return barMonitorOn && sinceBarMonitor.isValid() && sinceBarMonitor.elapsed()<750 && !barMonitorTarget.isEmpty();};
  bool monitorWasOn=false;
  // `stripPagePx`: the bar's width in page pixels when it is narrower than the page, else 0.
  // `stripFraction`: that width as a part of the page, for the page.
  int stripPagePx = 0;
  double stripFraction = 1.0;
  bool stripSaved = false;
  int lastStripDock = -1;
  bool pushPanelStateLater = false;
  // `pagePanelW`: the panel's width in page pixels when the page is wider than the panel (a bar
  // across the window), else 0. `panelFraction`: that width as a part of the page, for the page.
  int pagePanelW = 0;
  double panelFraction = 1.0;
  // After the page is resized or zoomed, the bar/panel split it reported is stale until it
  // reports again; frames wait briefly for that so the panel never shows a misplaced band.
  bool awaitLayout = false, layoutInFlight = false;
  QElapsedTimer sinceResize; sinceResize.start();
  VulkanUploader uploader;
  uploader.init(kPageW, kTexH);
  QByteArray previousStripHash;
  // A Command Bar docked across the window is drawn by a page of its own (bar.html), as wide as
  // the window and as tall as the bar, so the panel's page keeps the panel's width: pages are
  // drawn in software here, and each frame costs in proportion to the page's size. The panel
  // page keeps the bar's state and actions; the bar page shows a copy and passes taps back.
  // `barMode`: the bar page is up and showing the bar. `barH`: the bar's height it reported.
  std::unique_ptr<QWebEngineView> barView;
  BridgePage *barPage = nullptr;
  bool barLoaded = false, barMode = false, barNeedsAll = true;
  // The docked bar's page is not yet laid out for the width the window now gives it: the bar
  // takes that width at once, showing its last picture on a canvas until the page catches up.
  bool barFollowing = false;
  int barLaidW = 0;  // the width (pixels) the bar's page last reported drawing at
  int barH = 0;
  QElapsedTimer sinceBarDirty, sinceBarInput, sinceBarUpload;
  sinceBarDirty.start(); sinceBarInput.start(); sinceBarUpload.start();
  QWebEngineView *moveTarget = nullptr, *wheelTarget = nullptr;
  // The wrist's module panel: a second copy of the panel page (`?view=wrist`) showing one module,
  // made when a module is first opened from the arm and let go after 5 minutes unused. Its
  // requests to the service carry ids from kWristRpc up, so their replies come back to it.
  std::array<BracerPageState,2> bracerPages;
  auto &wristView=bracerPages[0].view;
  auto &wristPage=bracerPages[0].page;
  auto &wristLoaded=bracerPages[0].loaded;
  QString lastStateScript;
  constexpr int kWristRpc=600000000;
  std::function<void()> refreshWristRail,pollWristLaser;

  QWebEngineView view;
  view.resize(600, 720);
  view.setAttribute(Qt::WA_TranslucentBackground);
  auto *page = new BridgePage(&view);
  page->setBackgroundColor(Qt::transparent);
  // Its tap sounds also play for the wrist's native buttons, which are not taps on the page.
  page->settings()->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, false);
  view.setPage(page);
  bool open = false, shown = false, leftDown = false, loaded = false;
  QWebEngineView *pressedView=&view;
  bool stowed = false;  // docked, with its window closed: hidden (PanelPose::away)
  // One of the streaming PC's tabs (Desktop, Library, Settings) is selected (the service says so):
  // the panel and the Command Bar are put away like `stowed`, a free bar too, until the FrameWork
  // button lifts it.
  bool covered = false, coverLifted = false;
  auto coverHides = [&]() { return covered && !coverLifted && !panelPose.monitorRequested() && !barMonitorOn && !barSteamOn; };
  auto independentBar=[&](){return stripDetached;};
  auto barAvailable=[&](){return barBinding.available(barMonitorFresh(),!barSteamOn || panelPose.steamSpan()>0);};
  QPoint lastMouse(300, 360);
  vr::TrackedDeviceIndex_t lastPointer = vr::k_unTrackedDeviceIndexInvalid;
  QByteArray previousImageHash;
  // Frames are copied from the page only while something may be changing: for a moment after a
  // click or scroll (`sinceInput`) and after the page reports a change (`sinceDirty`, which
  // includes the laser moving onto another element); otherwise every 2 s.
  QElapsedTimer sinceInput, sinceUpload, sinceDirty;
  // The page is moving on purpose (a module sliding out of the rail): frames are copied at about
  // 60 fps until `motionMs` has passed since `sinceMotion`, then at the usual 20 fps.
  QTimer imageTimer;  // copies the page into the headset (see copyFrame)
  QElapsedTimer sinceMotion;
  qint64 motionMs = 0;
  auto moving = [&]() { return motionMs > 0 && sinceMotion.isValid() && sinceMotion.elapsed() < motionMs; };
  sinceInput.start(); sinceUpload.start(); sinceDirty.start();
  // Copies a frame at once (the page just reported a change); set once the frame timer exists.
  std::function<void()> grabNow;
  bool panelCaptureQueued=false;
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
  // The widest the detached bar may be: docked above the window, the window's width (Steam's
  // own surface), else the general limit.
  auto barMaxWidth = [&]() {
    const float span = barMonitorFresh()?float(barMonitorTarget.value("width_m").toDouble()):barSteamOn?panelPose.steamSpan():panelPose.windowSpan();
    return stripDock >= 0 && span > 0 ? std::clamp(span, kMinWidth, kBarFull) : kMaxWidth;
  };
  // A docked bar dragged out to the window's whole width keeps the window's width as it changes.
  auto chooseBarWidth = [&](float dragged) {
    const float most = barMaxWidth();
    // (Within a few centimetres of the window's end counts: the end is hard to hit exactly.)
    stripWidth = stripDock >= 0 && dragged >= most - std::max(0.03f, most * 0.03f) ? kBarFull
                                                                                 : std::clamp(dragged, kMinWidth, most);
  };
  // The docked bar's width now: its own, or the window's.
  auto dockedBarWidth = [&]() {
    if (stripDock == 3) return barMonitorFresh()?float(barMonitorTarget.value("width_m").toDouble()):barSteamOn?panelPose.steamSpan():panelPose.windowSpan();
    return stripWidth > 0 ? std::min(stripWidth, barMaxWidth()) : panelPose.widthMeters();
  };
  // ... in pixels of its own page, the panel's page being `panelPx` wide.
  auto barPixels = [&](int panelPx) {
    const float barM = dockedBarWidth();
    if (!(barM > 0 && panelPose.widthMeters() > 0)) return panelPx;
    return std::clamp(int(std::lround(panelPx * barM / panelPose.widthMeters())), stripDock == 3 ? panelPx : 120, kBarPageW);
  };
  auto barColumns = [&](int panelPx) {
    if (barMode || !stripDetached || stripDock == 3 || stripWidth <= 0 || panelPose.targetWidthMeters() <= 0) return 0;
    const float width = std::min(stripWidth, barMaxWidth());
    return std::max(120, int(std::lround(panelPx * width / panelPose.targetWidthMeters())));
  };
  // The bar's part of a page `pageW` wide, for the next upload and for the page's layout.
  auto updateBarColumns = [&](int panelPx, int pageW) {
    const int cols = barColumns(panelPx);
    stripPagePx = cols > 0 && cols < pageW - 4 ? cols : 0;
    const double barFraction = stripPagePx > 0 ? double(stripPagePx) / pageW : 1.0;
    if (std::abs(barFraction - stripFraction) > 0.0005) { stripFraction = barFraction; pushPanelStateLater = true; }
  };
  auto applyPixelsNow = [&]() {
    SlowLog slow("page layout");
    pixelsPending = false; sinceRelayout.restart();
    Pixels px = panelPose.pixels();
    // Docked with the Command Bar on its own surface, the panel keeps the window's full height:
    // the page grows by the rows the bar takes, and the panel shows the page from below them.
    if (!barMode && stripDetached && splitBody > 0 && panelPose.attached()) px.h = std::min(kTexH, px.h + splitBody);
    // A bar docked across the window is as wide as the window: the page widens to it and the
    // panel shows only its own width, from the left of the page.
    // A detached bar with a width of its own does the same when wider than the panel, and
    // when narrower shows only its own width of the page, from the left.
    // (While a surface is resized it shows its last picture on a canvas; see relayoutDue.)
    int pageW = px.w;
    const float span = panelPose.windowSpan();
    if (barMode) {
      // A docked bar has a page of its own, as wide as the bar (up to the whole window); this
      // page is the panel alone.
      int barW = barPixels(px.w);
      // The window's measured width wavers by a few pixels; don't re-lay the bar out for that.
      if (std::abs(barW - barView->width()) <= 8 && barView->width() > 0) barW = barView->width();
      const int barRows = std::clamp(barH > 0 ? barH : 200, 32, kTexH);
      if (barView->width() != barW || barView->height() != barRows) {
        barView->resize(barW, barRows);
        previousStripHash.clear(); sinceBarInput.restart();
      }
      if (std::abs(barView->zoomFactor() - px.zoom) > 0.001) { barView->setZoomFactor(px.zoom); previousStripHash.clear(); }
    } else if (stripDetached && stripDock == 3 && span > 0 && panelPose.widthMeters() > 0) {
      pageW = std::clamp(int(std::lround(px.w * span / panelPose.widthMeters())), px.w, kPageW);
      // The window's measured width wavers by a few pixels; don't re-lay the page out for that.
      if (view.width() > px.w && std::abs(pageW - view.width()) <= 8) pageW = view.width();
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
    // While a resize grip is held, each layout is waited for (the page reports it once drawn)
    // and shown before the next is asked for.
    const bool held = panelPose.resizing() || stripPose.resizing();
    if (relayout && held) layoutInFlight = true;
    if (relayout && (stripDetached || held)) {
      awaitLayout = true; sinceResize.restart();
      page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.relayout&&FrameWorkUI.relayout()");
    }
  };
  // While a resize grip is held the page is laid out for the size of the moment continuously, but
  // one layout at a time: the next is asked for once the last is on screen (`layoutInFlight`).
  // Asking every 60 ms regardless queued layouts faster than the software renderer draws them
  // (it and this thread used most of a core each), so the edge lagged the hand and the picture
  // jumped between sizes. Between layouts the surface follows the hand on a canvas (fillCanvas).
  auto resizeHeld = [&]() { return panelPose.resizing() || stripPose.resizing(); };
  auto relayoutDue = [&]() {
    if (panelPose.windowResizing()) return false;
    if (resizeHeld()) return !layoutInFlight || sinceRelayout.elapsed() > 600;
    return !panelPose.grabbing() || sinceRelayout.elapsed() > 60;
  };
  auto applyPixels = [&]() {
    pixelsPending = true;
    if (!resizeHeld() && relayoutDue()) applyPixelsNow();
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
    if (panelTex.w > 0) {
      const bool split = !barMode && splitActive;
      const float top = split ? float(splitBody) / panelTex.h : 0.0f;
      // Docked, the page has the bar's rows above the panel's full height (see applyPixelsNow).
      const float rows = panelPose.heightMeters() * panelTex.d / panelTex.h;
      const vr::VRTextureBounds_t b{0.0f, top, std::min(1.0f, panelPose.widthMeters() * panelTex.d / panelTex.w),
                                    std::min(1.0f, split && panelPose.attached() ? top + rows : rows)};
      overlay->SetOverlayTextureBounds(handle, &b);
    }
    if (barTex.w > 0 && splitActive) {
      const vr::VRTextureBounds_t b{0.0f, 0.0f, std::min(1.0f, stripPose.widthMeters() * barTex.d / barTex.w), 1.0f};
      overlay->SetOverlayTextureBounds(stripHandle, &b);
    }
  };
  // Matches both surfaces to the texture now on screen: which band of the page each shows,
  // its mouse space, and where the panel body sits once the bar has its own surface.
  // Where the bar's surface goes and how big it is, from its size in page pixels at the panel's
  // page density (`density`).
  auto placeBar = [&](float barWidth, float barHeight) {
    if (stripNeedsPlace) {
      barRelease.apply(stripPose,barWidth,barHeight);stripSaved=true;saveBarRelease=true;
      const V3 centre=stripPose.centre();
      sendLine(QJsonObject{{"type", "log"}, {"text", QString("Command Bar detached at %1 %2 %3, %4 x %5 m")
          .arg(centre.x, 0, 'f', 2).arg(centre.y, 0, 'f', 2).arg(centre.z, 0, 'f', 2)
          .arg(barWidth, 0, 'f', 2).arg(barHeight, 0, 'f', 3)}});
    } else if (!stripPose.sizing()) {
      // (While its end is dragged the bar follows the controller instead.)
      stripPose.setDimensions(barWidth, barHeight);
    }
  };
  auto applySplit = [&](int pw, int ph) {
    if (barMode) {
      // The panel shows its whole page; the bar's surface its own page (copyBar).
      const bool panelSizing = panelTex.w > 0;
      const vr::VRTextureBounds_t mainBounds{0.0f, 0.0f, 1.0f, 1.0f};
      if (!panelSizing) overlay->SetOverlayTextureBounds(handle, &mainBounds);
      panelPose.setCrop(0.0f);
      panelPose.setRowOffset(0);
      const MouseMap mainMap = panelSizing ? MouseMap{panelTex.w, panelTex.h, 0} : MouseMap{pw, ph, 0};
      if (mainMap.w != gMainMap.w || mainMap.h != gMainMap.h) {
        const vr::HmdVector2_t scale = {{float(mainMap.w), float(mainMap.h)}};
        overlay->SetOverlayMouseScale(handle, &scale);
      }
      gMainMap = mainMap;
      applySizingBounds();
      applyPixels();
      return;
    }
    const bool split = stripDetached && stripHandle != vr::k_ulOverlayHandleInvalid &&
        splitStrip > 8 && splitBody >= splitStrip && splitBody < ph - 32;
    const float top = split ? float(splitBody) / ph : 0.0f;
    const bool panelSizing = panelTex.w > 0;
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
      placeBar(barCols / density, splitStrip / density);
      const int mapCols = barTex.w > 0 ? barTex.w : barCols;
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
    const QString script = "window.frameworkPanel&&frameworkPanel.setState&&frameworkPanel.setState(" +
        jsValue(QJsonObject{{"attached", panelPose.attached()}, {"stripDetached", stripDetached},
                            {"stripDock", stripDock}, {"panelFraction", panelFraction},
                            {"stripFraction", stripFraction}, {"stripSized", stripWidth > 0},
                            {"barView", barMode}, {"wrist", wrist.settings.json()}, {"wristSecondary",secondaryWrist.settings.json()},
                            {"zoom", double(panelPose.zoomLevel())}}) + ")";
    page->runJavaScript(script);
    // The wrist's page shows the same Settings (its panel and bar facts only matter there).
    for(auto &p:bracerPages)if(p.loaded)p.page->runJavaScript(script);
  };
  panelPose.resized = applyPixels;
  // Dragging the detached bar's end: the page is laid out again for its new width.
  stripPose.resized = [&]() {
    if (!stripPose.resizing()) return;
    const bool first = stripWidth <= 0;
    chooseBarWidth(stripPose.targetWidthMeters());
    if (first) pushPanelStateLater = true;  // Settings: the bar now has a width of its own
    // The bar follows the hand on its canvas; the page is laid out for the new width once the
    // hand pauses.
    applyPixels();
    sinceInput.restart();
  };
  panelPose.changed = pushPanelState;
  auto savePlacement = [&]() {
    panelPose.remember();
    if (splitActive) stripPose.remember();
    QJsonObject saved = panelPose.savedPlacement().json();
    saved.insert("strip", QJsonObject{{"detached", stripDetached}, {"right", stripPose.placement.right},
                                      {"up", stripPose.placement.up}, {"ahead", stripPose.placement.ahead},
                                      {"dock", stripDock}, {"width", stripWidth},
                                      {"lastDock", stripDetached ? stripDock : lastStripDock},
                                      {"placed", stripSaved || splitActive}});
    saved.insert("wrist", wrist.settings.json());saved.insert("wristSecondary",secondaryWrist.settings.json());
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
    stripWidth = Placement::finiteIn(bar.value("width"), kMinWidth, kBarFull) ? float(bar.value("width").toDouble()) : 0.0f;
    // Earlier versions stopped a docked bar at 1.40 m: one saved at that limit was as wide as allowed.
    if (stripDock >= 0 && stripWidth >= kMaxWidth - 0.01f && stripWidth < kBarFull) stripWidth = kBarFull;
    lastStripDock = std::clamp(bar.value("lastDock").toInt(stripDock), -1, 3);
    stripSaved = bar.value("placed").toBool(false) || stripDetached;  // it has had a place of its own
    stripNeedsPlace = false;
  };
  auto hideStrip = [&]() {
    if (stripShown) { overlay->HideOverlay(stripHandle); stripShown = false; previousStripHash.clear(); }
  };
  QString pendingPanelDock,pendingBarDock;QElapsedTimer sincePanelDrop,sinceBarDrop;
  auto monitorSnap=[&](const QJsonObject &arg){
    const QString key=arg.value("screen").toString()+"|"+arg.value(arg.value("component").toString()=="panel"?"side":"bar").toString();
    if(arg.value("component").toString()=="panel"){pendingPanelDock=key;sincePanelDrop.restart();}
    else{pendingBarDock=key;sinceBarDrop.restart();}
    sendLine(QJsonObject{{"type","monitor_snap"},{"arg",arg}});};
  panelPose.monitorSnapped=[&](const QString &id,const QString &position){
    monitorSnap(QJsonObject{{"component","panel"},{"screen",id.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(id)},
                           {"side",position}});
  };
  auto endGrabs = [&]() {
    const bool stripMoved = stripPose.moving(), stripResized = stripPose.resizing();
    const bool a = panelPose.endGrab(), b = stripPose.endGrab();
    if (stripResized) {
      chooseBarWidth(stripPose.targetWidthMeters());
      applyPixelsNow();
    }
    if (b && stripMoved) {
      const auto drop=panelPose.findDrop(stripPose,true,true);
      if(drop.valid)sendLine(QJsonObject{{"type","log"},{"text",QString("Docked %1").arg(drop.caption(true))}});
      barMonitorOn=drop.valid && !drop.steam;barSteamOn=drop.valid && drop.steam;
      barMonitorTarget=barMonitorOn?drop.monitor:QJsonObject{};sinceBarMonitor.restart();
      stripDock=drop.valid?drop.top:-1;
      stripNeedsPlace=false;
      if(drop.valid)stripPose.hold(drop.pose,drop.width,drop.height,drop.curvature);
      else stripPose.flatten();
      const QString place=stripDock==0?"left":stripDock==1?"center":stripDock==2?"right":"free";
      monitorSnap(QJsonObject{{"component","bar"},{"screen",barMonitorOn?drop.monitor.value("id"):QJsonValue(QJsonValue::Null)},
                             {"bar",barSteamOn?"steam-"+place:place}});
      if(stripDock<0 && stripWidth>=kBarFull)stripWidth=std::clamp(stripPose.widthMeters(),kMinWidth,kMaxWidth);
      pushPanelStateLater = true;
    }
    return a || b;
  };
  vr::VROverlayHandle_t previewHandle=vr::k_ulOverlayHandleInvalid;
  QString previewImageKey;bool previewShown=false;QImage previewImage;
  auto previewDrop=[&](const PanelPose::DockDrop &drop,bool bar) {
    if(!drop.valid) {if(previewShown){overlay->HideOverlay(previewHandle);previewShown=false;}return;}
    if(previewHandle==vr::k_ulOverlayHandleInvalid) {
      if(overlay->CreateOverlay(testMode()?"com.framework.dock-preview.test":"com.framework.dock-preview","Dock here",&previewHandle)!=vr::VROverlayError_None)return;
      overlay->SetOverlayInputMethod(previewHandle,vr::VROverlayInputMethod_None);
      overlay->SetOverlayFlag(previewHandle,vr::VROverlayFlags_VisibleInDashboard,true);
      overlay->SetOverlaySortOrder(previewHandle,7);
      overlay->SetOverlayFlag(previewHandle,vr::VROverlayFlags_IsPremultiplied,true);
    }
    const QString text=drop.caption(bar);
    const int h=std::clamp(int(640*drop.height/std::max(0.05f,drop.width)),48,1024);
    const QString key=text+QString::number(h);
    if(key!=previewImageKey) {
      previewImage=QImage(640,1024,QImage::Format_ARGB32_Premultiplied);previewImage.fill(Qt::transparent);
      QPainter painter(&previewImage);painter.setRenderHint(QPainter::Antialiasing);
      painter.setBrush(QColor(116,72,190,55));painter.setPen(QPen(QColor(186,145,255,240),5));
      painter.drawRoundedRect(QRectF(4,4,632,h-8),12,12);
      QFont font=painter.font();font.setPixelSize(std::min(24,h-16));font.setBold(true);painter.setFont(font);
      painter.setPen(Qt::white);painter.drawText(QRect(10,6,620,std::min(h-12,44)),Qt::AlignCenter,text);painter.end();
      if(!uploader.upload(overlay,previewHandle,previewImage.constBits(),640,1024,3)) {
        auto rgba=previewImage.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        if(overlay->SetOverlayRaw(previewHandle,rgba.bits(),640,1024,4)!=vr::VROverlayError_None)return;
      }
      previewImageKey=key;
    }
    auto pose=drop.pose;for(int r=0;r<3;++r)pose.m[r][3]+=pose.m[r][2]*0.012f;
    const vr::VRTextureBounds_t bounds{0,0,1,float(h)/1024};
    overlay->SetOverlayTextureBounds(previewHandle,&bounds);
    overlay->SetOverlayTexelAspect(previewHandle,drop.width*h/(640*drop.height));
    overlay->SetOverlayWidthInMeters(previewHandle,drop.width);
    overlay->SetOverlayCurvature(previewHandle,drop.curvature);
    overlay->SetOverlayTransformAbsolute(previewHandle,vr::TrackingUniverseStanding,&pose);
    if(!previewShown){overlay->ShowOverlay(previewHandle);previewShown=true;}
  };
  bool keyboardShown = false,desktopKeyboard=false;
  QString keyboardField;
  // The surface the keyboard types into: the panel (`handle`, `page`) or the Bracer panel.
  vr::VROverlayHandle_t keyboardOwner = handle;
  QWebEnginePage *keyboardPage = page;
  // Its surface is still up: the panel open, or the Bracer panel showing a module.
  auto keyboardOwnerUp = [&]() {
    if(desktopKeyboard)return true;
    return keyboardOwner==handle?open:keyboardOwner==wrist.panelHandle()?wrist.panelWanted():keyboardOwner==secondaryWrist.panelHandle() && secondaryWrist.panelWanted();
  };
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
      keyboardPage->runJavaScript("window.fwKeyboard&&fwKeyboard.text(" + jsString(value) + ")",
                          [](const QVariant &result) {
        if (!result.toBool()) std::fprintf(stderr, "SteamVR keyboard field is no longer available\n");
      });
    }
    if (finished) {
      keyboardShown = false;
      keyboardField.clear();
      keyboardPage->runJavaScript("window.fwKeyboard&&fwKeyboard.done()");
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
                   static_cast<unsigned long long>(keyboardOwner),
                   static_cast<unsigned long long>(event.data.keyboard.uUserValue),
                   static_cast<unsigned long long>(keyboardGeneration), keyboardShown);
    }
    if (!keyboardOwnerUp() || !keyboardShown || (global && event.data.keyboard.overlayHandle != keyboardOwner) ||
        (event.data.keyboard.uUserValue && event.data.keyboard.uUserValue != keyboardGeneration)) return;
    if(desktopKeyboard && global && (event.eventType==vr::VREvent_KeyboardDone ||
        event.eventType==vr::VREvent_KeyboardClosed || event.eventType==vr::VREvent_KeyboardClosed_Global)){
      // The global queue is drained before the owner's overlay queue. Let its
      // final characters arrive before a global close clears keyboard state.
      const auto generation=keyboardGeneration;
      QTimer::singleShot(0,[&,generation](){if(generation==keyboardGeneration && desktopKeyboard){keyboardShown=false;desktopKeyboard=false;keyboardField.clear();}});
      return;
    }
    switch (event.eventType) {
      case vr::VREvent_KeyboardCharInput:
        if(desktopKeyboard){
          // Minimal keyboard events are delivered to both queues on some runtimes.
          // Consume only the owner's overlay queue to avoid typing twice.
          if(!global){const QString text=QString::fromUtf8(event.data.keyboard.cNewInput,int(strnlen(event.data.keyboard.cNewInput,sizeof(event.data.keyboard.cNewInput))));
            if(!text.isEmpty())sendLine(QJsonObject{{"type","desktop_key"},{"text",text}});}
        }else keyboardText(false);
        break;
      case vr::VREvent_KeyboardDone: if(desktopKeyboard){keyboardShown=false;desktopKeyboard=false;}else keyboardText(true); break;
      case vr::VREvent_KeyboardClosed:
      case vr::VREvent_KeyboardClosed_Global:
        keyboardShown = false;
        keyboardField.clear();
        keyboardPage->runJavaScript("window.fwKeyboard&&fwKeyboard.done()");
        break;
      default: break;
    }
  };
  // The SteamOS/SteamVR system keyboard for a field on `owner`'s page; text comes back as events.
  auto openKeyboard = [&](vr::VROverlayHandle_t owner, QWebEnginePage *target, const QJsonObject &object) {
    desktopKeyboard=false;
    const QString field = object.value("id").toString();
    if (field.isEmpty() || field.size() > 240 || !target) return;
    const QByteArray text = object.value("text").toString().left(100).toUtf8();
    const QByteArray description = object.value("description").toString().left(60).toUtf8();
    const int max = std::clamp(object.value("max").toInt(100), 1, 100);
    if (testMode()) {
      sendLine(QJsonObject{{"type", "keyboard"}, {"text", QString::fromUtf8(text)},
                           {"description", QString::fromUtf8(description)},
                           {"owner", owner == handle ? "panel" : "wrist"}});
      return;
    }
    if (keyboardShown && owner == keyboardOwner && field == keyboardField) {
      std::fprintf(stderr, "FrameWork keyboard reused for current field\n");
      return;
    }
    if (keyboardShown) {
      overlay->HideKeyboard(); keyboardShown = false;
      if (keyboardOwner != owner) keyboardPage->runJavaScript("window.fwKeyboard&&fwKeyboard.done()");
    }
    ++keyboardGeneration;
    const vr::EVROverlayError error = overlay->ShowKeyboardForOverlay(
        owner, vr::k_EGamepadTextInputModeNormal, vr::k_EGamepadTextInputLineModeSingleLine,
        0,
        description.constData(), uint32_t(max), text.constData(), keyboardGeneration);
    keyboardShown = error == vr::VROverlayError_None;
    keyboardTraceCount = 0;
    std::fprintf(stderr, "FrameWork keyboard opened for the %s result=%d token=%llu\n",
                 owner == handle ? "panel" : "Bracer panel", int(error),
                 static_cast<unsigned long long>(keyboardGeneration));
    if (keyboardShown) {
      keyboardOwner = owner; keyboardPage = target;
      keyboardField = field;
      lastKeyboardText = QString::fromUtf8(text);
      keyboardOpened.restart();
      target->runJavaScript("window.fwKeyboard&&fwKeyboard.sync(" + jsString(lastKeyboardText) + ")");
    }
    if (!keyboardShown) std::fprintf(stderr, "ShowKeyboardForOverlay failed: %d\n", int(error));
  };
  // The arm's shortcut shows SteamVR's keyboard immediately, independently of
  // a module page or PC capture. Desktop input still uses the authorized bridge.
  auto showDesktopKeyboard=[&](bool on){
    if(keyboardShown)overlay->HideKeyboard();
    if(keyboardPage)keyboardPage->runJavaScript("window.fwKeyboard&&fwKeyboard.done()");
    keyboardShown=false;desktopKeyboard=false;keyboardField.clear();
    keyboardOwner=handle;keyboardPage=page;
    if(!on)return;
    ++keyboardGeneration;
    const auto result=overlay->ShowKeyboardForOverlay(keyboardOwner,vr::k_EGamepadTextInputModeNormal,
        vr::k_EGamepadTextInputLineModeSingleLine,vr::KeyboardFlag_Minimal,"SteamVR keyboard",256,"",keyboardGeneration);
    desktopKeyboard=keyboardShown=result==vr::VROverlayError_None;
    if(!keyboardShown)sendLine(QJsonObject{{"type","log"},{"text",QString("SteamVR keyboard failed: %1").arg(int(result))}});
  };
  // The keyboard goes when its surface does.
  auto closeKeyboardIfGone = [&]() {
    if (keyboardShown && !keyboardOwnerUp()) {
      overlay->HideKeyboard(); keyboardShown = false; keyboardField.clear();
      if (keyboardPage) keyboardPage->runJavaScript("window.fwKeyboard&&fwKeyboard.done()");
    }
  };
  auto setOpen = [&](bool next) {
    if (next && !open) {
      coverLifted = covered;  // opened on purpose over the PC's tabs: shown there
      panelPose.placeFromSaved();
      // A detached Bar already has a world pose this session. Reopening the
      // Panel must not replace that pose with its clamped gaze-relative save.
      if (stripDetached && !stripNeedsPlace && !splitActive) stripPose.placeFromSaved();
      sinceInput.restart();
    }
    if (!next && endGrabs()) savePlacement();
    open = next;
    if (!open) hideStrip();
    if (!open && keyboardShown && keyboardOwner == handle) { overlay->HideKeyboard(); keyboardShown = false; keyboardField.clear(); }
    if (!open && shown) { overlay->HideOverlay(handle); shown = false; }
    if (!open) previousImageHash.clear();
    sendLine(QJsonObject{{"type", "menu"}, {"open", open}});
  };
  std::function<void(const QJsonObject &)> panelAction;
  std::function<void()> pullBar;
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
      if (object.value("action").toString() == "bar") {
        // The panel page's (hidden) bar changed: its copy goes to the bar's own page.
        QTimer::singleShot(0, [&]() { if (pullBar) pullBar(); });
        return;
      }
      if (!open) return;
      if (object.value("action").toString() == "motion") {
        motionMs = std::clamp<qint64>(object.value("ms").toInteger(), 0, 1000) + 100;
        sinceMotion.restart(); sinceDirty.restart();
        if (imageTimer.interval() != 16) imageTimer.setInterval(16);
        return;
      }
      if (object.value("action").toString() == "dirty") {
        // The page changed (or is animating): copy frames for a moment, the first one now.
        sinceDirty.restart();
        // Outside the console callback: copying renders the view.
        if (!panelCaptureQueued) {
          panelCaptureQueued=true;
          QTimer::singleShot(int(std::max<qint64>(0,45-sinceUpload.elapsed())), [&]() {
            panelCaptureQueued=false;if (grabNow) grabNow();
          });
        }
        return;
      }
      panelAction(object);
    }
  };
  panelAction = [&](const QJsonObject &object) {
    {
      const QString action = object.value("action").toString();
      if (action == "wristTest") {
        (object.value("bracer").toString()=="secondary"?secondaryWrist:wrist).test(object);
        return;
      }
      if (action == "wrist") {
        // Settings: the Bracer button's hand, size, viewing angle and place on the controller.
        auto &selected=object.value("bracer").toString()=="secondary"?secondaryWrist:wrist;
        auto &other=&selected==&wrist?secondaryWrist:wrist;
        auto next=selected.settings;next.load(object);
        if(!next.layoutFree()){sendLine(QJsonObject{{"type","log"},{"text","Bracer fit rejected: buttons overlap"}});savePlacement();pushPanelState();return;}
        selected.settings=next;selected.apply();
        if(object.contains("hand")){other.settings.left=!selected.settings.left;other.apply();}
        savePlacement(); pushPanelState();
        if (refreshWristRail) refreshWristRail();
        return;
      }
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
          monitorSnap(QJsonObject{{"component","bar"},{"screen",QJsonValue(QJsonValue::Null)},{"bar",on?"free":"panel"}});
          barBinding.detach();lastStripDock=-1;
          stripDetached = on;stripNeedsPlace=false;
          if (on) {
            barRelease.begin(panelPose);stripWidth=0;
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
        if (!stripDetached) { stripDetached = true;barRelease.begin(panelPose); }
        if(barMonitorOn || barSteamOn || panelPose.monitorRequested()) {
          const QString id=barMonitorOn?barMonitorTarget.value("id").toString():panelPose.monitorId();
          const QString alignment=place==0?"left":place==1?"center":place==2?"right":"across";
          monitorSnap(QJsonObject{{"component","bar"},{"screen",place<0||barSteamOn?QJsonValue(QJsonValue::Null):QJsonValue(id)},
                                 {"bar",place<0?"free":barSteamOn?"steam-"+alignment:alignment}});
          if(place<0){barMonitorOn=false;barSteamOn=false;barMonitorTarget={};}
        }
        stripDock = place;
        if(place>=0)stripNeedsPlace=false;
        stripWidth = 0.0f;  // a width chosen in Settings replaces one dragged by hand
        applyPixels();
        if (place < 0) stripPose.flatten();
        previousImageHash.clear(); sinceInput.restart();
        pushPanelState(); savePlacement();
      } else if (action == "grab" && leftDown && object.value("mode").toString() == "strip") {
        if (splitActive) {
          const Pixels px = stripPose.pixels();
          if(barBinding.beginMove(stripPose,lastPointer,
              QPoint(int(double(lastMouse.x()) * px.w / std::max(1, gStripMap.w)),
                     int(double(lastMouse.y()) * px.h / std::max(1, gStripMap.h))))){
            stripNeedsPlace=false;
            monitorSnap(QJsonObject{{"component","bar"},{"screen",QJsonValue(QJsonValue::Null)},{"bar","free"}});
            pushPanelStateLater=true;
          }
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
        openKeyboard(handle, page, object);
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
  // The bar's own page (see barView): made the first time a bar goes across the window.
  const QString barHtml = QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteDir().filePath("bar.html");
  std::function<void()> grabBarNow;
  pullBar = [&]() {
    if (!barMode || !barPage) return;
    const bool all = barNeedsAll;
    page->runJavaScript(QString("window.FrameWorkUI&&FrameWorkUI.barPayload?FrameWorkUI.barPayload(%1):''")
                            .arg(all ? "true" : "false"), [&, all](const QVariant &result) {
      const QByteArray json = result.toString().toUtf8();
      if (json.isEmpty() || !barPage || !QJsonDocument::fromJson(json).isObject()) return;
      if (all) barNeedsAll = false;
      barPage->runJavaScript("window.fwBar&&fwBar.show(" + QString::fromUtf8(json) + ")");
    });
  };
  auto ensureBarView = [&]() {
    if (barView || !QFileInfo::exists(barHtml)) return;
    barView = std::make_unique<QWebEngineView>();
    barView->resize(kPageW, 200);
    barView->setAttribute(Qt::WA_TranslucentBackground);
    barPage = new BridgePage(barView.get());
    barPage->setBackgroundColor(Qt::transparent);
    barView->setPage(barPage);
    barPage->onConsole = [&](const QString &message) {
      if (message.startsWith("FW_PANEL:")) {
        const QJsonObject object = QJsonDocument::fromJson(message.mid(9).toUtf8()).object();
        if (!open || !barMode) return;
        const QString action = object.value("action").toString();
        if (action == "dirty") {
          sinceBarDirty.restart();
          if (object.value("w").isDouble()) barLaidW = object.value("w").toInt();
          if (sinceBarUpload.elapsed() >= 45) QTimer::singleShot(0, [&]() { if (grabBarNow) grabBarNow(); });
        } else if (action == "grab" && (object.value("mode").toString() == "strip" ||
                                        object.value("mode").toString() == "stripResize")) {
          // The bar's own move grip and width handle.
          panelAction(QJsonObject{{"action", "grab"}, {"mode", object.value("mode").toString()}});
        }
      } else if (message.startsWith("FW_BAR:")) {
        const QJsonObject object = QJsonDocument::fromJson(message.mid(7).toUtf8()).object();
        const QString type = object.value("type").toString();
        if (type == "size") {
          const int rows = std::clamp(object.value("height").toInt(), 0, kTexH);
          if (rows != barH) { barH = rows; previousStripHash.clear(); if (barMode) applyPixelsNow(); }
        } else if (type == "release") {
          page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.barEvent&&FrameWorkUI.barEvent({type:'release'})");
        } else if (open && barMode && (type == "click" || type == "pointerdown" || type == "input" || type == "change")) {
          // Only a bounded, known shape goes on to the panel page's bar.
          const QJsonArray path = object.value("path").toArray();
          if (path.isEmpty() || path.size() > 16) return;
          QJsonArray clean;
          for (const QJsonValue &step : path) {
            if (!step.isDouble() || step.toInt(-1) < 0 || step.toInt() > 400) return;
            clean.append(step.toInt());
          }
          QJsonObject forward{{"type", type}, {"path", clean}};
          if (type == "click") forward.insert("label", object.value("label").toString().left(300));
          if (object.value("value").isDouble()) forward.insert("value", object.value("value").toDouble());
          page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.barEvent&&FrameWorkUI.barEvent(" + jsValue(forward) + ")");
        }
      }
    };
    QObject::connect(barView.get(), &QWebEngineView::loadFinished, [&](bool ok) {
      if (!ok) std::fprintf(stderr, "Command Bar HTML failed to load\n");
      barLoaded = ok; barNeedsAll = true;
    });
    barView->load(QUrl::fromLocalFile(barHtml));
    barView->show();
  };
  // The bar takes its own page while it is docked across the window (and that page is up), and
  // is part of the panel's page otherwise.
  auto updateBarMode = [&]() {
    const bool want = loaded && BarDockBinding::ownPage(stripDetached) && stripHandle != vr::k_ulOverlayHandleInvalid;
    if (want) ensureBarView();
    const bool next = want && barLoaded;
    if (next == barMode) return;
    barMode = next;
    if (barView) { if (barMode) barView->show(); else barView->hide(); }
    if (barMode) {
      barNeedsAll = true;
      barPage->runJavaScript("window.fwBar&&fwBar.refresh()");
    } else splitActive = false;
    // The bar shows again once its page has drawn it (or once the panel page split does).
    hideStrip();
    previousImageHash.clear(); sinceInput.restart(); sinceBarInput.restart();
    applyPixelsNow();
    pushPanelState();
    if (barMode) pullBar();
  };
  QObject::connect(&view, &QWebEngineView::loadFinished, [&](bool ok) {
    if (!ok) { std::fprintf(stderr, "Panel HTML failed to load\n"); app.quit(); return; }
    loaded = true; sendLine(QJsonObject{{"type", "ready"},{"bracerCuff",true},{"bracerSlots",true}});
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
  const QString monitorFrameSession=QUuid::createUuid().toString(QUuid::Id128);
  qint64 monitorFrameRevision=0;bool monitorWatch=false;
  QTimer monitorTrackingTimer;monitorTrackingTimer.setInterval(33);
  QObject::connect(&monitorTrackingTimer,&QTimer::timeout,[&]{if(monitorWatch){
    auto tracking=monitorTracking(vr::VRSystem(),monitorFrameSession,monitorFrameRevision);QJsonArray attachments;
    if(open && shown && panelPose.monitorRequested() && !panelPose.moving())attachments.append(QJsonObject{
      {"screen",panelPose.monitorId()},{"kind","panel"},{"side",panelPose.placement.top<0?(panelPose.placement.side<0?"left":"right"):"top"},
      {"extent",panelPose.placement.top<0?panelPose.widthMeters()+panelPose.sideGap():panelPose.heightMeters()+panelPose.aboveGap()}});
    if(open && stripShown && barMonitorOn && !stripPose.moving() && barMonitorFresh())attachments.append(QJsonObject{
      {"screen",barMonitorTarget.value("id")},{"kind","bar"},{"side","top"},{"extent",stripPose.heightMeters()+panelPose.aboveGap()}});
    tracking["attachments"]=attachments;tracking["physical_pointer"]=true;tracking["pointer_distances"]=laserGate.pointerDistances({open && shown?handle:0,open && stripShown?stripHandle:0,wrist.panelWanted()?wrist.panelHandle():0,secondaryWrist.panelWanted()?secondaryWrist.panelHandle():0});tracking["clock_ms"]=qint64(LaserGate::clockMs());
    sendLine(QJsonObject{{"type","monitor_tracking"},{"tracking",tracking}});
  }});
  monitorTrackingTimer.start();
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
      if(type=="controller_input"){if(object.value("frame_session").toString()==monitorFrameSession)laserGate.physicalInput(object);}
      else if(type=="desktop_keyboard"){
        showDesktopKeyboard(object.value("on").toBool());
      }else if(type=="monitor_watch")monitorWatch=object.value("on").toBool();
      else if(type=="monitor_dock") {
        const bool requested=object.value("requested").toBool();
        const bool valid=object.value("frame_session").toString()==monitorFrameSession &&
            object.value("frame_revision").toDouble(-1)==double(monitorFrameRevision);
        const QJsonObject target=valid?object.value("target").toObject():QJsonObject{};
        const QJsonObject barTarget=valid?object.value("bar_target").toObject():QJsonObject{};
        panelPose.setMonitorCandidates(valid?object.value("targets").toArray():QJsonArray{});
        const auto selection=object.value("selection").toObject();
        const QString panelKey=selection.value("screen").toString()+"|"+selection.value("side").toString();
        const QString barChoice=selection.value("bar").toString();
        QString barId=selection.value("bar_screen").toString();
        if(barId.isEmpty() && (barChoice=="left" || barChoice=="center" || barChoice=="right" || barChoice=="across"))barId=selection.value("screen").toString();
        const QString barKey=barId+"|"+barChoice;
        const bool panelAck=pendingPanelDock.isEmpty() || pendingPanelDock==panelKey || sincePanelDrop.elapsed()>1500;
        const bool barAck=pendingBarDock.isEmpty() || pendingBarDock==barKey || sinceBarDrop.elapsed()>1500;
        if(panelAck)pendingPanelDock.clear();if(barAck)pendingBarDock.clear();
        if(panelAck && !panelPose.moving()) {
          panelPose.setMonitor(requested,target);
          if(requested)panelPose.setDockPosition(object.value("side").toString());
        }
        const QString bar=object.value("bar").toString();
        const bool barRequested=object.value("bar_requested").toBool();
        if(barAck && !stripPose.moving()) {
          barSteamOn=bar.startsWith("steam-");
          barMonitorOn=barRequested;barMonitorTarget=barTarget;barMonitorFollow.receive(barTarget,QDateTime::currentMSecsSinceEpoch());sinceBarMonitor.restart();
          if(bar=="free"){barBinding.detach();if(!stripNeedsPlace)stripPose.flatten();}
          if(barRequested || barSteamOn) {
            stripDetached=stripHandle!=vr::k_ulOverlayHandleInvalid;
            const QString place=barSteamOn?bar.mid(6):bar;
            const int next=place=="left"?0:place=="center"?1:place=="right"?2:3;
            stripNeedsPlace=false;
            stripDock=next;
          }else if(monitorWasOn && bar=="panel"){stripDetached=false;stripDock=-1;}
        }
        const bool anyRequested=requested||barRequested||barSteamOn;
        if(anyRequested!=monitorWasOn){previousImageHash.clear();previousStripHash.clear();applyPixels();pushPanelState();}
        monitorWasOn=anyRequested;
      }else if (type == "state") {
        setTargetKeys(object.value("state").toObject().value("active_window_keys"));
        const QJsonObject dockConfig = object.value("state").toObject().value("config").toObject()
            .value("modules").toObject().value("dock_folders").toObject();
        // Gaps are saved in centimetres.
        panelPose.setGaps(float(dockConfig.value("dock_gap").toDouble(3.0)) / 100.0f,
                          float(dockConfig.value("bar_gap").toDouble(3.0)) / 100.0f);
        const QString script = "window.FrameWorkUI&&FrameWorkUI.receiveState(" + jsValue(object.value("state")) + ");";
        lastStateScript = script;
        page->runJavaScript(script);
        for(auto &p:bracerPages)if(p.loaded)p.page->runJavaScript(script);
      } else if (type == "target") {
        setTargetKeys(object.value("keys"));
      } else if(type=="cue" && loaded){
        const auto kind=object.value("kind").toString();
        if(kind=="tab" || kind=="close" || kind=="tap")page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.cue("+jsString(kind)+")");
      } else if(type=="reply" && object.value("id").toInt()>kWristRpc){
        const int id=object.value("id").toInt(),slot=id/kWristRpc-1;
        if(slot>=0 && slot<2 && bracerPages[size_t(slot)].loaded)
          bracerPages[size_t(slot)].page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.receive("+
            QString::number(id-kWristRpc*(slot+1))+","+jsValue(object.value("reply"))+");");
      } else if (type == "reply") {
        page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.receive(" +
                            QString::number(object.value("id").toInt()) + "," +
                            jsValue(object.value("reply")) + ");");
      } else if (type == "placement") {
        const QJsonObject saved = object.value("placement").toObject();
        if (panelPose.placement.load(saved)) {
          panelPose.setSide(panelPose.placement.side);
          loadStrip(saved);
          if (saved.value("wrist").isObject()) {
            wrist.settings.load(saved.value("wrist").toObject()); wrist.apply();
            if(saved.value("wristSecondary").isObject()){secondaryWrist.settings.load(saved.value("wristSecondary").toObject());secondaryWrist.apply();}
            if(secondaryWrist.settings.on && secondaryWrist.settings.left==wrist.settings.left)secondaryWrist.settings.left=!wrist.settings.left;
            if (refreshWristRail) refreshWristRail();
          }
          if (loaded) pushPanelState();
          if (!open) panelPose.placeFromSaved();
        }
      } else if (type == "attach") {
        if (panelPose.setAttach(object.value("attached").toBool())) {
          savePlacement();
          pushPanelState();
        }
      } else if (type == "panel" && loaded) {
        // The PC companion's Settings: the same few actions as the panel's own Settings, applied
        // whether or not the panel is open. The saved placement is always reported back.
        const QJsonObject request = object.value("panel").toObject();
        const QString action = request.value("action").toString();
        if (action == "zoomTo" || action == "strip" || action == "stripPlace" || action == "reset" || action == "wrist" ||
            action == "wristTest") {
          panelAction(request);
          pushPanelState();
        }
        savePlacement();
      } else if (type == "covered") {
        const bool on = object.value("on").toBool();
        if (on != covered) { covered = on; coverLifted = false; }
      } else if (type == "toggle" && loaded && object.value("dashboard").toBool() && panelPose.summonDashboard()) {
        coverLifted=covered;
        savePlacement();
        if(open)setOpen(true);
        else page->runJavaScript("window.FrameWorkUI?FrameWorkUI.toggleMenu():false",
            [&](const QVariant &result) { setOpen(result.toBool()); });
      } else if (type == "toggle" && loaded && open && coverHides()) {
        // Put away over the PC's tabs: the FrameWork button brings it back there.
        coverLifted = true;
        setOpen(true);
      } else if (type == "toggle" && loaded && open && stowed) {
        // Put away with its window closed: the FrameWork button brings it back on the taskbar.
        panelPose.standOnTaskbar();
        savePlacement();setOpen(true);
      } else if (type == "toggle" && loaded) {
        page->runJavaScript("window.FrameWorkUI?FrameWorkUI.toggleMenu():false",
            [&](const QVariant &result) { setOpen(result.toBool()); });
      } else if (type == "page" && loaded) {
        // The performance suite's scenes (the service checks the page name).
        page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.openPage(" + jsValue(object.value("page")) + ")");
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

  imageTimer.setInterval(50);
  // Without Vulkan, SteamVR's raw upload takes RGBA bytes.
  auto rawUpload = [&](vr::VROverlayHandle_t surface, const QImage &bgra) {
    QImage rgba = bgra.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
    return overlay->SetOverlayRaw(surface, rgba.bits(), uint32_t(rgba.width()), uint32_t(rgba.height()), 4) ==
           vr::VROverlayError_None;
  };
  // The bar's own page onto the bar's surface (barMode), copied only while it may be changing:
  // after a tap or the laser moving on it, or a change it reported; otherwise every 2 s.
  QImage panelCanvasImage, barCanvasImage;
  auto copyBar = [&](bool immediate) {
    if (!open || !barMode || barH <= 0 || (!shown && !independentBar()) || !barAvailable()) return;
    SlowLog slow("bar copy");
    const bool active = !stripShown || sinceBarInput.elapsed() < 200 || sinceBarDirty.elapsed() < 150 ||
        stripPose.grabbing() || stripPose.sizing() || barFollowing;
    if (!immediate && !active && sinceBarUpload.elapsed() < 2000) return;
    // Following the window, the canvas keeps the last whole picture until the page has drawn
    // itself at its new width.
    if (barFollowing && barTex.w > 0 && std::abs(barView->width() - barLaidW) > 8) return;
    sinceBarUpload.restart();
    const int bw = barView->width(), bh = std::min(barH, barView->height());
    if (bw <= 0 || bh <= 0) return;
    const QImage band = asTexture(barView->grab(QRect(0, 0, bw, bh)).toImage());
    if (band.width() != bw || band.height() != bh || band.bytesPerLine() != bw * 4) return;
    // At the panel page's density, so text is the same size on both surfaces.
    const float density = drawnDensity(view.width(), view.height());
    if (stripPose.sizing() && !stripPose.grabbing() && !pixelsPending &&
        std::abs(bw / density - stripPose.targetWidthMeters()) < 0.004f) stripPose.endSizing();
    // Docked (always, drawn by its own page), its size and place come from the window each frame.
    if (!barFollowing && stripDock < 0) placeBar(bw / density, bh / density);
    if (gStripMap.w != bw || gStripMap.h != bh) {
      const vr::HmdVector2_t scale = {{float(bw), float(bh)}};
      overlay->SetOverlayMouseScale(stripHandle, &scale);
    }
    gStripMap = {bw, bh, 0};
    // While its end is dragged the bar shows its last picture on a wider canvas, so nothing
    // stretches; it ends once the page is drawn for the width let go at.
    const bool canvas = stripPose.resizing() || stripPose.sizing() || barFollowing;
    if (!canvas && barTex.w > 0) {
      barTex = {}; previousStripHash.clear();
      const vr::VRTextureBounds_t full{0.0f, 0.0f, 1.0f, 1.0f};
      overlay->SetOverlayTextureBounds(stripHandle, &full);
    }
    const QByteArray hash = frameHash(band.constBits(), size_t(band.sizeInBytes())) +
                            QByteArray::number(bw) + "x" + QByteArray::number(bh);
    if (canvas && (hash != previousStripHash || barTex.w == 0)) {
      // As wide as the bar's page can be, so a growing window never runs past it.
      const int cw = std::max(bw, kBarPageW);
      fillCanvas(barCanvasImage, cw, bh, band.constBits(), bw, bh);
      if (!uploader.upload(overlay, stripHandle, barCanvasImage.constBits(), cw, bh, 1) &&
          !rawUpload(stripHandle, barCanvasImage)) return;
      previousStripHash = hash;
      barTex = {cw, bh, density};
      stripPose.setShowLimit(cw / density, 0.0f);
      applySizingBounds();
    } else if (!canvas && (hash != previousStripHash || !stripShown)) {
      if (!uploader.upload(overlay, stripHandle, band.constBits(), bw, bh, 1) && !rawUpload(stripHandle, band)) return;
      previousStripHash = hash;
    }
    if (!stripShown && overlay->ShowOverlay(stripHandle) == vr::VROverlayError_None) stripShown = true;
    splitActive = true;  // the bar has its own surface: it follows the window, and its grip moves it
    stripPose.reapply();
  };
  grabBarNow = [&]() { copyBar(true); };
  QElapsedTimer sinceResizeEnd; sinceResizeEnd.start();
  auto copyFrame = [&](bool immediate) {
    if (!open || !loaded) return;
    SlowLog slow("panel copy");
    // Put away (its window closed), only a free bar is still drawn.
    if (stowed && !independentBar() && (coverHides() || !(stripDetached && stripDock < 0 && splitActive && !barMode))) return;
    copyBar(false);
    if (awaitLayout && sinceResize.elapsed() < 400) return;
    awaitLayout = false;
    // ~20 fps while something may be changing; otherwise one check every 2 s for anything the
    // page did not report.
    if (!moving() && imageTimer.interval() != 50) imageTimer.setInterval(50);
    const bool active = moving() || (!shown && !stowed) || sinceInput.elapsed() < 200 || sinceDirty.elapsed() < 150 ||
        panelPose.sizing() || stripPose.sizing() || resizeHeld();
    if (!immediate && !active && sinceUpload.elapsed() < 2000) return;
    if (sinceUpload.elapsed() < (moving()?16:45)) return;
    sinceUpload.restart();
    const int pw = view.width(), ph = view.height();
    // Only the panel's own columns are copied (a bar across the window makes the page wider; the
    // bar's band is copied on its own below). Qt's premultiplied ARGB is BGRA in memory, which
    // the textures take as they are: no per-pixel conversion.
    const int panelW = pagePanelW > 0 && pagePanelW < pw ? pagePanelW : pw;
    QImage image;
    { SlowLog slowGrab("panel grab", 15); image = asTexture(view.grab(QRect(0, 0, panelW, ph)).toImage()); }
    if (image.width() != panelW || image.height() != ph || image.bytesPerLine() != panelW * 4) return;
    // The rounded corners are transparent; require the centre to be fully painted before
    // showing a new frame so a partially rendered page cannot flash through the panel.
    // A page with a closed module is mostly empty on purpose; the gap between the Command Bar
    // and the panel is always transparent, so a few clear samples are expected.
    const uchar *pixels = image.constBits();
    if (!sparsePage) {
      int samples = 0, clear = 0;
      for (int y = std::min(32, ph / 4); y < ph - std::min(32, ph / 4); y += 79)
        for (int x = std::min(32, panelW / 4); x < panelW - std::min(32, panelW / 4); x += 73) {
          ++samples;
          if (pixels[(y * panelW + x) * 4 + 3] != 255) ++clear;
        }
      if (clear * 5 > samples) return;
    }
    layoutInFlight = false;  // the last layout is drawn: the next may be asked for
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
    if (!barMode && stripPose.sizing() && !stripPose.grabbing() && !pixelsPending) stripPose.endSizing();
    // On a canvas while a size is being changed, until a frame laid out for the size the surface
    // now has is up (a docked panel's width changes without `sizing`).
    auto drawnForNow = [&]() {
      for (auto it = laidOut.rbegin(); it != laidOut.rend(); ++it)
        if (it->w == panelW && it->h == ph)
          return std::abs(it->wm - panelPose.widthMeters()) < 0.002f && std::abs(it->hm - panelPose.heightMeters()) < 0.002f;
      return false;
    };
    if (panelPose.resizing() || panelPose.sizing()) sinceResizeEnd.restart();
    const bool panelCanvas = panelW < kPageW && ph <= kTexH && (panelPose.resizing() || panelPose.sizing() ||
        (panelTex.w > 0 && !drawnForNow() && sinceResizeEnd.elapsed() < 1500));
    const bool barCanvas = !barMode && splitActive && (stripPose.resizing() || stripPose.sizing());
    if (!panelCanvas && panelTex.w > 0) { panelTex = {}; previousImageHash.clear(); }
    if (!barMode && !barCanvas && barTex.w > 0) {
      barTex = {}; previousStripHash.clear(); previousImageHash.clear();
      const vr::VRTextureBounds_t full{0.0f, 0.0f, 1.0f, 1.0f};
      overlay->SetOverlayTextureBounds(stripHandle, &full);
    }
    const QByteArray hash = frameHash(pixels, size_t(image.sizeInBytes()));
    // The detached bar is the top `splitStrip` rows of the page: all its columns, or the bar's
    // own narrower width of them.
    const int barCols = stripPagePx > 0 && stripPagePx < pw ? stripPagePx : pw;
    const int bandRows = std::min(splitStrip, ph);
    QImage band;
    if (!barMode && splitActive && bandRows > 0) {
      // Within the panel's columns the band is already copied; wider, it is copied on its own.
      band = barCols <= panelW ? image.copy(0, 0, barCols, bandRows)
                               : asTexture(view.grab(QRect(0, 0, barCols, bandRows)).toImage());
    }
    const bool bandOk = !band.isNull() && band.width() == barCols && band.height() == bandRows &&
                        band.bytesPerLine() == barCols * 4;
    const QByteArray bandHash = bandOk ? frameHash(band.constBits(), size_t(band.sizeInBytes())) +
                                         QByteArray::number(barCols) : QByteArray();
    const bool bandSame = barMode || !splitActive || (bandOk && bandHash == previousStripHash && stripShown);
    const bool needCanvas = (panelCanvas && panelTex.w == 0) || (barCanvas && barTex.w == 0);
    if (hash == previousImageHash && bandSame && shown && !needCanvas) return;
    const float density = drawnDensity(panelW, ph);
    if (stowed) {
      // The panel stays hidden; the free bar below is still drawn.
    } else if (hash != previousImageHash || !shown || (panelCanvas && panelTex.w == 0)) {
      if (panelCanvas) {
        fillCanvas(panelCanvasImage, kPageW, kTexH, pixels, panelW, ph);
        if (!uploader.upload(overlay, handle, panelCanvasImage.constBits(), kPageW, kTexH) &&
            !rawUpload(handle, panelCanvasImage)) return;
        panelTex = {kPageW, kTexH, density};
        panelPose.setShowLimit(kPageW / density, kTexH / density);
      } else if (!uploader.upload(overlay, handle, pixels, panelW, ph) && !rawUpload(handle, image)) {
        return;
      }
    }
    applySplit(pw, ph);  // the texture now on screen is exactly the page (or its canvas)
    if (barMode) {
      // The bar's surface is its own page's (copyBar).
    } else if (splitActive) {
      if (bandOk && barCanvas && (bandHash != previousStripHash || barTex.w == 0 || !stripShown)) {
        fillCanvas(barCanvasImage, kPageW, bandRows, band.constBits(), barCols, bandRows);
        if (uploader.upload(overlay, stripHandle, barCanvasImage.constBits(), kPageW, bandRows, 1) ||
            rawUpload(stripHandle, barCanvasImage)) {
          previousStripHash = bandHash;
          barTex = {kPageW, bandRows, density};
          stripPose.setShowLimit(kPageW / density, 0.0f);
        }
      } else if (bandOk && !barCanvas && (bandHash != previousStripHash || !stripShown)) {
        if (uploader.upload(overlay, stripHandle, band.constBits(), barCols, bandRows, 1) || rawUpload(stripHandle, band))
          previousStripHash = bandHash;
      }
      if (!stripShown && overlay->ShowOverlay(stripHandle) == vr::VROverlayError_None) stripShown = true;
      stripPose.reapply();
    } else {
      hideStrip();
    }
    applySizingBounds();
    previousImageHash = hash;
    if (!shown && !stowed && overlay->ShowOverlay(handle) == vr::VROverlayError_None) {
      shown = true;
      sendLine(QJsonObject{{"type", "shown"}, {"width", panelW}, {"height", ph},
                           {"texture", uploader.ready ? "vulkan" : "raw"}});
    }
  };
  QObject::connect(&imageTimer, &QTimer::timeout, [&]() { copyFrame(false); });
  grabNow = [&]() { copyFrame(true); };
  imageTimer.start();

  QTimer heartbeatTimer;
  heartbeatTimer.setInterval(4000);
  QObject::connect(&heartbeatTimer, &QTimer::timeout, [&]() {
    if (loaded) page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.heartbeat()");
    for(auto &p:bracerPages)if(p.loaded)p.page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.heartbeat()");
  });
  heartbeatTimer.start();

  QTimer eventTimer;
  eventTimer.setInterval(16);
  int closedTicks = 0;
  // Controller input arrives with every headset frame. The page sees laser movement at most
  // ~30 times a second and scrolling ~20 times a second (the deltas add up), the rate frames are
  // copied: each scroll step repaints the page in software.
  bool movePending = false; vr::VREvent_Mouse_t pendingMove{}; const MouseMap *moveMap = &gMainMap;
  QPoint wheelPending; QElapsedTimer sinceMoveSent, sinceWheelSent;
  sinceMoveSent.start(); sinceWheelSent.start();
  // The page under the laser: the bar's own page on the bar's surface in barMode, else the
  // panel's page (which holds the bar otherwise).
  auto pageView = [&](vr::VROverlayHandle_t surface) -> QWebEngineView & {
    return surface == stripHandle && barMode && barView ? *barView : view;
  };
  auto flushMove = [&]() {
    if (!movePending) return;
    movePending = false; sinceMoveSent.restart();
    // In the coordinates of the surface the move came from.
    const MouseMap *map = gMap;
    gMap = moveMap;
    mouseEvent(moveTarget ? *moveTarget : view, QEvent::MouseMove, pendingMove, Qt::NoButton,
               leftDown ? Qt::LeftButton : Qt::NoButton);
    gMap = map;
  };
  auto flushWheel = [&]() {
    if (wheelPending.isNull()) return;
    sinceWheelSent.restart();
    wheelAngle(wheelTarget ? *wheelTarget : view, lastMouse, wheelPending);
    wheelPending = {};
  };
  // ---- the wrist's module panel --------------------------------------------------------
  const QString panelHtml=QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath();
  auto setupBracerPage=[&](WristMenu &menu,BracerPageState &state,int rpcBase){
    auto &wrist=menu;auto &wristView=state.view;auto &wristPage=state.page;auto &wristLoaded=state.loaded;
    auto &wristShowing=state.showing;auto &wristAwait=state.await;auto &wristKeyboardNoted=state.keyboardNoted;
    auto &wristZoom=state.zoom;auto &previousWristHash=state.previousHash;
    auto &sinceWristDirty=state.dirty;auto &sinceWristInput=state.input;auto &sinceWristUpload=state.upload;
    auto &sinceWristShow=state.show;auto &sinceWristUsed=state.used;auto &sinceWristScroll=state.scrollClock;
    for(auto *t:{&sinceWristDirty,&sinceWristInput,&sinceWristUpload,&sinceWristShow,&sinceWristUsed,&sinceWristScroll})t->start();
    auto &wristScroll=state.scroll;auto &wristScrollAt=state.scrollAt;auto &wristLaserDown=state.laserDown;auto &wristLaserAt=state.laserAt;
    auto &showWristModule=state.showModule;auto &ensureWristView=state.ensureView;auto &copyWrist=state.copy;
    auto &grabWristNow=state.grabNow;auto &flushWristScroll=state.flushScroll;auto &pollWristLaser=state.pollLaser;
    auto &refreshWristRail=state.refreshRail;auto &wristRailJson=state.railJson;
  showWristModule = [&]() {
    if (!wristLoaded) return;
    wristPage->runJavaScript("window.FrameWorkUI&&FrameWorkUI.wristShow&&FrameWorkUI.wristShow(" +
                             jsString(wristShowing) + ");window.frameworkPanel&&frameworkPanel.wristLayout&&frameworkPanel.wristLayout("+QString::number(state.layoutEpoch)+")");
    sinceWristShow.restart();
  };
  ensureWristView = [&,rpcBase]() {
    if (wristView) return;
    wristView = std::make_unique<QWebEngineView>();
    wristView->resize(640, 460);
    wristView->setAttribute(Qt::WA_TranslucentBackground);
    wristPage = new BridgePage(wristView.get());
    wristPage->setBackgroundColor(Qt::transparent);
    // Its tap sounds play although its taps are not the page's own (see the panel page).
    wristPage->settings()->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, false);
    wristView->setPage(wristPage);
    wristPage->onConsole = [&,rpcBase](const QString &message) {
      if (message.startsWith("FW_RPC:")) {
        QJsonObject object = QJsonDocument::fromJson(message.mid(7).toUtf8()).object();
        const int id = object.value("id").toInt();
        if (id <= 0 || id >= kWristRpc) return;
        // Opening and closing the menu is the dashboard panel's own business.
        if (object.value("action").toString() == "menu_state") {
          wristPage->runJavaScript(QString("window.FrameWorkUI&&FrameWorkUI.receive(%1,{ok:true,value:null})").arg(id));
          return;
        }
        object.insert("id", rpcBase + id);
        sendLine(QJsonObject{{"type", "rpc"}, {"request", object}});
      } else if (message.startsWith("FW_PANEL:")) {
        const QJsonObject object = QJsonDocument::fromJson(message.mid(9).toUtf8()).object();
        const QString action = object.value("action").toString();
        if(action=="wristLayout"){
          const double width=object.value("width").toDouble(-1)*wristZoom,height=object.value("height").toDouble(-1)*wristZoom;
          if(object.value("epoch").toInt(-1)==state.layoutEpoch && wristView &&
              std::abs(width-wristView->width())<=3 && std::abs(height-wristView->height())<=3)state.viewportReady=true;
        }else if (action == "dirty") {
          sinceWristDirty.restart();
          if (!state.captureQueued) {
            state.captureQueued=true;
            QTimer::singleShot(int(std::max<qint64>(0,45-sinceWristUpload.elapsed())), [&]() {
              state.captureQueued=false;if (grabWristNow) grabWristNow();
            });
          }
        } else if (action == "wristClose") {
          wrist.closeModule();
        } else if (action == "wrist" || action == "zoomTo" || action == "attach" || action == "strip" ||
                   action == "stripPlace" || action == "reset") {
          // Settings in the wrist's window: the same settings as on the dashboard panel.
          auto command=object;if(action=="wrist" && !command.contains("bracer"))command["bracer"]=wrist.id;
          panelAction(command);
          pushPanelState();
          savePlacement();
        } else if (action == "keyboard") {
          // Typing on the Bracer panel: SteamVR's keyboard, as on the dashboard panel.
          if (!wristKeyboardNoted) {
            wristKeyboardNoted = true;
            sendLine(QJsonObject{{"type", "log"}, {"text", "Bracer panel: SteamVR keyboard opened for a text field"}});
          }
          sinceWristUsed.restart();
          openKeyboard(wrist.panelHandle(), wristPage, object);
        }
      }
    };
    QObject::connect(wristView.get(), &QWebEngineView::loadFinished, [&](bool ok) {
      if (!ok) { sendLine(QJsonObject{{"type", "log"}, {"text", "Bracer panel page failed to load"}}); return; }
      wristLoaded = true;
      wristView->setZoomFactor(wristZoom);
      pushPanelState();
      if (!lastStateScript.isEmpty()) wristPage->runJavaScript(lastStateScript);
      wristPage->runJavaScript("window.FrameWorkUI&&FrameWorkUI.heartbeat()");
      if (!wristShowing.isEmpty()) showWristModule();
    });
    QUrl url = QUrl::fromLocalFile(panelHtml);
    url.setQuery("view=wrist&bracer="+wrist.id);
    wristView->load(url);
    wristView->show();
  };
  // A module on the Bracer panel: its page sized for the panel (read at arm's length, so denser
  // than the dashboard panel), then drawn.
  wrist.openPage = [&](const QString &target, float widthM, float heightM) {
    wristShowing = target;
    sinceWristUsed.restart();
    if (target.isEmpty()) { wristAwait = false; showWristModule(); return; }
    ensureWristView();
    const float density = kDensity / 0.4f;
    const double pw = widthM * density, ph = heightM * density;
    const double fit = std::min({1.0, kTexW / pw, kTexH / ph});
    const QSize size(std::max(64, int(std::lround(pw * fit))), std::max(64, int(std::lround(ph * fit))));
    if (wristView->size() != size) wristView->resize(size);
    wristZoom = wrist.settings.panelZoom * fit;
    if (std::abs(wristView->zoomFactor() - wristZoom) > 0.001) wristView->setZoomFactor(wristZoom);
    wristAwait = true; previousWristHash.clear();
    state.viewportReady=false;++state.layoutEpoch;
    showWristModule();
  };
  copyWrist = [&](bool immediate) {
    if (!wristView || !wristLoaded || !wrist.panelWanted()) return;
    sinceWristUsed.restart();
    const bool active = wristAwait || sinceWristInput.elapsed() < 250 || sinceWristDirty.elapsed() < 150;
    if (!immediate && !active && sinceWristUpload.elapsed() < 2000) return;
    if (sinceWristUpload.elapsed() < 45) return;
    // A module just asked for: copied once it has had a moment to lay out.
    if (wristAwait && sinceWristShow.elapsed() < 180) return;
    if(wristAwait && !state.viewportReady)return;
    SlowLog slow("wrist copy");
    sinceWristUpload.restart();
    const int w = wristView->width(), h = wristView->height();
    const QImage image = asTexture(wristView->grab(QRect(0, 0, w, h)).toImage());
    if (image.width() != w || image.height() != h || image.bytesPerLine() != w * 4) return;
    const QByteArray hash = frameHash(image.constBits(), size_t(image.sizeInBytes())) + QByteArray::number(w);
    if (hash == previousWristHash && !wristAwait) return;
    if (!uploader.upload(overlay, wrist.panelHandle(), image.constBits(), w, h, wrist.id=="secondary"?4:2) &&
        !rawUpload(wrist.panelHandle(), image)) return;
    previousWristHash = hash;
    overlay->SetOverlayTexelAspect(wrist.panelHandle(),wrist.settings.panelWidth*h/(wrist.settings.panelHeight*w));
    // The laser's coordinates are the texture's pixels.
    const vr::HmdVector2_t scale = {{float(w), float(h)}};
    overlay->SetOverlayMouseScale(wrist.panelHandle(), &scale);
    if (wristAwait) { wristAwait = false; wrist.panelReady(); }
  };
  grabWristNow = [&]() { copyWrist(true); };
  // Touch scrolling: the page scrolls what is under the finger by as much as it moved.
  flushWristScroll = [&]() {
    if (wristScroll.isNull() || !wristLoaded) return;
    sinceWristScroll.restart();
    wristPage->runJavaScript(QString("window.frameworkPanel&&frameworkPanel.touchScroll&&"
                                     "frameworkPanel.touchScroll(%1,%2,%3,%4)")
                             .arg(wristScrollAt.x(), 0, 'f', 1).arg(wristScrollAt.y(), 0, 'f', 1)
                             .arg(wristScroll.x(), 0, 'f', 1).arg(wristScroll.y(), 0, 'f', 1));
    wristScroll = {};
  };
  wrist.pointer = [&](WristMenu::Pointer kind, QPointF uv, QPointF moved) {
    if (!wristView || !wristLoaded) return;
    sinceWristInput.restart();
    QWebEngineView &v = *wristView;
    const QPoint at(int(uv.x() * v.width()), int(uv.y() * v.height()));
    switch (kind) {
      case WristMenu::Hover: pageMouse(v, QEvent::MouseMove, at, Qt::NoButton, Qt::NoButton); break;
      case WristMenu::Leave: pageMouse(v, QEvent::MouseMove, QPoint(-50, -50), Qt::NoButton, Qt::NoButton); break;
      case WristMenu::Press:
        pageMouse(v, QEvent::MouseMove, at, Qt::NoButton, Qt::NoButton);
        pageMouse(v, QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton);
        break;
      case WristMenu::Drag: pageMouse(v, QEvent::MouseMove, at, Qt::NoButton, Qt::LeftButton); break;
      case WristMenu::Release: pageMouse(v, QEvent::MouseButtonRelease, at, Qt::LeftButton, Qt::NoButton); break;
      case WristMenu::Click:
        pageMouse(v, QEvent::MouseMove, at, Qt::NoButton, Qt::NoButton);
        pageMouse(v, QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton);
        pageMouse(v, QEvent::MouseButtonRelease, at, Qt::LeftButton, Qt::NoButton);
        break;
      case WristMenu::Scroll: {
        // In the page's own (CSS) pixels.
        const double zoom = std::max(0.1, v.zoomFactor());
        wristScroll += QPointF(moved.x() * v.width() / zoom, moved.y() * v.height() / zoom);
        wristScrollAt = QPointF(at.x() / zoom, at.y() / zoom);
        if (sinceWristScroll.elapsed() >= 33) flushWristScroll();
        break;
      }
    }
  };
  // The Bracer button's and arm buttons' sounds: the panel's own tap cues, played by its page.
  wrist.report = [&](const QJsonObject &now) { sendLine(QJsonObject{{"type", "bracer"}, {"bracer",wrist.id}, {"state", now}}); };
  wrist.cue = [&](const QString &kind) {
    if (loaded) page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.cue&&FrameWorkUI.cue(" + jsString(kind) + ")");
  };
  wrist.showKeyboard=[&](){showDesktopKeyboard(true);};
  // Moved by hand, or locked from the panel's handle: kept, and Settings shows the new values.
  wrist.changed = [&]() { savePlacement(); pushPanelState(); };
  wrist.togglePanel=[&](){
    if(!loaded)return;
    const auto sound=[&](){page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.cue("+jsString(open?"tab":"close")+")");};
    if(open && coverHides()){coverLifted=true;setOpen(true);sound();}
    else if(open && stowed){panelPose.standOnTaskbar();savePlacement();setOpen(true);sound();}
    else page->runJavaScript("window.FrameWorkUI?FrameWorkUI.toggleMenu():false",[&](const QVariant &result){
      setOpen(result.toBool());page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.cue("+jsString(open?"tab":"close")+")");
    });
  };
  // SteamVR's laser on the Bracer panel (Panel Input: Laser or Both): its events go to the page.
  pollWristLaser = [&]() {
    const vr::VROverlayHandle_t surface = wrist.panelHandle();
    if (surface == vr::k_ulOverlayHandleInvalid) return;
    vr::VREvent_t event;
    QPointF wheel;
    bool moved = false;
    while (overlay->PollNextOverlayEvent(surface, &event, sizeof(event))) {
      laserGate.note(surface, event);
      if (event.eventType == vr::VREvent_KeyboardCharInput || event.eventType == vr::VREvent_KeyboardDone ||
          event.eventType == vr::VREvent_KeyboardClosed || event.eventType == vr::VREvent_KeyboardClosed_Global) {
        keyboardEvent(event, false);
        continue;
      }
      if (!wristView || !wristLoaded || !wrist.laserLive()) continue;
      QWebEngineView &v = *wristView;
      const bool mouse = event.eventType == vr::VREvent_MouseMove || event.eventType == vr::VREvent_MouseButtonDown ||
                         event.eventType == vr::VREvent_MouseButtonUp;
      if (mouse)
        wristLaserAt = QPoint(std::clamp(int(event.data.mouse.x), 0, v.width() - 1),
                              std::clamp(v.height() - 1 - int(event.data.mouse.y), 0, v.height() - 1));
      switch (event.eventType) {
        case vr::VREvent_MouseMove: moved = true; break;
        case vr::VREvent_MouseButtonDown:
          if (event.data.mouse.button != vr::VRMouseButton_Left) break;
          pageMouse(v, QEvent::MouseMove, wristLaserAt, Qt::NoButton, Qt::NoButton); moved = false;
          wristLaserDown = true; sinceWristInput.restart();
          pageMouse(v, QEvent::MouseButtonPress, wristLaserAt, Qt::LeftButton, Qt::LeftButton);
          break;
        case vr::VREvent_MouseButtonUp:
          if (event.data.mouse.button != vr::VRMouseButton_Left) break;
          if (moved) pageMouse(v, QEvent::MouseMove, wristLaserAt, Qt::NoButton, Qt::LeftButton);
          moved = false; wristLaserDown = false; sinceWristInput.restart();
          pageMouse(v, QEvent::MouseButtonRelease, wristLaserAt, Qt::LeftButton, Qt::NoButton);
          break;
        case vr::VREvent_ScrollSmooth:
          wheel += QPointF(event.data.scroll.xdelta * 240.0, event.data.scroll.ydelta * 240.0); break;
        case vr::VREvent_ScrollDiscrete:
          wheel += QPointF(event.data.scroll.xdelta * 120.0, event.data.scroll.ydelta * 120.0); break;
        case vr::VREvent_FocusLeave:
          if (wristLaserDown) pageMouse(v, QEvent::MouseButtonRelease, wristLaserAt, Qt::LeftButton, Qt::NoButton);
          wristLaserDown = false;
          pageMouse(v, QEvent::MouseMove, QPoint(-50, -50), Qt::NoButton, Qt::NoButton);
          break;
        default: break;
      }
    }
    if (!wristView || !wristLoaded) return;
    if (moved) pageMouse(*wristView, QEvent::MouseMove, wristLaserAt, Qt::NoButton,
                         wristLaserDown ? Qt::LeftButton : Qt::NoButton);
    if (!wheel.isNull()) {
      sinceWristInput.restart();
      wheelAngle(*wristView, wristLaserAt, QPoint(int(std::lround(wheel.x())), int(std::lround(wheel.y()))));
    }
  };
  state.timer=std::make_unique<QTimer>();
  state.timer->setInterval(50);
  QObject::connect(state.timer.get(), &QTimer::timeout, [&]() {
    if (sinceWristScroll.elapsed() >= 33) flushWristScroll();
    copyWrist(false);
  });
  state.timer->start();
  // The arm's module buttons: the rail's icons, from the panel page in the theme's colours.
  refreshWristRail = [&]() {
    if (!loaded) return;
    page->runJavaScript("window.FrameWorkUI&&FrameWorkUI.wristRail?FrameWorkUI.wristRail(" +
                        jsValue(QJsonArray::fromStringList(wrist.settings.rail)) + "):''",
        [&](const QVariant &result) {
      const QString text = result.toString();
      if (text.isEmpty() || text == wristRailJson) return;
      wristRailJson = text;
      wrist.setRail(QJsonDocument::fromJson(text.toUtf8()).array());
    });
  };
  };
  setupBracerPage(wrist,bracerPages[0],kWristRpc);
  setupBracerPage(secondaryWrist,bracerPages[1],2*kWristRpc);
  refreshWristRail=[&](){for(auto &p:bracerPages)if(p.refreshRail)p.refreshRail();};
  pollWristLaser=[&](){for(auto &p:bracerPages)if(p.pollLaser)p.pollLaser();};
  QTimer themeTimer;themeTimer.setInterval(2000);
  QObject::connect(&themeTimer,&QTimer::timeout,[&](){
    if(!loaded)return;refreshWristRail();
    for(size_t i=0;i<bracerPages.size();++i){auto &p=bracerPages[i];auto &menu=i?secondaryWrist:wrist;
      if(p.view && !menu.panelWanted() && p.used.elapsed()>(menu.settings.on?300000:0)){
        if(keyboardPage==p.page){closeKeyboardIfGone();keyboardOwner=handle;keyboardPage=page;}
        p.view.reset();p.page=nullptr;p.loaded=false;p.previousHash.clear();
      }
    }
    page->runJavaScript("(() => { const host=document.getElementById('framework-main');if(!host)return '';const style=getComputedStyle(host);return ['--fw-surface','--fw-accent','--fw-accent-blue','--fw-accent-soft'].map(name=>style.getPropertyValue(name).trim()).join('|'); })()",[&](const QVariant &result){
      const auto parts=result.toString().split('|');if(parts.size()!=4)return;QColor c[4];for(int i=0;i<4;++i){c[i]=QColor::fromString(parts[i]);if(!c[i].isValid())return;}
      wrist.setColors(c[0],c[1],c[2],c[3]);secondaryWrist.setColors(c[0],c[1],c[2],c[3]);
    });
  });themeTimer.start();
  QElapsedTimer sinceTick; sinceTick.start();
  QElapsedTimer syntheticClock;syntheticClock.start();qint64 lastSynthetic=-1000;
  vr::TrackedDeviceIndex_t syntheticOwner=vr::k_unTrackedDeviceIndexInvalid;
  QObject::connect(&eventTimer, &QTimer::timeout, [&]() {
    wrist.update(); secondaryWrist.update(); // both arms share the existing OpenVR connection
    if (pollWristLaser) pollWristLaser();
    {
      // SteamVR's laser, only while it is aimed at a visible FrameWork surface or in use on one.
      std::vector<LaserGate::Surface> surfaces;
      if (open && shown) surfaces.push_back({handle, "the panel"});
      if (stripShown && stripHandle != vr::k_ulOverlayHandleInvalid) surfaces.push_back({stripHandle, "the Command Bar"});
      wrist.laserSurfaces(surfaces); secondaryWrist.laserSurfaces(surfaces);
      laserGate.update(surfaces, wrist.laserBusy() || secondaryWrist.laserBusy() || keyboardShown || panelPose.grabbing() || stripPose.grabbing() || syntheticOwner!=vr::k_unTrackedDeviceIndexInvalid);
    }
    // Closed, nothing follows the window or the controller: check events ~10 times a second.
    if (!open && ++closedTicks % 6) return;
    if (open && sinceTick.elapsed() >= 150)
      sendLine(QJsonObject{{"type", "log"}, {"text", QString("Slow step: %1 ms between frames").arg(sinceTick.elapsed())}});
    sinceTick.restart();
    SlowLog slow("frame");
    vr::VREvent_t event;
    if (vr::IVRSystem *system = vr::VRSystem()) {
      while (system->PollNextEvent(&event, sizeof(event))) {
        if(event.eventType==vr::VREvent_StandingZeroPoseReset || event.eventType==vr::VREvent_SeatedZeroPoseReset ||
            // OpenVR renamed RoomSetupFinished to RoomSetupCommitted; both are event 807.
            event.eventType==vr::VREvent_ChaperoneUniverseHasChanged || event.eventType==807) {
          ++monitorFrameRevision;panelPose.setMonitorCandidates({});panelPose.invalidateSteamCandidates();
          barMonitorTarget={};sinceBarMonitor.invalidate();
          if(panelPose.monitorRequested())panelPose.setMonitor(true,{});
        }
        if (event.eventType == vr::VREvent_Quit) {
          system->AcknowledgeQuit_Exiting();
          app.quit();
          return;
        }
        if (event.eventType == vr::VREvent_KeyboardOpened_Global) {
          std::fprintf(stderr, "FrameWork keyboard opened globally owner=%llu self=%llu shown=%d\n",
                       static_cast<unsigned long long>(event.data.keyboard.overlayHandle),
                       static_cast<unsigned long long>(handle), keyboardShown);
          if (keyboardShown && event.data.keyboard.overlayHandle != keyboardOwner) {
            keyboardShown = false;
            keyboardField.clear();
            keyboardPage->runJavaScript("window.fwKeyboard&&fwKeyboard.done()");
          }
        }
        // Keyboard events may be delivered globally, as overlay events, or both.
        keyboardEvent(event, true);
      }
    }
    const auto rays=laserGate.triggerRays(open && stripShown?stripHandle:0,gStripMap);
    for (const auto surface : {handle, stripHandle}) {
    if (surface == vr::k_ulOverlayHandleInvalid) continue;
    gMap = surface == handle ? &gMainMap : &gStripMap;
    QWebEngineView &target = pageView(surface);
    while (overlay->PollNextOverlayEvent(surface, &event, sizeof(event))) {
      laserGate.note(surface, event);
      if(event.eventType==vr::VREvent_KeyboardCharInput || event.eventType==vr::VREvent_KeyboardDone ||
          event.eventType==vr::VREvent_KeyboardClosed || event.eventType==vr::VREvent_KeyboardClosed_Global){
        keyboardEvent(event,false);continue;
      }
      if (!open) continue;  // Discard input queued while hidden.
      const bool mouse = event.eventType == vr::VREvent_MouseMove ||
          event.eventType == vr::VREvent_MouseButtonDown || event.eventType == vr::VREvent_MouseButtonUp;
      if (mouse) {
        if(surface==stripHandle || (surface==handle && panelPose.monitorRequested())){
          const auto hits=laserGate.hitPoints(surface,event.trackedDeviceIndex);vr::VRTextureBounds_t bounds{};
          if(hits.size()==1 && overlay->GetOverlayTextureBounds(surface,&bounds)==vr::VROverlayError_None)
            (surface==stripHandle?stripPose:panelPose).mousePoint(hits.front(),surface==stripHandle?gStripMap:gMainMap,bounds,event.data.mouse);
        }
        // (Hover changes from the laser moving are reported by the page itself.)
        if (event.eventType != vr::VREvent_MouseMove) (&target != &view ? sinceBarInput : sinceInput).restart();
        panelPose.touch(); stripPose.touch();
        lastMouse = viewPointOf(event.data.mouse, target.size());
      }
      switch (event.eventType) {
        case vr::VREvent_MouseMove:
          // Moving onto the other page: the last move on the page it left goes first.
          if (movePending && (moveTarget != &target || moveMap != gMap)) flushMove();
          pendingMove = event.data.mouse; movePending = true; moveTarget = &target; moveMap = gMap;
          break;
        case vr::VREvent_MouseButtonDown:
          if (event.data.mouse.button != vr::VRMouseButton_Left) break;
          if(surface==stripHandle && syntheticClock.elapsed()-lastSynthetic<250)break;
          flushMove();
          if (endGrabs()) savePlacement();  // A lost release ends a stuck grab.
          leftDown = true;pressedView=&target;
          lastPointer = event.trackedDeviceIndex;
          mouseEvent(target, QEvent::MouseButtonPress, event.data.mouse,
                     Qt::LeftButton, Qt::LeftButton);
          break;
        case vr::VREvent_MouseButtonUp:
          if (event.data.mouse.button != vr::VRMouseButton_Left) break;
          if(syntheticOwner!=vr::k_unTrackedDeviceIndexInvalid)break; // raw owner releases below
          flushMove();
          if((panelPose.grabbing() && event.trackedDeviceIndex!=panelPose.grabOwner()) ||
             (stripPose.grabbing() && event.trackedDeviceIndex!=stripPose.grabOwner()))break;
          leftDown = false;
          syntheticOwner=vr::k_unTrackedDeviceIndexInvalid;
          if (endGrabs()) savePlacement();
          mouseEvent(target, QEvent::MouseButtonRelease, event.data.mouse,
                     Qt::LeftButton, Qt::NoButton);
          break;
        case vr::VREvent_FocusLeave:
          // The laser crosses from one surface to the other while a grip is held (the panel's
          // grip sits right under a detached bar): the release, or four quiet seconds, ends it.
          if (!leftDown && endGrabs()) savePlacement();
          break;
        case vr::VREvent_ScrollSmooth:
          sinceInput.restart();
          if (panelPose.grabbing() || stripPose.grabbing()) {
            panelPose.touch(); stripPose.touch();
            panelPose.push(event.data.scroll.ydelta); stripPose.push(event.data.scroll.ydelta); break;
          }
          if (wheelTarget != &target) { flushWheel(); wheelTarget = &target; }
          wheelPending += QPoint(int(std::lround(event.data.scroll.xdelta * 240.0f)),
                                 int(std::lround(event.data.scroll.ydelta * 240.0f)));
          break;
        case vr::VREvent_ScrollDiscrete:
          sinceInput.restart();
          if (panelPose.grabbing() || stripPose.grabbing()) {
            panelPose.touch(); stripPose.touch();
            panelPose.push(event.data.scroll.ydelta); stripPose.push(event.data.scroll.ydelta); break;
          }
          if (wheelTarget != &target) { flushWheel(); wheelTarget = &target; }
          wheelPending += QPoint(int(std::lround(event.data.scroll.xdelta * 120.0f)),
                                 int(std::lround(event.data.scroll.ydelta * 120.0f)));
          break;
        default: break;
      }
    }
    }
    if(syntheticOwner!=vr::k_unTrackedDeviceIndexInvalid && std::none_of(rays.begin(),rays.end(),[&](const auto &r){return r.device==syntheticOwner && r.known && r.pressed;})){
      gMap=&gStripMap;leftDown=false;if(endGrabs())savePlacement();
      pageMouse(*pressedView,QEvent::MouseButtonRelease,lastMouse,Qt::LeftButton,Qt::NoButton);
      syntheticOwner=vr::k_unTrackedDeviceIndexInvalid;
    }
    for(auto ray:rays){
      if(ray.surface){vr::VRTextureBounds_t bounds{};if(overlay->GetOverlayTextureBounds(ray.surface,&bounds)==vr::VROverlayError_None)stripPose.mousePoint(ray.point,gStripMap,bounds,ray.mouse);}
      if(!ray.surface || !ray.known)continue;
      if(ray.rising && !leftDown){
        flushMove();gMap=&gStripMap;auto &target=pageView(stripHandle);
        lastMouse=viewPointOf(ray.mouse,target.size());lastPointer=ray.device;
        leftDown=true;pressedView=&target;syntheticOwner=ray.device;lastSynthetic=syntheticClock.elapsed();sinceBarInput.restart();
        mouseEvent(target,QEvent::MouseMove,ray.mouse,Qt::NoButton,Qt::NoButton);
        mouseEvent(target,QEvent::MouseButtonPress,ray.mouse,Qt::LeftButton,Qt::LeftButton);
      }else if(syntheticOwner==ray.device && ray.pressed){
        gMap=&gStripMap;auto &target=pageView(stripHandle);lastMouse=viewPointOf(ray.mouse,target.size());
        mouseEvent(target,QEvent::MouseMove,ray.mouse,Qt::NoButton,Qt::LeftButton);
      }
    }
    gMap = &gMainMap;
    if (movePending && (leftDown || sinceMoveSent.elapsed() >= 33)) flushMove();
    if (!wheelPending.isNull() && sinceWheelSent.elapsed() >= 50) flushWheel();
    // A release can occur over a PC monitor or Steam, where this process will
    // receive no overlay MouseButtonUp. Finalize through the same drop path.
    if(panelPose.grabReleased() || stripPose.grabReleased()) {
      if(endGrabs())savePlacement();
      if(leftDown){leftDown=false;pageMouse(*pressedView,QEvent::MouseButtonRelease,lastMouse,Qt::LeftButton,Qt::NoButton);}
    }
    panelPose.update(open);
    if (splitActive) stripPose.update(open);
    if(panelPose.moving())previewDrop(panelPose.findDrop(panelPose,false,true),false);
    else if(stripPose.moving())previewDrop(panelPose.findDrop(stripPose,true,true),true);
    else previewDrop({},false);
    // A docked panel whose window closed is put away, with a bar docked to the window; a free
    // bar stays. Both come back when the window does.
    if ((open && (panelPose.away() || coverHides())) != stowed) {
      stowed = !stowed;
      if (stowed) {
        if(!independentBar())endGrabs();
        if (shown) { overlay->HideOverlay(handle); shown = false; }
        if (!independentBar() && (stripDock >= 0 || !stripDetached || coverHides())) hideStrip();
        sendLine(QJsonObject{{"type", "log"}, {"text", coverHides() ? "Panel and Command Bar hidden over the PC's tabs" :
                                                                  "Docked panel hidden: its window closed"}});
      }
      previousImageHash.clear(); previousStripHash.clear();
      if (!stowed && grabNow) grabNow();
    }
    if(independentBar() && !barAvailable())hideStrip();
    if (panelTex.w > 0 || barTex.w > 0) applySizingBounds();
    updateBarMode();  // also while closed, so the bar's page is ready when the panel opens
    stripPose.maxWidth = barMaxWidth();
    stripPose.growth = stripDock == 1 ? 1 : stripDock == 2 ? -1 : 0;
    if (pushPanelStateLater) { pushPanelStateLater = false; pushPanelState(); }
    if(saveBarRelease){saveBarRelease=false;savePlacement();}
    // A docked bar with the window's width follows the window's size: at once on a canvas
    // (below), and its page is laid out again for the new width.
    const bool relayBar = open && barMode && barView && !stripPose.resizing() && !stripPose.sizing() &&
        std::abs(barPixels(panelPose.pixels().w) - barView->width()) > 8;
    const bool follow = relayBar || (open && barMode && barView && barFollowing &&
                                     std::abs(barView->width() - barLaidW) > 8 && sinceBarUpload.elapsed() < 1500);
    if (follow != barFollowing) { barFollowing = follow; if (grabBarNow) grabBarNow(); }
    if (relayBar && !pixelsPending) applyPixels();
    // A docked bar stays on the window's curve while its end is dragged, too.
    if (open && splitActive && stripDock >= 0 && !stripPose.moving()) {
      float w = stripPose.widthMeters(), h = stripPose.heightMeters();
      // Drawn by its own page, the bar takes its width from the window every frame (its page's
      // picture is the same as the window grows, so no new copy says so). Following a change
      // of shape, it takes the new width once its canvas is up.
      if (barMode && !stripPose.resizing() && !stripPose.sizing()) {
        const float want = dockedBarWidth();
        const int bw = barView ? barView->width() : 0, bh = barView ? std::min(barH, barView->height()) : 0;
        if (!barFollowing && want > 0 && bw > 0 && bh > 0) { w = want; h = bh * want / bw; }
        else if (barFollowing && want > 0 && barTex.w > 0 && want <= barTex.w / barTex.d + 0.002f) w = want;
      }
      vr::HmdMatrix34_t pose{}; float curvature = 0;
      const bool above=barMonitorOn?
          (barMonitorFresh() && panelPose.monitorAbove(barMonitorFollow.sample(QDateTime::currentMSecsSinceEpoch()),stripDock,w,h,pose,curvature)):
          barSteamOn?panelPose.steamAbove(stripDock,w,h,pose,curvature):panelPose.aboveWindow(stripDock,w,h,pose,curvature);
      if (above) {
        if(barMonitorOn && panelPose.monitorRequested() && panelPose.placement.top>=0 && panelPose.monitorId()==barMonitorTarget.value("id").toString()){
          for(int r=0;r<3;++r)pose.m[r][3]+=pose.m[r][1]*(panelPose.heightMeters()+0.03f);
        }
        stripPose.hold(pose, w, h, curvature);
        if (barTex.w > 0) applySizingBounds();
      }
    }
    if (pixelsPending && relayoutDue()) applyPixelsNow();
  });
  eventTimer.start();

  // Buffered SteamVR keyboards do not always send a character event for each edit. Polling
  // their current text also catches Delete while the keyboard remains open.
  QTimer keyboardTimer;
  keyboardTimer.setInterval(100);
  QObject::connect(&keyboardTimer, &QTimer::timeout, [&]() {
    closeKeyboardIfGone();
    if (keyboardShown && !desktopKeyboard) keyboardText(false);
  });
  keyboardTimer.start();

  const int result = app.exec();
  if(previewHandle!=vr::k_ulOverlayHandleInvalid)overlay->DestroyOverlay(previewHandle);
  if (shown) overlay->HideOverlay(handle);
  overlay->DestroyOverlay(handle);
  if (stripHandle != vr::k_ulOverlayHandleInvalid) overlay->DestroyOverlay(stripHandle);
  // SteamVR's client owns objects created on our Vulkan device; shut it down first.
  vr::VR_Shutdown();
  uploader.release();
  return result;
}

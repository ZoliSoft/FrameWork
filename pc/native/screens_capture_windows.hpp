#pragma once
// Windows capture: DXGI Desktop Duplication of each display, SendInput for the laser's mouse and
// the keyboard, and the Virtual Display Driver for virtual monitors. Fills the same Shared streams
// as Linux's portal capture (screens_capture_portal.hpp), so the event loop is the same.
//
// Every display on the desktop is shared (less those removed from VR); there is no sharing
// dialog. A virtual monitor is one of VDD's monitors, put on the desktop for as long as its
// capture runs and taken off again afterwards, as Linux's portal-made virtual outputs exist only
// for their session. VDD monitors FrameWork did not put there are left alone (other apps use VDD).
#include "screens_session.hpp"
#include "screens_config.hpp"
#include "screens_frame.hpp"
#include "screens_state.hpp"
#include "screens_windows_display.hpp"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <map>
#include <optional>
#include <thread>
#include <d3d11.h>
#include <dxgi1_2.h>

namespace windows_capture {

// ---- input ------------------------------------------------------------------------------------

// X keysyms (as the keyboard request builds them for both platforms) to Windows keys. While a
// modifier is held, letters and digits are sent as keys rather than characters, so a chord such as
// Ctrl+C reaches the application as a shortcut.
inline void key(int symbol, bool pressed) {
  static int modifiersHeld = 0;
  WORD vk = 0;
  bool extended = false, isModifier = false;
  switch (symbol) {
    case 0xff08: vk = VK_BACK; break;
    case 0xff09: vk = VK_TAB; break;
    case 0xff0d: vk = VK_RETURN; break;
    case 0xff8d: vk = VK_RETURN; extended = true; break;
    case 0xff1b: vk = VK_ESCAPE; break;
    case 0xff51: vk = VK_LEFT; extended = true; break;
    case 0xff52: vk = VK_UP; extended = true; break;
    case 0xff53: vk = VK_RIGHT; extended = true; break;
    case 0xff54: vk = VK_DOWN; extended = true; break;
    case 0xff50: vk = VK_HOME; extended = true; break;
    case 0xff57: vk = VK_END; extended = true; break;
    case 0xff55: vk = VK_PRIOR; extended = true; break;
    case 0xff56: vk = VK_NEXT; extended = true; break;
    case 0xff63: vk = VK_INSERT; extended = true; break;
    case 0xffff: vk = VK_DELETE; extended = true; break;
    case 0xff61: vk = VK_SNAPSHOT; break;
    case 0xff13: vk = VK_PAUSE; break;
    case 0xff14: vk = VK_SCROLL; break;
    case 0xffe5: vk = VK_CAPITAL; break;
    case 0xff7f: vk = VK_NUMLOCK; break;
    case 0xff67: vk = VK_APPS; extended = true; break;
    case 0xffaa: vk = VK_MULTIPLY; break;
    case 0xffab: vk = VK_ADD; break;
    case 0xffad: vk = VK_SUBTRACT; break;
    case 0xffae: vk = VK_DECIMAL; break;
    case 0xffaf: vk = VK_DIVIDE; extended = true; break;
    case 0xffe1: vk = VK_LSHIFT; isModifier = true; break;
    case 0xffe3: vk = VK_LCONTROL; isModifier = true; break;
    case 0xffe9: vk = VK_LMENU; isModifier = true; break;
    case 0xffeb: vk = VK_LWIN; isModifier = true; extended = true; break;
    default:
      if (symbol >= 0xffbe && symbol <= 0xffc9) vk = WORD(VK_F1 + (symbol - 0xffbe));
      else if (symbol >= 0xffb0 && symbol <= 0xffb9) vk = WORD(VK_NUMPAD0 + (symbol - 0xffb0));
      else if (modifiersHeld > 0 && symbol < 128 && std::isalnum(symbol)) vk = WORD(std::toupper(symbol));
      break;
  }
  if (isModifier) modifiersHeld = std::max(0, modifiersHeld + (pressed ? 1 : -1));
  INPUT inputs[2]{};
  UINT count = 0;
  if (vk) {
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = vk;
    inputs[0].ki.dwFlags = (pressed ? 0 : KEYEVENTF_KEYUP) | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
    count = 1;
  } else {
    uint32_t code = (uint32_t(symbol) & 0xff000000u) == 0x01000000u ? uint32_t(symbol) & 0xffffffu
                    : uint32_t(symbol) < 256 ? uint32_t(symbol) : 0;
    if (!code || code > 0x10ffff) return;
    wchar_t units[2];
    if (code >= 0x10000) {
      code -= 0x10000;
      units[0] = wchar_t(0xd800 + (code >> 10)); units[1] = wchar_t(0xdc00 + (code & 0x3ff)); count = 2;
    } else { units[0] = wchar_t(code); count = 1; }
    for (UINT i = 0; i < count; ++i) {
      inputs[i].type = INPUT_KEYBOARD;
      inputs[i].ki.wScan = WORD(units[i]);
      inputs[i].ki.dwFlags = KEYEVENTF_UNICODE | (pressed ? 0 : KEYEVENTF_KEYUP);
    }
  }
  SendInput(count, inputs, sizeof(INPUT));
}

struct Wheel { double x = 0, y = 0; };

// One laser event as desktop input. Positions are in the display's pixels (the helper is per-
// monitor DPI aware), from its top-left corner; Shared::input calls this holding state.mutex.
inline void sendEvent(const monitor_input::Event &event, const Shared &state, Wheel &wheel) {
  INPUT input{};
  input.type = INPUT_MOUSE;
  if (event.kind == monitor_input::Kind::Motion) {
    const int left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN), height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (width < 2 || height < 2) return;
    input.mi.dx = LONG(std::lround((state.originX + event.x - left) * 65535.0 / (width - 1)));
    input.mi.dy = LONG(std::lround((state.originY + event.y - top) * 65535.0 / (height - 1)));
    input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
  } else if (event.kind == monitor_input::Kind::Button) {
    // Linux button codes (BTN_LEFT 272, BTN_RIGHT 273, BTN_MIDDLE 274). The trigger is the
    // primary button, also for a left-handed (swapped) mouse.
    int button = event.button;
    if (GetSystemMetrics(SM_SWAPBUTTON) && (button == 272 || button == 273)) button = button == 272 ? 273 : 272;
    input.mi.dwFlags = button == 272 ? (event.pressed ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP)
                     : button == 273 ? (event.pressed ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP)
                     : button == 274 ? (event.pressed ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP) : 0;
    if (!input.mi.dwFlags) return;
  } else if (event.kind == monitor_input::Kind::Axis) {
    // Scroll pixels (positive: up, right) as wheel units: one notch, 120, is about 120 pixels.
    wheel.y += event.y;
    wheel.x += event.x;
    const int up = int(wheel.y), right = int(wheel.x);
    wheel.y -= up;
    wheel.x -= right;
    INPUT wheels[2]{};
    UINT count = 0;
    if (up) { wheels[count].type = INPUT_MOUSE; wheels[count].mi.dwFlags = MOUSEEVENTF_WHEEL; wheels[count].mi.mouseData = DWORD(up); ++count; }
    if (right) { wheels[count].type = INPUT_MOUSE; wheels[count].mi.dwFlags = MOUSEEVENTF_HWHEEL; wheels[count].mi.mouseData = DWORD(right); ++count; }
    if (count) SendInput(count, wheels, sizeof(INPUT));
    return;
  } else {
    key(event.button, event.pressed);
    return;
  }
  SendInput(1, &input, sizeof(INPUT));
}

// ---- pictures ---------------------------------------------------------------------------------

// The duplicated image is in the panel's own orientation; the desktop shows it rotated.
inline void orient(const uint8_t *source, UINT pitch, int width, int height, DXGI_MODE_ROTATION rotation,
                   std::vector<uint8_t> &out, int &outWidth, int &outHeight) {
  const bool turned = rotation == DXGI_MODE_ROTATION_ROTATE90 || rotation == DXGI_MODE_ROTATION_ROTATE270;
  outWidth = turned ? height : width;
  outHeight = turned ? width : height;
  out.resize(size_t(outWidth) * outHeight * 4);
  auto *pixels = reinterpret_cast<uint32_t *>(out.data());
  for (int y = 0; y < height; ++y) {
    const auto *row = reinterpret_cast<const uint32_t *>(source + size_t(y) * pitch);
    if (!turned && rotation != DXGI_MODE_ROTATION_ROTATE180) {
      uint32_t *to = pixels + size_t(y) * outWidth;
      for (int x = 0; x < width; ++x) to[x] = row[x] | 0xff000000u;
      continue;
    }
    for (int x = 0; x < width; ++x) {
      int tx = x, ty = y;
      if (rotation == DXGI_MODE_ROTATION_ROTATE90) { tx = height - 1 - y; ty = x; }
      else if (rotation == DXGI_MODE_ROTATION_ROTATE180) { tx = width - 1 - x; ty = height - 1 - y; }
      else if (rotation == DXGI_MODE_ROTATION_ROTATE270) { tx = y; ty = width - 1 - x; }
      pixels[size_t(ty) * outWidth + tx] = row[x] | 0xff000000u;
    }
  }
}

struct Pointer {
  bool visible = false;
  int x = 0, y = 0;  // its top-left corner on this display
  DXGI_OUTDUPL_POINTER_SHAPE_INFO shape{};
  std::vector<uint8_t> pixels;
};

// The mouse pointer drawn into the picture, as Linux's portal embeds it (the PC's own mouse
// stays visible in VR). Desktop Duplication reports it separately, in three kinds of shape.
inline void drawPointer(const Pointer &pointer, std::vector<uint8_t> &frame, int width, int height) {
  if (!pointer.visible || pointer.pixels.empty()) return;
  auto *pixels = reinterpret_cast<uint32_t *>(frame.data());
  const auto &shape = pointer.shape;
  const bool mono = shape.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME;
  const int w = int(shape.Width), h = int(mono ? shape.Height / 2 : shape.Height);
  for (int y = 0; y < h; ++y) {
    const int ty = pointer.y + y;
    if (ty < 0 || ty >= height) continue;
    for (int x = 0; x < w; ++x) {
      const int tx = pointer.x + x;
      if (tx < 0 || tx >= width) continue;
      uint32_t &to = pixels[size_t(ty) * width + tx];
      if (mono) {
        const uint8_t mask = uint8_t(0x80 >> (x % 8));
        const bool keep = pointer.pixels[size_t(y) * shape.Pitch + x / 8] & mask;
        const bool flip = pointer.pixels[size_t(y + h) * shape.Pitch + x / 8] & mask;
        to = ((keep ? to : 0xff000000u) ^ (flip ? 0x00ffffffu : 0)) | 0xff000000u;
        continue;
      }
      const uint32_t from = *reinterpret_cast<const uint32_t *>(&pointer.pixels[size_t(y) * shape.Pitch + size_t(x) * 4]);
      const uint32_t alpha = from >> 24;
      if (shape.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MASKED_COLOR) {
        to = (alpha ? to ^ (from & 0x00ffffffu) : from) | 0xff000000u;  // mask set: XOR, else replace
        continue;
      }
      if (!alpha) continue;
      uint32_t blended = 0xff000000u;
      for (int shift = 0; shift < 24; shift += 8) {
        const uint32_t a = (from >> shift) & 0xff, b = (to >> shift) & 0xff;
        blended |= ((a * alpha + b * (255 - alpha) + 127) / 255) << shift;
      }
      to = blended;
    }
  }
}

// One display's capture thread. Frames are copied on the GPU as they come and read back at the
// monitor's frame rate, so a fast-changing desktop costs one readback per shown frame.
class Duplicator {
 public:
  Duplicator(std::shared_ptr<Shared> state, windows_display::Display display)
      : owner(std::move(state)), s(*owner), display(std::move(display)) {}
  ~Duplicator() { close(); }
  std::atomic<bool> stop{false};

  void run() noexcept {
    try {
      while (!stop && !s.quit && !s.retired) {
        { std::lock_guard<std::mutex> guard(s.mutex); if (!s.error.isEmpty()) break; }
        if (!s.wanted) { close(); setPhase("paused"); sleep(100); continue; }
        if (!duplication && !open()) { sleep(500); continue; }
        step();
      }
    } catch (const std::exception &e) { s.fail(QString::fromUtf8(e.what())); }
    catch (...) { s.fail("monitor capture failed"); }
    close();
  }
  // Set once by the capture's loop when a virtual display gets a new size.
  QString gdiName() { std::lock_guard<std::mutex> guard(nameMutex); return display.gdiName; }

 private:
  std::shared_ptr<Shared> owner;
  Shared &s;
  windows_display::Display display;
  std::mutex nameMutex;
  ID3D11Device *device = nullptr;
  ID3D11DeviceContext *context = nullptr;
  IDXGIOutputDuplication *duplication = nullptr;
  ID3D11Texture2D *copy = nullptr, *staging = nullptr;
  DXGI_OUTDUPL_DESC described{};
  Pointer pointer;
  std::vector<uint8_t> frame;
  bool haveImage = false, dirty = false;
  Clock::time_point lastFrame{}, nextFrame{};

  static void sleep(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
  void setPhase(const char *phase) {
    std::lock_guard<std::mutex> guard(s.mutex);
    if (s.error.isEmpty()) s.phase = phase;
  }
  template<class T> static void drop(T *&value) { if (value) { value->Release(); value = nullptr; } }
  void close() {
    if (duplication) duplication->ReleaseFrame();
    drop(duplication); drop(copy); drop(staging); drop(context); drop(device);
    haveImage = dirty = false;
  }

  // The display by its monitor (its \\.\DISPLAYn name can change when displays come and go).
  bool open() {
    if (!display.devicePath.isEmpty()) {
      const auto now = windows_display::byDevicePath(display.devicePath);
      if (!now || now->gdiName.isEmpty()) { setPhase("waiting-for-display"); return false; }
      std::lock_guard<std::mutex> guard(nameMutex);
      display.gdiName = now->gdiName;
    }
    IDXGIFactory1 *factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory)))) return false;
    IDXGIAdapter1 *adapter = nullptr;
    IDXGIOutput1 *output = nullptr;
    DXGI_OUTPUT_DESC outputDesc{};
    const auto wanted = gdiName().toStdWString();
    for (UINT a = 0; !output && factory->EnumAdapters1(a, &adapter) != DXGI_ERROR_NOT_FOUND; ++a) {
      IDXGIOutput *candidate = nullptr;
      for (UINT o = 0; !output && adapter->EnumOutputs(o, &candidate) != DXGI_ERROR_NOT_FOUND; ++o) {
        DXGI_OUTPUT_DESC desc{};
        if (SUCCEEDED(candidate->GetDesc(&desc)) && desc.AttachedToDesktop && wanted == desc.DeviceName &&
            SUCCEEDED(candidate->QueryInterface(__uuidof(IDXGIOutput1), reinterpret_cast<void **>(&output))))
          outputDesc = desc;
        candidate->Release();
      }
      if (!output) drop(adapter);
    }
    factory->Release();
    if (!output) { setPhase("waiting-for-display"); return false; }
    // Duplication needs a device on the adapter the display is attached to.
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    HRESULT result = D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                       levels, 3, D3D11_SDK_VERSION, &device, nullptr, &context);
    adapter->Release();
    if (SUCCEEDED(result)) result = output->DuplicateOutput(device, &duplication);
    output->Release();
    if (FAILED(result)) {
      close();
      // The secure desktop (UAC prompts, the lock screen) and full-screen exclusive switches
      // come back by themselves; an unsupported display does not.
      if (result == DXGI_ERROR_UNSUPPORTED)
        throw std::runtime_error("Windows cannot capture this display (Desktop Duplication is unsupported for it)");
      if (result == DXGI_ERROR_NOT_CURRENTLY_AVAILABLE) setPhase("waiting-for-capture");
      else setPhase("waiting-for-desktop");
      return false;
    }
    duplication->GetDesc(&described);
    const auto &rect = outputDesc.DesktopCoordinates;
    {
      std::lock_guard<std::mutex> guard(s.mutex);
      s.originX = rect.left; s.originY = rect.top; s.originKnown = true;
      s.logicalWidth = rect.right - rect.left; s.logicalHeight = rect.bottom - rect.top;
      const auto &rate = described.ModeDesc.RefreshRate;
      s.sourceFps = rate.Denominator ? int(std::lround(double(rate.Numerator) / rate.Denominator)) : 0;
      s.displayName = QString::fromWCharArray(outputDesc.DeviceName);
      s.displayModes = windows_display::modes(s.displayName);
      if (s.error.isEmpty()) s.phase = "capturing";
    }
    return true;
  }

  void step() {
    const int fps = std::max(1, s.fps.load());
    const auto interval = std::chrono::microseconds(1000000 / fps);
    const auto due = nextFrame - interval / 4 - Clock::now();
    const int wait = dirty ? int(std::clamp<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(due).count(), 0, 50)) : 50;
    DXGI_OUTDUPL_FRAME_INFO info{};
    IDXGIResource *resource = nullptr;
    const HRESULT result = duplication->AcquireNextFrame(UINT(wait), &info, &resource);
    if (result == DXGI_ERROR_WAIT_TIMEOUT) { produce(interval); return; }
    if (FAILED(result)) { close(); return; }  // a mode change or desktop switch: duplicate again
    if (info.LastPresentTime.QuadPart && resource) {
      ID3D11Texture2D *texture = nullptr;
      if (SUCCEEDED(resource->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&texture)))) {
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc(&desc);
        D3D11_TEXTURE2D_DESC have{};
        if (copy) copy->GetDesc(&have);
        if (!copy || have.Width != desc.Width || have.Height != desc.Height) {
          drop(copy); drop(staging);
          desc.MipLevels = 1; desc.ArraySize = 1; desc.SampleDesc = {1, 0};
          desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = 0; desc.CPUAccessFlags = 0; desc.MiscFlags = 0;
          device->CreateTexture2D(&desc, nullptr, &copy);
          desc.Usage = D3D11_USAGE_STAGING; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
          device->CreateTexture2D(&desc, nullptr, &staging);
        }
        if (copy && staging) { context->CopyResource(copy, texture); haveImage = dirty = true; }
        texture->Release();
      }
    }
    if (info.LastMouseUpdateTime.QuadPart) {
      pointer.visible = info.PointerPosition.Visible;
      pointer.x = info.PointerPosition.Position.x;
      pointer.y = info.PointerPosition.Position.y;
      dirty = true;
    }
    if (info.PointerShapeBufferSize) {
      std::vector<uint8_t> shape(info.PointerShapeBufferSize);
      UINT size = 0;
      DXGI_OUTDUPL_POINTER_SHAPE_INFO shapeInfo{};
      if (SUCCEEDED(duplication->GetFramePointerShape(UINT(shape.size()), shape.data(), &size, &shapeInfo))) {
        pointer.shape = shapeInfo; pointer.pixels = std::move(shape);
      }
    }
    if (resource) resource->Release();
    duplication->ReleaseFrame();
    produce(interval);
  }

  // The latest image, rotated and with the pointer, when the monitor's next frame is due.
  void produce(std::chrono::microseconds interval) {
    const auto now = Clock::now();
    // On a schedule with a quarter-interval of slack, so a frame arriving a little early is kept.
    if (!dirty || !haveImage || now + interval / 4 < nextFrame) return;
    if (!s.wanted || s.quit || s.retired) { ++s.dropped; dirty = false; return; }
    context->CopyResource(staging, copy);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) { close(); return; }
    D3D11_TEXTURE2D_DESC desc{};
    staging->GetDesc(&desc);
    int width = 0, height = 0;
    if (desc.Width > screens::maxWidth || desc.Height > screens::maxHeight || uint64_t(desc.Width) * desc.Height > screens::maxPixels) {
      context->Unmap(staging, 0);
      throw std::runtime_error("unsupported capture dimensions");
    }
    orient(static_cast<const uint8_t *>(mapped.pData), mapped.RowPitch, int(desc.Width), int(desc.Height),
           described.Rotation, frame, width, height);
    context->Unmap(staging, 0);
    drawPointer(pointer, frame, width, height);
    dirty = false;
    lastFrame = now;
    nextFrame = std::max(nextFrame, now - interval) + interval;
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.width != width || s.height != height) { s.pending = false; s.latest.clear(); }
    s.width = width; s.height = height;
    if (s.pending) ++s.dropped;
    s.latest.swap(frame);
    s.pending = true;
    ++s.received;
    s.cv.notify_one();
  }
};

// ---- virtual monitors -------------------------------------------------------------------------

// Which VDD monitors FrameWork put on the desktop, by slot: taken off again after a helper that
// did not exit normally, and never mistaken for another app's.
inline QString claimsPath() { return stateDir() + "/screens_virtual_displays.json"; }
inline QJsonObject readClaims() {
  QFile file(claimsPath());
  if (QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly) || file.size() > 16384) return {};
  return QJsonDocument::fromJson(file.readAll()).object();
}
inline void writeClaims(const QJsonObject &claims) {
  QSaveFile file(claimsPath());
  const auto bytes = QJsonDocument(claims).toJson();
  if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
    throw std::runtime_error("cannot save the virtual monitor list");
}
inline std::mutex &claimsMutex() { static std::mutex mutex; return mutex; }

// The helper's start, and `framework_screens.exe --detach-virtual` (uninstall): FrameWork's VDD
// monitors off the desktop. With all=true every VDD monitor.
inline bool detachVirtual(bool all = false) {
  std::lock_guard<std::mutex> guard(claimsMutex());
  const auto claims = readClaims();
  bool ok = true;
  for (const auto &display : windows_display::virtualDisplays()) {
    if (!display.active) continue;
    const bool ours = std::any_of(claims.begin(), claims.end(), [&](const QJsonValue &v) {
      return v.toString().compare(display.devicePath, Qt::CaseInsensitive) == 0;
    });
    if (all || ours) ok = windows_display::setActive(display, false) && ok;
  }
  if (!claims.isEmpty()) {
    try { writeClaims({}); } catch (...) { ok = false; }
  }
  return ok;
}

// Right after the installer added the driver (nothing of FrameWork's runs yet): Windows attaches
// its monitor to the desktop on its own, a few seconds later. Waits up to 20 s for that, then
// takes every VDD monitor off the desktop; Monitors attaches them only while it shows them.
inline bool detachNewDriverMonitor() {
  for (int i = 0; i < 100; ++i) {
    const auto found = windows_display::virtualDisplays();
    if (std::any_of(found.begin(), found.end(), [](const auto &d) { return d.active; })) {
      Sleep(1000);  // let Windows finish arranging the desktop before changing it
      return detachVirtual(true);
    }
    Sleep(200);
  }
  return true;
}

// ---- the capture ------------------------------------------------------------------------------

inline QString sourceIdentity(const windows_display::Display &d, QString &method) {
  if (!d.devicePath.isEmpty() && d.devicePath.size() <= 240) { method = "device-path"; return "display:" + d.devicePath; }
  method = "display-name";
  return "display-name:" + d.gdiName;
}

class Capture {
 public:
  Capture(Session &session, int fps, int /*revision: Windows has no saved sharing choice*/, QString virtualSlot = {})
      : s(session), fps(fps), virtualSlot(std::move(virtualSlot)) {}
  ~Capture() { close(); }
  void run() noexcept {
    try { start(); } catch (const std::exception &e) { if (!s.quit) s.fail(QString::fromUtf8(e.what())); }
    catch (...) { if (!s.quit) s.fail("capture failed"); }
    close();
    s.finished = true;
  }

 private:
  struct Stream {
    std::shared_ptr<Shared> state;
    std::unique_ptr<Duplicator> duplicator;
    std::thread worker;
    bool virtualDisplay = false;
  };
  Session &s;
  int fps;
  QString virtualSlot;
  std::vector<std::unique_ptr<Stream>> streams;
  std::optional<windows_display::Display> claimed;  // this slot's VDD monitor

  void start() {
    if (virtualSlot.isEmpty()) startDisplays();
    else startVirtual();
    s.setPhase("capturing");
    while (!s.quit) {
      { std::lock_guard<std::mutex> guard(s.mutex); if (!s.error.isEmpty()) break; }
      for (auto &stream : streams) {
        auto &state = *stream->state;
        if (state.retired) { stopStream(*stream); continue; }
        const int w = state.requestedWidth.exchange(0), h = state.requestedHeight.exchange(0);
        if (w > 0 && h > 0 && stream->virtualDisplay && !windows_display::setMode(stream->duplicator->gdiName(), w, h))
          state.fail("Windows rejected the requested monitor resolution");
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
  }

  void startDisplays() {
    s.setPhase("selecting-monitors");
    detachVirtual();  // ones a helper that did not exit normally left on the desktop
    auto shown = windows_display::displays();
    std::sort(shown.begin(), shown.end(), [](const auto &a, const auto &b) { return a.gdiName < b.gdiName; });
    QJsonArray diagnostics;
    const auto removed = readRemovedSources();
    std::set<QString> used;
    for (const auto &display : shown) {
      if (display.gdiName.isEmpty()) continue;
      diagnostics.append(QJsonObject{{"display", display.gdiName}, {"virtual_driver", display.virtualDriver},
                                     {"has_device_path", !display.devicePath.isEmpty()}});
      QString method;
      const auto identity = sourceIdentity(display, method);
      if (removed.contains(identity) || used.count(identity) || streams.size() >= kMaxActiveScreens) continue;
      used.insert(identity);
      add(identity, method, "physical", display);
    }
    std::lock_guard<std::mutex> guard(s.mutex);
    s.captureSources = diagnostics;
  }

  void startVirtual() {
    s.setPhase("creating-virtual-monitor");
    if (!vdd::installed())
      throw std::runtime_error("Virtual monitors need the Virtual Display Driver: run FrameWork-PC-Setup.exe and choose Virtual monitors");
    bool ok = false;
    const int slot = virtualSlot.toInt(&ok);
    if (!ok || slot < 1 || slot > 8) throw std::runtime_error("invalid virtual monitor slot");
    {
      std::lock_guard<std::mutex> guard(claimsMutex());
      auto claims = readClaims();
      // A VDD monitor no one shows, else one more from the driver.
      auto choose = [&]() -> std::optional<windows_display::Display> {
        for (const auto &d : windows_display::virtualDisplays()) {
          const bool taken = std::any_of(claims.begin(), claims.end(), [&](const QJsonValue &v) {
            return v.toString().compare(d.devicePath, Qt::CaseInsensitive) == 0;
          });
          if (!d.active && !taken && !d.devicePath.isEmpty()) return d;
        }
        return std::nullopt;
      };
      auto display = choose();
      if (!display) {
        const auto before = windows_display::virtualDisplays();
        if (vdd::offer(before.size() + 1)) {
          // The driver restarts its monitors to add one, and Windows may then show them all: the
          // ones that were off the desktop go off again, and the new one is this slot's.
          for (const auto &d : windows_display::virtualDisplays()) {
            const auto old = std::find_if(before.begin(), before.end(), [&](const auto &b) {
              return b.devicePath.compare(d.devicePath, Qt::CaseInsensitive) == 0;
            });
            if (old == before.end()) { if (!display && !d.devicePath.isEmpty()) display = d; }
            else if (!old->active && d.active) windows_display::setActive(d, false);
          }
          if (!display) display = choose();
        }
      }
      if (!display) throw std::runtime_error("The Virtual Display Driver did not offer another monitor");
      if (!windows_display::setActive(*display, true)) throw std::runtime_error("Windows did not add the virtual monitor to the desktop");
      claims[virtualSlot] = display->devicePath;
      writeClaims(claims);
      claimed = display;
    }
    std::optional<windows_display::Display> shown;
    for (int attempt = 0; attempt < 40 && !s.quit; ++attempt) {
      shown = windows_display::byDevicePath(claimed->devicePath);
      if (shown && !shown->gdiName.isEmpty()) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    if (!shown || shown->gdiName.isEmpty()) throw std::runtime_error("The virtual monitor did not appear on the desktop");
    const QString source = "managed-virtual:" + virtualSlot;
    // The size chosen for this slot before (screensctl.py's virtual modes), else Windows' own.
    QFile saved(stateDir() + "/screens_resolutions.json");
    if (!QFileInfo(saved).isSymLink() && saved.open(QIODevice::ReadOnly) && saved.size() <= 16384) {
      const auto size = QJsonDocument::fromJson(saved.readAll()).object().value(source).toArray();
      if (size.size() == 2) windows_display::setMode(shown->gdiName, size[0].toInt(), size[1].toInt());
    }
    add(source, "managed-slot", "virtual", *shown, true);
  }

  void add(const QString &identity, const QString &method, const QString &kind, const windows_display::Display &display,
           bool virtualDisplay = false) {
    auto state = std::make_shared<Shared>(s.renderQuit);
    state->sourceId = identity;
    state->identityMethod = method;
    state->kind = kind;
    state->inputBackend = "sendinput";
    state->displayName = display.gdiName;
    const auto config = readConfig();
    const auto saved = std::find_if(config.screens.begin(), config.screens.end(), [&](const auto &v) { return v.sourceId == identity; });
    state->fps = std::min(fps, saved != config.screens.end() && saved->fps > 0 ? saved->fps : config.fps);
    // SendInput needs no permission (it cannot reach windows of programs run as administrator).
    state->inputReady = true;
    state->keyboardReady = true;
    auto wheel = std::make_shared<Wheel>();
    state->inputSend = [raw = state.get(), wheel](const monitor_input::Event &event) { sendEvent(event, *raw, *wheel); };
    state->wanted = true;
    state->setPhase("connecting");
    auto stream = std::make_unique<Stream>();
    stream->state = state;
    stream->virtualDisplay = virtualDisplay;
    stream->duplicator = std::make_unique<Duplicator>(state, display);
    { std::lock_guard<std::mutex> guard(s.mutex); s.streams.push_back(state); }
    auto *duplicator = stream->duplicator.get();
    stream->worker = std::thread([duplicator] { duplicator->run(); });
    streams.push_back(std::move(stream));
  }

  void stopStream(Stream &stream) {
    if (stream.duplicator) stream.duplicator->stop = true;
    if (stream.worker.joinable()) stream.worker.join();
    stream.state->closeInput();
  }

  void close() noexcept {
    for (auto &stream : streams) {
      stream->state->cv.notify_all();
      stopStream(*stream);
    }
    streams.clear();
    if (claimed) {
      try {
        std::lock_guard<std::mutex> guard(claimsMutex());
        windows_display::setActive(*claimed, false);
        auto claims = readClaims();
        claims.remove(virtualSlot);
        writeClaims(claims);
      } catch (...) {}
      claimed.reset();
    }
  }
};

}  // namespace windows_capture

using windows_capture::Capture;

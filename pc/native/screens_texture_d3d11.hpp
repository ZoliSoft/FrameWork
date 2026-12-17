#pragma once
// Windows: screens_texture.hpp's uploader over Direct3D 11. Captured BGRA pixels go into one of
// two textures per overlay, on the adapter SteamVR renders with; SetOverlayTexture hands SteamVR
// the texture, which it reads from there. One device serves every monitor (as on Linux, one
// device per OpenVR client), and outlives the overlays.
#include <openvr.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <QDateTime>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <map>
#include <mutex>
#include <vector>

class ScreensUploader {
  struct Surface {
    int w = 0, h = 0, next = 0;
    ID3D11Texture2D *textures[2] = {nullptr, nullptr};
    vr::Texture_t handles[2]{};
  };

 public:
  static constexpr const char *kind = "d3d11";
  std::mutex mutex;
  bool attempted = false;
  bool ready = false;
  std::mutex *vrLock = nullptr;
  ~ScreensUploader() { release(); }

  bool init(int maxWidth, int maxHeight, size_t pixelLimit = 0) {
    if (attempted) return ready;
    attempted = true;
    maxW = maxWidth; maxH = maxHeight;
    capacity = pixelLimit ? std::min(pixelLimit, size_t(maxW) * maxH) : size_t(maxW) * maxH;
    vr::IVRSystem *system = vr::VRSystem();
    if (!system) return fail("OpenVR system unavailable");
    // The adapter the headset's compositor uses; textures on another one would be copied
    // across adapters, or not shown.
    int32_t adapterIndex = -1;
    system->GetDXGIOutputInfo(&adapterIndex);
    IDXGIFactory1 *factory = nullptr;
    IDXGIAdapter1 *adapter = nullptr;
    if (adapterIndex >= 0 && SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory))))
      factory->EnumAdapters1(UINT(adapterIndex), &adapter);
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    HRESULT result = E_FAIL;
    for (int first = 0; first < 2 && FAILED(result); ++first)  // 11.1 is refused by older runtimes
      result = D3D11CreateDevice(adapter, adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels + first, UINT(2 - first),
                                 D3D11_SDK_VERSION, &device, nullptr, &context);
    if (adapter) adapter->Release();
    if (factory) factory->Release();
    if (FAILED(result)) return fail("device");
    ready = true;
    return true;
  }

  // As on Linux: `deferred` when a hidden or quitting frame is dropped; `vrHeld` when the caller
  // already holds vrLock. One immediate context, which is not thread-safe, so uploads take turns
  // on it. Lock order, wherever both are held: vrLock, then contextMutex (the monitor controls
  // upload from the event loop, which holds vrLock).
  bool upload(vr::IVROverlay *overlay, vr::VROverlayHandle_t handle, const uchar *bgra, int pw, int ph,
              const std::atomic<bool> *quit, const std::atomic<bool> *wanted, bool &deferred, bool vrHeld = false) {
    deferred = false;
    Surface *found = nullptr;
    int index = 0;
    {
      std::lock_guard<std::mutex> turn(contextMutex);
      if (!ready || pw < 1 || ph < 1 || pw > maxW || ph > maxH || size_t(pw) * ph > capacity) return false;
      Surface &t = surfaces[handle];
      found = &t;
      collect();
      if ((pw != t.w || ph != t.h) && !resize(t, pw, ph)) { ready = false; return fail("texture resize"); }
      index = t.next;
      context->UpdateSubresource(t.textures[index], 0, nullptr, bgra, UINT(pw) * 4, 0);
      context->Flush();
    }
    Surface &t = *found;
    vr::EVROverlayError error;
    {
      std::unique_lock<std::mutex> guard;
      if (vrLock && !vrHeld) guard = std::unique_lock<std::mutex>(*vrLock);
      // As on Linux: never publish a frame after AcknowledgeQuit_Exiting or once hidden.
      if ((quit && quit->load()) || (wanted && !wanted->load())) { deferred = true; return false; }
      // SteamVR copies the texture on its device's immediate context: no other upload meanwhile.
      std::lock_guard<std::mutex> turn(contextMutex);
      error = overlay->SetOverlayTexture(handle, &t.handles[index]);
    }
    if (error != vr::VROverlayError_None) {
      std::fprintf(stderr, "SetOverlayTexture failed: %d; capture held until normal restart\n", int(error));
      ready = false;
      return false;
    }
    t.next = 1 - index;
    return true;
  }

  void release() {
    if (context) context->ClearState();
    collect(true);
    for (auto &entry : surfaces)
      for (auto *texture : entry.second.textures)
        if (texture) texture->Release();
    surfaces.clear();
    if (context) { context->Flush(); context->Release(); context = nullptr; }
    if (device) { device->Release(); device = nullptr; }
    ready = false;
  }

 private:
  std::mutex contextMutex;
  bool fail(const char *what) {
    std::fprintf(stderr, "Direct3D 11 overlay texture unavailable (%s); capture held until normal restart\n", what);
    return false;
  }
  // New textures for a new size. SteamVR may still show the old pair, so they are released a
  // little later (collect), never at once.
  bool resize(Surface &t, int pw, int ph) {
    for (auto *&texture : t.textures) {
      if (texture) retired.push_back({texture, QDateTime::currentMSecsSinceEpoch()});
      texture = nullptr;
    }
    t.next = 0;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = UINT(pw); desc.Height = UINT(ph); desc.MipLevels = 1; desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; desc.SampleDesc.Count = 1; desc.Usage = D3D11_USAGE_DEFAULT;
    // Shareable, as SteamVR opens overlay textures from its own process.
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
    for (int i = 0; i < 2; ++i) {
      if (FAILED(device->CreateTexture2D(&desc, nullptr, &t.textures[i]))) return false;
      // Desktop pixels are sRGB-encoded, as Linux's B8G8R8A8_SRGB images say.
      t.handles[i] = {t.textures[i], vr::TextureType_DirectX, vr::ColorSpace_Gamma};
    }
    t.w = pw; t.h = ph;
    return true;
  }
  void collect(bool all = false) {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (auto it = retired.begin(); it != retired.end();) {
      if (!all && now - it->since < 2000) { ++it; continue; }
      it->texture->Release();
      it = retired.erase(it);
    }
  }
  struct Retired { ID3D11Texture2D *texture; qint64 since; };
  std::vector<Retired> retired;
  std::map<vr::VROverlayHandle_t, Surface> surfaces;
  int maxW = 0, maxH = 0;
  size_t capacity = 0;
  ID3D11Device *device = nullptr;
  ID3D11DeviceContext *context = nullptr;
};

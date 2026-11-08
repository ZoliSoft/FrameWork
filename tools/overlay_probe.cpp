// Temporary FrameWork hardware probe: a standalone OpenVR overlay with no Steam UI edits.
// Build on the Frame with:
// g++ -std=c++17 -O2 -I/opt/steamvr/tools/hellovr_vulkan_linux/src/openvr/headers \
//   tools/overlay_probe.cpp -L/usr/lib -lopenvr_api -Wl,-rpath,/usr/lib -o /tmp/framework-overlay-probe
#include <openvr.h>

#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace {
volatile std::sig_atomic_t running = 1;
void stop(int) { running = 0; }
}

int main(int argc, char **argv) {
  const int seconds = argc > 1 ? std::atoi(argv[1]) : 30;
  if (seconds < 1 || seconds > 120) {
    std::fprintf(stderr, "Duration must be 1–120 seconds\n");
    return 2;
  }
  std::signal(SIGINT, stop);
  std::signal(SIGTERM, stop);
  vr::EVRInitError init_error = vr::VRInitError_None;
  vr::VR_Init(&init_error, vr::VRApplication_Overlay);
  if (init_error != vr::VRInitError_None || !vr::VROverlay()) {
    std::fprintf(stderr, "OpenVR init failed: %d\n", int(init_error));
    return 1;
  }
  auto *api = vr::VROverlay();
  vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid;
  auto error = api->CreateOverlay("com.framework.native.probe", "FrameWork overlay probe", &handle);
  if (error != vr::VROverlayError_None) {
    std::fprintf(stderr, "CreateOverlay failed: %d\n", int(error));
    vr::VR_Shutdown();
    return 1;
  }
  constexpr int width = 512, height = 512;
  std::vector<std::uint8_t> pixels(width * height * 4, 0);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const int edge = (x < 80 ? 80 - x : x > 431 ? x - 431 : 0) +
                       (y < 80 ? 80 - y : y > 431 ? y - 431 : 0);
      if (edge > 80) continue;
      auto *pixel = &pixels[(y * width + x) * 4];
      const bool border = edge > 66 || x < 10 || x > 501 || y < 10 || y > 501;
      pixel[0] = border ? std::uint8_t(45 + x * 115 / width) : 19;
      pixel[1] = border ? std::uint8_t(179 - x * 87 / width) : 35;
      pixel[2] = border ? 255 : 56;
      pixel[3] = 235;
    }
  }
  error = api->SetOverlayRaw(handle, pixels.data(), width, height, 4);
  if (error == vr::VROverlayError_None) error = api->SetOverlayWidthInMeters(handle, 0.8f);
  vr::HmdMatrix34_t transform = {{{1, 0, 0, 0.28f}, {0, 1, 0, 0}, {0, 0, 1, -1.0f}}};
  if (error == vr::VROverlayError_None)
    error = api->SetOverlayTransformTrackedDeviceRelative(handle, vr::k_unTrackedDeviceIndex_Hmd, &transform);
  if (error == vr::VROverlayError_None) error = api->ShowOverlay(handle);
  if (error != vr::VROverlayError_None) {
    std::fprintf(stderr, "Overlay setup failed: %d\n", int(error));
    api->DestroyOverlay(handle);
    vr::VR_Shutdown();
    return 1;
  }
  std::puts("FrameWork native overlay probe is visible for the requested duration.");
  std::fflush(stdout);
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
  while (running && std::chrono::steady_clock::now() < end) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  api->HideOverlay(handle);
  api->DestroyOverlay(handle);
  vr::VR_Shutdown();
  return 0;
}

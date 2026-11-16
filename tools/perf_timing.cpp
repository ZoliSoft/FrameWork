// FrameWork performance suite: SteamVR's own frame timings, once a second, as JSON lines.
// Read-only: it joins SteamVR as a background application (no overlay, no rendering, no
// settings) and asks the compositor for the timings of the frames it has already shown.
// Built by install.sh into the release's tools/; run by tools/perf_suite.py.
//
//   perf_timing [seconds]   (1-7200, default 60)
#include <openvr.h>

#include <algorithm>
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

float percentile(std::vector<float> values, double fraction) {
  if (values.empty()) return 0.0f;
  std::sort(values.begin(), values.end());
  const size_t index = std::min(values.size() - 1, size_t(fraction * double(values.size() - 1) + 0.5));
  return values[index];
}
}  // namespace

int main(int argc, char **argv) {
  const int seconds = argc > 1 ? std::atoi(argv[1]) : 60;
  if (seconds < 1 || seconds > 7200) {
    std::fprintf(stderr, "Duration must be 1-7200 seconds\n");
    return 2;
  }
  std::signal(SIGINT, stop);
  std::signal(SIGTERM, stop);
  vr::EVRInitError error = vr::VRInitError_None;
  vr::VR_Init(&error, vr::VRApplication_Background);
  if (error != vr::VRInitError_None || !vr::VRCompositor()) {
    std::printf("{\"error\":\"%s\"}\n", vr::VR_GetVRInitErrorAsEnglishDescription(error));
    return 1;
  }
  const float hz = vr::VRSystem()->GetFloatTrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd,
                                                                  vr::Prop_DisplayFrequency_Float);
  std::printf("{\"display_hz\":%.1f}\n", hz);
  std::fflush(stdout);

  uint32_t lastIndex = 0;
  std::vector<vr::Compositor_FrameTiming> history(128);
  std::vector<float> compositorGpu, compositorCpu, totalGpu, appGpu, interval;
  uint32_t frames = 0, dropped = 0, mispresented = 0, reprojected = 0, motion = 0;
  auto next = std::chrono::steady_clock::now();
  auto report = next + std::chrono::seconds(1);
  const auto end = next + std::chrono::seconds(seconds);
  while (running && std::chrono::steady_clock::now() < end) {
    // The compositor keeps a short history; reading it four times a second misses nothing.
    for (auto &timing : history) timing.m_nSize = sizeof(vr::Compositor_FrameTiming);
    const uint32_t count = vr::VRCompositor()->GetFrameTimings(history.data(), uint32_t(history.size()));
    for (uint32_t i = 0; i < count; ++i) {
      const auto &timing = history[i];
      if (timing.m_nFrameIndex <= lastIndex) continue;
      ++frames;
      dropped += timing.m_nNumDroppedFrames;
      mispresented += timing.m_nNumMisPresented;
      if (timing.m_nReprojectionFlags & (vr::VRCompositor_ReprojectionReason_Cpu | vr::VRCompositor_ReprojectionReason_Gpu))
        ++reprojected;
      if (timing.m_nReprojectionFlags & vr::VRCompositor_ReprojectionMotion) ++motion;
      compositorGpu.push_back(timing.m_flCompositorRenderGpuMs);
      compositorCpu.push_back(timing.m_flCompositorRenderCpuMs);
      totalGpu.push_back(timing.m_flTotalRenderGpuMs);
      appGpu.push_back(timing.m_flPreSubmitGpuMs + timing.m_flPostSubmitGpuMs);
      interval.push_back(timing.m_flClientFrameIntervalMs);
    }
    for (uint32_t i = 0; i < count; ++i) lastIndex = std::max(lastIndex, history[i].m_nFrameIndex);
    const auto now = std::chrono::steady_clock::now();
    if (now >= report) {
      std::printf("{\"t\":%.3f,\"frames\":%u,\"dropped\":%u,\"mispresented\":%u,\"reprojected\":%u,\"motion\":%u,"
                  "\"compositor_gpu_ms\":[%.3f,%.3f,%.3f],\"compositor_cpu_ms\":[%.3f,%.3f,%.3f],"
                  "\"total_gpu_ms\":[%.3f,%.3f,%.3f],\"app_gpu_ms\":[%.3f,%.3f],\"client_interval_ms\":[%.3f,%.3f]}\n",
                  std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(),
                  frames, dropped, mispresented, reprojected, motion,
                  percentile(compositorGpu, 0.5), percentile(compositorGpu, 0.95), percentile(compositorGpu, 1.0),
                  percentile(compositorCpu, 0.5), percentile(compositorCpu, 0.95), percentile(compositorCpu, 1.0),
                  percentile(totalGpu, 0.5), percentile(totalGpu, 0.95), percentile(totalGpu, 1.0),
                  percentile(appGpu, 0.5), percentile(appGpu, 0.95),
                  percentile(interval, 0.5), percentile(interval, 0.95));
      std::fflush(stdout);
      frames = dropped = mispresented = reprojected = motion = 0;
      compositorGpu.clear(); compositorCpu.clear(); totalGpu.clear(); appGpu.clear(); interval.clear();
      report += std::chrono::seconds(1);
    }
    next += std::chrono::milliseconds(250);
    std::this_thread::sleep_until(next);
  }
  vr::VR_Shutdown();
  return 0;
}

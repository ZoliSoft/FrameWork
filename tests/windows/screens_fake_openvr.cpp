// A fake openvr_api.dll for the Windows Monitors helper's smoke test (tests/windows/screens_smoke.py).
// It answers the calls framework_screens.exe makes, logs the interesting ones to
// FRAMEWORK_TEST_VR_LOG and delivers VREvent_Quit once FRAMEWORK_TEST_VR_QUIT exists. No call
// reaches SteamVR. The vtable slots come from openvr.h, passed in as defines by the test (SETUP).
//
// MSVC's member functions return every struct through a hidden pointer passed after `this`, so
// a struct-returning slot is filled by a function taking (self, out) and returning out.
#define VR_API_EXPORT
#include <openvr.h>
#include <windows.h>
#include <d3d11.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>

static void log(const std::string &text) {
  FILE *file = nullptr;
  if (const char *path = std::getenv("FRAMEWORK_TEST_VR_LOG"); path && !fopen_s(&file, path, "a") && file) {
    std::fprintf(file, "%s\n", text.c_str());
    std::fclose(file);
  }
}
static bool exists(const char *variable) {
  const char *path = std::getenv(variable);
  return path && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

static uintptr_t noop(void *, ...) { return 0; }
static bool poll(void *, vr::VREvent_t *event, uint32_t) {
  static bool delivered = false;
  if (delivered || !exists("FRAMEWORK_TEST_VR_QUIT")) return false;
  delivered = true;
  *event = {};
  event->eventType = vr::VREvent_Quit;
  log("quit");
  return true;
}
static void ack(void *) { log("ack"); }
static float refresh(void *, vr::TrackedDeviceIndex_t, vr::ETrackedDeviceProperty, vr::ETrackedPropertyError *error) {
  if (error) *error = vr::TrackedProp_Success;
  return 90.f;
}
static void devicePoses(void *, vr::ETrackingUniverseOrigin, float, vr::TrackedDevicePose_t *poses, uint32_t count) {
  for (uint32_t i = 0; i < count; ++i) poses[i] = {};
}
static vr::HmdMatrix34_t *rawZero(void *, vr::HmdMatrix34_t *out) {
  *out = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
  return out;
}
static uint64_t universe(void *, vr::TrackedDeviceIndex_t, vr::ETrackedDeviceProperty, vr::ETrackedPropertyError *error) {
  if (error) *error = vr::TrackedProp_Success;
  return 0;
}
static void outputInfo(void *, int32_t *adapter) { *adapter = 0; }

static std::set<vr::VROverlayHandle_t> visible;
static vr::EVROverlayError create(void *, const char *key, const char *, vr::VROverlayHandle_t *handle) {
  static vr::VROverlayHandle_t next = 1;
  *handle = next++;
  log(std::string("overlay-") + key);
  return vr::VROverlayError_None;
}
static vr::EVROverlayError destroy(void *, vr::VROverlayHandle_t) { log("destroy"); return vr::VROverlayError_None; }
static vr::EVROverlayError show(void *, vr::VROverlayHandle_t h) { visible.insert(h); return vr::VROverlayError_None; }
static vr::EVROverlayError hide(void *, vr::VROverlayHandle_t h) { visible.erase(h); return vr::VROverlayError_None; }
static bool isVisible(void *, vr::VROverlayHandle_t h) { return visible.count(h) != 0; }
static vr::EVROverlayError raw(void *, vr::VROverlayHandle_t, void *, uint32_t, uint32_t, uint32_t) {
  return vr::VROverlayError_None;
}
// Monitor pictures arrive as shareable Direct3D 11 textures SteamVR can open.
static vr::EVROverlayError texture(void *, vr::VROverlayHandle_t h, const vr::Texture_t *value) {
  if (!value || value->eType != vr::TextureType_DirectX || !value->handle) std::abort();
  D3D11_TEXTURE2D_DESC desc{};
  static_cast<ID3D11Texture2D *>(value->handle)->GetDesc(&desc);
  if (desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM || !(desc.MiscFlags & D3D11_RESOURCE_MISC_SHARED)) std::abort();
  static std::set<std::string> seen;
  const auto line = "texture-" + std::to_string(h) + "-" + std::to_string(desc.Width) + "x" + std::to_string(desc.Height);
  if (seen.insert(line).second) log(line);
  return vr::VROverlayError_None;
}
// SteamVR's floor reflections, which the helper turns off and reads back (screens_compositor_guard.hpp).
static bool floorReflections = true;
static bool getSetting(void *, const char *section, const char *key, vr::EVRSettingsError *error) {
  if (std::strcmp(section, "dashboard") || std::strcmp(key, "enableLTCReflections")) std::abort();
  if (error) *error = vr::VRSettingsError_None;
  return floorReflections;
}
static void setSetting(void *, const char *section, const char *key, bool value, vr::EVRSettingsError *error) {
  if (std::strcmp(section, "dashboard") || std::strcmp(key, "enableLTCReflections") || value) std::abort();
  floorReflections = value;
  if (error) *error = vr::VRSettingsError_None;
  log("floor-reflections-disabled");
}
static float getFloat(void *, const char *, const char *, vr::EVRSettingsError *error) {
  if (error) *error = vr::VRSettingsError_None;
  return 0.f;
}

static void *systemTable[160], *overlayTable[192], *appTable[128], *compositorTable[128], *settingsTable[32];
struct Object { void **table; };
static Object systemObject{systemTable}, overlayObject{overlayTable}, appObject{appTable},
    compositorObject{compositorTable}, settingsObject{settingsTable};

namespace vr {
VR_INTERFACE uint32_t VR_CALLTYPE VR_InitInternal2(EVRInitError *error, EVRApplicationType, const char *) {
  log("init");
  *error = VRInitError_None;
  for (auto &f : systemTable) f = reinterpret_cast<void *>(noop);
  for (auto &f : overlayTable) f = reinterpret_cast<void *>(noop);
  for (auto &f : appTable) f = reinterpret_cast<void *>(noop);
  for (auto &f : compositorTable) f = reinterpret_cast<void *>(noop);
  for (auto &f : settingsTable) f = reinterpret_cast<void *>(noop);
  SETUP
  return 1;
}
VR_INTERFACE void VR_CALLTYPE VR_ShutdownInternal() { log("shutdown"); }
VR_INTERFACE bool VR_CALLTYPE VR_IsHmdPresent() { return true; }
VR_INTERFACE bool VR_CALLTYPE VR_IsRuntimeInstalled() { return true; }
VR_INTERFACE bool VR_CALLTYPE VR_GetRuntimePath(char *path, uint32_t size, uint32_t *required) {
  if (required) *required = 1;
  if (path && size) path[0] = 0;
  return false;
}
VR_INTERFACE const char *VR_CALLTYPE VR_GetVRInitErrorAsSymbol(EVRInitError) { return "VRInitError_None"; }
VR_INTERFACE const char *VR_CALLTYPE VR_GetVRInitErrorAsEnglishDescription(EVRInitError) { return "none"; }
VR_INTERFACE bool VR_CALLTYPE VR_IsInterfaceVersionValid(const char *) { return true; }
VR_INTERFACE uint32_t VR_CALLTYPE VR_GetInitToken() { return 1; }
VR_INTERFACE void *VR_CALLTYPE VR_GetGenericInterface(const char *name, EVRInitError *error) {
  *error = VRInitError_None;
  if (!std::strncmp(name, "IVRSystem_", 10)) return &systemObject;
  if (!std::strncmp(name, "IVROverlay_", 11)) return &overlayObject;
  if (!std::strncmp(name, "IVRApplications_", 16)) return &appObject;
  if (!std::strncmp(name, "IVRCompositor_", 14)) return &compositorObject;
  if (!std::strncmp(name, "IVRSettings_", 12)) return &settingsObject;
  log(std::string("unexpected-interface-") + name);
  *error = VRInitError_Init_InterfaceNotFound;
  return nullptr;
}
}  // namespace vr

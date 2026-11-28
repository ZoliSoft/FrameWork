#pragma once
// Windows displays: which are on the desktop, what monitor each one is (its stable device path),
// their modes, putting a display on or off the desktop, and the Virtual Display Driver (VDD,
// github.com/VirtualDrivers/Virtual-Display-Driver) that virtual monitors come from.
#include <QJsonArray>
#include <QString>
#include <algorithm>
#include <chrono>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <windows.h>

namespace windows_display {

struct Display {
  QString gdiName;     // \\.\DISPLAY3: what DXGI, GDI and ChangeDisplaySettings call it now
  QString devicePath;  // \\?\DISPLAY#DEL40F4#...: the monitor on its connector, the same every session
  QString name;        // the monitor's own name (EDID)
  bool virtualDriver = false, active = false;
  LUID adapter{};
  UINT32 targetId = 0, sourceId = 0, connector = 0;
};

inline bool sameTarget(const Display &d, const DISPLAYCONFIG_PATH_INFO &path) {
  return d.adapter.LowPart == path.targetInfo.adapterId.LowPart &&
         d.adapter.HighPart == path.targetInfo.adapterId.HighPart && d.targetId == path.targetInfo.id;
}

// VDD's monitors: EDID manufacturer MTT, product 0x1337 (Driver.cpp's EDID), which Windows puts in
// their device path as DISPLAY#MTT1337.
inline bool isVirtualDriver(const DISPLAYCONFIG_TARGET_DEVICE_NAME &target) {
  if (QString::fromWCharArray(target.monitorDevicePath).toUpper().contains("#MTT1337#")) return true;
  const auto maker = target.edidManufactureId, product = target.edidProductCodeId;
  return target.flags.edidIdsValid && (maker == 0x3694 || maker == 0x9436) && (product == 0x1337 || product == 0x3713);
}

struct Config {
  std::vector<DISPLAYCONFIG_PATH_INFO> paths;
  std::vector<DISPLAYCONFIG_MODE_INFO> modes;
};
inline bool query(UINT32 flags, Config &config) {
  for (int attempt = 0; attempt < 4; ++attempt) {
    UINT32 pathCount = 0, modeCount = 0;
    if (GetDisplayConfigBufferSizes(flags, &pathCount, &modeCount) != ERROR_SUCCESS) return false;
    config.paths.resize(pathCount);
    config.modes.resize(modeCount);
    const LONG result = QueryDisplayConfig(flags, &pathCount, config.paths.data(), &modeCount, config.modes.data(), nullptr);
    if (result == ERROR_INSUFFICIENT_BUFFER) continue;  // a display came or went meanwhile
    if (result != ERROR_SUCCESS) return false;
    config.paths.resize(pathCount);
    config.modes.resize(modeCount);
    return true;
  }
  return false;
}

// The displays on the desktop; with all=true also those Windows knows but does not show.
inline std::vector<Display> displays(bool all = false) {
  Config config;
  if (!query(all ? QDC_ALL_PATHS : QDC_ONLY_ACTIVE_PATHS, config)) return {};
  std::vector<Display> found;
  for (const auto &path : config.paths) {
    if (!path.targetInfo.targetAvailable) continue;
    const bool active = path.flags & DISPLAYCONFIG_PATH_ACTIVE;
    // QDC_ALL_PATHS lists a target once for every source that could show it: keep one, the active.
    const auto known = std::find_if(found.begin(), found.end(), [&](const Display &d) { return sameTarget(d, path); });
    if (known != found.end() && (known->active || !active)) continue;
    DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
    target.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
    target.header.size = sizeof(target);
    target.header.adapterId = path.targetInfo.adapterId;
    target.header.id = path.targetInfo.id;
    if (DisplayConfigGetDeviceInfo(&target.header) != ERROR_SUCCESS) continue;
    Display d;
    d.devicePath = QString::fromWCharArray(target.monitorDevicePath);
    d.name = QString::fromWCharArray(target.monitorFriendlyDeviceName);
    d.virtualDriver = isVirtualDriver(target);
    d.active = active;
    d.adapter = path.targetInfo.adapterId;
    d.targetId = path.targetInfo.id;
    d.sourceId = path.sourceInfo.id;
    d.connector = target.connectorInstance;
    if (active) {
      DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
      source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
      source.header.size = sizeof(source);
      source.header.adapterId = path.sourceInfo.adapterId;
      source.header.id = path.sourceInfo.id;
      if (DisplayConfigGetDeviceInfo(&source.header) == ERROR_SUCCESS)
        d.gdiName = QString::fromWCharArray(source.viewGdiDeviceName);
    }
    if (known != found.end()) *known = d;
    else found.push_back(d);
  }
  return found;
}

// VDD's monitors in the driver's own order (its connector index).
inline std::vector<Display> virtualDisplays() {
  auto all = displays(true);
  all.erase(std::remove_if(all.begin(), all.end(), [](const Display &d) { return !d.virtualDriver; }), all.end());
  std::sort(all.begin(), all.end(), [](const Display &a, const Display &b) {
    return std::make_pair(a.connector, a.targetId) < std::make_pair(b.connector, b.targetId);
  });
  return all;
}

inline std::optional<Display> byDevicePath(const QString &path, bool all = false) {
  for (const auto &d : displays(all))
    if (!path.isEmpty() && d.devicePath.compare(path, Qt::CaseInsensitive) == 0) return d;
  return std::nullopt;
}

// Puts one display on the desktop or takes it off, keeping every other display as it is; Windows
// chooses the new one's mode and place. No administrator rights are needed (Settings' "Extend
// desktop to this display" and "Disconnect this display" do the same).
inline bool setActive(const Display &display, bool on) {
  Config all;
  if (!query(QDC_ALL_PATHS, all)) return false;
  std::vector<DISPLAYCONFIG_PATH_INFO> chosen;
  std::set<std::pair<std::pair<DWORD, LONG>, UINT32>> sources;
  bool was = false;
  for (const auto &path : all.paths) {
    if (!(path.flags & DISPLAYCONFIG_PATH_ACTIVE)) continue;
    if (sameTarget(display, path)) { was = true; if (!on) continue; }
    chosen.push_back(path);
    sources.insert({{path.sourceInfo.adapterId.LowPart, path.sourceInfo.adapterId.HighPart}, path.sourceInfo.id});
  }
  if (was == on) return true;
  if (on) {
    // Any source of the same adapter that no active path uses.
    const auto free = std::find_if(all.paths.begin(), all.paths.end(), [&](const DISPLAYCONFIG_PATH_INFO &path) {
      return sameTarget(display, path) && path.targetInfo.targetAvailable &&
             !sources.count({{path.sourceInfo.adapterId.LowPart, path.sourceInfo.adapterId.HighPart}, path.sourceInfo.id});
    });
    if (free == all.paths.end()) return false;
    auto path = *free;
    path.flags |= DISPLAYCONFIG_PATH_ACTIVE;
    path.sourceInfo.modeInfoIdx = DISPLAYCONFIG_PATH_MODE_IDX_INVALID;
    path.targetInfo.modeInfoIdx = DISPLAYCONFIG_PATH_MODE_IDX_INVALID;
    chosen.push_back(path);
  }
  // The others keep their modes; Windows fills in the added display's.
  const UINT32 keep = SDC_APPLY | SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_ALLOW_CHANGES | SDC_SAVE_TO_DATABASE;
  if (SetDisplayConfig(UINT32(chosen.size()), chosen.data(), UINT32(all.modes.size()), all.modes.data(), keep) == ERROR_SUCCESS)
    return true;
  // Or, failing that, Windows' saved arrangement for this set of displays.
  for (auto &path : chosen) {
    path.sourceInfo.modeInfoIdx = DISPLAYCONFIG_PATH_MODE_IDX_INVALID;
    path.targetInfo.modeInfoIdx = DISPLAYCONFIG_PATH_MODE_IDX_INVALID;
  }
  return SetDisplayConfig(UINT32(chosen.size()), chosen.data(), 0, nullptr,
                          SDC_APPLY | SDC_TOPOLOGY_SUPPLIED | SDC_ALLOW_PATH_ORDER_CHANGES) == ERROR_SUCCESS;
}

// The sizes a display offers (largest last), as [[width, height], ...].
inline QJsonArray modes(const QString &gdiName) {
  std::set<std::pair<int, int>> sizes;
  const auto name = gdiName.toStdWString();
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  for (DWORD i = 0; EnumDisplaySettingsExW(name.c_str(), i, &mode, 0); ++i)
    if (mode.dmBitsPerPel >= 24 && mode.dmPelsWidth >= 640 && mode.dmPelsHeight >= 480)
      sizes.insert({int(mode.dmPelsWidth), int(mode.dmPelsHeight)});
  std::vector<std::pair<int, int>> ordered(sizes.begin(), sizes.end());
  std::sort(ordered.begin(), ordered.end(), [](const auto &a, const auto &b) {
    return int64_t(a.first) * a.second < int64_t(b.first) * b.second || (int64_t(a.first) * a.second == int64_t(b.first) * b.second && a.first < b.first);
  });
  QJsonArray result;
  for (const auto &[w, h] : ordered) result.append(QJsonArray{w, h});
  return result;
}

// Changes a display's resolution (Windows keeps it for that display), at the highest refresh
// rate the display offers at that size. False when it offers no such size.
inline bool setMode(const QString &gdiName, int width, int height) {
  const auto name = gdiName.toStdWString();
  DEVMODEW current{};
  current.dmSize = sizeof(current);
  if (!EnumDisplaySettingsExW(name.c_str(), ENUM_CURRENT_SETTINGS, &current, 0)) return false;
  if (int(current.dmPelsWidth) == width && int(current.dmPelsHeight) == height) return true;
  DWORD rate = 0;
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  for (DWORD i = 0; EnumDisplaySettingsExW(name.c_str(), i, &mode, 0); ++i)
    if (int(mode.dmPelsWidth) == width && int(mode.dmPelsHeight) == height && mode.dmBitsPerPel >= 24)
      rate = std::max(rate, mode.dmDisplayFrequency);
  if (!rate) return false;
  current.dmPelsWidth = DWORD(width);
  current.dmPelsHeight = DWORD(height);
  current.dmDisplayFrequency = rate;
  current.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
  return ChangeDisplaySettingsExW(name.c_str(), &current, nullptr, CDS_UPDATEREGISTRY, nullptr) == DISP_CHANGE_SUCCESSFUL;
}

}  // namespace windows_display

// The Virtual Display Driver's control pipe, which any user may write to (its DACL allows
// everyone): SETDISPLAYCOUNT n makes the driver offer n monitors.
namespace vdd {
constexpr const wchar_t *pipe = L"\\\\.\\pipe\\MTTVirtualDisplayPipe";

inline bool installed() {
  return WaitNamedPipeW(pipe, 1) || GetLastError() == ERROR_SEM_TIMEOUT;  // busy still means there
}

inline bool command(const std::wstring &text) {
  for (int attempt = 0; attempt < 10; ++attempt) {
    HANDLE handle = CreateFileW(pipe, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
      if (GetLastError() != ERROR_PIPE_BUSY) return false;
      WaitNamedPipeW(pipe, 500);
      continue;
    }
    DWORD mode = PIPE_READMODE_MESSAGE, written = 0;
    SetNamedPipeHandleState(handle, &mode, nullptr, nullptr);
    const BOOL sent = WriteFile(handle, text.c_str(), DWORD((text.size() + 1) * sizeof(wchar_t)), &written, nullptr);
    if (sent) FlushFileBuffers(handle);  // until the driver has read it
    CloseHandle(handle);
    return sent;
  }
  return false;
}

// Asks for `count` monitors and waits until Windows sees them; the driver restarts its monitors
// to do it, so the ones already shown blink once.
inline bool offer(size_t count) {
  if (windows_display::virtualDisplays().size() >= count) return true;
  if (!command(L"SETDISPLAYCOUNT " + std::to_wstring(count))) return false;
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
  while (std::chrono::steady_clock::now() < deadline) {
    if (windows_display::virtualDisplays().size() >= count) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
  }
  return false;
}
}  // namespace vdd

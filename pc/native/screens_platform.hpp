#pragma once
// What differs between the PCs the helper runs on outside capture and upload: its private
// folders, the control channel screensctl.py talks to, and stop signals.
#include "screens_config.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <atomic>
#include <csignal>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

// SIGTERM, SIGINT and SIGHUP pause capture on Linux; the OpenVR connection stays until Quit.
inline std::atomic<bool> pauseRequested{false};

namespace screens_platform {
#ifdef _WIN32
constexpr const char *platformName = "windows", *captureKind = "dxgi-duplication";
// %LOCALAPPDATA% is already private to this user.
inline QString runtimeDir() { return stateDir() + "/run"; }
inline bool privateDir(const QString &path) {
  const QFileInfo info(path);
  return QDir().mkpath(path) && !info.isSymLink() && !info.isJunction();
}
// \\.\pipe\framework-pc-screens-<user>, readable by this user only (UserAccessOption), named as
// pc/hostos.py user_tag() names it.
inline QString controlServerName() {
  QString tag;
  for (const uint code : qEnvironmentVariable("USERNAME", "user").toUcs4())
    tag += (code < 128 && (QChar(code).isLetterOrNumber() || code == '_' || code == '-')) ? QChar(code) : QChar('_');
  return "framework-pc-screens-" + (tag.isEmpty() ? QString("user") : tag);
}
inline void catchStopSignals() {}
#else
constexpr const char *platformName = "linux", *captureKind = "pipewire-shm";
inline QString runtimeDir() {
  return qEnvironmentVariable("XDG_RUNTIME_DIR", "/run/user/" + QString::number(getuid())) + "/framework-pc";
}
inline bool privateDir(const QString &path) {
  if (!QDir().mkpath(path)) return false;
  struct stat st{};
  const auto bytes = QFile::encodeName(path);
  return ::lstat(bytes.constData(), &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == getuid() &&
         ::chmod(bytes.constData(), 0700) == 0;
}
inline QString controlServerName() { return runtimeDir() + "/screens.sock"; }
inline void pauseSignal(int) { pauseRequested = true; }
inline void catchStopSignals() {
  std::signal(SIGTERM, pauseSignal); std::signal(SIGINT, pauseSignal); std::signal(SIGHUP, pauseSignal);
  std::signal(SIGPIPE, SIG_IGN);
}
#endif
}  // namespace screens_platform

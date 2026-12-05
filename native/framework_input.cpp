// FrameWork Controls helper: the aux button, knocks and headset taps, and the SteamVR calls
// their actions need (screenshot, recenter, dashboard, haptics). Started by the FrameWork
// service while SteamVR runs; no Qt, no overlay, no network listener, no root.
//
// Lines in on stdin (space-separated; values percent-encoded where noted):
//   config key=value ...                       settings (see applyConfig)
//   do <id> haptic <left|right|both> <count>   buzz
//   do <id> screenshot <dir%> <to_steam 0|1>   SteamVR screenshot into dir
//   do <id> recenter | dashboard | original_aux
//   calibrate <kind> | calibrate cancel        record 10 knocks of one kind
//   trial <kind> <peak> <approach> | trial cancel
//   record <seconds> <path%>                   write raw poses as CSV
//   quit
// JSON lines out on stdout: ready, aux, knock, tap, room_view, result, calibration, status, log.
//
// The aux button: gpio-keys reports it as KEY_SELECT (353), which SteamVR acts on. While
// FrameWork owns it, the keymap maps it to KEY_MACRO1 (656) instead, so SteamVR no longer sees
// it, and this helper reads the presses (the device is not grabbed: volume-up shares it). The
// keymap lives in the kernel until reboot; every exit path, including fatal signals, maps it
// back, and `framework_input --restore-aux` (run by the service's ExecStopPost) does too.
// The approach follows frame-aux-shortcuts (MIT); the knock logic is KnockThru's (MIT); see
// gestures.hpp and docs/THIRD_PARTY_NOTICES.md.
#include "gestures.hpp"

#include <openvr.h>

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr unsigned kAuxCode = 353;      // KEY_SELECT: what SteamVR listens for
constexpr unsigned kStandInCode = 656;  // KEY_MACRO1: what the button sends while FrameWork owns it

// ---- output ---------------------------------------------------------------------------------

std::mutex outLock;
std::FILE *gOut = stdout;  // the protocol; SteamVR's library prints go to stderr instead

std::string esc(const std::string &text) {
  std::string out;
  for (const unsigned char c : text) {
    if (c == '"' || c == '\\') { out += '\\'; out += char(c); }
    else if (c == '\n') out += "\\n";
    else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); out += b; }
    else out += char(c);
  }
  return out;
}
std::string str(const std::string &text) { return "\"" + esc(text) + "\""; }
std::string num(double value) { char b[32]; std::snprintf(b, sizeof b, "%.4g", value); return b; }

void emit(const std::string &type, const std::string &fields = "") {
  std::lock_guard<std::mutex> lock(outLock);
  std::string line = "{\"type\":" + str(type) + (fields.empty() ? "" : "," + fields) + "}\n";
  std::fwrite(line.data(), 1, line.size(), gOut);
  std::fflush(gOut);
}
void logLine(const std::string &text) { emit("log", "\"text\":" + str(text)); }

std::string decode(const std::string &text) {
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '%' && i + 2 < text.size()) {
      out += char(std::strtol(text.substr(i + 1, 2).c_str(), nullptr, 16));
      i += 2;
    } else out += text[i];
  }
  return out;
}

int64_t nowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
double nowS() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// ---- the aux button's keymap ----------------------------------------------------------------

volatile std::sig_atomic_t gAuxFd = -1;
volatile std::sig_atomic_t gOwner = 0;
volatile std::sig_atomic_t gOwned = 0;  // FrameWork mapped the button away (so only FrameWork maps it back)

bool keymapEntry(int fd, unsigned index, input_keymap_entry &entry) {
  std::memset(&entry, 0, sizeof entry);
  entry.flags = INPUT_KEYMAP_BY_INDEX;
  entry.index = static_cast<__u16>(index);
  return ::ioctl(fd, EVIOCGKEYCODE_V2, &entry) == 0;
}

// Changes every `from` entry to `to`; how many changed, or -1. Async-signal-safe (stack and ioctl only).
int swapKeycode(int fd, unsigned from, unsigned to) {
  int count = 0;
  bool any = false;
  for (unsigned i = 0; i < 64; ++i) {
    input_keymap_entry entry;
    if (!keymapEntry(fd, i, entry)) break;
    any = true;
    if (entry.keycode != from) continue;
    entry.flags = INPUT_KEYMAP_BY_INDEX;
    entry.keycode = to;
    if (::ioctl(fd, EVIOCSKEYCODE_V2, &entry) != 0) return -1;
    ++count;
  }
  return any ? count : -1;
}

bool hasCode(int fd, unsigned code) {
  for (unsigned i = 0; i < 64; ++i) {
    input_keymap_entry entry;
    if (!keymapEntry(fd, i, entry)) break;
    if (entry.keycode == code) return true;
  }
  return false;
}

std::string findGpioKeys() {
  std::vector<int> numbers;
  if (DIR *dir = ::opendir("/sys/class/input")) {
    while (const dirent *entry = ::readdir(dir))
      if (std::strncmp(entry->d_name, "event", 5) == 0) numbers.push_back(std::atoi(entry->d_name + 5));
    ::closedir(dir);
  }
  std::sort(numbers.begin(), numbers.end());
  for (const int n : numbers) {
    std::ifstream file("/sys/class/input/event" + std::to_string(n) + "/device/name");
    std::string name;
    std::getline(file, name);
    if (name == "gpio-keys") return "/dev/input/event" + std::to_string(n);
  }
  return "";
}

void restoreKeymap() {
  if (gAuxFd >= 0 && gOwned && ::getpid() == gOwner) swapKeycode(gAuxFd, kStandInCode, kAuxCode);
}

void onFatal(int sig) {
  const int saved = errno;
  restoreKeymap();
  ::raise(sig);  // SA_RESETHAND: the default action now
  errno = saved;
}

std::atomic<bool> gQuit{false};
void onQuit(int) { gQuit = true; }

void installSignals() {
  struct sigaction quit {};
  quit.sa_handler = onQuit;
  sigemptyset(&quit.sa_mask);
  for (const int sig : {SIGTERM, SIGINT, SIGHUP}) ::sigaction(sig, &quit, nullptr);
  ::signal(SIGPIPE, SIG_IGN);
  struct sigaction fatal {};
  fatal.sa_handler = onFatal;
  sigemptyset(&fatal.sa_mask);
  fatal.sa_flags = SA_RESETHAND | SA_NODEFER;
  for (const int sig : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL, SIGQUIT, SIGTRAP, SIGSYS, SIGUSR1, SIGUSR2})
    ::sigaction(sig, &fatal, nullptr);
  std::atexit(restoreKeymap);
}

class AuxButton {
 public:
  std::string device, problem;
  bool remapped = false;

  bool open() {
    device = findGpioKeys();
    if (device.empty()) { problem = "The aux button (gpio-keys) was not found"; return false; }
    const int fd = ::open(device.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) { problem = device + ": " + std::strerror(errno); return false; }
    if (!hasCode(fd, kAuxCode) && !hasCode(fd, kStandInCode)) {
      problem = device + " has no aux button";
      ::close(fd);
      return false;
    }
    gOwner = ::getpid();
    gAuxFd = fd;
    remapped = hasCode(fd, kStandInCode);  // another app's, or left over from an earlier owner
    return true;
  }
  // A leftover mapping becomes FrameWork's only once no other aux app is running.
  void adopt() { if (remapped) gOwned = 1; }
  int fd() const { return gAuxFd; }

  bool own(bool want) {
    if (gAuxFd < 0 || want == remapped) return true;
    // A mapping FrameWork did not make or adopt is another app's (Frame Aux Shortcuts): never undo it.
    if (!want && !gOwned) return true;
    const int changed = want ? swapKeycode(gAuxFd, kAuxCode, kStandInCode) : swapKeycode(gAuxFd, kStandInCode, kAuxCode);
    if (changed < 0) { logLine(std::string("Aux keymap change failed: ") + std::strerror(errno)); return false; }
    remapped = want;
    gOwned = want;
    logLine(want ? "Aux button taken over from SteamVR" : "Aux button given back to SteamVR");
    return true;
  }

  // One press of SteamVR's own aux action: the real code for 80 ms, then FrameWork's again.
  bool pressOriginal(std::string &error) {
    if (gAuxFd < 0) { error = "The aux button is not available"; return false; }
    if (remapped && !gOwned) { error = "Frame Aux Shortcuts has the aux button"; return false; }
    const bool was = remapped;
    if (was && swapKeycode(gAuxFd, kStandInCode, kAuxCode) < 0) { error = std::strerror(errno); return false; }
    const bool wrote = writeKey(1) && (::usleep(80000), writeKey(0));
    if (!wrote) { error = std::string("Writing the press failed: ") + std::strerror(errno); writeKey(0); }
    bool back = true;
    if (was) {
      back = false;
      for (int i = 0; i < 3 && !back; ++i) back = swapKeycode(gAuxFd, kAuxCode, kStandInCode) >= 0 || (::usleep(10000), false);
      if (!back) { remapped = false; gOwned = 0; error = "The aux button stayed with SteamVR"; }
    }
    return wrote && back;
  }

 private:
  bool writeKey(int value) {
    input_event events[2]{};
    events[0].type = EV_KEY; events[0].code = kAuxCode; events[0].value = value;
    events[1].type = EV_SYN; events[1].code = SYN_REPORT;
    return ::write(gAuxFd, events, sizeof events) == ssize_t(sizeof events);
  }
};

bool otherAuxApp() {
  // frame-aux-shortcuts and its panel ("frame-aux-short" as the kernel truncates the name).
  if (DIR *dir = ::opendir("/proc")) {
    while (const dirent *entry = ::readdir(dir)) {
      if (entry->d_name[0] < '0' || entry->d_name[0] > '9') continue;
      std::ifstream file(std::string("/proc/") + entry->d_name + "/comm");
      std::string name;
      std::getline(file, name);
      if (name == "frame-aux-short") { ::closedir(dir); return true; }
    }
    ::closedir(dir);
  }
  return false;
}

// ---- poses ----------------------------------------------------------------------------------

struct PoseSample { fw::Device device; double t; fw::Vec3 p, v, w; };

fw::Vec3 position(const vr::TrackedDevicePose_t &pose) {
  const auto &m = pose.mDeviceToAbsoluteTracking.m;
  return {m[0][3], m[1][3], m[2][3]};
}
fw::Vec3 vec(const vr::HmdVector3_t &v) { return {v.v[0], v.v[1], v.v[2]}; }

// Reads the headset and both controllers on its own thread, at the rate the gestures need
// (1 kHz while a controller moves, slower when still, nothing at all when no gesture listens),
// so a busy main loop never stretches the gaps that knock strength is measured over.
class PoseThread {
 public:
  std::atomic<bool> knocks{false}, taps{false}, fast{false};
  std::atomic<bool> worn{false};
  std::atomic<bool> reading{false};  // poses are being read now
  std::atomic<int> controllers{0};
  // What the knocks hear, for the helper's check: valid controller samples since it last looked,
  // whether both hands have a role, and whether the raw poses came back empty (standing used then).
  std::atomic<int> seenLeft{0}, seenRight{0};
  std::atomic<bool> roles{false}, standing{false};
  void takeSeen(int &left, int &right) { left = seenLeft.exchange(0); right = seenRight.exchange(0); }

  PoseThread() : thread_([this] { loop(); }) {}
  ~PoseThread() { stop_ = true; thread_.join(); }
  void take(std::vector<PoseSample> &out) {
    out.clear();
    std::lock_guard<std::mutex> lock(mutex_);
    out.swap(samples_);
  }

 private:
  std::mutex mutex_;
  std::vector<PoseSample> samples_;
  std::atomic<bool> stop_{false};
  std::thread thread_;

  static void sleepUntil(std::chrono::steady_clock::time_point until) {
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(until.time_since_epoch()).count();
    const timespec ts{time_t(ns / 1000000000), long(ns % 1000000000)};
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {}
  }

  void loop() {
    fw::PoseRate rate;
    std::array<vr::TrackedDeviceIndex_t, 3> index{vr::k_unTrackedDeviceIndex_Hmd, vr::k_unTrackedDeviceIndexInvalid,
                                                  vr::k_unTrackedDeviceIndexInvalid};
    std::array<vr::TrackedDevicePose_t, vr::k_unMaxTrackedDeviceCount> poses{}, fallback{};
    auto next = std::chrono::steady_clock::now();
    auto refresh = next;
    while (!stop_) {
      const auto now = std::chrono::steady_clock::now();
      vr::IVRSystem *system = vr::VRSystem();
      if (now >= refresh && system) {
        index[1] = system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand);
        index[2] = system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_RightHand);
        const auto activity = system->GetTrackedDeviceActivityLevel(vr::k_unTrackedDeviceIndex_Hmd);
        // SteamVR still considers Interaction_Timeout in use. Waiting for fresh head
        // movement here misses the first knocks after entering VR or standing still.
        worn = activity == vr::k_EDeviceActivityLevel_UserInteraction ||
               activity == vr::k_EDeviceActivityLevel_UserInteraction_Timeout;
        int count = 0;
        for (vr::TrackedDeviceIndex_t i = 1; i < vr::k_unMaxTrackedDeviceCount; ++i)
          if (system->GetTrackedDeviceClass(i) == vr::TrackedDeviceClass_Controller && system->IsTrackedDeviceConnected(i)) ++count;
        controllers = count;
        roles = index[1] < vr::k_unMaxTrackedDeviceCount || index[2] < vr::k_unMaxTrackedDeviceCount;
        refresh = now + std::chrono::milliseconds(100);
      }
      // Knocks need a controller; taps and recordings only the headset.
      const bool listen = ((knocks && controllers > 0) || taps || fast) && worn && system;
      reading = listen;
      if (!listen) {
        next = now + std::chrono::milliseconds(200);
        sleepUntil(next);
        continue;
      }
      uint32_t count = 0;
      for (const auto i : index) if (i < vr::k_unMaxTrackedDeviceCount) count = std::max(count, i + 1);
      // Gestures use relative motion, never the playspace. Raw poses remain independent
      // of room setup/recentering, including when starting outside the boundary.
      system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseRawAndUncalibrated, 0, poses.data(), count);
      // A controller SteamVR knows but whose raw pose is empty: read all three as standing poses
      // instead (the gestures only use motion relative to each other, so either universe works).
      bool empty = false;
      for (std::size_t k = 1; k < 3; ++k)
        if (index[k] < count && !poses[index[k]].bPoseIsValid) empty = true;
      bool helped = false;
      if (empty) {
        system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, fallback.data(), count);
        for (std::size_t k = 1; k < 3; ++k)
          if (index[k] < count && fallback[index[k]].bPoseIsValid) helped = true;
        if (helped) poses.swap(fallback);  // otherwise nothing better there: the raw poses stay
      }
      standing = helped;
      const double t = std::chrono::duration<double>(now.time_since_epoch()).count();
      std::array<PoseSample, 3> read;
      std::size_t n = 0;
      int tracked = 0;
      double fastest = 0;
      for (std::size_t k = 0; k < 3; ++k) {
        if (index[k] >= vr::k_unMaxTrackedDeviceCount || !poses[index[k]].bPoseIsValid) continue;
        const auto &pose = poses[index[k]];
        read[n++] = {fw::Device(k), t, position(pose), vec(pose.vVelocity), vec(pose.vAngularVelocity)};
        if (k) { ++tracked; fastest = std::max(fastest, fw::norm(vec(pose.vVelocity))); }
        if (k == 1) ++seenLeft;
        if (k == 2) ++seenRight;
      }
      {
        std::lock_guard<std::mutex> lock(mutex_);
        samples_.insert(samples_.end(), read.begin(), read.begin() + n);
        if (samples_.size() > 20000) samples_.erase(samples_.begin(), samples_.begin() + 10000);
      }
      double wait = knocks || fast ? rate.next(t, tracked, fastest) : 0.2;
      if (fast) wait = 0.001;
      if (taps) wait = std::min(wait, fw::TapDetector::kSamplePeriod);
      next = std::max(next + std::chrono::microseconds(int64_t(wait * 1e6)), now);
      sleepUntil(next);
    }
  }
};

// ---- the helper -----------------------------------------------------------------------------

struct Buzz { int64_t at; vr::TrackedDeviceIndex_t device; };
struct Shot { int id; vr::ScreenshotHandle_t handle; std::string path, vrBase; bool toSteam; int64_t deadline; };

class Helper {
 public:
  AuxButton aux;
  PoseThread poses;
  fw::GestureEngine engine;
  fw::PressDetector press;
  fw::HeadPointerTracker pointer;

  bool auxEnabled = true, headPointerOriginal = false, conflict = false, auxHeld = false;
  bool knocksOn = true, tapsOn = false;
  std::array<std::pair<double, double>, 3> calibration{};  // per kind: peak, approach (0 = none)
  std::array<bool, 3> kinds{true, true, true};
  std::optional<fw::Calibrator> calibrator;
  std::optional<fw::KnockKind> trial;
  int64_t trialEnds = 0;
  int64_t recordUntil = 0;
  std::string recordPath;
  std::vector<PoseSample> recorded;
  std::array<std::pair<double, double>, 3> savedCalibration{};  // restored when a trial ends
  int housekeepingTicks = 0;
  std::string sceneKey = "-";
  std::vector<Buzz> buzzes;
  std::vector<Shot> shots;
  int64_t lastRecenter = -10000;
  bool roomViewKnown = false, roomView = false;

  fw::KnockConfig baseConfig() const {
    fw::KnockConfig config;
    for (int k = 0; k < 3; ++k) {
      if (calibration[k].first > 0) fw::applyCalibration(config, fw::KnockKind(k), calibration[k].first, calibration[k].second);
      config.enabled[k] = kinds[k];
    }
    return config;
  }

  void applyGestures() {
    engine.knocks = knocksOn || calibrator || trial;
    engine.taps = tapsOn && !calibrator && !trial;
    poses.knocks = engine.knocks;
    poses.taps = engine.taps;
    poses.fast = bool(calibrator) || recordUntil > 0;
    if (calibrator) engine.detector.setConfig(calibrator->detectorConfig());
    else if (trial) {
      auto config = baseConfig();
      config.enabled = {true, true, true};
      engine.detector.setConfig(config);
    } else engine.detector.setConfig(baseConfig());
  }

  void applyConfig(const std::vector<std::string> &words) {
    for (std::size_t i = 1; i < words.size(); ++i) {
      const auto eq = words[i].find('=');
      if (eq == std::string::npos) continue;
      const std::string key = words[i].substr(0, eq), value = words[i].substr(eq + 1);
      const bool on = value == "1";
      if (key == "aux") auxEnabled = on;
      else if (key == "long_ms") press.long_press_ms = std::clamp<int64_t>(std::atoll(value.c_str()), 300, 3000);
      else if (key == "gap_ms") press.gap_ms = std::clamp<int64_t>(std::atoll(value.c_str()), 150, 1000);
      else if (key == "head_pointer_original") headPointerOriginal = on;
      else if (key == "knocks") knocksOn = on;
      else if (key == "taps") tapsOn = on;
      else if (key == "tap_triple") engine.tapper.setFireDoubleImmediately(!on);
      else if (key == "kinds") {
        kinds = {value.find("together") != std::string::npos, value.find("surface") != std::string::npos,
                 value.find("headset") != std::string::npos};
      } else if (key.rfind("cal.", 0) == 0) {
        const auto kind = fw::parseKind(key.substr(4));
        const auto colon = value.find(':');
        if (kind && colon != std::string::npos)
          calibration[int(*kind)] = {std::atof(value.substr(0, colon).c_str()), std::atof(value.substr(colon + 1).c_str())};
        else if (kind) calibration[int(*kind)] = {0, 0};
      }
    }
    applyGestures();
    updateAux();
  }

  void updateAux() {
    if (aux.fd() < 0 || conflict) return;  // frame-aux-shortcuts owns the keymap while it runs
    aux.adopt();
    const bool handBack = headPointerOriginal && pointer.state();
    aux.own(auxEnabled && !conflict && !handBack);
  }

  void buzz(const std::string &hand, int count) {
    vr::IVRSystem *system = vr::VRSystem();
    if (!system) return;
    std::vector<vr::TrackedDeviceIndex_t> devices;
    if (hand != "right") devices.push_back(system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand));
    if (hand != "left") devices.push_back(system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_RightHand));
    const int64_t start = nowMs();
    for (int c = 0; c < std::clamp(count, 1, 4); ++c)
      for (const auto device : devices)
        for (int pulse = 0; pulse < 6; ++pulse)  // ~60 ms of pulses: one buzz
          if (device < vr::k_unMaxTrackedDeviceCount) buzzes.push_back({start + c * 180 + pulse * 10, device});
  }

  void result(int id, bool ok, const std::string &value, const std::string &error = "") {
    emit("result", "\"id\":" + std::to_string(id) + ",\"ok\":" + (ok ? "true" : "false") +
         ",\"value\":" + str(value) + ",\"error\":" + str(error));
  }

  void screenshot(int id, const std::string &folder, bool toSteam) {
    vr::IVRScreenshots *screenshots = vr::VRScreenshots();
    if (!screenshots) return result(id, false, "", "SteamVR is not available");
    ::mkdir(folder.c_str(), 0755);
    std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    char stamp[64];
    std::strftime(stamp, sizeof stamp, "FrameWork_%Y-%m-%d_%H-%M-%S", &tm);
    std::string stem = folder + "/" + stamp;
    for (int n = 2; ::access((stem + ".png").c_str(), F_OK) == 0 && n < 100; ++n)
      stem = folder + "/" + stamp + "_" + std::to_string(n);
    const std::string vrBase = folder + "/." + std::string(stamp) + "_vr";
    vr::ScreenshotHandle_t handle = vr::k_unScreenshotHandleInvalid;
    const auto error = screenshots->RequestScreenshot(&handle, vr::VRScreenshotType_Mono, stem.c_str(), vrBase.c_str());
    if (error != vr::VRScreenshotError_None || handle == vr::k_unScreenshotHandleInvalid)
      return result(id, false, "", "SteamVR refused the screenshot (" + std::to_string(int(error)) + ")");
    shots.push_back({id, handle, stem + ".png", vrBase, toSteam, nowMs() + 5000});
  }

  void finishShot(const Shot &shot, bool taken) {
    for (const char *ext : {".png", ".jpg", ""}) ::unlink((shot.vrBase + ext).c_str());
    struct stat st {};
    if (!taken || ::stat(shot.path.c_str(), &st) != 0 || st.st_size == 0)
      return result(shot.id, false, "", taken ? "The screenshot file was not written" : "SteamVR could not take the screenshot");
    if (shot.toSteam && vr::VRScreenshots())
      vr::VRScreenshots()->SubmitScreenshot(shot.handle, vr::VRScreenshotType_Mono, shot.path.c_str(), shot.path.c_str());
    result(shot.id, true, shot.path);
  }

  void recenter(int id) {
    vr::IVRSystem *system = vr::VRSystem();
    vr::IVRChaperone *chaperone = vr::VRChaperone();
    if (!system || !chaperone) return result(id, false, "", "SteamVR is not available");
    if (system->GetTrackedDeviceActivityLevel(vr::k_unTrackedDeviceIndex_Hmd) != vr::k_EDeviceActivityLevel_UserInteraction)
      return result(id, false, "", "The headset is not being worn");
    vr::TrackedDevicePose_t pose{};
    system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, &pose, 1);
    if (!pose.bPoseIsValid || pose.eTrackingResult != vr::TrackingResult_Running_OK)
      return result(id, false, "", "The headset is not tracking");
    if (nowMs() - lastRecenter < 1000) return result(id, true, "repeated");  // never twice by accident
    chaperone->ResetZeroPose(vr::TrackingUniverseStanding);
    chaperone->ResetZeroPose(vr::TrackingUniverseSeated);
    lastRecenter = nowMs();
    result(id, true, "recentered");
  }

  void command(const std::string &line) {
    std::istringstream in(line);
    std::vector<std::string> words;
    for (std::string word; in >> word;) words.push_back(word);
    if (words.empty()) return;
    const std::string &verb = words[0];
    if (verb == "config") return applyConfig(words);
    if (verb == "quit") { gQuit = true; return; }
    if (verb == "do" && words.size() >= 3) {
      const int id = std::atoi(words[1].c_str());
      const std::string &what = words[2];
      if (what == "haptic" && words.size() >= 5) { buzz(words[3], std::atoi(words[4].c_str())); return result(id, true, ""); }
      if (what == "screenshot" && words.size() >= 5) return screenshot(id, decode(words[3]), words[4] == "1");
      if (what == "recenter") return recenter(id);
      if (what == "dashboard") {
        if (!vr::VROverlay()) return result(id, false, "", "SteamVR is not available");
        vr::VROverlay()->ShowDashboard("");
        return result(id, true, "");
      }
      if (what == "original_aux") {
        std::string error;
        const bool ok = aux.pressOriginal(error);
        return result(id, ok, "", error);
      }
      return result(id, false, "", "Unknown action");
    }
    if (verb == "calibrate" && words.size() >= 2) {
      if (words[1] == "cancel") { calibrator.reset(); applyGestures(); return; }
      const auto kind = fw::parseKind(words[1]);
      if (!kind) return;
      trial.reset();
      calibrator.emplace(*kind, baseConfig(), nowS());
      applyGestures();
      engine.detector.takeKnocks();
      emit("calibration", "\"state\":\"started\",\"kind\":" + str(words[1]) + ",\"get_ready\":" +
           num(fw::Calibrator::kGetReady) + ",\"seconds\":" + num(fw::Calibrator::kSeconds) +
           ",\"wanted\":" + std::to_string(fw::Calibrator::kWanted));
      return;
    }
    if (verb == "trial" && words.size() >= 2) {
      if (words[1] == "cancel") { endTrial(); return; }
      const auto kind = fw::parseKind(words[1]);
      if (!kind || words.size() < 4) return;
      calibrator.reset();
      if (!trial) savedCalibration = calibration;
      trial = kind;
      trialEnds = nowMs() + 30000;
      // Try the new thresholds: the base config with this kind's new values.
      calibration[int(*kind)] = {std::atof(words[2].c_str()), std::atof(words[3].c_str())};
      applyGestures();
      return;
    }
    if (verb == "record" && words.size() >= 3) {
      recordUntil = nowMs() + std::clamp(std::atoi(words[1].c_str()), 1, 30) * 1000;
      recordPath = decode(words[2]);
      recorded.clear();
      applyGestures();
      return;
    }
  }

  void auxEvent(const input_event &event) {
    if (event.type == EV_SYN && event.code == SYN_DROPPED) { press.reset(); return; }
    if (event.type != EV_KEY || event.code != kStandInCode || event.value == 2) return;
    if (!aux.remapped || conflict) return;  // SteamVR has the button
    const bool down = event.value == 1;
    if (down != auxHeld) emit("aux_state", std::string("\"down\":") + (down ? "true" : "false"));
    auxHeld = down;
    pressResult(press.onKey(down, nowMs()));
  }

  void pressResult(const fw::PressDetector::Result &r) {
    using K = fw::PressDetector::Result::Kind;
    if (r.kind == K::LongPress) emit("aux", "\"press\":\"long\"");
    else if (r.kind == K::Count) emit("aux", "\"press\":" + std::to_string(r.count));
    else if (r.kind == K::TooMany) logLine("Aux: " + std::to_string(r.count) + " presses, ignored");
  }

  void gestures() {
    std::vector<PoseSample> samples;
    poses.take(samples);
    const int64_t ms = nowMs();
    for (const auto &s : samples) {
      engine.push(s.device, s.t, s.p, s.v, s.w);
      if (recordUntil) recorded.push_back(s);
    }
    if (recordUntil && ms >= recordUntil) writeRecording();
    std::vector<fw::Knock> heard;
    const auto events = engine.poll(nowS(), &heard);
    if (calibrator) {
      for (const auto &knock : heard) calibrator->hear(knock);
      while (auto r = calibrator->next(nowS())) {
        const auto verdict = r->first;
        if (verdict == fw::Calibrator::Heard::Ignored) continue;
        // Felt at once, without looking at the panel: one buzz counted, two not.
        const std::string hand = r->second.source == int(fw::Device::Left) ? "left"
                               : r->second.source == int(fw::Device::Right) ? "right" : "both";
        if (verdict != fw::Calibrator::Heard::Countdown)
          buzz(hand, verdict == fw::Calibrator::Heard::Counted ? 1 : 2);
        emit("calibration", "\"state\":\"heard\",\"heard\":" + str(fw::heardName(verdict)) +
             ",\"count\":" + std::to_string(calibrator->count()) + ",\"kind\":" + str(fw::kindName(r->second.kind)) +
             ",\"peak\":" + num(r->second.peak) + ",\"need\":" + num(fw::Calibrator::floor(calibrator->kind())) +
             ",\"approach\":" + num(r->second.approach_speed));
      }
      if (calibrator->done()) {
        buzz("both", 3);
        std::string peaks, speeds;
        for (const double v : calibrator->peaks()) peaks += (peaks.empty() ? "" : ",") + num(v);
        for (const double v : calibrator->speeds()) speeds += (speeds.empty() ? "" : ",") + num(v);
        emit("calibration", "\"state\":\"done\",\"kind\":" + str(fw::kindName(calibrator->kind())) +
             ",\"peak\":" + num(calibrator->peakThreshold()) + ",\"approach\":" + num(calibrator->approachThreshold()) +
             ",\"peaks\":[" + peaks + "],\"speeds\":[" + speeds + "]");
        calibrator.reset();
        applyGestures();
      } else if (calibrator->expired(nowS())) {
        emit("calibration", "\"state\":\"expired\",\"count\":" + std::to_string(calibrator->count()));
        calibrator.reset();
        applyGestures();
      }
      return;  // calibration knocks never act
    }
    for (const auto &e : events) {
      if (e.type == fw::GestureEvent::Type::Tap) {
        emit("tap", "\"count\":" + std::to_string(e.count));
        continue;
      }
      const std::string hand = e.source == int(fw::Device::Left) ? "left" : e.source == int(fw::Device::Right) ? "right"
                             : e.source == int(fw::Device::Hmd) ? "headset" : "both";
      emit(trial ? "trial" : "knock", "\"kind\":" + str(fw::kindName(e.kind)) + ",\"count\":" + std::to_string(e.count) +
           ",\"hand\":" + str(hand));
    }
    if (trial && ms > trialEnds) { endTrial(); emit("trial", "\"ended\":true"); }
  }

  void endTrial() {
    if (!trial) return;
    trial.reset();
    calibration = savedCalibration;
    applyGestures();
  }

  void writeRecording() {
    std::FILE *file = std::fopen(recordPath.c_str(), "w");
    bool ok = file != nullptr;
    if (file) {
      std::fputs("t_s,device,valid,px,py,pz,vx,vy,vz,wx,wy,wz\n", file);
      static const char *names[] = {"hmd", "left", "right"};
      const double start = recorded.empty() ? 0 : recorded.front().t;
      for (const auto &s : recorded)
        std::fprintf(file, "%.6f,%s,1,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f\n", s.t - start, names[int(s.device)],
                     s.p[0], s.p[1], s.p[2], s.v[0], s.v[1], s.v[2], s.w[0], s.w[1], s.w[2]);
      ok = std::fclose(file) == 0;
    }
    emit("recording", "\"ok\":" + std::string(ok ? "true" : "false") + ",\"samples\":" + std::to_string(recorded.size()));
    recorded.clear();
    recordUntil = 0;
    applyGestures();
  }

  void vrEvents() {
    vr::IVRSystem *system = vr::VRSystem();
    if (!system) return;
    vr::VREvent_t event;
    while (system->PollNextEvent(&event, sizeof event)) {
      switch (event.eventType) {
        case vr::VREvent_Quit:
          system->AcknowledgeQuit_Exiting();
          gQuit = true;
          break;
        case vr::VREvent_RoomViewShown:
        case vr::VREvent_RoomViewHidden: {
          const bool shown = event.eventType == vr::VREvent_RoomViewShown;
          if (!roomViewKnown || shown != roomView) emit("room_view", std::string("\"shown\":") + (shown ? "true" : "false"));
          roomViewKnown = true;
          roomView = shown;
          break;
        }
        case vr::VREvent_ScreenshotTaken:
        case vr::VREvent_ScreenshotFailed:
          for (auto it = shots.begin(); it != shots.end(); ++it)
            if (it->handle == event.data.screenshot.handle) {
              finishShot(*it, event.eventType == vr::VREvent_ScreenshotTaken);
              shots.erase(it);
              break;
            }
          break;
        default: break;
      }
    }
  }

  void housekeeping(int64_t ms) {
    for (auto it = shots.begin(); it != shots.end();) {
      if (ms > it->deadline) { result(it->id, false, "", "SteamVR did not finish the screenshot"); it = shots.erase(it); }
      else ++it;
    }
    const bool other = housekeepingTicks++ % 10 ? conflict : otherAuxApp();  // every 5 s
    if (other != conflict) {
      conflict = other;
      emit("status", std::string("\"aux_conflict\":") + (other ? "true" : "false"));
    }
    // The game in front (for "no knocks in this game"), by SteamVR's application key.
    if (vr::IVRApplications *apps = vr::VRApplications(); apps && housekeepingTicks % 4 == 1) {
      const uint32_t pid = apps->GetCurrentSceneProcessId();
      char key[vr::k_unMaxApplicationKeyLength] = "";
      if (pid) apps->GetApplicationKeyByProcessId(pid, key, sizeof key);
      if (sceneKey != key) {
        sceneKey = key;
        char name[256] = "";
        if (*key) apps->GetApplicationPropertyString(key, vr::VRApplicationProperty_Name_String, name, sizeof name);
        emit("status", "\"scene_app\":" + str(sceneKey) + ",\"scene_name\":" + str(name));
      }
    }
    if (housekeepingTicks % 20 == 0) checkKnockSense();  // every 10 s
    const bool headPointer = pointer.update(poses.controllers == 0, ms);
    static bool lastPointer = false;
    if (headPointer != lastPointer) {
      lastPointer = headPointer;
      emit("status", std::string("\"head_pointer\":") + (headPointer ? "true" : "false"));
    }
    updateAux();
  }

  // Whether knocks can hear the controllers: told to the service (and the log) when it changes,
  // so "knocks do nothing" has an answer.
  std::string knockSense = "";
  void checkKnockSense() {
    int left = 0, right = 0;
    poses.takeSeen(left, right);
    std::string sense = "ok", text;
    if (!engine.knocks) sense = "off";
    else if (!poses.worn) sense = "not_worn";
    else if (poses.controllers == 0) sense = "no_controllers", text = "SteamVR shows no controllers connected";
    else if (!poses.roles) sense = "no_roles", text = "SteamVR gives neither controller a left or right hand";
    else if (!left && !right) sense = "no_poses", text = "SteamVR gives no controller positions to Controls";
    else if (!right) sense = "no_right", text = "SteamVR gives no right controller positions to Controls";
    else if (!left) sense = "no_left", text = "SteamVR gives no left controller positions to Controls";
    static bool loggedStanding = false;
    if (sense == "ok" && poses.standing != loggedStanding) {
      loggedStanding = poses.standing;
      logLine(loggedStanding ? "Knocks: raw controller poses are empty; using standing poses"
                             : "Knocks: raw controller poses are back");
    }
    if (sense == knockSense) return;
    const bool wasProblem = !knockSense.empty() && knockSense != "ok" && knockSense != "off" && knockSense != "not_worn";
    knockSense = sense;
    emit("status", "\"knock_sense\":" + str(sense));
    if (!text.empty()) logLine("Knocks can't hear the controllers: " + text);
    else if (sense == "ok" && wasProblem) logLine("Knocks hear the controllers again");
  }

  void hapticTick(int64_t ms) {
    vr::IVRSystem *system = vr::VRSystem();
    for (auto it = buzzes.begin(); it != buzzes.end();) {
      if (it->at > ms) { ++it; continue; }
      if (system) system->TriggerHapticPulse(it->device, 0, 3000);
      it = buzzes.erase(it);
    }
  }
};

int restoreOnly() {
  if (otherAuxApp()) { std::printf("Frame Aux Shortcuts is running: the aux button is its own\n"); return 0; }
  const std::string device = findGpioKeys();
  if (device.empty()) { std::printf("gpio-keys not found\n"); return 0; }
  const int fd = ::open(device.c_str(), O_RDWR | O_CLOEXEC);
  if (fd < 0) { std::printf("%s: %s\n", device.c_str(), std::strerror(errno)); return 1; }
  const int restored = swapKeycode(fd, kStandInCode, kAuxCode);
  ::close(fd);
  std::printf(restored > 0 ? "Aux button given back to SteamVR\n" : "Aux button already with SteamVR\n");
  return restored < 0 ? 1 : 0;
}

}  // namespace

int main(int argc, char **argv) {
  if (argc > 1 && std::string(argv[1]) == "--restore-aux") return restoreOnly();
  // SteamVR's client library may print to stdout: the protocol keeps its own descriptor.
  const int protocol = ::dup(STDOUT_FILENO);
  if (protocol < 0 || !(gOut = ::fdopen(protocol, "w"))) return 2;
  ::fcntl(protocol, F_SETFD, FD_CLOEXEC);
  ::dup2(STDERR_FILENO, STDOUT_FILENO);
  installSignals();

  vr::EVRInitError initError = vr::VRInitError_None;
  vr::VR_Init(&initError, vr::VRApplication_Overlay);
  if (initError != vr::VRInitError_None || !vr::VRSystem()) {
    emit("ready", "\"vr\":false,\"error\":" + str(vr::VR_GetVRInitErrorAsEnglishDescription(initError)));
    return 3;
  }
  {
    Helper helper;
    const bool auxOk = helper.aux.open();
    helper.conflict = otherAuxApp();
    helper.pointer.reset(nowMs());
    emit("ready", std::string("\"vr\":true,\"aux\":") + (auxOk ? "true" : "false") + ",\"aux_problem\":" + str(helper.aux.problem) +
         ",\"aux_conflict\":" + (helper.conflict ? "true" : "false"));

    std::string input;
    int64_t nextGesture = 0, nextVr = 0, nextHouse = 0;
    while (!gQuit) {
      const int64_t ms = nowMs();
      int64_t wait = std::max<int64_t>(0, std::min({nextGesture, nextVr, nextHouse}) - ms);
      const int64_t deadline = helper.press.nextDeadline();
      if (deadline >= 0) wait = std::min(wait, std::max<int64_t>(0, deadline - ms));
      if (!helper.buzzes.empty()) wait = std::min<int64_t>(wait, 5);
      pollfd fds[2] = {{STDIN_FILENO, POLLIN, 0}, {helper.aux.fd(), POLLIN, 0}};
      const int count = helper.aux.fd() >= 0 ? 2 : 1;
      if (::poll(fds, count, int(wait)) < 0 && errno != EINTR) break;
      if (fds[0].revents & (POLLIN | POLLHUP)) {
        char buffer[4096];
        const ssize_t got = ::read(STDIN_FILENO, buffer, sizeof buffer);
        if (got <= 0) break;  // the service is gone
        input.append(buffer, size_t(got));
        if (input.size() > 65536) break;
        for (std::size_t end; (end = input.find('\n')) != std::string::npos;) {
          helper.command(input.substr(0, end));
          input.erase(0, end + 1);
        }
      }
      if (count == 2 && (fds[1].revents & POLLIN)) {
        input_event events[16];
        ssize_t got;
        while ((got = ::read(helper.aux.fd(), events, sizeof events)) > 0)
          for (ssize_t i = 0; i < got / ssize_t(sizeof(input_event)); ++i) helper.auxEvent(events[i]);
      }
      const int64_t now = nowMs();
      helper.pressResult(helper.press.onTick(now));
      helper.hapticTick(now);
      // While no poses are read there is nothing to detect: wake rarely (a held tap set is
      // released within a quarter second either way).
      if (now >= nextGesture) { helper.gestures(); nextGesture = now + (helper.poses.reading ? 10 : 250); }
      if (now >= nextVr) { helper.vrEvents(); nextVr = now + 50; }
      if (now >= nextHouse) { helper.housekeeping(now); nextHouse = now + 500; }
    }
    helper.aux.own(false);
  }
  restoreKeymap();
  vr::VR_Shutdown();
  return 0;
}

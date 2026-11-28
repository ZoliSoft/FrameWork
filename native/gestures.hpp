// FrameWork Controls: the aux button, knock and headset-tap detectors (pure logic, no OpenVR).
//
// framework_input.cpp feeds these from SteamVR poses and the gpio-keys device; the host tests
// (tests/gesture_test.cpp) replay recorded poses through them.
//
// The knock detector, its calibration and the pose rate are ported from KnockThru
// (https://github.com/VioletTides/KnockThru, MIT, Copyright (c) 2026 Robin Anderson); its
// thresholds come from KnockThru's Steam Frame recordings and docs/knock-detection.md there.
// The press and tap detectors are ported from frame-aux-shortcuts
// (https://github.com/sasaken1102r/frame-aux-shortcuts, MIT, Copyright (c) 2026 sasaken1102r
// and contributors). Both licences are in docs/THIRD_PARTY_NOTICES.md.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fw {

using Vec3 = std::array<double, 3>;
enum class Device { Hmd = 0, Left = 1, Right = 2 };
enum class KnockKind { Together = 0, Surface = 1, Headset = 2 };

inline double norm(const Vec3 &v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
inline double distance(const Vec3 &a, const Vec3 &b) { return norm({a[0] - b[0], a[1] - b[1], a[2] - b[2]}); }
inline double acceleration(const Vec3 &from, const Vec3 &to, double seconds) {
  return norm({to[0] - from[0], to[1] - from[1], to[2] - from[2]}) / seconds;
}

inline const char *kindName(KnockKind kind) {
  switch (kind) {
    case KnockKind::Together: return "together";
    case KnockKind::Surface: return "surface";
    case KnockKind::Headset: return "headset";
  }
  return "unknown";
}
inline std::optional<KnockKind> parseKind(const std::string &name) {
  if (name == "together") return KnockKind::Together;
  if (name == "surface") return KnockKind::Surface;
  if (name == "headset") return KnockKind::Headset;
  return std::nullopt;
}

// ---- knocks -------------------------------------------------------------------------------

struct KnockConfig {
  double controller_peak = 60;     // m/s^2, spike on the knocking controller (surface knock)
  double confirmed_peak = 40;      // m/s^2, together knock: the other controller confirms it
  double headset_knock_peak = 40;  // m/s^2, headset knock: the headset confirms it
  double partner_peak = 20;        // m/s^2, the other controller's spike in a together knock
  double headset_peak = 25;        // m/s^2, the headset's spike in a headset knock
  double max_speed_after = 0.4;    // m/s, 30 ms after the spike
  double surface_speed_after = 0.55;
  double max_speed_before = 1.8;   // m/s, 30 ms before the spike
  double surface_speed_before = 2.2;
  double together_distance = 0.15; // m
  double same_spot = 0.06;         // m, surface knocks in one set land this close
  double merge_s = 0.08;           // spikes closer than this are one knock
  double min_gap_s = 0.15;         // closer surface knocks are table bounces
  double fast_gap_s = 0.105;       // closer together/headset knocks are rebounds
  double max_gap_s = 0.35;         // a set ends after this long without a knock
  double quiet_before_s = 0.8;     // a set starts this long after the previous one ended
  std::array<double, 3> min_approach{0, 0, 0};  // m/s, per KnockKind (calibration sets these)
  std::array<bool, 3> enabled{true, true, true};
};

struct Knock {
  double t = 0;
  KnockKind kind = KnockKind::Surface;
  int source = 0;  // Device as int, or -1 for both controllers
  Vec3 position{};
  double peak = 0;
  double speed_before = 0;    // m/s, mean speed 0.6 to 0.15 s before the spike
  double approach_speed = 0;  // m/s, fastest speed in the 100 ms before the spike
};

struct KnockEvent {
  double t = 0;
  KnockKind kind = KnockKind::Surface;
  int count = 0;   // 2 or 3
  int source = 0;  // Device as int, or -1 for both controllers
};

// Feed every pose in time order with push(), then poll() with the current time. A knock is
// judged ~50 ms after it happens and a set is reported max_gap_s after its last knock.
class KnockDetector {
 public:
  explicit KnockDetector(KnockConfig config = {}) : config_(config) {}
  const KnockConfig &config() const { return config_; }
  void setConfig(const KnockConfig &config) { config_ = config; }

  void push(Device device, double t, const Vec3 &position, const Vec3 &velocity) {
    auto &history = history_[int(device)];
    // SteamVR repeats the last pose between controller updates: only a changed velocity is new.
    if (!history.empty() && (history.back().velocity == velocity || t <= history.back().t)) return;
    double accel = 0;
    if (!history.empty()) accel = acceleration(history.back().velocity, velocity, t - history.back().t);
    history.push_back({t, position, velocity, accel});
    while (!history.empty() && history.front().t < t - kKeep) history.pop_front();
  }

  std::optional<KnockEvent> poll(double now) {
    const double horizon = now - kJudgeDelay;
    std::vector<Knock> found;
    for (const Device device : {Device::Left, Device::Right}) {
      const auto &history = history_[int(device)];
      double &judged = judged_until_[int(device)];
      auto i = std::size_t(std::upper_bound(history.begin(), history.end(), judged,
                                            [](double t, const Sample &s) { return t < s.t; }) - history.begin());
      for (; i < history.size() && history[i].t <= horizon; ++i) {
        if (auto knock = judge(device, i)) found.push_back(*knock);
        judged = history[i].t;
      }
    }
    std::sort(found.begin(), found.end(), [](const Knock &a, const Knock &b) { return a.t < b.t; });
    for (const auto &knock : found) add(knock);
    if (!sequence_.empty() && horizon - sequence_.back().t > config_.max_gap_s) return finish();
    return std::nullopt;
  }

  // Every knock heard since the last call (for calibration, tap arbitration and the log).
  std::deque<Knock> takeKnocks() { return std::exchange(log_, {}); }
  // How the last finished set was judged ("action", "wrong count", ...), for the log.
  const char *lastVerdict() const { return verdict_; }

  void reset() {
    for (auto &h : history_) h.clear();
    judged_until_ = {-1, -1, -1};
    sequence_.clear();
    mixed_ = nullptr;
  }

 private:
  struct Sample { double t; Vec3 position, velocity; double accel; };
  using History = std::deque<Sample>;
  static constexpr double kJudgeDelay = 0.05;
  static constexpr double kKeep = 0.8;

  KnockConfig config_;
  std::array<History, 3> history_;
  std::array<double, 3> judged_until_{{-1, -1, -1}};
  std::deque<Knock> sequence_, log_;
  const char *mixed_ = nullptr;  // the first reason the open set cannot act
  const char *verdict_ = "";
  double burst_end_t_ = -1e9, last_knock_t_ = -1e9;

  static History::const_iterator firstFrom(const History &h, double t) {
    return std::lower_bound(h.begin(), h.end(), t, [](const Sample &s, double v) { return s.t < v; });
  }
  static const Sample *nearest(const History &h, double t) {
    if (h.empty()) return nullptr;
    const auto after = firstFrom(h, t);
    if (after == h.begin()) return &*after;
    const auto before = std::prev(after);
    if (after == h.end() || std::abs(before->t - t) <= std::abs(after->t - t)) return &*before;
    return &*after;
  }
  static double meanSpeed(const History &h, double from, double to) {
    double sum = 0; int count = 0;
    for (auto it = firstFrom(h, from); it != h.end() && it->t <= to; ++it) { sum += norm(it->velocity); ++count; }
    return count ? sum / count : 0;
  }
  static double maxSpeed(const History &h, double from, double to) {
    double fastest = 0;
    for (auto it = firstFrom(h, from); it != h.end() && it->t <= to; ++it) fastest = std::max(fastest, norm(it->velocity));
    return fastest;
  }
  static double peakIn(const History &h, double from, double to) {
    double peak = 0;
    for (auto it = firstFrom(h, from); it != h.end() && it->t <= to; ++it) peak = std::max(peak, it->accel);
    return peak;
  }

  // A local spike above its kind's threshold after which the controller nearly stops.
  std::optional<Knock> judge(Device device, std::size_t i) const {
    const auto &history = history_[int(device)];
    const auto &sample = history[i];
    const double lowest = std::min({config_.controller_peak, config_.confirmed_peak, config_.headset_knock_peak});
    if (sample.accel < lowest) return std::nullopt;
    for (std::size_t k = i > 3 ? i - 3 : 0; k < std::min(history.size(), i + 4); ++k)
      if (history[k].accel > sample.accel) return std::nullopt;
    Knock knock{sample.t, KnockKind::Surface, int(device), sample.position, sample.accel,
                meanSpeed(history, sample.t - 0.6, sample.t - 0.15), maxSpeed(history, sample.t - 0.1, sample.t - 0.005)};
    const auto &hmd = history_[int(Device::Hmd)];
    const auto &other = history_[int(device == Device::Left ? Device::Right : Device::Left)];
    const auto *otherNow = nearest(other, sample.t);
    if (peakIn(hmd, sample.t - 0.03, sample.t + 0.03) > config_.headset_peak) {
      knock.kind = KnockKind::Headset;
      knock.source = int(Device::Hmd);
    } else if (otherNow && peakIn(other, sample.t - 0.04, sample.t + 0.04) > config_.partner_peak &&
               distance(sample.position, otherNow->position) < config_.together_distance) {
      knock.kind = KnockKind::Together;
      knock.source = -1;
    }
    const bool surface = knock.kind == KnockKind::Surface;
    const double threshold = surface ? config_.controller_peak
        : knock.kind == KnockKind::Together ? config_.confirmed_peak : config_.headset_knock_peak;
    const auto *before = nearest(history, sample.t - 0.03);
    const auto *after = nearest(history, sample.t + 0.03);
    if (sample.accel < threshold || !before || !after) return std::nullopt;
    if (norm(before->velocity) >= (surface ? config_.surface_speed_before : config_.max_speed_before)) return std::nullopt;
    if (norm(after->velocity) >= (surface ? config_.surface_speed_after : config_.max_speed_after)) return std::nullopt;
    return knock;
  }

  void mix(const char *reason) { if (!mixed_) mixed_ = reason; }

  void add(const Knock &knock) {
    if (knock.t - last_knock_t_ < config_.merge_s) return;  // a bounce, or the other hand of one knock
    last_knock_t_ = knock.t;
    log_.push_back(knock);
    if (log_.size() > 64) log_.pop_front();
    if (sequence_.empty()) {
      if (knock.t - burst_end_t_ < config_.quiet_before_s) mix("not quiet before");
    } else {
      const auto &last = sequence_.back();
      const double gap = knock.kind == KnockKind::Surface ? config_.min_gap_s : config_.fast_gap_s;
      if (knock.t - last.t < gap) return;  // a rebound
      if (knock.kind != last.kind) mix("mixed kinds");
      else if (knock.source != last.source) mix("mixed hands");
      else if (knock.kind == KnockKind::Surface && distance(knock.position, last.position) > config_.same_spot)
        mix("mixed spots");
    }
    sequence_.push_back(knock);
  }

  std::optional<KnockEvent> finish() {
    const int count = int(sequence_.size());
    const Knock last = sequence_.back();
    double fastest = 0;
    for (const auto &knock : sequence_) fastest = std::max(fastest, knock.approach_speed);
    burst_end_t_ = last.t;
    const char *verdict = "action";
    if (count != 2 && count != 3) verdict = "wrong count";
    else if (mixed_) verdict = mixed_;
    else if (fastest < config_.min_approach[int(last.kind)]) verdict = "approach too slow";
    else if (!config_.enabled[int(last.kind)]) verdict = "kind off";
    verdict_ = verdict;
    sequence_.clear();
    mixed_ = nullptr;
    if (std::string(verdict) != "action") return std::nullopt;
    return KnockEvent{last.t, last.kind, count, last.source};
  }
};

// Calibration: 10 deliberate single knocks of one kind at lowered thresholds give that kind's
// spike threshold (60% of the weakest, within the kind's floor and 150) and approach threshold
// (55% of the second slowest). KnockThru's docs/calibration.md explains each rule.
class Calibrator {
 public:
  static constexpr int kWanted = 10;
  static constexpr double kSeconds = 90, kGetReady = 3, kPace = 1, kBurstGap = 0.25;
  static constexpr double kQuietBefore = 0.6, kMinApproach = 0.25, kStillSpeed = 0.6;
  // What became of one knock, so the panel can say what to change. Ignored: after the tenth.
  enum class Heard { Counted, Countdown, NoPause, Moving, TooGentle, TooSoon, OtherKind, TooLight, Ignored };

  Calibrator(KnockKind kind, const KnockConfig &base, double start) : kind_(kind), config_(base), start_(start) {
    config_.controller_peak = std::min(config_.controller_peak, 30.0);
    config_.confirmed_peak = std::min(config_.confirmed_peak, 12.0);
    config_.headset_knock_peak = std::min(config_.headset_knock_peak, 12.0);
    config_.partner_peak = std::min(config_.partner_peak, 8.0);
    config_.min_approach = {0, 0, 0};
    config_.enabled = {true, true, true};
  }
  const KnockConfig &detectorConfig() const { return config_; }
  KnockKind kind() const { return kind_; }
  int count() const { return int(peaks_.size()); }
  bool done() const { return count() >= kWanted; }
  bool expired(double now) const { return now - start_ > kSeconds; }
  const std::vector<double> &peaks() const { return peaks_; }
  const std::vector<double> &speeds() const { return speeds_; }

  void hear(const Knock &knock) {
    if (!burst_.empty() && knock.t - burst_.back().t > kBurstGap) finishBurst();
    if (burst_.empty()) quiet_ = knock.t - last_heard_ >= kQuietBefore;
    burst_.push_back(knock);
  }
  std::optional<std::pair<Heard, Knock>> next(double now) {
    if (!burst_.empty() && now - burst_.back().t > kBurstGap) finishBurst();
    if (results_.empty()) return std::nullopt;
    auto result = results_.front();
    results_.erase(results_.begin());
    return result;
  }

  static double floor(KnockKind kind) {
    return kind == KnockKind::Surface ? 50 : kind == KnockKind::Together ? 30 : 20;
  }
  double peakThreshold() const {
    return std::clamp(0.6 * *std::min_element(peaks_.begin(), peaks_.end()), floor(kind_), 150.0);
  }
  double approachThreshold() const {
    auto sorted = speeds_;
    std::sort(sorted.begin(), sorted.end());
    return 0.55 * sorted[std::min<std::size_t>(1, sorted.size() - 1)];
  }

 private:
  KnockKind kind_;
  KnockConfig config_;
  double start_;
  std::vector<Knock> burst_;
  bool quiet_ = false;
  double last_heard_ = -1e9, last_counted_ = -1e9;
  std::vector<std::pair<Heard, Knock>> results_;
  std::vector<double> peaks_, speeds_;

  void finishBurst() {
    const auto best = *std::max_element(burst_.begin(), burst_.end(),
        [](const Knock &a, const Knock &b) { return a.approach_speed < b.approach_speed; });
    const bool still = best.kind != KnockKind::Surface || burst_.front().speed_before < kStillSpeed;
    const double first = burst_.front().t;
    last_heard_ = burst_.back().t;
    burst_.clear();
    // The first reason that applies, in the order the user can act on them.
    const Heard heard = done() ? Heard::Ignored
        : first < start_ + kGetReady ? Heard::Countdown
        : !quiet_ ? Heard::NoPause
        : !still ? Heard::Moving
        : best.approach_speed < kMinApproach ? Heard::TooGentle
        : first - last_counted_ < kPace ? Heard::TooSoon
        : best.kind != kind_ ? Heard::OtherKind
        : best.peak < floor(kind_) ? Heard::TooLight : Heard::Counted;
    if (heard == Heard::Counted) {
      last_counted_ = best.t;
      peaks_.push_back(best.peak);
      speeds_.push_back(best.approach_speed);
    }
    results_.push_back({heard, best});
  }
};

inline const char *heardName(Calibrator::Heard heard) {
  switch (heard) {
    case Calibrator::Heard::Counted: return "counted";
    case Calibrator::Heard::Countdown: return "countdown";
    case Calibrator::Heard::NoPause: return "no pause";
    case Calibrator::Heard::Moving: return "moving";
    case Calibrator::Heard::TooGentle: return "too gentle";
    case Calibrator::Heard::TooSoon: return "too soon";
    case Calibrator::Heard::OtherKind: return "other kind";
    case Calibrator::Heard::TooLight: return "too light";
    case Calibrator::Heard::Ignored: return "ignored";
  }
  return "ignored";
}

// A kind's calibration applied to the detector (KnockThru's apply_calibration).
inline void applyCalibration(KnockConfig &config, KnockKind kind, double peak, double approach) {
  peak = std::max(peak, Calibrator::floor(kind));
  if (kind == KnockKind::Surface) config.controller_peak = peak;
  if (kind == KnockKind::Together) {
    config.confirmed_peak = peak;
    config.partner_peak = std::min(config.partner_peak, peak * 2 / 3);  // a soft together knock: soft partner
  }
  if (kind == KnockKind::Headset) config.headset_knock_peak = peak;
  config.min_approach[int(kind)] = approach;
}

// How long to wait before the next pose read: fast while a controller moves (and for hold_s
// after), slower while both are still, slowest with no controller tracked.
struct PoseRate {
  double fast = 0.001, still = 0.010, idle = 0.050;
  double moving_speed = 0.1, hold_s = 0.5;
  double next(double t, int controllers, double fastest) {
    if (!controllers) return idle;
    if (fastest > moving_speed) moved_t_ = t;
    return t - moved_t_ < hold_s ? fast : still;
  }
 private:
  double moved_t_ = -1e9;
};

// ---- headset taps -------------------------------------------------------------------------

// A finger tap on the headset: a short spike in its angular acceleration while the head was
// nearly still just before. Groups of 2 or 3 act. Thresholds from frame-aux-shortcuts.
class TapDetector {
 public:
  static constexpr double kPeakAngAccel = 60.0;  // rad/s^2
  static constexpr double kPeakHold = 0.080, kGateFrom = 0.160, kGateTo = 0.010;
  static constexpr double kGateAngVel = 0.5;     // rad/s, mean before the spike
  static constexpr double kMinGap = 0.100, kMaxGap = 0.450, kLockout = 1.0, kMaxSampleGap = 0.020;
  static constexpr double kSamplePeriod = 0.004; // read at 250 Hz or faster

  // A finished group: its tap count (0 = nothing) and when its last tap happened.
  struct Result { int taps = 0; double last = 0; bool fired() const { return taps == 2 || taps == 3; } };

  void setFireDoubleImmediately(bool on) { double_now_ = on; }
  void reset() { restart(); count_ = 0; lockout_until_ = 0; }

  Result onSample(double t, const Vec3 &w) {
    Result result;
    if (have_prev_) {
      const double dt = t - prev_t_;
      if (dt <= 0) return result;
      if (dt > kMaxSampleGap) restart();
    }
    if (count_ > 0 && t - last_tap_ > kMaxGap) result = finish();
    const double magnitude = norm(w);
    double accel = 0;
    const bool haveAccel = have_prev_;
    if (have_prev_) accel = acceleration(prev_, w, t - prev_t_);
    have_prev_ = true; prev_t_ = t; prev_ = w;
    double sum = 0; int samples = 0;
    for (const auto &s : speeds_) {
      const double before = t - s.first;
      if (before < kGateFrom && before >= kGateTo) { sum += s.second; ++samples; }
    }
    speeds_.push_back({t, magnitude});
    while (!speeds_.empty() && t - speeds_.front().first >= kGateFrom) speeds_.pop_front();
    if (!haveAccel || t < hold_until_ || accel <= kPeakAngAccel) return result;
    hold_until_ = t + kPeakHold;
    if (t < lockout_until_) return result;
    if (samples == 0 || sum / samples >= kGateAngVel) return result;
    if (count_ > 0 && t - last_tap_ < kMinGap) {
      result = finish();
      if (t < lockout_until_) return result;
    }
    ++count_;
    last_tap_ = t;
    if (double_now_ && count_ == 2) result = finish();
    return result;
  }
  // Ends a group whose window has passed without another sample arriving.
  Result tick(double t) { return count_ > 0 && t - last_tap_ > kMaxGap ? finish() : Result{}; }

 private:
  bool double_now_ = false, have_prev_ = false;
  double prev_t_ = 0, hold_until_ = 0, lockout_until_ = 0, last_tap_ = 0;
  Vec3 prev_{};
  std::deque<std::pair<double, double>> speeds_;
  int count_ = 0;

  void restart() { have_prev_ = false; speeds_.clear(); hold_until_ = 0; }
  Result finish() {
    Result result{count_, last_tap_};
    count_ = 0;
    if (result.fired()) lockout_until_ = last_tap_ + kLockout;
    return result;
  }
};

// ---- knocks and taps together -------------------------------------------------------------

struct GestureEvent {
  enum class Type { Knock, Tap } type = Type::Knock;
  int count = 0;
  KnockKind kind = KnockKind::Surface;  // knocks only
  int source = 0;                       // knocks only: Device as int, or -1 for both controllers
  double t = 0;
};

// One stream of poses in, knock and tap sets out. A controller knocking on the headset also
// jolts the headset, which would read as a tap too, so a tap set is held back briefly and
// dropped when any knock landed during it: the knock wins.
class GestureEngine {
 public:
  static constexpr double kTapHold = 0.12;     // s, a tap set waits this long for knocks to be judged
  static constexpr double kTapWindow = 1.5;    // s before the last tap in which a knock cancels the set

  bool knocks = true, taps = false;
  KnockDetector detector;
  TapDetector tapper;

  void push(Device device, double t, const Vec3 &position, const Vec3 &velocity, const Vec3 &angular) {
    if (knocks) detector.push(device, t, position, velocity);
    if (taps && device == Device::Hmd) hold(tapper.onSample(t, angular), t);
  }

  // Sets that finished by `now`; `heard` (when given) receives every single knock judged.
  std::vector<GestureEvent> poll(double now, std::vector<Knock> *heard = nullptr) {
    std::vector<GestureEvent> out;
    if (knocks) {
      if (auto event = detector.poll(now)) out.push_back({GestureEvent::Type::Knock, event->count, event->kind, event->source, event->t});
      for (const auto &knock : detector.takeKnocks()) {
        knock_times_.push_back(knock.t);
        if (heard) heard->push_back(knock);
      }
      while (!knock_times_.empty() && knock_times_.front() < now - 5) knock_times_.pop_front();
    }
    if (taps) hold(tapper.tick(now), now);
    for (auto it = held_.begin(); it != held_.end();) {
      if (now - it->first < kTapHold) { ++it; continue; }
      const double last = it->second.last;
      const bool knocked = std::any_of(knock_times_.begin(), knock_times_.end(),
          [&](double k) { return k >= last - kTapWindow && k <= last + kTapHold; });
      if (!knocked) out.push_back({GestureEvent::Type::Tap, it->second.taps, KnockKind::Surface, int(Device::Hmd), last});
      it = held_.erase(it);
    }
    return out;
  }

  // How often to read poses: KnockThru's rates for knocks, at least 250 Hz while taps listen.
  double nextRead(double t, int controllers, double fastest) {
    double wait = knocks ? rate_.next(t, controllers, fastest) : 0.2;
    if (taps) wait = std::min(wait, TapDetector::kSamplePeriod);
    return wait;
  }

  void reset() { detector.reset(); tapper.reset(); held_.clear(); knock_times_.clear(); }

 private:
  PoseRate rate_;
  std::vector<std::pair<double, TapDetector::Result>> held_;
  std::deque<double> knock_times_;
  void hold(TapDetector::Result result, double now) { if (result.fired()) held_.push_back({now, result}); }
};

// ---- the aux button -----------------------------------------------------------------------

// Presses: a long press fires while still held (and its release is not counted); otherwise
// the presses are counted until gap_ms after the last release. More than max_count does nothing.
class PressDetector {
 public:
  struct Result {
    enum class Kind { None, LongPress, Count, TooMany } kind = Kind::None;
    int count = 0;
    bool decided() const { return kind != Kind::None; }
  };
  int64_t long_press_ms = 600, gap_ms = 350;
  int max_count = 5;

  Result onTick(int64_t now) {
    Result result;
    if (pressed_) {
      if (!long_fired_ && now - down_at_ >= long_press_ms) {
        long_fired_ = true;
        count_ = 0;
        result.kind = Result::Kind::LongPress;
      }
      return result;
    }
    if (count_ > 0 && now - up_at_ >= gap_ms) {
      result.kind = count_ > max_count ? Result::Kind::TooMany : Result::Kind::Count;
      result.count = count_;
      count_ = 0;
    }
    return result;
  }
  Result onKey(bool down, int64_t now) {
    Result result = onTick(now);
    if (down) {
      if (pressed_) return result;
      pressed_ = true; long_fired_ = false; down_at_ = now;
      return result;
    }
    if (!pressed_) return result;
    pressed_ = false;
    if (long_fired_) { long_fired_ = false; return result; }
    ++count_;
    up_at_ = now;
    return result;
  }
  int64_t nextDeadline() const {
    if (pressed_) return long_fired_ ? -1 : down_at_ + long_press_ms;
    if (count_ > 0) return up_at_ + gap_ms;
    return -1;
  }
  void reset() { pressed_ = false; long_fired_ = false; count_ = 0; }
  bool pressed() const { return pressed_; }
  bool longHeld() const { return pressed_ && long_fired_; }

 private:
  bool pressed_ = false, long_fired_ = false;
  int count_ = 0;
  int64_t down_at_ = 0, up_at_ = 0;
};

// SteamVR's head pointer (no controller connected): steadied so a controller blinking out, or
// SteamVR starting before the controllers connect, does not flip the aux button back and forth.
class HeadPointerTracker {
 public:
  int64_t enter_ms = 2000, leave_ms = 500, start_grace_ms = 5000;
  void reset(int64_t now) { started_ = now; raw_since_ = now; raw_ = false; state_ = false; }
  bool update(bool raw, int64_t now) {
    if (raw != raw_) { raw_ = raw; raw_since_ = now; }
    if (raw_ == state_) return state_;
    if (raw_ && now - started_ < start_grace_ms) return state_;
    if (now - raw_since_ >= (raw_ ? enter_ms : leave_ms)) state_ = raw_;
    return state_;
  }
  bool state() const { return state_; }
 private:
  int64_t started_ = 0, raw_since_ = 0;
  bool raw_ = false, state_ = false;
};

}  // namespace fw

// Host tests for native/gestures.hpp: synthetic knocks, taps and presses, then (when present)
// replays of KnockThru's Steam Frame recordings (tests/data/knocks, fetched by
// tools/fetch_knock_recordings.sh). Built and run by tests/test_native_gestures.py.
// Recording expectations follow KnockThru's own tests (its docs/test-recordings.md).
#include "../native/gestures.hpp"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <vector>

using namespace fw;

static int failures = 0;
static void check(bool ok, const std::string &what) {
  std::cout << (ok ? "  ok   " : "  FAIL ") << what << "\n";
  if (!ok) ++failures;
}

// The right controller resting 3 s with knocks at `times`: each a 0.8 m/s approach that stops dead.
static std::vector<GestureEvent> synthetic(const std::vector<double> &times, KnockConfig config = {}) {
  GestureEngine engine;
  engine.detector.setConfig(config);
  std::vector<GestureEvent> events;
  const double dt = 1.0 / 233;
  for (double t = 0; t < 3.0; t += dt) {
    double speed = 0;
    for (const double k : times) if (t > k - 0.06 && t <= k) speed = 0.8;
    const double jitter = 0.001 * ((int(t / dt) % 2) ? 1 : -1);
    engine.push(Device::Right, t, {0.2, 0.8, -0.3}, {jitter, -speed, 0}, {0, 0, 0});
    engine.push(Device::Hmd, t, {0, 1.6, 0}, {0, jitter, 0}, {0, 0, 0});
    for (const auto &e : engine.poll(t)) events.push_back(e);
  }
  return events;
}

static void knockTests() {
  std::cout << "knocks\n";
  check(synthetic({1.0}).empty(), "a single knock does nothing");
  auto events = synthetic({1.0, 1.25});
  check(events.size() == 1 && events[0].count == 2 && events[0].kind == KnockKind::Surface,
        "two knocks 250 ms apart are a surface double");
  events = synthetic({1.0, 1.25, 1.5});
  check(events.size() == 1 && events[0].count == 3, "three knocks are a triple");
  check(synthetic({0.5, 0.75, 1.0, 1.25}).empty(), "four knocks do nothing");
  check(synthetic({1.0, 1.7}).empty(), "knocks 700 ms apart do nothing");
  check(synthetic({0.5, 0.75, 1.75, 2.0}).size() == 2, "two doubles 1 s apart both count");
  check(synthetic({0.75, 1.3, 1.55}).empty(), "a double 550 ms after another knock does nothing");
  KnockConfig off;
  off.enabled[int(KnockKind::Surface)] = false;
  check(synthetic({1.0, 1.25}, off).empty(), "a kind that is off does nothing");
  KnockConfig slow;
  slow.min_approach[int(KnockKind::Surface)] = 2;
  check(synthetic({1.0, 1.25}, slow).empty(), "a double slower than the calibrated approach does nothing");
  KnockConfig calibrated;
  applyCalibration(calibrated, KnockKind::Together, 10, 0.2);
  check(calibrated.confirmed_peak == Calibrator::floor(KnockKind::Together) && calibrated.partner_peak == 20,
        "calibration never goes below its kind's floor");
}

// The calibration names each mistake, in the order the user can act on it.
static void calibratorTests() {
  std::cout << "calibration\n";
  Calibrator cal(KnockKind::Surface, KnockConfig{}, 0.0);
  const auto knock = [](double t, double peak, KnockKind kind = KnockKind::Surface, double approach = 0.6,
                        double before = 0.1) {
    Knock k; k.t = t; k.kind = kind; k.peak = peak; k.approach_speed = approach; k.speed_before = before; return k;
  };
  const auto verdict = [&](const Knock &k) {
    cal.hear(k);
    const auto r = cal.next(k.t + 1);
    return r ? std::string(heardName(r->first)) : std::string("nothing");
  };
  check(verdict(knock(1.0, 80)) == "countdown", "a knock in the get-ready seconds waits for the countdown");
  check(verdict(knock(4.0, 80)) == "counted", "a clean knock counts");
  check(verdict(knock(4.4, 80)) == "no pause", "a knock with no pause before it is named");
  check(verdict(knock(6.0, 80, KnockKind::Surface, 0.6, 1.0)) == "moving", "a moving controller is named");
  check(verdict(knock(8.0, 80, KnockKind::Surface, 0.1)) == "too gentle", "a tiny swing is named");
  check(verdict(knock(10.0, 30)) == "too light", "a light knock is named");
  check(verdict(knock(12.0, 80, KnockKind::Together)) == "other kind", "the wrong kind is named");
  for (int i = 0; i < 9; ++i) check(verdict(knock(14.0 + 2 * i, 60 + i)) == "counted", "ten clean knocks count");
  check(cal.done(), "ten knocks finish the calibration");
  check(cal.peakThreshold() == Calibrator::floor(KnockKind::Surface), "the threshold never goes below the floor");
  check(verdict(knock(40.0, 80)) == "ignored", "knocks after the tenth are ignored");
}

static void tapTests() {
  std::cout << "taps\n";
  // The headset still, with 3 ms angular kicks at the tap times.
  const auto run = [](const std::vector<double> &taps, double turning = 0) {
    TapDetector detector;
    std::vector<int> fired;
    for (double t = 0; t < 4.0; t += 0.004) {
      Vec3 w{turning, 0, 0};
      for (const double k : taps) if (t >= k && t < k + 0.004) w = {turning + 0.6, 0.3, 0};
      const auto result = detector.onSample(t, w);
      if (result.fired()) fired.push_back(result.taps);
    }
    return fired;
  };
  check(run({1.0, 1.25}) == std::vector<int>{2}, "two taps are a double");
  check(run({1.0, 1.2, 1.4}) == std::vector<int>{3}, "three taps are a triple");
  check(run({1.0}).empty(), "one tap does nothing");
  check(run({1.0, 1.25}, 1.0).empty(), "taps while turning the head do nothing");

  // A headset knock also jolts the headset: the knock wins over the tap.
  GestureEngine engine;
  engine.taps = true;
  std::vector<GestureEvent> events;
  const double dt = 0.001;
  for (double t = 0; t < 3.0; t += dt) {
    double speed = 0;
    Vec3 w{0, 0, 0}, hv{0, 0.001 * ((int(t / dt) % 2) ? 1 : -1), 0};
    for (const double k : {1.0, 1.25}) {
      if (t > k - 0.06 && t <= k) speed = 0.8;
      if (t >= k && t < k + 0.004) { w = {0.6, 0.3, 0}; hv = {0, 0.2, 0}; }
    }
    const double jitter = 0.001 * ((int(t / dt) % 2) ? 1 : -1);
    engine.push(Device::Right, t, {0.05, 1.6, -0.05}, {jitter, -speed, 0}, {0, 0, 0});
    engine.push(Device::Hmd, t, {0, 1.6, 0}, hv, w);
    for (const auto &e : engine.poll(t)) events.push_back(e);
  }
  bool tap = false, knock = false;
  for (const auto &e : events) (e.type == GestureEvent::Type::Tap ? tap : knock) = true;
  check(knock && !tap, "a knock on the headset is a knock, not a tap");
}

static void pressTests() {
  std::cout << "aux presses\n";
  PressDetector p;
  using K = PressDetector::Result::Kind;
  int64_t t = 0;
  p.onKey(true, t); p.onKey(false, t += 80);
  check(!p.onTick(t + 300).decided(), "a press waits for the gap");
  auto r = p.onTick(t + 351);
  check(r.kind == K::Count && r.count == 1, "one press is counted after 350 ms");
  t = 10000;
  for (int i = 0; i < 3; ++i) { p.onKey(true, t += 100); p.onKey(false, t += 80); }
  r = p.onTick(t + 400);
  check(r.kind == K::Count && r.count == 3, "three quick presses are a triple");
  t = 20000;
  p.onKey(true, t);
  r = p.onTick(t + 600);
  check(r.kind == K::LongPress && p.longHeld(), "holding 600 ms is a long press, while still held");
  p.onKey(false, t + 900);
  check(!p.onTick(t + 2000).decided(), "the release after a long press is not counted");
  t = 30000;
  for (int i = 0; i < 6; ++i) { p.onKey(true, t += 100); p.onKey(false, t += 80); }
  check(p.onTick(t + 400).kind == K::TooMany, "six presses do nothing");

  HeadPointerTracker h;
  h.reset(0);
  check(!h.update(true, 3000), "no head pointer during the start-up grace");
  check(h.update(true, 7100), "no controller for 2 s after the grace is the head pointer");
  check(h.update(false, 7300) && !h.update(false, 7900), "a controller back for 0.5 s ends it");
}

// ---- recordings ---------------------------------------------------------------------------

struct Row { double t; Device device; Vec3 p, v, w; };

static std::vector<Row> load(const std::string &path) {
  std::vector<Row> rows;
  FILE *pipe = popen(("gzip -dc '" + path + "'").c_str(), "r");
  if (!pipe) return rows;
  char buffer[512];
  bool header = true;
  while (std::fgets(buffer, sizeof buffer, pipe)) {
    if (header) { header = false; continue; }
    std::stringstream line(buffer);
    std::string field;
    std::vector<std::string> f;
    while (std::getline(line, field, ',')) f.push_back(field);
    if (f.size() < 12 || f[2] != "1") continue;
    const Device d = f[1] == "hmd" ? Device::Hmd : f[1] == "left" ? Device::Left : Device::Right;
    rows.push_back({std::stod(f[0]), d, {std::stod(f[3]), std::stod(f[4]), std::stod(f[5])},
                    {std::stod(f[6]), std::stod(f[7]), std::stod(f[8])},
                    {std::stod(f[9]), std::stod(f[10]), std::stod(f[11])}});
  }
  pclose(pipe);
  return rows;
}

// Reads at the times the engine's rate picks, as the pose thread does: each read returns the
// latest pose of each device, stamped with the read time.
static std::map<std::string, int> replay(const std::vector<Row> &rows, bool taps, const KnockConfig &config) {
  GestureEngine engine;
  engine.taps = taps;
  engine.detector.setConfig(config);
  std::map<std::string, int> counts;
  std::array<const Row *, 3> latest{};
  double next = -1e9;
  for (std::size_t i = 0; i < rows.size();) {
    const double t = rows[i].t;
    for (; i < rows.size() && rows[i].t == t; ++i) latest[int(rows[i].device)] = &rows[i];
    if (t < next - 0.0005) continue;
    int controllers = 0;
    double fastest = 0;
    for (const Row *row : latest) {
      if (!row) continue;
      engine.push(row->device, t, row->p, row->v, row->w);
      if (row->device == Device::Hmd) continue;
      ++controllers;
      fastest = std::max(fastest, norm(row->v));
    }
    next = t + engine.nextRead(t, controllers, fastest);
    for (const auto &e : engine.poll(t))
      ++counts[e.type == GestureEvent::Type::Tap ? "tapx" + std::to_string(e.count)
                                                 : std::string(kindName(e.kind)) + "x" + std::to_string(e.count)];
  }
  if (!rows.empty())
    for (const auto &e : engine.poll(rows.back().t + 2))
      ++counts[e.type == GestureEvent::Type::Tap ? "tapx" + std::to_string(e.count)
                                                 : std::string(kindName(e.kind)) + "x" + std::to_string(e.count)];
  return counts;
}

static int total(const std::map<std::string, int> &c) { int n = 0; for (const auto &e : c) n += e.second; return n; }
static std::string show(const std::map<std::string, int> &c) {
  std::string s;
  for (const auto &e : c) s += " " + e.first + "=" + std::to_string(e.second);
  return s.empty() ? " none" : s;
}

static void recordingTests(const std::string &dir) {
  struct stat st {};
  if (stat((dir + "/together.csv.gz").c_str(), &st) != 0) {
    std::cout << "recordings: skipped (run tools/fetch_knock_recordings.sh)\n";
    return;
  }
  std::cout << "recordings\n";
  // The user's own calibration on the Frame (2026-11-03), as FrameWork imports it.
  KnockConfig mine;
  applyCalibration(mine, KnockKind::Headset, 21.44, 0.158);
  applyCalibration(mine, KnockKind::Surface, 50.0, 0.314);
  applyCalibration(mine, KnockKind::Together, 30.0, 0.161);
  for (const bool taps : {false, true}) {
    const std::string with = taps ? " (taps on)" : "";
    auto c = replay(load(dir + "/together.csv.gz"), taps, {});
    std::cout << "    together" << with << ":" << show(c) << "\n";
    check(c["togetherx2"] >= 18 && c["tapx2"] + c["tapx3"] == 0, "together: at least 18 doubles" + with);
    c = replay(load(dir + "/surface.csv.gz"), taps, {});
    std::cout << "    surface" << with << ":" << show(c) << "\n";
    check(c["surfacex2"] >= 16, "surface: at least 16 doubles" + with);
    c = replay(load(dir + "/headset.csv.gz"), taps, {});
    std::cout << "    headset" << with << ":" << show(c) << "\n";
    check(c["headsetx2"] >= 15 && c["tapx2"] + c["tapx3"] == 0, "headset: at least 15 doubles, no taps" + with);
    c = replay(load(dir + "/fast.csv.gz"), taps, {});
    check(c["togetherx2"] >= 12 && total(c) == c["togetherx2"], "fast: together doubles and nothing else" + with);
    for (const char *name : {"play", "noise", "straps"}) {
      c = replay(load(dir + "/" + name + ".csv.gz"), taps, {});
      check(total(c) == 0, std::string(name) + ": no actions" + with + show(c));
    }
  }
  for (const char *name : {"play", "noise", "straps"}) {
    const auto c = replay(load(dir + "/" + name + ".csv.gz"), false, mine);
    check(total(c) == 0, std::string(name) + ": no actions with the imported calibration" + show(c));
  }
  auto c = replay(load(dir + "/together.csv.gz"), false, mine);
  check(c["togetherx2"] >= 18, "together: at least 18 doubles with the imported calibration");
}

int main(int argc, char **argv) {
  knockTests();
  calibratorTests();
  tapTests();
  pressTests();
  recordingTests(argc > 1 ? argv[1] : "tests/data/knocks");
  std::cout << (failures ? "FAILED: " + std::to_string(failures) : std::string("all passed")) << "\n";
  return failures ? 1 : 0;
}

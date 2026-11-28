#pragma once
// What a capture backend fills in and the event loop reads: one Shared per monitor stream, one
// Session per capture (the primary selection, or one additional virtual monitor).
#include "screens_desktop.hpp"
#include "screens_platform.hpp"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <vector>

using Clock = std::chrono::steady_clock;
// One OpenVR client serves the event loop and every monitor's render thread. Its calls are not
// made concurrently (SteamVR's client keeps per-device graphics state and shared queues).
inline std::mutex vrLock;
struct Shared {
  explicit Shared(std::atomic<bool> &q): quit(q) {}
  std::atomic<bool> &quit;
  QString sourceId, identityMethod, kind="physical",mappingId,inputBackend="portal",inputError;
  std::atomic<bool> wanted{true}, frameReady{false},retired{false},rendererStopped{false};
  std::atomic<int> fps{30}, sourceFps{0}, width{0}, height{0}, requestedWidth{0}, requestedHeight{0};
  std::atomic<uint64_t> received{0}, submitted{0}, dropped{0};
  Clock::time_point rateSample=Clock::now();uint64_t rateReceived=0,rateSubmitted=0;double receivedFps=0,submittedFps=0;bool rateReady=false;
  std::mutex mutex;
  std::condition_variable cv;
  std::vector<uint8_t> latest;
  bool pending = false;
  QString error, phase = "starting", texture = "none";
  std::atomic<bool> inputReady{false},keyboardReady{false};
  int logicalWidth=0,logicalHeight=0,originX=0,originY=0,preferredWidth=1920,preferredHeight=1080;bool originKnown=false;
  uint32_t node=0;
  QString displayName;QJsonArray displayModes;
  std::function<void(const monitor_input::Event &)> inputSend;
  std::set<int> inputButtons;
  std::atomic<uint64_t> pointerEvents{0};
  double pointerX=0,pointerY=0;
  void input(const monitor_input::Event &event) {
    std::lock_guard<std::mutex> lock(mutex);
    if((event.kind==monitor_input::Kind::Key?keyboardReady.load():inputReady.load()) && inputSend){
      inputSend(event);++pointerEvents;
      if(event.kind==monitor_input::Kind::Motion){pointerX=event.x;pointerY=event.y;}
      if(event.kind==monitor_input::Kind::Button){
        if(event.pressed)inputButtons.insert(event.button);else inputButtons.erase(event.button);
      }
    }
  }
  void closeInput() {
    std::lock_guard<std::mutex> lock(mutex);
    // Release only buttons this session pressed. Another portal session may
    // already own the desktop pointer when this capture closes.
    if(inputSend)for(int button:inputButtons)inputSend({monitor_input::Kind::Button,0,0,button,false});
    inputButtons.clear();inputReady=false;keyboardReady=false;inputSend={};
  }
  void fail(const QString &text) {
    { std::lock_guard<std::mutex> lock(mutex); error = text; phase = "error"; }
    frameReady = false; wanted = false; cv.notify_all();
  }
  void setPhase(const QString &text) { std::lock_guard<std::mutex> lock(mutex); phase = text; }
  QJsonObject status(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex);
    const auto now=Clock::now();const double elapsed=std::chrono::duration<double>(now-rateSample).count();
    if(elapsed>=1){const auto r=received.load(),s=submitted.load();receivedFps=(r-rateReceived)/elapsed;submittedFps=(s-rateSubmitted)/elapsed;rateReceived=r;rateSubmitted=s;rateSample=now;rateReady=true;}
    return {{"ok", true}, {"milestone", "M2-physical"}, {"pid", int(QCoreApplication::applicationPid())}, {"connected", true}, {"enabled", enabled},
            {"wanted", wanted.load()}, {"frame_ready", frameReady.load()}, {"phase", phase},
            {"error", error}, {"capture", screens_platform::captureKind}, {"texture", texture},
            {"identity_method", identityMethod},
            {"kind",kind},
            {"pointer_mapping_id",mappingId},{"input_backend",inputBackend},{"input_error",inputError},
            {"desktop_control",inputReady.load()},
            {"desktop_position",originKnown?QJsonValue(QJsonArray{originX,originY}):QJsonValue()},
            {"pointer_events",qint64(pointerEvents.load())},
            {"pointer_position",QJsonArray{pointerX,pointerY}},
            {"pointer_size",QJsonArray{logicalWidth>0?logicalWidth:width.load(),logicalHeight>0?logicalHeight:height.load()}},
            {"width", width.load()}, {"height", height.load()}, {"fps_cap", fps.load()}, {"source_fps",sourceFps.load()}, {"observed_capture_fps",rateReady?QJsonValue(receivedFps):QJsonValue()}, {"observed_upload_fps",rateReady?QJsonValue(submittedFps):QJsonValue()},
            {"frames_received", qint64(received.load())}, {"frames_submitted", qint64(submitted.load())},
            {"frames_dropped", qint64(dropped.load())},
            {"display_name",displayName},{"display_modes",displayModes}};
  }
};

struct Session {
  explicit Session(std::atomic<bool> *parent=nullptr):renderQuit(parent ? *parent : quit){}
  std::atomic<bool> quit{false},finished{false};
  std::atomic<bool> &renderQuit;
  std::mutex mutex;
  QString error, phase = "starting";
  QJsonArray captureSources;
  std::vector<std::shared_ptr<Shared>> streams;
  void fail(const QString &message) {
    std::lock_guard<std::mutex> guard(mutex); error = message; phase = "error";
    for (auto &s : streams) s->fail(message);
  }
  void setPhase(const QString &p) { std::lock_guard<std::mutex> guard(mutex); phase=p; }
  std::vector<std::shared_ptr<Shared>> list() { std::lock_guard<std::mutex> guard(mutex); auto active=streams;active.erase(std::remove_if(active.begin(),active.end(),[](const auto &state){return state->retired.load();}),active.end());return active; }
};

// M2 physical monitors: one portal session, one overlay per source. Only this process connects to OpenVR, once per session.
#include "screens_frame.hpp"
#include "screens_texture.hpp"
#include "screens_arrange_vr.hpp"
#include "screens_config.hpp"
#include "screens_budget.hpp"
#include "screens_network_budget.hpp"
#include "screens_state.hpp"
#include "screens_attachments.hpp"
#include "screens_source.hpp"
#include "screens_chrome.hpp"
#include "screens_icon.hpp"
#include "screens_desktop.hpp"
#include "screens_cursor.hpp"
#include "screens_eis.hpp"
#include "screens_compositor_guard.hpp"
#include "../../native/monitor_tracking.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QSaveFile>
#include <QTimer>
#include <QUuid>
#include <gio/gio.h>
#include <gio/gunixfdlist.h>
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#if __has_include(<spa/param/buffers.h>)
#include <spa/param/buffers.h>
#else
#include <spa/param/param.h>
#endif
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <csignal>
#include <mutex>
#include <memory>
#include <stdexcept>
#include <thread>
#include <sys/stat.h>
#include <unistd.h>

using Clock = std::chrono::steady_clock;
static volatile sig_atomic_t pauseRequested = 0;
// One OpenVR client serves the event loop and every monitor's render thread. Its calls are not
// made concurrently (SteamVR's client keeps per-device Vulkan state and shared queues).
static std::mutex vrLock;
static void pauseSignal(int) { pauseRequested = 1; }
static QString runtimeDir() {
  return qEnvironmentVariable("XDG_RUNTIME_DIR", "/run/user/" + QString::number(getuid())) + "/framework-pc";
}
static bool privateDir(const QString &path) {
  if (!QDir().mkpath(path)) return false;
  struct stat st{};
  const auto bytes = QFile::encodeName(path);
  return ::lstat(bytes.constData(), &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == getuid() &&
         ::chmod(bytes.constData(), 0700) == 0;
}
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
    return {{"ok", true}, {"milestone", "M2-physical"}, {"pid", int(getpid())}, {"connected", true}, {"enabled", enabled},
            {"wanted", wanted.load()}, {"frame_ready", frameReady.load()}, {"phase", phase},
            {"error", error}, {"capture", "pipewire-shm"}, {"texture", texture},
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
            {"frames_dropped", qint64(dropped.load())}};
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

// Portal operations live on their own GLib context, away from the OpenVR event loop.
class Capture {
 public:
  Capture(Session &session, int fps, int revision,QString virtualSlot={}): s(session), fps(fps), revision(revision),virtualSlot(virtualSlot) {}
  ~Capture() { close(); }
  void run() noexcept {
    try { start(); } catch (const std::exception &e) { if (!s.quit) s.fail(QString::fromUtf8(e.what())); }
    catch (...) { if (!s.quit) s.fail("capture failed"); }
    close();s.finished=true;
  }
 private:
  Session &s;
  int fps, revision;
  QString virtualSlot;
  GMainContext *context = nullptr;
  GDBusConnection *bus = nullptr;
  std::string session;
  guint closedSubscription = 0;
  pw_thread_loop *loop = nullptr;
  pw_context *pwContext = nullptr;
  pw_core *core = nullptr;
  spa_hook coreListener{};
  struct Node {
    explicit Node(std::shared_ptr<Shared> state): owner(std::move(state)), s(*owner) {}
    std::shared_ptr<Shared> owner;
    Shared &s;
    pw_stream *stream = nullptr;
    spa_hook listener{};
    spa_video_info_raw format{};double logicalScaleX=1,logicalScaleY=1;
    Clock::time_point lastFrame{};
    bool active = true;
    int appliedFps=0;
    uint32_t node = 0;
    uint64_t serial = 0;
  };
  std::vector<std::unique_ptr<Node>> nodes;
  bool loopStarted = false;
  bool remoteInput=false;
  struct Response { bool done = false; uint32_t code = 2; GVariant *data = nullptr; std::string path; };
  static void response(GDBusConnection *, const gchar *, const gchar *path, const gchar *, const gchar *,
                       GVariant *value, gpointer data) {
    auto &r = *static_cast<Response *>(data);
    if (r.path != path || r.done) return;
    g_variant_get(value, "(u@a{sv})", &r.code, &r.data); r.done = true;
  }
  GVariant *call(const char *path, const char *iface, const char *method, GVariant *params) {
    GError *error = nullptr;
    GVariant *value = g_dbus_connection_call_sync(bus, "org.freedesktop.portal.Desktop", path,
        iface, method, params, nullptr, G_DBUS_CALL_FLAGS_NONE, 2000, nullptr, &error);
    if (!value) {
      if (error) g_error_free(error);
      throw std::runtime_error(std::string("portal ") + method + " failed");
    }
    return value;
  }
  GVariant *request(const char *method, GVariantBuilder &options, const std::string &sessionPath = {},const char *interface="org.freedesktop.portal.ScreenCast") {
    const std::string token = "screens" + std::to_string(g_get_monotonic_time());
    g_variant_builder_add(&options, "{sv}", "handle_token", g_variant_new_string(token.c_str()));
    std::string sender = g_dbus_connection_get_unique_name(bus) + 1;
    for (auto &ch : sender) if (ch == '.') ch = '_';
    Response r;
    r.path = "/org/freedesktop/portal/desktop/request/" + sender + "/" + token;
    guint id = g_dbus_connection_signal_subscribe(bus, "org.freedesktop.portal.Desktop",
        "org.freedesktop.portal.Request", "Response", r.path.c_str(), nullptr,
        G_DBUS_SIGNAL_FLAGS_NONE, response, &r, nullptr);
    try {
      GVariant *params = nullptr;
      if (std::string(method) == "CreateSession") params = g_variant_new("(a{sv})", &options);
      else if (std::string(method) == "Start") params = g_variant_new("(osa{sv})", sessionPath.c_str(), "", &options);
      else params = g_variant_new("(oa{sv})", sessionPath.c_str(), &options);
      GVariant *reply = call("/org/freedesktop/portal/desktop", interface, method, params);
      const char *path = nullptr; g_variant_get(reply, "(&o)", &path);
      const bool matches = path && r.path == path; g_variant_unref(reply);
      if (!matches) throw std::runtime_error("portal returned an unexpected request path");
      const auto deadline = Clock::now() + std::chrono::minutes(3);
      while (!r.done && !s.quit && Clock::now() < deadline) {
        while (g_main_context_iteration(context, false)) {}
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
      if (!r.done) {
        GError *error = nullptr;
        auto *closed = g_dbus_connection_call_sync(bus, "org.freedesktop.portal.Desktop", r.path.c_str(),
            "org.freedesktop.portal.Request", "Close", nullptr, nullptr, G_DBUS_CALL_FLAGS_NONE, 500, nullptr, &error);
        if (closed) g_variant_unref(closed);
        if (error) g_error_free(error);
      }
      g_dbus_connection_signal_unsubscribe(bus, id);
      id = 0;
      if (!r.done || r.code != 0) {
        if (r.data) g_variant_unref(r.data);
        throw std::runtime_error(r.code == 1 ? "screen selection cancelled" : "portal request failed or timed out");
      }
      return r.data;
    } catch (...) { if (id) g_dbus_connection_signal_unsubscribe(bus, id); throw; }
  }
  static void sessionClosed(GDBusConnection *, const gchar *, const gchar *, const gchar *, const gchar *,
                            GVariant *, gpointer data) {
    static_cast<Capture *>(data)->s.fail("capture permission revoked or portal session closed");
  }
  void start() {
    context = g_main_context_new(); g_main_context_push_thread_default(context);
    GError *error = nullptr;
    auto *address=g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION,nullptr,&error);
    if(address){bus=g_dbus_connection_new_for_address_sync(address,GDBusConnectionFlags(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT|G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),nullptr,nullptr,&error);g_free(address);}
    if (!bus) { if (error) g_error_free(error); throw std::runtime_error("session bus unavailable"); }
    // KDE derives virtual output names from the portal app ID. A private bus
    // connection and identity per slot keep independent sessions distinguishable.
    const QString portalApp=virtualSlot.isEmpty()?"org.framework.Screens":"org.framework.Screens.Virtual"+virtualSlot;
    GVariantBuilder registration;g_variant_builder_init(&registration,G_VARIANT_TYPE_VARDICT);
    bool registered=false;
    try{auto *r=call("/org/freedesktop/portal/desktop","org.freedesktop.host.portal.Registry","Register",g_variant_new("(sa{sv})",portalApp.toUtf8().constData(),&registration));g_variant_unref(r);registered=true;}
    catch(const std::exception &e){if(!virtualSlot.isEmpty())throw std::runtime_error(std::string("Virtual monitor identity registration failed; update the desktop portal and reinstall monitor support: ")+e.what());}
    uint32_t inputVersion=0;
    try {
      auto *reply=call("/org/freedesktop/portal/desktop","org.freedesktop.DBus.Properties","Get",
                      g_variant_new("(ss)","org.freedesktop.portal.RemoteDesktop","version"));
      GVariant *boxed=nullptr;g_variant_get(reply,"(v)",&boxed);
      if(g_variant_is_of_type(boxed,G_VARIANT_TYPE_UINT32))inputVersion=g_variant_get_uint32(boxed);
      g_variant_unref(boxed);g_variant_unref(reply);
    }catch(...){} // Display-only capture still works when input is unavailable.
    remoteInput=inputVersion>0;
    const char *sessionInterface=remoteInput?"org.freedesktop.portal.RemoteDesktop":"org.freedesktop.portal.ScreenCast";
    s.setPhase(virtualSlot.isEmpty()?"selecting-monitors":"selecting-virtual-monitor");
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    const auto sessionToken = "screens" + std::to_string(g_get_monotonic_time());
    g_variant_builder_add(&options, "{sv}", "session_handle_token", g_variant_new_string(sessionToken.c_str()));
    GVariant *result = request("CreateSession", options,{},sessionInterface);
    GVariant *handle = g_variant_lookup_value(result, "session_handle", nullptr);
    if (handle && (g_variant_is_of_type(handle, G_VARIANT_TYPE_STRING) || g_variant_is_of_type(handle, G_VARIANT_TYPE_OBJECT_PATH)))
      session = g_variant_get_string(handle, nullptr);
    if (handle) g_variant_unref(handle);
    g_variant_unref(result);
    if (session.empty() || !g_variant_is_object_path(session.c_str())) throw std::runtime_error("portal session missing");
    closedSubscription = g_dbus_connection_signal_subscribe(bus, "org.freedesktop.portal.Desktop",
        "org.freedesktop.portal.Session", "Closed", session.c_str(), nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
        sessionClosed, this, nullptr);
    auto portalUInt=[&](const char *property) {
      auto *reply=call("/org/freedesktop/portal/desktop","org.freedesktop.DBus.Properties","Get",
                      g_variant_new("(ss)","org.freedesktop.portal.ScreenCast",property));
      GVariant *boxed=nullptr;g_variant_get(reply,"(v)",&boxed);
      const uint32_t value=g_variant_is_of_type(boxed,G_VARIANT_TYPE_UINT32) ? g_variant_get_uint32(boxed) : 0;
      g_variant_unref(boxed);g_variant_unref(reply);return value;
    };
    const uint32_t displayTypes=portalUInt("AvailableSourceTypes")&(virtualSlot.isEmpty() ? (1|4) : 4);
    if(!displayTypes)throw std::runtime_error("the desktop portal does not offer monitor capture");
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    // KDE can offer a portal-owned virtual display alongside physical outputs.
    // Request only supported display types, excluding application windows.
    g_variant_builder_add(&options, "{sv}", "types", g_variant_new_uint32(displayTypes));
    g_variant_builder_add(&options, "{sv}", "multiple", g_variant_new_boolean(virtualSlot.isEmpty()));
    GVariantBuilder devices;g_variant_builder_init(&devices,G_VARIANT_TYPE_VARDICT);
    if(remoteInput)g_variant_builder_add(&devices,"{sv}","types",g_variant_new_uint32(3));
    auto *persistence=remoteInput?&devices:&options;
    if(!remoteInput || inputVersion>=2)g_variant_builder_add(persistence, "{sv}", "persist_mode", g_variant_new_uint32(2));
    // An embedded cursor permits the physical PC mouse to remain visible.
    const uint32_t modes=portalUInt("AvailableCursorModes");
    g_variant_builder_add(&options, "{sv}", "cursor_mode", g_variant_new_uint32(modes & 2 ? 2 : 1));
    const QString tokenStem=(virtualSlot.isEmpty()?QString("/screens"):"/screens_virtual_"+virtualSlot)+(remoteInput?"_input_token":"_token");
    QFile tokenFile(stateDir() + tokenStem);
    QFile metaFile(stateDir() + tokenStem+"_meta.json");
    QJsonObject meta;
    if (metaFile.open(QIODevice::ReadOnly) && metaFile.size() <= 4096)
      meta = QJsonDocument::fromJson(metaFile.readAll()).object();
    const bool restore = meta.value("multiple").toBool()==virtualSlot.isEmpty() &&
        meta.value("selection_revision").toInt(-1)==revision && meta.value("virtual_slot").toString()==virtualSlot &&
        (!remoteInput || meta.value("input_devices").toInt()==3) &&
        (!registered || meta.value("portal_app_id").toString()==portalApp);
    if (restore && (!remoteInput || inputVersion>=2) && tokenFile.open(QIODevice::ReadOnly) && tokenFile.size() <= 4096) {
      const auto token = tokenFile.readAll().trimmed();
      if (!token.isEmpty()) g_variant_builder_add(persistence, "{sv}", "restore_token", g_variant_new_string(token.constData()));
    }
    if(remoteInput){result=request("SelectDevices",devices,session,sessionInterface);g_variant_unref(result);}
    result = request("SelectSources", options, session); g_variant_unref(result);
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    result = request("Start", options, session,sessionInterface);
    uint32_t granted=0;g_variant_lookup(result,"devices","u",&granted);
    const char *restoreToken = nullptr;
    if (g_variant_lookup(result, "restore_token", "&s", &restoreToken)) {
      QSaveFile saved(stateDir() + tokenStem);
      const QByteArray bytes(restoreToken);
      if (bytes.size() > 4096 || !saved.open(QIODevice::WriteOnly) ||
          !saved.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
          saved.write(bytes) != bytes.size() || !saved.commit()) {
        g_variant_unref(result); throw std::runtime_error("cannot save rotated portal restore token");
      }
      QSaveFile metadata(stateDir()+tokenStem+"_meta.json");
      const auto data=QJsonDocument(QJsonObject{{"multiple",virtualSlot.isEmpty()},{"selection_revision",revision},{"virtual_slot",virtualSlot},{"input_devices",remoteInput?int(granted):0},{"portal_app_id",registered?portalApp:QString()}}).toJson();
      if (!metadata.open(QIODevice::WriteOnly) || !metadata.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner) ||
          metadata.write(data)!=data.size() || !metadata.commit()) {
        g_variant_unref(result); throw std::runtime_error("cannot save capture selection metadata");
      }
    }
    auto *streams = g_variant_lookup_value(result, "streams", G_VARIANT_TYPE("a(ua{sv})"));
    if (!streams || g_variant_n_children(streams)<1 || g_variant_n_children(streams)>kMaxActiveScreens) {
      if (streams) g_variant_unref(streams);
      g_variant_unref(result); throw std::runtime_error("select between one and eight monitors");
    }
    std::vector<ScreenSource> sources;
    for (gsize i=0; i<g_variant_n_children(streams); ++i) {
      auto *entry=g_variant_get_child_value(streams,i); GVariant *props=nullptr; ScreenSource source;
      g_variant_get(entry,"(u@a{sv})",&source.node,&props);
      g_variant_lookup(props,"source_type","u",&source.type);
      const char *id=nullptr,*mapping=nullptr;
      if(g_variant_lookup(props,"id","&s",&id))source.portalId=QString::fromUtf8(id);
      if(g_variant_lookup(props,"mapping_id","&s",&mapping))source.mappingId=QString::fromUtf8(mapping);
      int x=0,y=0;
      if(g_variant_lookup(props,"position","(ii)",&x,&y))source.position={{x,y}};
      if(g_variant_lookup(props,"size","(ii)",&x,&y))source.size={{x,y}};
      if(g_variant_lookup(props,"logical_size","(ii)",&x,&y))source.logicalSize={{x,y}};
      g_variant_lookup(props,"pipewire-serial","t",&source.serial);
      g_variant_unref(props); g_variant_unref(entry);
      sources.push_back(std::move(source));
    }
    g_variant_unref(streams); g_variant_unref(result);
    // Keep bounded, token-free diagnostics even when identity validation fails.
    {
      QJsonArray metadata;
      for(const auto &source:sources) {
        QJsonObject item{{"node",int(source.node)},{"source_type",int(source.type)},
            {"has_id",!source.portalId.isEmpty()},{"has_mapping_id",!source.mappingId.isEmpty()}};
        if(source.position)item["position"]=QJsonArray{source.position->first,source.position->second};
        if(source.size)item["size"]=QJsonArray{source.size->first,source.size->second};
        metadata.append(item);
      }
      std::lock_guard<std::mutex> guard(s.mutex);s.captureSources=metadata;
    }
    identifyScreenSources(sources);
    if(!virtualSlot.isEmpty() && (sources.size()!=1 || sources[0].type!=4))
      throw std::runtime_error("Select one new virtual monitor for this additional display");
    std::shared_ptr<ScreensEis> eis;
    if(remoteInput && inputVersion>=2 && std::all_of(sources.begin(),sources.end(),[](const auto &v){return !v.mappingId.isEmpty();})){
#ifdef FRAMEWORK_EIS
      GVariantBuilder options;g_variant_builder_init(&options,G_VARIANT_TYPE_VARDICT);GUnixFDList *fds=nullptr;GError *error=nullptr;
      auto *reply=g_dbus_connection_call_with_unix_fd_list_sync(bus,"org.freedesktop.portal.Desktop","/org/freedesktop/portal/desktop","org.freedesktop.portal.RemoteDesktop","ConnectToEIS",g_variant_new("(oa{sv})",session.c_str(),&options),G_VARIANT_TYPE("(h)"),G_DBUS_CALL_FLAGS_NONE,2000,nullptr,&fds,nullptr,&error);
      if(reply){int index=-1;g_variant_get(reply,"(h)",&index);g_variant_unref(reply);const int fd=fds?g_unix_fd_list_get(fds,index,&error):-1;
        if(fd>=0){eis=std::make_shared<ScreensEis>();if(!eis->setup(fd))throw std::runtime_error("Cannot initialize authorized monitor input connection");}}
      if(fds)g_object_unref(fds);
      if(error)g_error_free(error);
#endif
    }
    const auto excluded=readRemovedSources();
    for(const auto &source:sources) {
      if(virtualSlot.isEmpty() && excluded.contains(source.identity))continue;
      auto state=std::make_shared<Shared>(s.renderQuit); state->sourceId=virtualSlot.isEmpty()?source.identity:"managed-virtual:"+virtualSlot;
      state->identityMethod=virtualSlot.isEmpty()?source.identityMethod:"managed-slot";
      state->mappingId=source.mappingId;state->inputBackend=eis?"portal-eis":"portal";
      const auto captureConfig=readConfig();
      const auto saved=std::find_if(captureConfig.screens.begin(),captureConfig.screens.end(),[&](const auto &v){return v.sourceId==state->sourceId;});
      state->fps=std::min(fps,saved!=captureConfig.screens.end() && saved->fps>0?saved->fps:captureConfig.fps);
      state->kind=source.type==4 ? "virtual" : "physical";
      if(state->kind=="virtual"){
        QFile saved(stateDir()+"/screens_resolutions.json");if(!QFileInfo(saved).isSymLink() && saved.open(QIODevice::ReadOnly) && saved.size()<=16384){
          const auto size=QJsonDocument::fromJson(saved.readAll()).object().value(state->sourceId).toArray();
          if(size.size()==2){const int w=size[0].toInt(),h=size[1].toInt();if(w>=640 && h>=480 && w<=int(screens::maxWidth) && h<=int(screens::maxHeight) && uint64_t(w)*h<=screens::maxPixels){state->preferredWidth=w;state->preferredHeight=h;}}
        }
      }
      state->node=source.node;state->inputReady=!eis && source.type!=4 && remoteInput && (granted&2);state->keyboardReady=!eis && remoteInput && (granted&1);
      if(source.type==4 && !eis)state->inputError="This desktop does not offer coordinate-safe virtual monitor input (portal EIS and libei 1.6 are required)";
      const auto logical=source.logicalSize?source.logicalSize:source.size;
      if(source.position){state->originKnown=true;state->originX=source.position->first;state->originY=source.position->second;}
      if(logical){state->logicalWidth=logical->first;state->logicalHeight=logical->second;}
      const auto inputBus=std::shared_ptr<GDBusConnection>(static_cast<GDBusConnection *>(g_object_ref(bus)),[](auto *b){g_object_unref(b);});
      const auto inputSession=session;const auto inputNode=source.node;
      // Queue directly on the held connection, in event-loop order across all
      // monitors. A release on one capture must precede a press on another.
      const bool kde=qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("KDE",Qt::CaseInsensitive);
      state->inputSend=[inputBus,inputSession,inputNode,eis,mapping=source.mappingId,kde](const monitor_input::Event &event) {
        if(eis){eis->send(mapping,event);return;}
        GVariantBuilder opts;g_variant_builder_init(&opts,G_VARIANT_TYPE_VARDICT);
        const char *method=nullptr;GVariant *params=nullptr;
        if(event.kind==monitor_input::Kind::Motion){method="NotifyPointerMotionAbsolute";params=g_variant_new("(oa{sv}udd)",inputSession.c_str(),&opts,inputNode,event.x,event.y);}
        if(event.kind==monitor_input::Kind::Button){method="NotifyPointerButton";params=g_variant_new("(oa{sv}iu)",inputSession.c_str(),&opts,event.button,uint32_t(event.pressed));}
        if(event.kind==monitor_input::Kind::Key){method="NotifyKeyboardKeysym";params=g_variant_new("(oa{sv}iu)",inputSession.c_str(),&opts,event.button,uint32_t(event.pressed));}
        if(event.kind==monitor_input::Kind::Axis){method="NotifyPointerAxis";params=g_variant_new("(oa{sv}dd)",inputSession.c_str(),&opts,event.x,kde?event.y:-event.y);}
        if(method)g_dbus_connection_call(inputBus.get(),"org.freedesktop.portal.Desktop","/org/freedesktop/portal/desktop",
            "org.freedesktop.portal.RemoteDesktop",method,params,nullptr,G_DBUS_CALL_FLAGS_NONE,1000,nullptr,nullptr,nullptr);
      };
      state->wanted=true; state->setPhase("connecting");
      auto item=std::make_unique<Node>(state); item->node=source.node; item->serial=source.serial;
      if(source.type==4 && source.logicalSize && source.size){item->logicalScaleX=double(source.size->first)/source.logicalSize->first;item->logicalScaleY=double(source.size->second)/source.logicalSize->second;}
      nodes.push_back(std::move(item));
    }
    { std::lock_guard<std::mutex> guard(s.mutex); for (auto &node:nodes) s.streams.push_back(node->owner); }
    GUnixFDList *fds = nullptr;
    GVariantBuilder empty; g_variant_builder_init(&empty, G_VARIANT_TYPE_VARDICT);
    auto *remote = g_dbus_connection_call_with_unix_fd_list_sync(bus, "org.freedesktop.portal.Desktop",
        "/org/freedesktop/portal/desktop", "org.freedesktop.portal.ScreenCast", "OpenPipeWireRemote",
        g_variant_new("(oa{sv})", session.c_str(), &empty), G_VARIANT_TYPE("(h)"), G_DBUS_CALL_FLAGS_NONE,
        2000, nullptr, &fds, nullptr, &error);
    if (!remote) { if (error) g_error_free(error); throw std::runtime_error("portal PipeWire remote unavailable"); }
    int index = -1; g_variant_get(remote, "(h)", &index); g_variant_unref(remote);
    const int fd = fds ? g_unix_fd_list_get(fds, index, &error) : -1;
    if (fds) g_object_unref(fds);
    if (fd < 0) { if (error) g_error_free(error); throw std::runtime_error("portal PipeWire descriptor missing"); }
    connectPipeWire(fd);
    s.setPhase("capturing");
    while (!s.quit) {
      while (g_main_context_iteration(context, false)) {}
      if(eis){eis->poll();for(auto &item:nodes){if(item->s.retired)continue;const auto region=eis->region(item->s.mappingId);auto &state=item->s;
        std::lock_guard<std::mutex> guard(state.mutex);state.inputReady=region.has_value();state.keyboardReady=eis->textReady();
        if(region){state.logicalWidth=int(region->width);state.logicalHeight=int(region->height);state.originX=int(region->x);state.originY=int(region->y);state.originKnown=true;state.inputError.clear();}
        else state.inputError="Waiting for a unique current input region for this monitor";}}
      { std::lock_guard<std::mutex> lock(s.mutex); if (!s.error.isEmpty()) break; }
      for (auto &item:nodes) {
        auto &node=*item;
        if(node.s.retired){
          node.s.closeInput();
          if(node.stream){pw_thread_loop_lock(loop);spa_hook_remove(&node.listener);pw_stream_destroy(node.stream);node.stream=nullptr;pw_thread_loop_unlock(loop);}
          continue;
        }
        const bool wanted=node.s.wanted;
        const int requestedW=node.s.requestedWidth.exchange(0),requestedH=node.s.requestedHeight.exchange(0);
        const int rateWanted=node.s.fps.load();
        if((requestedW>0 && requestedH>0) || node.appliedFps!=rateWanted){
          uint8_t buffer[1024];spa_pod_builder builder=SPA_POD_BUILDER_INIT(buffer,sizeof(buffer));
          const bool resizing=requestedW>0 && requestedH>0;
          const spa_rectangle preferred{uint32_t(resizing?requestedW:node.s.preferredWidth),uint32_t(resizing?requestedH:node.s.preferredHeight)};
          const spa_rectangle low=resizing || node.s.kind=="virtual"?preferred:spa_rectangle{1,1};
          const spa_rectangle high=resizing || node.s.kind=="virtual"?preferred:spa_rectangle{screens::maxWidth,screens::maxHeight};
          const spa_fraction rate{uint32_t(rateWanted),1},minimum{0,1};
          const spa_pod *params[]={static_cast<spa_pod *>(spa_pod_builder_add_object(&builder,
            SPA_TYPE_OBJECT_Format,SPA_PARAM_EnumFormat,SPA_FORMAT_mediaType,SPA_POD_Id(SPA_MEDIA_TYPE_video),
            SPA_FORMAT_mediaSubtype,SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
            SPA_FORMAT_VIDEO_format,SPA_POD_CHOICE_ENUM_Id(5,SPA_VIDEO_FORMAT_BGRx,SPA_VIDEO_FORMAT_BGRx,SPA_VIDEO_FORMAT_BGRA,SPA_VIDEO_FORMAT_RGBx,SPA_VIDEO_FORMAT_RGBA),
            SPA_FORMAT_VIDEO_size,SPA_POD_CHOICE_RANGE_Rectangle(&preferred,&low,&high),
            SPA_FORMAT_VIDEO_framerate,SPA_POD_CHOICE_RANGE_Fraction(&rate,&minimum,&rate),
            SPA_FORMAT_VIDEO_maxFramerate,SPA_POD_Fraction(&rate)))};
          pw_thread_loop_lock(loop);const int result=pw_stream_update_params(node.stream,params,1);pw_thread_loop_unlock(loop);
          node.appliedFps=rateWanted;
          if(result<0)node.s.fail("Desktop rejected the requested monitor resolution/frame rate");
        }
        if (node.active==wanted) continue;
        pw_thread_loop_lock(loop);
        const int rc=pw_stream_set_active(node.stream,wanted);
        pw_thread_loop_unlock(loop);
        if (rc<0) node.s.fail("cannot pause/resume this monitor stream");
        node.active=wanted;
        { std::lock_guard<std::mutex> guard(node.s.mutex);
          if (node.s.error.isEmpty()) node.s.phase=wanted ? "capturing" : "paused"; }
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
  }
  static void changed(void *data, uint32_t id, const spa_pod *param) noexcept {
    auto &c = *static_cast<Node *>(data);
    if (id != SPA_PARAM_Format || !param) return;
    try {
      spa_video_info_raw fmt{};
      if (spa_format_video_raw_parse(param, &fmt) < 0 || !fmt.size.width || !fmt.size.height ||
          fmt.size.width > screens::maxWidth || fmt.size.height > screens::maxHeight ||
          uint64_t(fmt.size.width) * fmt.size.height > screens::maxPixels ||
          (fmt.format != SPA_VIDEO_FORMAT_BGRx && fmt.format != SPA_VIDEO_FORMAT_BGRA &&
           fmt.format != SPA_VIDEO_FORMAT_RGBx && fmt.format != SPA_VIDEO_FORMAT_RGBA)) {
        c.s.fail("unsupported capture format or dimensions"); return;
      }
      if(!c.s.width && c.s.kind!="virtual"){c.logicalScaleX=c.s.logicalWidth>0?double(fmt.size.width)/c.s.logicalWidth:1;c.logicalScaleY=c.s.logicalHeight>0?double(fmt.size.height)/c.s.logicalHeight:1;}
      if(c.s.width!=int(fmt.size.width) || c.s.height!=int(fmt.size.height)){
        std::lock_guard<std::mutex> guard(c.s.mutex);c.s.pending=false;c.s.latest.clear();
        if(c.s.inputBackend!="portal-eis"){c.s.logicalWidth=std::lround(fmt.size.width/c.logicalScaleX);c.s.logicalHeight=std::lround(fmt.size.height/c.logicalScaleY);}
      }
      {std::lock_guard<std::mutex> guard(c.s.mutex);c.format=fmt;c.s.width=fmt.size.width;c.s.height=fmt.size.height;
        const auto rate=fmt.framerate.num?fmt.framerate:fmt.max_framerate;
        c.s.sourceFps=rate.denom?int(std::lround(double(rate.num)/rate.denom)):0;}
      uint8_t buffer[512]; spa_pod_builder builder = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
      const spa_pod *params[] = {static_cast<spa_pod *>(spa_pod_builder_add_object(&builder,
          SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
          SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(4, 2, 8),
          SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr))))};
      if (pw_stream_update_params(c.stream, params, 1) < 0) c.s.fail("SHM buffer negotiation failed");
    } catch (...) { c.s.fail("capture format processing failed"); }
  }
  static void stateChanged(void *data, pw_stream_state, pw_stream_state state, const char *) noexcept {
    auto &c = *static_cast<Node *>(data);
    if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED)
      c.s.fail("PipeWire monitor stream disconnected");
    else if (state == PW_STREAM_STATE_STREAMING) c.s.setPhase("capturing");
  }
  static void coreError(void *data, uint32_t, int, int, const char *) noexcept {
    static_cast<Capture *>(data)->s.fail("PipeWire core connection failed");
  }
  static void process(void *data) noexcept {
    auto &c = *static_cast<Node *>(data);
    pw_buffer *buffer = nullptr;
    // Keep only the newest available frame; return every dequeued buffer.
    for (pw_buffer *next; (next = pw_stream_dequeue_buffer(c.stream));) {
      if (buffer) { pw_stream_queue_buffer(c.stream, buffer); ++c.s.dropped; }
      buffer = next;
    }
    if (!buffer) return;
    try {
      const auto now = Clock::now();
      if (c.s.wanted && !c.s.quit && !c.s.retired && now - c.lastFrame >= std::chrono::microseconds(1000000 / c.s.fps.load())) {
        spa_buffer *b = buffer->buffer;
        if (!b || b->n_datas != 1 || !b->datas[0].chunk ||
            (b->datas[0].type != SPA_DATA_MemFd && b->datas[0].type != SPA_DATA_MemPtr))
          throw std::runtime_error("capture did not supply a mapped SHM buffer");
        const auto &d = b->datas[0];
        if (d.chunk->flags & SPA_CHUNK_FLAG_CORRUPTED) { ++c.s.dropped; }
        else if (d.chunk->size) {
          std::string error;
          std::lock_guard<std::mutex> lock(c.s.mutex);
          if (!screens::copyFrame(static_cast<const uint8_t *>(d.data), d.maxsize, d.chunk->offset,
              d.chunk->size, d.chunk->stride, c.format.size.width, c.format.size.height,
              c.format.format == SPA_VIDEO_FORMAT_RGBx || c.format.format == SPA_VIDEO_FORMAT_RGBA,
              c.s.latest, error)) throw std::runtime_error(error);
          if (c.s.pending) ++c.s.dropped;
          c.s.pending = true; ++c.s.received; c.lastFrame = now; c.s.cv.notify_one();
        }
      } else ++c.s.dropped;
    } catch (const std::exception &e) { c.s.fail(QString::fromUtf8(e.what())); }
    catch (...) { c.s.fail("SHM frame processing failed"); }
    pw_stream_queue_buffer(c.stream, buffer);
  }
  void connectPipeWire(int fd) {
    pw_init(nullptr, nullptr);
    loop = pw_thread_loop_new("framework-screens-capture", nullptr);
    if (!loop) { ::close(fd); throw std::runtime_error("PipeWire loop unavailable"); }
    pwContext = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0);
    if (!pwContext) { ::close(fd); throw std::runtime_error("PipeWire context unavailable"); }
    // connect_fd takes ownership of fd, including on failure.
    core = pw_context_connect_fd(pwContext, fd, nullptr, 0);
    if (!core) throw std::runtime_error("PipeWire connection failed");
    static const pw_core_events coreEvents = [] {
      pw_core_events e{}; e.version = PW_VERSION_CORE_EVENTS; e.error = coreError; return e;
    }();
    pw_core_add_listener(core, &coreListener, &coreEvents, this);
    for (auto &item:nodes) {
      auto &node=*item; const uint64_t serial=node.serial;
    auto *props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture",
                                   PW_KEY_MEDIA_ROLE, "Screen", nullptr);
    if (serial) pw_properties_setf(props, PW_KEY_TARGET_OBJECT, "%llu", static_cast<unsigned long long>(serial));
    node.stream = pw_stream_new(core, "FrameWork physical monitor", props);
    if (!node.stream) throw std::runtime_error("PipeWire stream unavailable");
    static const pw_stream_events events = [] {
      pw_stream_events e{}; e.version = PW_VERSION_STREAM_EVENTS;
      e.state_changed = stateChanged; e.param_changed = changed; e.process = process; return e;
    }();
    pw_stream_add_listener(node.stream, &node.listener, &events, &node);
    uint8_t buffer[1024]; spa_pod_builder builder = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
    const spa_rectangle preferred{uint32_t(node.s.preferredWidth),uint32_t(node.s.preferredHeight)};
    const spa_rectangle low=node.s.kind=="virtual"?preferred:spa_rectangle{1,1},high=node.s.kind=="virtual"?preferred:spa_rectangle{screens::maxWidth,screens::maxHeight};
    const spa_fraction rate{uint32_t(node.s.fps.load()), 1}, minRate{0, 1};
    const spa_pod *params[] = {static_cast<spa_pod *>(spa_pod_builder_add_object(&builder,
        SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
        SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
        SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
        SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(5, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA,
                                                      SPA_VIDEO_FORMAT_RGBx, SPA_VIDEO_FORMAT_RGBA),
        SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&preferred, &low, &high),
        SPA_FORMAT_VIDEO_framerate, SPA_POD_CHOICE_RANGE_Fraction(&rate, &minRate, &rate),
        SPA_FORMAT_VIDEO_maxFramerate,SPA_POD_Fraction(&rate)))};
    node.appliedFps=node.s.fps.load();
    if (pw_stream_connect(node.stream, PW_DIRECTION_INPUT, serial ? PW_ID_ANY : node.node,
        pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_DONT_RECONNECT),
        params, 1) < 0) throw std::runtime_error("PipeWire capture negotiation failed");
    }
    if (pw_thread_loop_start(loop) < 0) throw std::runtime_error("PipeWire loop could not start");
    loopStarted = true;
  }
  void close() noexcept {
    for(auto &node:nodes)node->s.closeInput();
    if (loopStarted) { pw_thread_loop_stop(loop); loopStarted = false; }
    for (auto &node:nodes) if (node->stream) { spa_hook_remove(&node->listener); pw_stream_destroy(node->stream); node->stream=nullptr; }
    if (core) { spa_hook_remove(&coreListener); pw_core_disconnect(core); core = nullptr; }
    if (pwContext) { pw_context_destroy(pwContext); pwContext = nullptr; }
    if (loop) { pw_thread_loop_destroy(loop); loop = nullptr; }
    if (bus && closedSubscription) { g_dbus_connection_signal_unsubscribe(bus, closedSubscription); closedSubscription = 0; }
    if (bus && !session.empty()) {
      GError *error = nullptr;
      auto *value = g_dbus_connection_call_sync(bus, "org.freedesktop.portal.Desktop", session.c_str(),
          "org.freedesktop.portal.Session", "Close", nullptr, nullptr, G_DBUS_CALL_FLAGS_NONE, 500, nullptr, &error);
      if (value) g_variant_unref(value);
      if (error) g_error_free(error);
      session.clear();
    }
    if (bus) { g_object_unref(bus); bus = nullptr; }
    if (context) { g_main_context_pop_thread_default(context); g_main_context_unref(context); context = nullptr; }
  }
};

struct ExtraCapture {
  explicit ExtraCapture(Session &root):group(&root.quit){}
  Session group;bool retired=false;
  std::unique_ptr<Capture> capture;
  std::thread worker;
};

static void render(Shared &s, vr::IVROverlay *overlay, vr::VROverlayHandle_t handle, ScreensUploader &uploader) noexcept {
  // Allocations, GPU waits and uploads never block the thread that polls VREvent_Quit.
  // All monitors share an uploader that outlives these threads: its Vulkan device must stay
  // alive until the overlay is destroyed and OpenVR is shut down (SteamVR's client still holds
  // its copy of the last image on that device; destroying the device first aborted every Quit).
  std::vector<uint8_t> frame;int frameWidth=0,frameHeight=0;
  try {
    while (!s.quit && !s.retired) {
      {
        std::unique_lock<std::mutex> lock(s.mutex);
        s.cv.wait_for(lock, std::chrono::milliseconds(200), [&] { return s.quit || s.retired || (s.pending && s.wanted); });
        if (s.quit || s.retired) break;
        if (!s.pending || !s.wanted) continue;
        frame.swap(s.latest);frameWidth=s.width;frameHeight=s.height; s.pending = false;
      }
      std::unique_lock<std::mutex> gpu(uploader.mutex);
      uploader.vrLock=&vrLock;uploader.quit=&s.quit;uploader.wanted=&s.wanted;
      if (!uploader.attempted) {
        {std::lock_guard<std::mutex> guard(vrLock);
         if(s.quit)break;
         if(!s.wanted)continue;
         uploader.init(screens::maxWidth,screens::maxHeight,screens::maxPixels);}
      }
      const bool ok=uploader.ready && uploader.upload(overlay,handle,frame.data(),frameWidth,frameHeight);
      const bool deferred=uploader.deferred;
      gpu.unlock();
      if (!ok) {
        if(s.quit)break;
        if(deferred)continue;
        if(!s.wanted)continue;
        s.fail("Monitor GPU upload unavailable. Quit and start SteamVR normally to retry.");break;
      }
      {std::lock_guard<std::mutex> lock(s.mutex);s.texture="vulkan-shm";}
      ++s.submitted; s.frameReady = true;
    }
  } catch (...) { s.fail("texture worker failed"); }
  // Graphics resources and the connection are held through errors; main releases them after Quit.
  while (!s.quit && !s.retired) std::this_thread::sleep_for(std::chrono::milliseconds(200));
  s.rendererStopped=true;
}

struct Monitor {
  monitor_input::Pointer pointer;
  std::shared_ptr<Shared> state;
  ScreenConfig settings;
  vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid;
  std::unique_ptr<ScreensArrange> arranger;
  ScreensChrome chrome;
  std::thread renderer;
  bool shown=false, geometryValid=false, dirty=false;
  float appliedCurvature=0;
  int64_t lastChange=0;
  vr::HmdMatrix34_t pose{};
  void apply(vr::IVROverlay *overlay) {
    const auto matrix=screens::frame({settings.x,settings.y,settings.z,settings.yaw,settings.width,settings.curvature,settings.pitch,settings.roll});
    vr::HmdMatrix34_t next{};std::memcpy(next.m,matrix.m,sizeof(next.m));
    if (overlay->SetOverlayTransformAbsolute(handle,vr::TrackingUniverseStanding,&next)!=vr::VROverlayError_None ||
        overlay->SetOverlayWidthInMeters(handle,settings.width)!=vr::VROverlayError_None ||
        overlay->SetOverlayAlpha(handle,settings.opacity)!=vr::VROverlayError_None) {
      geometryValid=false; throw std::runtime_error("monitor geometry update failed");
    }
    if(settings.curvature!=appliedCurvature) {
      if(overlay->SetOverlayCurvature(handle,settings.curvature)!=vr::VROverlayError_None)
        {geometryValid=false;throw std::runtime_error("monitor curvature update failed");}
      appliedCurvature=settings.curvature;
    }
    pose=next; geometryValid=true;
  }
  QJsonObject target() const {
    QJsonArray matrix; for (const auto &row:pose.m) matrix.append(QJsonArray{row[0],row[1],row[2],row[3]});
    const auto key="com.framework.screen."+settings.id.mid(8);
    return {{"id",settings.id},{"overlay_key",key},{"kind",state->kind},{"visible",shown},
        {"attachment_support",settings.curvature>0 ? "cylinder-v1" : "flat-v1"},{"curvature",settings.curvature},{"width_m",settings.width},
        {"height_m",settings.width*state->height.load()/state->width.load()},
        {"pixels",QJsonArray{state->width.load(),state->height.load()}},{"pose",matrix}};
  }
};
// Only the curvature differs: a bend, which keeps the middle where it is (screens::recurve).
static bool onlyCurvature(const screens::Layout &a,const screens::Layout &b) {
  return a.curvature!=b.curvature && a.x==b.x && a.y==b.y && a.z==b.z && a.yaw==b.yaw && a.width==b.width && a.pitch==b.pitch && a.roll==b.roll;
}
template<class A,class B> static void copyGeometry(A &to,const B &from) {
  to.x=from.x; to.y=from.y; to.z=from.z; to.yaw=from.yaw; to.width=from.width; to.opacity=from.opacity;to.curvature=from.curvature;
  to.pitch=from.pitch;to.roll=from.roll;
}

int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  Config config;
  try { config=readConfig(); } catch(const std::exception &e) { std::fprintf(stderr,"%s\n",e.what()); return 2; }
  if (!config.enabled) return 0;
  // FrameWork's icon for the header: this PC's copy, beside the helper's folder. Its 64-unit
  // viewBox at about 60 pixels: an octagon framed as in the icon is as wide as the marks beside it.
  loadFrameworkIcon(QCoreApplication::applicationDirPath()+"/../framework-template.svg",64.f*27.f/29.f);
  if (!app.arguments().contains("--steamvr")) {
    std::fprintf(stderr,"Enable Screens while SteamVR is stopped, then let SteamVR launch it.\n"); return 2;
  }
  if (!privateDir(stateDir()) || !privateDir(runtimeDir())) return 2;
  QLockFile lock(runtimeDir()+"/screens.lock"); lock.setStaleLockTime(0);
  if (!lock.tryLock(0)) return 2;
  QLocalServer server; server.setSocketOptions(QLocalServer::UserAccessOption);
  const QString socket=runtimeDir()+"/screens.sock";
  QLocalServer::removeServer(socket); if (!server.listen(socket)) return 2;
  std::signal(SIGTERM,pauseSignal); std::signal(SIGINT,pauseSignal); std::signal(SIGHUP,pauseSignal); std::signal(SIGPIPE,SIG_IGN);
  vr::EVRInitError error=vr::VRInitError_None;
  auto *system=vr::VR_Init(&error,vr::VRApplication_Overlay);
  if (error!=vr::VRInitError_None || !system) {
    std::fprintf(stderr,"Screens OpenVR initialization failed (%d); no retry.\n",int(error)); return 2;
  }
  Session session;
  auto *overlay=vr::VROverlay();
  vr::VROverlayHandle_t placeholder=vr::k_ulOverlayHandleInvalid;
  std::unique_ptr<Capture> capture; std::thread captureThread;
  std::vector<std::unique_ptr<ExtraCapture>> extraCaptures;
  ScreensUploader uploader;
  std::vector<std::unique_ptr<Monitor>> monitors;
  std::set<Shared *> adopted;
  screens::Links links;ScreensTheme theme;theme.read();
  ControlAttachments controlAttachments;
  try{links=readLinks();}catch(const std::exception &e){std::fprintf(stderr,"%s; links ignored\n",e.what());}
  int sessionFps=144;
  const int selectionRevision=config.selectionRevision;
  const QString runtimeSession=QUuid::createUuid().toString(QUuid::Id128);
  qint64 sequence=0, spaceRevision=0;bool capturePaused=false;
  // The playspace is checked once the headset is tracked: at start, and after SteamVR reports a
  // reset or a changed universe (screens_space.hpp).
  bool spacePending=true;qint64 placementCarries=0;
  QJsonObject tracking;int64_t trackingAt=0;
  auto passive=[&](vr::VROverlayHandle_t h) {
    if (overlay->SetOverlayInputMethod(h,vr::VROverlayInputMethod_None)!=vr::VROverlayError_None ||
        overlay->SetOverlayFlag(h,vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible,false)!=vr::VROverlayError_None)
      throw std::runtime_error("could not enforce passive monitor input");
  };
  ScreensLaser laser(overlay);
  ScreensInput controllerInput;
  monitor_input::Arbiter desktopArbiter;monitor_input::LaserOwner desktopLaser;ScreensCursor desktopCursor;ScreensCompositorGuard compositorGuard;
  Monitor *desktopMotionTarget=nullptr;
  // Quit, failures: hand the controllers back without letting an OpenVR error stop the release.
  auto releaseInput=[&](vr::VROverlayHandle_t h) {
    if (!h) return;
    overlay->SetOverlayFlag(h,vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible,false);
    overlay->SetOverlayInputMethod(h,vr::VROverlayInputMethod_None);
  };
  // Reserve the legacy key before capture. Startup errors still retain the one connection.
  try {
    monitors.reserve(kMaxActiveScreens);
    extraCaptures.reserve(8);
    vr::VRApplications()->IdentifyApplication(getpid(),"com.framework.screens");
    if (!overlay || overlay->CreateOverlay("com.framework.screen.0","FrameWork Monitor",&placeholder)!=vr::VROverlayError_None)
      throw std::runtime_error("could not create monitor overlay");
    passive(placeholder);
    if(!compositorGuard.apply(vr::VRSettings()))throw std::runtime_error("SteamVR floor-reflection crash protection failed; disable floor reflections before sharing monitors");
    const auto manifest=QCoreApplication::applicationDirPath()+"/input-r18/actions.json";
    if(QFileInfo::exists(manifest) && !controllerInput.initialize(vr::VRInput(),manifest.toUtf8().constData()))
      std::fprintf(stderr,"Monitor action input unavailable (%d)\n",controllerInput.lastError());
    const float refresh=system->GetFloatTrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd,vr::Prop_DisplayFrequency_Float);
    if (std::isfinite(refresh) && refresh>=1) sessionFps=std::min(sessionFps,int(refresh));
    capture=std::make_unique<Capture>(session,sessionFps,selectionRevision);
    captureThread=std::thread([&]{capture->run();});
  } catch(const std::exception &e) {session.fail(QString::fromUtf8(e.what()));}
  catch(...) {session.fail("Screens startup failed; waiting for SteamVR quit");}
  QString frameworkScreen;quint64 frameworkRequest=0;int64_t frameworkAt=0;
  auto allStreams=[&] {
    auto states=session.list();
    for(auto &extra:extraCaptures){auto added=extra->group.list();states.insert(states.end(),added.begin(),added.end());}
    return states;
  };
  auto failAll=[&](const QString &message){session.fail(message);for(auto &extra:extraCaptures)extra->group.fail(message);};
  auto addVirtuals=[&] {
    if(capturePaused)return;
    {std::lock_guard<std::mutex> guard(session.mutex);if(session.phase!="capturing" || !session.error.isEmpty())return;}
    const auto primary=session.list();int initial=0;for(const auto &state:primary)if(state->kind=="virtual")++initial;
    const int wanted=std::max(0,config.virtualCount-initial);
    const int active=std::count_if(extraCaptures.begin(),extraCaptures.end(),[](const auto &extra){return !extra->retired;});
    if(active>=wanted || allStreams().size()>=kMaxActiveScreens)return;
    for(const auto &extra:extraCaptures)if(!extra->retired){std::lock_guard<std::mutex> guard(extra->group.mutex);
      if(extra->group.phase!="capturing" && extra->group.phase!="error")return;}
    size_t index=extraCaptures.size();
    for(size_t i=0;i<extraCaptures.size();++i)if(extraCaptures[i]->retired){if(!extraCaptures[i]->group.finished)return;index=i;break;}
    auto extra=std::make_unique<ExtraCapture>(session);const QString slot=QString::number(index+1);
    extra->capture=std::make_unique<Capture>(extra->group,sessionFps,0,slot);
    auto *item=extra.get();
    if(index<extraCaptures.size()){if(extraCaptures[index]->worker.joinable())extraCaptures[index]->worker.join();extraCaptures[index]=std::move(extra);}
    else extraCaptures.push_back(std::move(extra));
    try{item->worker=std::thread([item]{item->capture->run();});}
    catch(...){item->group.fail("could not start this virtual monitor capture");}
  };
  auto persist=[&](Monitor &m) {
    Config fresh=readConfig();
    auto found=std::find_if(fresh.screens.begin(),fresh.screens.end(),[&](const auto &v){return v.id==m.settings.id;});
    if (found==fresh.screens.end()) throw std::runtime_error("saved monitor identity disappeared during movement");
    copyGeometry(*found,m.settings);
    if (found->id=="monitor-0") copyGeometry(fresh,*found);
    writeConfig(fresh); config=fresh; m.settings=*found; m.dirty=false;
  };
  auto linkedNodes=[&]{std::vector<screens::LinkedScreen> nodes;
    for(const auto &m:monitors){if(m->state->retired)continue;const auto &s=m->settings;
      nodes.push_back({s.id.toStdString(),{s.x,s.y,s.z,s.yaw,s.width,s.curvature,s.pitch,s.roll},
          m->state->width>0?float(m->state->height.load())/m->state->width.load():0.5625f,m->shown,!config.arrange||s.locked});}
    return nodes;};
  auto groupLocked=[&](const std::string &id){const auto group=screens::component(links,id);
    return !config.arrange || std::any_of(monitors.begin(),monitors.end(),[&](const auto &other){return !other->state->retired && group.count(other->settings.id.toStdString()) && other->settings.locked;});};
  auto headerFor=[&](const Monitor &m){
    const auto id=m.settings.id.toStdString();
    const auto placement=screens::groupHeader(linkedNodes(),links,id);
    monitor_controls::Header<screens::Matrix> header;
    header.pose=screens::frame(placement.layout);header.width=placement.layout.width;header.height=placement.height;header.curvature=placement.layout.curvature;
    header.enabled=placement.owner==id;
    return header;
  };
  auto applyLinked=[&](const std::vector<screens::LinkedScreen> &nodes,int64_t now){
    for(auto &m:monitors){const int i=screens::index(nodes,m->settings.id.toStdString());if(i<0)continue;
      const auto &l=nodes[i].layout;const auto &s=m->settings;
      if(l.x==s.x && l.y==s.y && l.z==s.z && l.yaw==s.yaw && l.width==s.width && l.curvature==s.curvature && l.pitch==s.pitch && l.roll==s.roll)continue;
      m->settings.x=l.x;m->settings.y=l.y;m->settings.z=l.z;m->settings.yaw=l.yaw;m->settings.width=l.width;
      m->settings.curvature=l.curvature;m->settings.pitch=l.pitch;m->settings.roll=l.roll;
      m->apply(overlay);m->dirty=true;m->lastChange=now;
    }};
  // The wearer's eyes and heading, while the headset is tracked.
  auto headNow=[&]()->std::optional<screens::Viewer>{
    vr::TrackedDevicePose_t head{};system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding,0,&head,1);
    if(!head.bPoseIsValid || !head.bDeviceIsConnected)return std::nullopt;
    screens::Matrix m;std::memcpy(m.m,head.mDeviceToAbsoluteTracking.m,sizeof(m.m));return screens::viewer(m);
  };
  auto spaceNow=[&]{
    const auto raw=system->GetRawZeroPoseToStandingAbsoluteTrackingPose();screens::Matrix m;std::memcpy(m.m,raw.m,sizeof(m.m));
    return screens::space(m,system->GetUint64TrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd,vr::Prop_CurrentUniverseId_Uint64));
  };
  // What an arrangement is built around: the primary monitor (else monitor-0, else the first), or
  // the middle of its linked row.
  auto referenceLayout=[&](const Config &c)->std::optional<screens::Layout>{
    if(c.screens.empty())return std::nullopt;
    auto found=std::find_if(c.screens.begin(),c.screens.end(),[&](const auto &s){return !c.primaryScreen.isEmpty() && s.id==c.primaryScreen;});
    if(found==c.screens.end())found=std::find_if(c.screens.begin(),c.screens.end(),[](const auto &s){return s.id=="monitor-0";});
    if(found==c.screens.end())found=c.screens.begin();
    std::vector<screens::LinkedScreen> nodes;
    for(const auto &s:c.screens)nodes.push_back({s.id.toStdString(),{s.x,s.y,s.z,s.yaw,s.width,s.curvature,s.pitch,s.roll}});
    screens::Layout out{found->x,found->y,found->z,found->yaw,found->width,found->curvature,found->pitch,found->roll};
    screens::Matrix middle;
    if(screens::rowMiddle(nodes,links,found->id.toStdString(),middle)){screens::angles(middle,out);out.x=middle.m[0][3];out.y=middle.m[1][3];out.z=middle.m[2][3];}
    return out;
  };
  // Move every saved monitor (and the defaults new ones start from) from where the wearer stood to
  // where they stand now, keeping the arrangement's own shape.
  auto carryAll=[&](const screens::Viewer &from,const screens::Viewer &to){
    auto fresh=readConfig();
    for(auto &m:monitors)if(!m->state->retired && m->dirty)for(auto &s:fresh.screens)if(s.id==m->settings.id)copyGeometry(s,m->settings);
    auto carry=[&](auto &s){const auto l=screens::carry({s.x,s.y,s.z,s.yaw,s.width,s.curvature,s.pitch,s.roll},from,to);s.x=l.x;s.y=l.y;s.z=l.z;s.yaw=l.yaw;};
    carry(fresh);for(auto &s:fresh.screens)carry(s);
    writeConfig(fresh);config=fresh;++placementCarries;
    for(auto &m:monitors){
      if(m->arranger)m->arranger->cancel();
      for(const auto &s:fresh.screens)if(s.id==m->settings.id){copyGeometry(m->settings,s);m->dirty=false;}
      if(!m->state->retired)m->apply(overlay);
    }
  };
  auto rememberViewer=[&](const screens::Viewer &head){
    auto saved=readSpace();if(!saved)return;saved->viewer=head;writeSpace(*saved);
  };
  // Same playspace: the saved placement stands. Another one (or a reset): carry the arrangement
  // from where the wearer last arranged it, or else from in front of its main monitor, into view.
  auto checkSpace=[&]{
    if(!spacePending)return;
    const auto head=headNow();if(!head)return;
    const auto current=spaceNow();if(!current)return;
    spacePending=false;
    try{
      const auto saved=readSpace();SavedSpace next{*current,saved?saved->viewer:std::nullopt};
      if(saved && !screens::sameSpace(saved->space,*current)){
        const auto reference=referenceLayout(config);
        if(saved->viewer || reference){carryAll(saved->viewer?*saved->viewer:screens::facing(*reference),*head);next.viewer=*head;}
      }
      writeSpace(next);
    }catch(const std::exception &e){std::fprintf(stderr,"Monitor playspace: %s\n",e.what());}
  };
  // A new monitor starts in front of the wearer, beside the monitors already there.
  auto placeInView=[&](ScreenConfig &added,const Shared &state){
    const auto head=headNow();if(!head)return false;
    std::vector<std::pair<screens::Layout,float>> shown;
    for(const auto &other:monitors)if(!other->state->retired && other->settings.visible){const auto &s=other->settings;
      shown.push_back({{s.x,s.y,s.z,s.yaw,s.width,s.curvature,s.pitch,s.roll},other->state->width>0?float(other->state->height.load())/other->state->width.load():0.5625f});}
    const auto l=screens::inView(*head,{added.x,added.y,added.z,added.yaw,added.width,added.curvature,added.pitch,added.roll},
        state.width>0?float(state.height.load())/state.width.load():0.5625f,shown);
    added.x=l.x;added.y=l.y;added.z=l.z;added.yaw=l.yaw;added.pitch=l.pitch;added.roll=l.roll;return true;
  };
  auto linkAction=[&](Monitor &m,bool unlink,int64_t now,bool wholeGroup=false){
    auto next=links;const auto id=m.settings.id.toStdString();auto nodes=linkedNodes();
    if(unlink){const auto group=screens::component(links,id);next.erase(std::remove_if(next.begin(),next.end(),[&](const auto &e){return wholeGroup?group.count(e.first)&&group.count(e.second):e.first==id || e.second==id;}),next.end());}
    else {
      const auto candidate=screens::nearest(nodes,links,id);if(candidate.target<0)throw std::runtime_error("Move an unlocked monitor edge close to another monitor to link them");
      const auto target=nodes[candidate.target].id;
      next.emplace_back(candidate.side>0?id:target,candidate.side>0?target:id,std::abs(candidate.side));
      if(!screens::validLinks(next) || !screens::reflow(nodes,next,target))throw std::runtime_error("This monitor link would exceed the placement limits");
    }
    writeLinks(next);links=std::move(next);applyLinked(nodes,now);
    for(auto &item:monitors)if(item->dirty)persist(*item);
  };
  auto removeMonitor=[&](Monitor &monitor){
    if(monitor.state->retired)return;
    const auto previous=readConfig();auto fresh=previous;
    fresh.screens.erase(std::remove_if(fresh.screens.begin(),fresh.screens.end(),[&](const auto &screen){return screen.id==monitor.settings.id;}),fresh.screens.end());
    const auto oldSources=readRemovedSources();auto sources=oldSources;
    if(!monitor.state->sourceId.startsWith("managed-virtual:")){sources.insert(monitor.state->sourceId);if(fresh.selectionRevision<1000000)++fresh.selectionRevision;}
    int virtuals=0;for(const auto &state:allStreams())if(state.get()!=monitor.state.get() && state->kind=="virtual")++virtuals;
    fresh.virtualCount=virtuals;
    auto next=links;const auto id=monitor.settings.id.toStdString();next.erase(std::remove_if(next.begin(),next.end(),[&](const auto &e){return e.first==id || e.second==id;}),next.end());
    for(auto &other:monitors)if(other.get()!=&monitor && !other->state->retired && other->dirty)
      for(auto &screen:fresh.screens)if(screen.id==other->settings.id)copyGeometry(screen,other->settings);
    try{writeRemovedSources(sources);writeLinks(next);writeConfig(fresh);}
    catch(...){try{writeRemovedSources(oldSources);writeLinks(links);writeConfig(previous);}catch(...){}throw;}
    links=std::move(next);config=fresh;
    monitor.pointer.release();if(monitor.arranger)monitor.arranger->cancel();monitor.chrome.hide(overlay);
    overlay->HideOverlay(monitor.handle);releaseInput(monitor.handle);monitor.shown=false;monitor.dirty=false;
    monitor.state->wanted=false;monitor.state->retired=true;monitor.state->frameReady=false;monitor.state->closeInput();monitor.state->cv.notify_all();
    if(monitor.state->sourceId.startsWith("managed-virtual:")){
      bool ok=false;const int slot=monitor.state->sourceId.mid(16).toInt(&ok);
      if(ok && slot>0 && slot<=int(extraCaptures.size())){auto &extra=extraCaptures[size_t(slot-1)];extra->retired=true;extra->group.quit=true;}
    }
  };
  auto adopt=[&] {
    for (auto &state:allStreams()) {
      if(adopted.count(state.get()))continue;
      Config fresh=readConfig();const size_t saved=fresh.screens.size();auto bound=bindScreen(fresh,state->sourceId);
      if(fresh.screens.size()>saved && placeInView(fresh.screens.back(),*state))bound=fresh.screens.back();
      auto retired=std::find_if(monitors.begin(),monitors.end(),[&](const auto &m){return m->state->retired && m->settings.id==bound.id;});
      if(retired!=monitors.end() && (*retired)->renderer.joinable() && !(*retired)->state->rendererStopped)continue;
      std::unique_ptr<Monitor> m;
      const bool reused=retired!=monitors.end();
      if(reused){m=std::move(*retired);monitors.erase(retired);if(m->renderer.joinable())m->renderer.join();adopted.erase(m->state.get());m->arranger.reset();m->shown=false;m->dirty=false;}
      else m=std::make_unique<Monitor>();
      adopted.insert(state.get());m->state=state;m->settings=bound;
      try {
        writeConfig(fresh); config=fresh;
        const QByteArray key=("com.framework.screen."+m->settings.id.mid(8)).toUtf8();
        if(!reused){
          if(m->settings.id=="monitor-0" && placeholder){m->handle=placeholder;placeholder=vr::k_ulOverlayHandleInvalid;}
          else if(overlay->CreateOverlay(key.constData(),m->settings.id.toUtf8().constData(),&m->handle)!=vr::VROverlayError_None)throw std::runtime_error("could not create this monitor overlay");
        }
        // The picture always takes the laser's mouse input (it shows the laser); ScreensLaser
        // alone decides when SteamVR offers the laser, so a game keeps its controllers otherwise.
        if (overlay->SetOverlayFlag(m->handle,vr::VROverlayFlags_MakeOverlaysInteractiveIfVisible,false)!=vr::VROverlayError_None ||
            overlay->SetOverlayFlag(m->handle,vr::VROverlayFlags_VisibleInDashboard,true)!=vr::VROverlayError_None ||
            overlay->SetOverlayInputMethod(m->handle,vr::VROverlayInputMethod_Mouse)!=vr::VROverlayError_None)
          throw std::runtime_error("could not prepare monitor laser input");
        const vr::HmdVector2_t mouseScale{{1,1}};
        overlay->SetOverlayMouseScale(m->handle,&mouseScale);
        m->chrome.setTheme(theme.rest,theme.active,theme.blue);if(!reused)m->chrome.create(overlay,key.constData());
        m->arranger=std::make_unique<ScreensArrange>(system,overlay,m->handle,m->chrome.handles,&controllerInput);
        m->pointer.input=&controllerInput;
        auto *monitor=m.get();m->pointer.send=[state,monitor,&desktopArbiter,&desktopCursor,&desktopLaser](const auto &event){
          const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
          desktopCursor.poll(now);
          if(event.kind==monitor_input::Kind::Motion){
            int x,y;bool known;{std::lock_guard<std::mutex> guard(state->mutex);x=state->originX;y=state->originY;known=state->originKnown;}
            if(!desktopCursor.allow(event.x,event.y,x,y,known,event.pressed,now))return;
          }
          if(event.kind==monitor_input::Kind::Axis && !desktopCursor.allow(0,0,0,0,false,true,now))return;
          if(desktopArbiter.accept(monitor,event)){if(event.kind==monitor_input::Kind::Button){desktopCursor.button(event.pressed);desktopLaser.button(monitor->pointer.device(),event.button,event.pressed);}state->input(event);}
        };
        m->arranger->desktopEvent=[monitor,&desktopArbiter,&desktopLaser,&monitors](const auto &event,bool /*aimed*/){
          if(std::any_of(monitors.begin(),monitors.end(),[](const auto &m){return m->arranger && m->arranger->dragging();})){monitor->pointer.release();return;}
          if(desktopArbiter.holder()){
            // SteamVR delivers release to the picture currently under the ray,
            // which may be different from the session that pressed the button.
            if(event.eventType==vr::VREvent_MouseButtonUp){
              for(auto &owner:monitors)if(owner.get()==desktopArbiter.holder()){
                auto release=event;
                if(release.trackedDeviceIndex==vr::k_unTrackedDeviceIndexInvalid)release.trackedDeviceIndex=desktopLaser.device();
                owner->pointer.event(release,false,std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count());break;
              }
              return;
            }
            // A single pass after all surfaces update routes drag motion. The
            // original picture must not clamp the cursor back to its own edge.
            if(event.eventType==vr::VREvent_MouseMove)return;
          }
          if(!desktopArbiter.allows(monitor))return;
          auto input=event;
          auto device=monitor->pointer.held()?monitor->pointer.device():input.trackedDeviceIndex;
          if(device==vr::k_unTrackedDeviceIndexInvalid)device=desktopLaser.device();
          if(device==vr::k_unTrackedDeviceIndexInvalid)device=monitor->arranger->surfaceDevice();
          if(!monitor->arranger->controllerTracked(device))return;
          const bool press=input.eventType==vr::VREvent_MouseButtonDown;
          if(!desktopLaser.accept(device,press))return;
          const bool aimed=monitor->arranger->surfaceAimedBy(device);
          if(input.eventType==vr::VREvent_MouseMove || press){
            if(!monitor->arranger->surfacePoint(device,input.data.mouse,monitor->pointer.held()))return;
          }
          if(input.eventType==vr::VREvent_ScrollSmooth || input.eventType==vr::VREvent_ScrollDiscrete){
            vr::VREvent_t hover{};hover.eventType=vr::VREvent_MouseMove;hover.trackedDeviceIndex=device;
            if(monitor->arranger->surfacePoint(device,hover.data.mouse))monitor->pointer.event(hover,aimed,std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count());
          }
          input.trackedDeviceIndex=device;
          monitor->pointer.event(input,aimed,std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count());
        };
        overlay->SetOverlayFlag(m->handle,vr::VROverlayFlags_SendVRSmoothScrollEvents,true);
        m->apply(overlay);
        // Resolve the cached compositor interface once on the event thread before
        // render workers ask for Vulkan extensions on this same OpenVR connection.
        vr::VRCompositor();
        m->renderer=std::thread(render,std::ref(*state),overlay,m->handle,std::ref(uploader));
      } catch(const std::exception &e) {state->fail(QString::fromUtf8(e.what()));}
      catch(...) {state->fail("could not prepare this monitor");}
      monitors.push_back(std::move(m));
    }
  };
  ScreensNetworkBudget networkBudget;
  bool networkBudgetReady=true;
  screens::RateBudget ratePolicy;
  QJsonObject transportBudget;
  std::map<std::string,int> allocatedFps;
  auto report=[&] {
    const auto reportNow=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
    QString sessionError,phase; QJsonArray captureSources;
    {std::lock_guard<std::mutex> guard(session.mutex); sessionError=session.error; phase=session.phase;captureSources=session.captureSources;}
    QJsonArray screens,targets; qint64 received=0,submitted=0,dropped=0;
    QJsonArray virtualSessions;
    for(size_t i=0;i<extraCaptures.size();++i){if(extraCaptures[i]->retired)continue;auto &group=extraCaptures[i]->group;std::lock_guard<std::mutex> guard(group.mutex);
      virtualSessions.append(QJsonObject{{"slot",int(i+1)},{"phase",group.phase},{"error",group.error}});}
    bool anyWanted=false,anyReady=false,anyDragging=false;
    int width=0,height=0; QString texture="none";
    for (const auto &m:monitors) {
      if(m->state->retired)continue;
      auto r=m->state->status(config.enabled);
      const bool locked=groupLocked(m->settings.id.toStdString());
      r["fps_requested"]=m->settings.fps>0?m->settings.fps:config.fps;
      if(allocatedFps.count(m->settings.id.toStdString()))r["fps_cap"]=allocatedFps[m->settings.id.toStdString()];
      r["id"]=m->settings.id; r["visible"]=m->shown; r["shown_setting"]=m->settings.visible;
      r["locked"]=locked; r["width_m"]=m->settings.width;
      r["curvature"]=m->settings.curvature;
      r["pitch"]=m->settings.pitch;r["roll"]=m->settings.roll;
      const auto outside=controlAttachments.insets(m->settings.id,reportNow);
      r["controls"]=QJsonObject{{"left_extent",outside.left},{"right_extent",outside.right},{"top_extent",outside.top}};
      r["group_header"]=headerFor(*m).enabled;
      r["linked_below"]=QString::fromStdString(screens::neighbor(links,m->settings.id.toStdString(),-2));
      r["linked_above"]=QString::fromStdString(screens::neighbor(links,m->settings.id.toStdString(),2));
      const auto linkedGroup=screens::component(links,m->settings.id.toStdString());
      bool verticalLinked=false;float verticalBend=0;for(const auto &e:links)if(e.axis==2 && linkedGroup.count(e.first)){verticalLinked=true;verticalBend=e.bend;}
      r["vertical_linked"]=verticalLinked;r["vertical_bend"]=verticalBend;
      r["linked_left"]=QString::fromStdString(screens::neighbor(links,m->settings.id.toStdString(),-1));
      r["linked_right"]=QString::fromStdString(screens::neighbor(links,m->settings.id.toStdString(),1));
      const auto candidate=screens::nearest(linkedNodes(),links,m->settings.id.toStdString());
      r["link_candidate"]=candidate.target>=0?monitors[candidate.target]->settings.id:QString{};
      const bool aimed=m->arranger && m->arranger->aimed();
      r["input"]=QJsonObject{{"requested_mode",laser.active() && aimed?"laser":"none"},
          {"header_clicks",qint64(m->arranger?m->arranger->headerClickCount():0)},{"header_moves",qint64(m->arranger?m->arranger->headerMoveCount():0)},
          {"link_clicks",qint64(m->arranger?m->arranger->linkClickCount():0)},
          {"grip_frames",qint64(m->arranger?m->arranger->gripFrameCount():0)},
          {"aimed",aimed},{"laser_requested",laser.active() && aimed},
          {"dragging",m->arranger && m->arranger->dragging()},
          {"lock_clicks",qint64(m->arranger?m->arranger->lockClicks():0)},
          {"trigger_lock_clicks",qint64(m->arranger?m->arranger->triggerLockClicks():0)}};
      screens.append(r);
      received+=m->state->received; submitted+=m->state->submitted; dropped+=m->state->dropped;
      anyWanted=anyWanted||m->state->wanted; anyReady=anyReady||m->state->frameReady;
      if (m->arranger) anyDragging|=m->arranger->dragging();
      if (!width) {width=m->state->width; height=m->state->height; std::lock_guard<std::mutex> guard(m->state->mutex); texture=m->state->texture;}
      if (m->geometryValid && m->state->frameReady && m->state->width>0 && m->state->height>0){
        auto target=m->target();const auto group=screens::component(links,m->settings.id.toStdString());
        target["linked_above"]=r["linked_above"];target["linked_below"]=r["linked_below"];
        target["linked_left"]=QString::fromStdString(screens::neighbor(links,m->settings.id.toStdString(),-1));
        target["linked_right"]=QString::fromStdString(screens::neighbor(links,m->settings.id.toStdString(),1));
        target["dragging"]=std::any_of(monitors.begin(),monitors.end(),[&](const auto &other){return group.count(other->settings.id.toStdString()) && other->arranger && other->arranger->dragging();});targets.append(target);
      }
    }
    if(phase=="capturing" && screens.isEmpty())phase="empty";
    else if(phase=="capturing" && !anyWanted)phase="paused";
    QJsonArray screenIds;for(const auto &screen:config.screens)screenIds.append(screen.id);
    auto trackingReport=tracking;
    trackingReport["age_ms"]=qint64(reportNow-trackingAt);
    QJsonArray inputHands;for(const auto &hand:controllerInput.hands)inputHands.append(QJsonObject{{"device",int(hand.device)},{"active",hand.active},{"grip",hand.grip},{"bumper",hand.bumper},{"squeeze",hand.state.rAxis[2].x},
        {"headset_trigger_known",hand.physical.triggerKnown},{"headset_stick",hand.physical.stickKnown?QJsonValue(QJsonArray{hand.physical.stickX,hand.physical.stickY}):QJsonValue()},{"headset_known",hand.headsetKnown},{"headset_grip",hand.headsetGrip},{"rotate_click",hand.rotateClick},{"rotate_active",hand.rotateActive},{"squeeze_active",hand.squeezeActive},{"bumper_active",hand.bumperActive},
        {"trigger_pressed",bool(hand.state.ulButtonPressed&vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger))}});
    return QJsonObject{{"compositor_guard",QJsonObject{{"active",compositorGuard.active},{"changed",compositorGuard.changed},{"error",compositorGuard.error},{"floor_reflections_disabled",compositorGuard.active}}},{"screen_ids",screenIds},{"framework_request",QJsonObject{{"id",qint64(frameworkRequest)},{"screen",frameworkScreen},{"at_ms",qint64(frameworkAt)}}},{"controller_input",QJsonObject{{"clock_ms",qint64(reportNow)},{"mode",controllerInput.modern()?"actions":"legacy"},{"error",controllerInput.lastError()},{"hands",inputHands}}},{"ok",true},{"milestone","M2-physical"},{"helper_revision",27},{"pid",int(getpid())},{"tracking",trackingReport},
        {"connected",true},{"enabled",config.enabled},{"streaming",config.enabled&&!capturePaused},{"phase",phase},{"error",sessionError},
        {"wanted",anyWanted},{"frame_ready",anyReady},{"capture","pipewire-shm"},{"texture",texture},
        {"width",width},{"height",height},{"fps_cap",std::min(config.fps,sessionFps)},{"headset_refresh_cap",sessionFps},
        {"frames_received",received},{"frames_submitted",submitted},{"frames_dropped",dropped},{"screens",screens},
        {"capture_sources",captureSources},
        {"virtual_sessions",virtualSessions},{"virtual_count",config.virtualCount},
        {"selection_pending",config.selectionRevision!=selectionRevision},
        {"rate_budget",QJsonObject{{"stream_limit_mbps",networkBudget.limit()},{"network_guard_ready",networkBudgetReady},{"primary",config.primaryScreen},{"pixel_budget_mpps",config.pixelBudget},{"secondary_fps_cap",ratePolicy.measured?(ratePolicy.degraded?10:config.secondaryFps):15},{"transport",transportBudget}}},
        {"features",QJsonObject{{"framework_feedback",true},{"workspace_visibility",true},{"monitor_budget",true},{"per_monitor_fps",true},{"max_monitor_fps",144},{"headset_grip",true},{"headset_pointer",true},{"headset_occlusion",true},{"resolution",true},{"external_controls",true},{"stream_pause",true},{"monitor_linking",true},{"vertical_linking",true},{"chrome_theme",true},{"chrome_palette",true},{"quick_hide",true},{"monitor_remove",true},{"multi_monitor",true},{"per_monitor_controls",true},{"scaling",true},{"placement_lock",true},{"portal_virtual_capture",true},{"curvature",true},{"grab_handles",true},{"bend_handles",true},{"multiple_virtual",true},{"shared_vulkan_device",true},{"ray_pointer",true},{"orientation",true},{"persistent_visibility",true},{"center_view",true},{"bottom_controls",true}}},
        {"placement",QJsonObject{{"playspace_checked",!spacePending},{"carried",placementCarries}}},
        {"input",QJsonObject{{"controller_arrangement",true},{"arrange_enabled",config.arrange},
            {"requested_mode",laser.active()?"laser":"none"},{"laser_requested",laser.active()},{"dragging",anyDragging},
            {"laser_mode_changes",qint64(laser.modeChanges())},{"laser_flag_failures",qint64(laser.flagFailures())},
            {"desktop_keyboard",std::any_of(monitors.begin(),monitors.end(),[](const auto &m){return m->state->keyboardReady.load();})},{"laser_device",int(desktopLaser.device())},{"joystick_scrolling",true},{"desktop_control",std::any_of(monitors.begin(),monitors.end(),[](const auto &m){return m->state->inputReady.load();})}}},
        {"docking",QJsonObject{{"schema_version",1},{"coordinate_space","steamvr.pc.standing"},
            {"runtime_session_id",runtimeSession},{"space_revision",spaceRevision},{"sample_id",++sequence},{"targets",targets}}}};
  };
  QObject::connect(&server,&QLocalServer::newConnection,[&]{
    while (auto *client=server.nextPendingConnection()) {
      auto *expiry=new QTimer(client); expiry->setSingleShot(true); expiry->start(2000);
      QObject::connect(expiry,&QTimer::timeout,client,&QLocalSocket::abort);
      QObject::connect(client,&QLocalSocket::disconnected,client,&QObject::deleteLater); client->setReadBufferSize(4096);
      QObject::connect(client,&QLocalSocket::readyRead,[&,client]{
        if (!client->canReadLine()) {if(client->bytesAvailable()>=4096)client->abort();return;}
        std::lock_guard<std::mutex> vrGuard(vrLock);
        const auto doc=QJsonDocument::fromJson(client->readLine(4097));
        QJsonObject reply;
        const auto request=doc.object();const auto action=request.value("action").toString();
        if(doc.isObject() && action=="attachments"){
          try{controlAttachments.update(request,runtimeSession,spaceRevision,std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count());reply=report();}
          catch(const std::exception &e){reply={{"ok",false},{"error",QString::fromUtf8(e.what())}};}
        }else if(doc.isObject() && (action=="pause" || action=="resume")){
          if(action=="resume" && !compositorGuard.apply(vr::VRSettings())){reply={{"ok",false},{"error","SteamVR floor-reflection crash protection failed"}};}
          else {
          capturePaused=action=="pause";
          if(capturePaused){for(auto &m:monitors){m->state->wanted=false;m->pointer.release();if(m->arranger)m->arranger->cancel();}laser.release();}
          reply=report();}
        }else if(doc.isObject() && action=="remove"){
          try{const auto id=request.value("screen").toString();
            if(!request.value("confirm").isBool() || !request.value("confirm").toBool())throw std::runtime_error("Confirm monitor removal first");
            const auto found=std::find_if(monitors.begin(),monitors.end(),[&](const auto &m){return !m->state->retired && m->settings.id==id;});
            if(found==monitors.end())throw std::runtime_error("Monitor is unavailable");
            removeMonitor(**found);reply=report();
          }catch(const std::exception &e){reply={{"ok",false},{"error",QString::fromUtf8(e.what())}};}
        }else if(doc.isObject() && action=="keyboard"){
          try{const auto text=request.value("text").toString(),key=request.value("key").toString();
            auto target=std::find_if(monitors.begin(),monitors.end(),[](const auto &m){return m->state->keyboardReady.load();});
            if(target==monitors.end())throw std::runtime_error("Approve desktop keyboard access in the sharing dialog");
            QList<uint> symbols;const QMap<QString,uint> special{{"Backspace",0xff08},{"Tab",0xff09},{"Enter",0xff0d},{"Escape",0xff1b},{"Left",0xff51},{"Up",0xff52},{"Right",0xff53},{"Down",0xff54}};
            if(!key.isEmpty()){if(!special.contains(key))throw std::runtime_error("Unsupported desktop key");symbols.append(special[key]);}
            else {if(text.isEmpty() || text.size()>32)throw std::runtime_error("Invalid desktop text");for(auto code:text.toUcs4()){
              uint symbol=code==8?0xff08:code==9?0xff09:(code==10 || code==13)?0xff0d:code==27?0xff1b:code<256?code:0x01000000|code;symbols.append(symbol);}}
            for(uint symbol:symbols){(*target)->state->input({monitor_input::Kind::Key,0,0,int(symbol),true});(*target)->state->input({monitor_input::Kind::Key,0,0,int(symbol),false});}reply={{"ok",true}};
          }catch(const std::exception &e){reply={{"ok",false},{"error",QString::fromUtf8(e.what())}};}
        }else if(doc.isObject() && action=="center_view"){
          // Bring the arrangement in front of the wearer, as after a playspace change.
          try{const auto head=headNow();if(!head)throw std::runtime_error("Put the headset on to bring the monitors in front of you");
            const auto reference=referenceLayout(config);if(!reference)throw std::runtime_error("There are no monitors to bring into view");
            carryAll(screens::facing(*reference),*head);
            if(spacePending){if(const auto current=spaceNow()){spacePending=false;writeSpace({*current,*head});}}else rememberViewer(*head);
            reply=report();
          }catch(const std::exception &e){reply={{"ok",false},{"error",QString::fromUtf8(e.what())}};}
        }else if(doc.isObject() && action=="vertical_curve"){
          try{const auto id=request.value("screen").toString().toStdString();const double value=request.value("value").toDouble(NAN);
            const auto group=screens::component(links,id);auto next=links;bool found=false;
            auto oldNodes=linkedNodes();screens::Matrix center;if(!screens::reflow(oldNodes,links,id,nullptr,&center))throw std::runtime_error("The monitor stack cannot be centered");
            if(!std::isfinite(value) || value<0 || value>60)throw std::runtime_error("Vertical bend must be between 0 and 60 degrees");
            for(auto &e:next)if(e.axis==2 && group.count(e.first)){e.bend=value;found=true;}
            if(!found)throw std::runtime_error("Link a monitor above or below before bending rows");
            auto nodes=linkedNodes();if(!screens::reflow(nodes,next,id,&center))throw std::runtime_error("This bend exceeds the placement limits");
            writeLinks(next);links=next;const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();applyLinked(nodes,now);
            for(auto &m:monitors)if(m->dirty)persist(*m);
            reply=report();
          }catch(const std::exception &e){reply={{"ok",false},{"error",QString::fromUtf8(e.what())}};}
        }else if(doc.isObject() && action=="resolution"){
          try{const auto id=request.value("screen").toString();const auto size=request.value("size").toArray();
            auto found=std::find_if(monitors.begin(),monitors.end(),[&](const auto &m){return m->settings.id==id;});
            if(found==monitors.end() || (*found)->state->kind!="virtual" || size.size()!=2)throw std::runtime_error("Virtual monitor is unavailable");
            const int w=size[0].toInt(),h=size[1].toInt();
            if(w<640 || h<480 || w>int(screens::maxWidth) || h>int(screens::maxHeight) || uint64_t(w)*h>screens::maxPixels)throw std::runtime_error("Unsupported monitor dimensions");
            QFile saved(stateDir()+"/screens_resolutions.json");QJsonObject modes;
            if(QFileInfo(saved).isSymLink())throw std::runtime_error("Invalid saved resolutions");
            if(saved.open(QIODevice::ReadOnly)){if(saved.size()>16384)throw std::runtime_error("Invalid saved resolutions");modes=QJsonDocument::fromJson(saved.readAll()).object();saved.close();}
            modes[(*found)->state->sourceId]=QJsonArray{w,h};QSaveFile output(saved.fileName());const auto bytes=QJsonDocument(modes).toJson();
            if(!output.open(QIODevice::WriteOnly) || !output.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner) || output.write(bytes)!=bytes.size() || !output.commit())throw std::runtime_error("Could not save monitor resolution");
            (*found)->pointer.release();(*found)->state->requestedHeight=h;(*found)->state->requestedWidth=w;reply=report();
          }catch(const std::exception &e){reply={{"ok",false},{"error",QString::fromUtf8(e.what())}};}
        }else if(doc.isObject() && (action=="link" || action=="unlink")){
          try{const auto id=request.value("screen").toString();
            const auto found=std::find_if(monitors.begin(),monitors.end(),[&](const auto &m){return m->settings.id==id;});
            if(found==monitors.end())throw std::runtime_error("Monitor is unavailable");
            linkAction(**found,action=="unlink",std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count());reply=report();
          }catch(const std::exception &e){reply={{"ok",false},{"error",QString::fromUtf8(e.what())}};}
        }else if (!doc.isObject() || action!="status")
          reply={{"ok",false},{"error","only status is supported; use screensctl for validated settings"}};
        else reply=report();
        client->write(QJsonDocument(reply).toJson(QJsonDocument::Compact)+'\n'); client->disconnectFromServer();
      });
    }
  });
  auto allocateMonitorRates=[&](){
    std::vector<screens::RateRequest> requests;
    for(const auto &m:monitors){if(m->state->retired)continue;const auto &st=*m->state;
      requests.push_back({m->settings.id.toStdString(),uint32_t(st.width>0?st.width.load():st.preferredWidth),uint32_t(st.height>0?st.height.load():st.preferredHeight),
        m->settings.fps>0?m->settings.fps:config.fps,config.visible && m->settings.visible});}
    ratePolicy.primary=config.primaryScreen.toStdString();ratePolicy.megapixels=config.pixelBudget;ratePolicy.secondary=config.secondaryFps;
    const auto rates=screens::allocateRates(requests,ratePolicy,sessionFps);allocatedFps.clear();
    for(size_t i=0;i<requests.size();++i)allocatedFps[requests[i].id]=rates[i];
  };
  QTimer poll;
  QObject::connect(&poll,&QTimer::timeout,[&]{
    std::lock_guard<std::mutex> vrGuard(vrLock);
    try {
      vr::VREvent_t event{};
      while (system->PollNextEvent(&event,sizeof(event))) {
        if (event.eventType==vr::VREvent_Quit) {
          for (auto &m:monitors) {
            m->pointer.release();
            if(m->arranger)m->arranger->cancel();
            try {if(m->dirty)persist(*m);}catch(...){} // A failed input release must not lose the placement.
          }
          // Controllers back, then everything hidden, before acknowledging. OpenVR errors here
          // (an overlay already gone) never stop the acknowledgement.
          laser.release();
          for(auto &m:monitors){releaseInput(m->handle);for(auto h:m->chrome.handles)releaseInput(h);}
          releaseInput(placeholder);
          for(auto &m:monitors){m->chrome.hide(overlay);if(m->handle)overlay->HideOverlay(m->handle);}
          networkBudget.restore(vr::VRSettings());
          system->AcknowledgeQuit_Exiting(); session.quit=true;
          for(auto &extra:extraCaptures)extra->group.quit=true;
          for(auto &state:allStreams()){state->wanted=false;state->cv.notify_all();}
          app.quit();return;
        }
        if (event.eventType==vr::VREvent_StandingZeroPoseReset || event.eventType==vr::VREvent_SeatedZeroPoseReset ||
            event.eventType==vr::VREvent_ChaperoneUniverseHasChanged || event.eventType==vr::VREvent_ChaperoneRoomSetupCommitted) {
          ++spaceRevision;spacePending=true;controlAttachments.clear();for(auto &m:monitors){m->pointer.release();if(m->arranger)m->arranger->cancel();}
        }
      }
      const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
      desktopCursor.poll(now);
      controllerInput.update(system,&controlAttachments.grip,now);
      if(config.enabled){checkSpace();addVirtuals();adopt();}
      allocateMonitorRates();
      // Dashboard visibility includes passthrough and streamed Frame UI. Visible
      // monitors remain interactive; the aim/dwell gate still owns laser focus.
      const bool dashboardVisible=overlay->IsDashboardVisible();
      if(now-trackingAt>=(capturePaused?100:20)){tracking=monitorTracking(system,runtimeSession,spaceRevision);trackingAt=now;}
      auto primary=overlay->GetPrimaryDashboardDevice();bool primaryTracked=false;
      for(int i=0;i<2;++i)if(controllerInput.hands[i].device==primary && tracking.contains(i?"right":"left"))primaryTracked=true;
      desktopLaser.primary(primaryTracked?primary:vr::k_unTrackedDeviceIndexInvalid);
      bool ownerTracked=false;for(int i=0;i<2;++i)if(controllerInput.hands[i].device==desktopLaser.device() && tracking.contains(i?"right":"left"))ownerTracked=true;
      if(!ownerTracked)desktopLaser.lost(desktopLaser.device());
      std::vector<vr::VROverlayHandle_t> surfaces; bool anyAimed=false,anyBusy=false;
      for(auto &m:monitors) {
        if(m->state->retired)continue;
        auto &state=*m->state;
        if(desktopCursor.hardwareActive())m->pointer.release();
        try {
          bool healthy; {std::lock_guard<std::mutex> guard(state.mutex);healthy=state.error.isEmpty();}
          const int rate=allocatedFps.count(m->settings.id.toStdString())?allocatedFps[m->settings.id.toStdString()]:effectiveFps(config,m->settings,sessionFps);
          const bool wanted=rate>0 && config.enabled && !capturePaused && config.visible && m->settings.visible && !pauseRequested && healthy;
          state.wanted=wanted; state.fps=std::max(1,rate);
          const bool visible=wanted && state.frameReady && m->geometryValid && (m->settings.pinned.value_or(config.pinned) || dashboardVisible);
          if(m->handle && (visible!=m->shown || (visible && !overlay->IsOverlayVisible(m->handle)))) {
            const auto rc=visible?overlay->ShowOverlay(m->handle):overlay->HideOverlay(m->handle);
            if(rc!=vr::VROverlayError_None)throw std::runtime_error("monitor visibility update failed");
            m->shown=visible;
          }
          if(m->arranger) {
            m->arranger->controlInsets(controlAttachments.insets(m->settings.id,now));
            m->arranger->controlHeader(headerFor(*m));
            screens::Layout layout{m->settings.x,m->settings.y,m->settings.z,m->settings.yaw,m->settings.width,m->settings.curvature,m->settings.pitch,m->settings.roll};
            const auto id=m->settings.id.toStdString();const auto group=screens::component(links,id);
            const bool locked=groupLocked(id);
            const bool leftLinked=!screens::neighbor(links,id,-1).empty(),rightLinked=!screens::neighbor(links,id,1).empty();
            m->arranger->settings(locked,state.width>0 ? float(state.height.load())/state.width.load() : 0.5625f,m->settings.curvature,leftLinked,rightLinked);
            const bool eligible=visible;
            std::vector<float> snapWidths;
            const float aspect=state.width>0?float(state.height.load())/state.width.load():0.5625f;
            for(const auto &other:monitors)if(other.get()!=m.get() && other->shown && other->state->width>0) {
              const auto &b=other->settings;
              const screens::Layout neighbor{b.x,b.y,b.z,b.yaw,b.width,b.curvature,b.pitch,b.roll};
              const float ratio=float(other->state->height.load())/other->state->width.load();
              if(screens::adjacent(layout,aspect,neighbor,ratio))snapWidths.push_back(b.width*ratio/aspect);
            }
            m->arranger->resizeTargets(snapWidths);
            {std::lock_guard<std::mutex> guard(state.mutex);m->pointer.geometry(state.logicalWidth>0?state.logicalWidth:state.width.load(),state.logicalHeight>0?state.logicalHeight:state.height.load());}
            const bool moving=m->arranger->moving();
            if(m->arranger->update(eligible,layout,now)) {
              auto nodes=linkedNodes();const int driven=screens::index(nodes,id);const float scale=layout.width/m->settings.width;
              // A bend changes only the curvature: bend around the group's middle, not the held end.
              if(onlyCurvature(nodes[driven].layout,layout)){if(screens::recurve(nodes,links,id,layout.curvature))applyLinked(nodes,now);}
              else {
                for(auto &node:nodes)if(group.count(node.id) && node.id!=id)node.layout.width*=scale;
                nodes[driven].layout=layout;
                const bool widthsValid=std::all_of(nodes.begin(),nodes.end(),[](const auto &n){return n.layout.width>=0.3f && n.layout.width<=8;});
                if(widthsValid && screens::reflow(nodes,links,id))applyLinked(nodes,now);
              }
            }
            if(moving && m->arranger->released()){auto nodes=linkedNodes();if(screens::snapEdges(nodes,links,id))applyLinked(nodes,now);}
            if(m->arranger->released() && !spacePending)if(const auto head=headNow()){
              try{rememberViewer(*head);}catch(const std::exception &e){std::fprintf(stderr,"Monitor playspace: %s\n",e.what());}}
            if(m->dirty && !m->arranger->dragging() && (m->arranger->released() || !eligible || now-m->lastChange>250))persist(*m);
            if(m->arranger->takeAddRequest() && allStreams().size()<kMaxActiveScreens){auto fresh=readConfig();int current=0;for(const auto &state:allStreams())if(state->kind=="virtual")++current;fresh.virtualCount=std::min(8,std::max(fresh.virtualCount,current)+1);writeConfig(fresh);config=fresh;}
            if(m->arranger->takeRemoveRequest()){removeMonitor(*m);continue;}
            if(m->arranger->takeFrameworkRequest()){frameworkScreen=m->settings.id;frameworkAt=now;++frameworkRequest;}
            if(m->arranger->takeLockRequest()) {
              if(m->dirty)persist(*m);
              auto fresh=readConfig();
              if(locked && !fresh.arrange){for(auto &screen:fresh.screens)screen.locked=true;fresh.arrange=true;}
              for(auto &screen:fresh.screens)if(group.count(screen.id.toStdString())){screen.locked=!locked;if(screen.id==m->settings.id)m->settings=screen;}
              writeConfig(fresh);config=fresh;
              for(auto &other:monitors)for(const auto &screen:fresh.screens)if(screen.id==other->settings.id) {
                auto next=screen;if(other->dirty)copyGeometry(next,other->settings);
                other->settings=next;
                if(other->arranger && other->arranger->dragging() && (!fresh.arrange || next.locked))other->arranger->cancel();
              }
            }
            if(m->arranger->takeHideRequest()){
              auto fresh=readConfig();for(auto &s:fresh.screens)if(group.count(s.id.toStdString()))s.visible=false;
              writeConfig(fresh);config=fresh;
              for(auto &other:monitors)if(group.count(other->settings.id.toStdString())){other->settings.visible=false;other->state->wanted=false;other->pointer.release();}
            }
            if(m->arranger->takeLinkRequest() && (group.size()>1||screens::nearest(linkedNodes(),links,id).target>=0)){try{linkAction(*m,group.size()>1,now,true);}catch(const std::exception &e){std::fprintf(stderr,"Monitor link: %s\n",e.what());}}
          }
          const auto controlHeader=headerFor(*m);monitor_controls::Header<vr::HmdMatrix34_t> chromeHeader;
          std::memcpy(chromeHeader.pose.m,controlHeader.pose.m,sizeof(chromeHeader.pose.m));
          chromeHeader.width=controlHeader.width;chromeHeader.height=controlHeader.height;chromeHeader.curvature=controlHeader.curvature;chromeHeader.enabled=controlHeader.enabled;
          m->chrome.update(overlay,m->pose,m->settings.width,
              state.width>0 ? m->settings.width*state.height.load()/state.width.load() : m->settings.width*0.5625f,
              m->settings.curvature,visible,groupLocked(m->settings.id.toStdString()),m->arranger ? m->arranger->highlighted() : -1,
              !screens::neighbor(links,m->settings.id.toStdString(),-1).empty(),!screens::neighbor(links,m->settings.id.toStdString(),1).empty(),
              screens::component(links,m->settings.id.toStdString()).size()>1,controlAttachments.insets(m->settings.id,now),&chromeHeader,m->arranger && m->arranger->removeArmed(now),
              !controlAttachments.openPanel(now).isEmpty() && screens::component(links,controlAttachments.openPanel(now).toStdString()).count(m->settings.id.toStdString()));
          if(visible && m->arranger) {
            surfaces.push_back(m->handle);
          for(int i=0;i<7;++i)if(ScreensChrome::inputSurface(i) && m->chrome.visible(i))surfaces.push_back(m->chrome.handles[i]);
            anyAimed|=m->arranger->aimed(); anyBusy|=m->arranger->busy();
          }
        } catch(const std::exception &e) {
          try{if(m->arranger)m->arranger->cancel();}catch(...){}
          m->chrome.hide(overlay);
          state.fail(QString::fromUtf8(e.what()));
        } catch(...) {
          try{if(m->arranger)m->arranger->cancel();}catch(...){}
          m->chrome.hide(overlay);
          state.fail("monitor update failed; connection retained");
        }
      }
      const bool desktopBusy=std::any_of(monitors.begin(),monitors.end(),[](const auto &m){return m->arranger && m->arranger->dragging();});
      auto active=desktopLaser.device();
      if(active==vr::k_unTrackedDeviceIndexInvalid)for(auto &m:monitors)if(m->shown && m->arranger && m->arranger->surfaceAimed()){
        const auto candidate=m->arranger->surfaceDevice();if(desktopLaser.accept(candidate)){active=candidate;break;}
      }
      // Keep the button in its original session, including release on tracking
      // loss or hide. Only the held controller may move the cursor across screens.
      Monitor *owner=nullptr;
      for(auto &m:monitors)if(m->arranger){
        const bool eligible=m->shown && m->state->inputReady && !desktopBusy;
        const bool aimed=m->arranger->surfaceAimedBy(active);
        m->pointer.update(eligible && desktopArbiter.allows(m.get()) &&
            (!m->pointer.held() || m->arranger->controllerTracked(m->pointer.device())),
            aimed && laser.active() && desktopArbiter.allows(m.get()),now,system,active);
        if(m->pointer.held())owner=m.get();
      }
      if(owner)active=owner->pointer.device();
      Monitor *target=nullptr;float nearest=8;
      if(!desktopBusy && laser.active())for(auto &m:monitors)if(m->shown && m->state->inputReady && m->arranger){
        const float distance=m->arranger->surfaceDistance(active);
        if(distance>0 && distance<nearest){nearest=distance;target=m.get();}
      }
      if(!target && owner && laser.active())target=owner; // Clamp only across a gap with no other picture hit.
      if(target!=desktopMotionTarget){if(target)target->pointer.forgetPoint();desktopMotionTarget=target;}
      if(owner)desktopArbiter.routeMotion(owner,target);
      if(target){
        vr::VREvent_t motion{};motion.eventType=vr::VREvent_MouseMove;motion.trackedDeviceIndex=active;
        if(target->arranger->surfacePoint(active,motion.data.mouse,target==owner))target->pointer.event(motion,true,now);
      }
      laser.update(surfaces,anyAimed,anyBusy || owner,now);
    } catch(...) {laser.release();failAll("Screens event processing failed; connection retained");}
  });
  QTimer settings;
  QObject::connect(&settings,&QTimer::timeout,[&]{
    std::lock_guard<std::mutex> vrGuard(vrLock);
    try {
      Config fresh=readConfig();
      const float currentRefresh=system->GetFloatTrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd,vr::Prop_DisplayFrequency_Float);
      if(std::isfinite(currentRefresh) && currentRefresh>=1)sessionFps=std::clamp(int(currentRefresh),1,144);
      QFile info(stateDir()+"/screens_transport.json");transportBudget={};
      if(!QFileInfo(info).isSymLink() && info.open(QIODevice::ReadOnly) && info.size()<=8192){transportBudget=QJsonDocument::fromJson(info.readAll()).object();}
      const double stamp=transportBudget.value("sampled_at").toDouble(),now=QDateTime::currentMSecsSinceEpoch()/1000.;
      const bool freshTransport=stamp>0 && now>=stamp && now-stamp<=15;
      ratePolicy.measured=freshTransport && transportBudget.value("measured").toBool();
      ratePolicy.degraded=freshTransport && transportBudget.value("degraded").toBool();
      const float safeMbps=float(transportBudget.value("usable_mbps").toDouble());
      const bool protecting=fresh.enabled && fresh.visible && !capturePaused && freshTransport && transportBudget.value("active_links").toInt()>0 && std::any_of(monitors.begin(),monitors.end(),[&](const auto &m){return !m->state->retired && std::any_of(fresh.screens.begin(),fresh.screens.end(),[&](const auto &v){return v.id==m->settings.id && v.visible;});});
      networkBudgetReady=ratePolicy.measured?networkBudget.apply(vr::VRSettings(),safeMbps*(ratePolicy.degraded?.7f:1.f),protecting):networkBudget.automatic(vr::VRSettings(),protecting);
      if(!networkBudgetReady)ratePolicy.degraded=true;
      theme.read();
      const auto beforeNodes=linkedNodes();std::string changedId;
      for(auto &m:monitors) {
        if(m->state->retired)continue;
        const auto found=std::find_if(fresh.screens.begin(),fresh.screens.end(),[&](const auto &v){return v.id==m->settings.id;});
        if(found==fresh.screens.end()){m->state->fail("saved monitor settings unavailable");continue;}
        ScreenConfig next=*found;
        if(m->dirty)copyGeometry(next,m->settings);
        else if(next.width!=m->settings.width || next.curvature!=m->settings.curvature || next.x!=m->settings.x || next.y!=m->settings.y || next.z!=m->settings.z || next.yaw!=m->settings.yaw || next.pitch!=m->settings.pitch || next.roll!=m->settings.roll)changedId=next.id.toStdString();
        m->settings=next;
        m->chrome.setTheme(theme.rest,theme.active,theme.blue);
        try{m->apply(overlay);}catch(const std::exception &e){m->state->fail(QString::fromUtf8(e.what()));}
      }
      config=fresh;
      if(!changedId.empty()){
        auto nodes=linkedNodes();const int current=screens::index(nodes,changedId),previous=screens::index(beforeNodes,changedId);
        const auto group=screens::component(links,changedId);
        if(current>=0 && previous>=0 && group.size()>1 && onlyCurvature(beforeNodes[previous].layout,nodes[current].layout)){
          // The Curvature setting bends a linked group around its middle, as the bend handles do.
          auto bent=beforeNodes;
          if(screens::recurve(bent,links,changedId,nodes[current].layout.curvature)){
            const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
            applyLinked(bent,now);for(auto &m:monitors)if(m->dirty)persist(*m);
          }
        }else if(current>=0 && previous>=0 && group.size()>1){
          const float scale=nodes[current].layout.width/beforeNodes[previous].layout.width;
          for(auto &n:nodes)if(n.id!=changedId && group.count(n.id))n.layout.width*=scale;
          if(std::all_of(nodes.begin(),nodes.end(),[](const auto &n){return n.layout.width>=0.3f && n.layout.width<=8;}) && screens::reflow(nodes,links,changedId)){
            const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
            applyLinked(nodes,now);for(auto &m:monitors)if(m->dirty)persist(*m);
          }
        }
      }
    }catch(...){failAll("invalid settings; monitors hidden, connection retained");}
  });
  settings.start(500);poll.start(20);app.exec();
  networkBudget.restore(vr::VRSettings());
  session.quit=true;for(auto &extra:extraCaptures)extra->group.quit=true;
  for(auto &state:allStreams())state->cv.notify_all();
  if(captureThread.joinable())captureThread.join();
  for(auto &extra:extraCaptures)if(extra->worker.joinable())extra->worker.join();
  for(auto &m:monitors)if(m->renderer.joinable())m->renderer.join();
  // Overlays first, then OpenVR, and only then the Vulkan devices their images live on.
  laser.release();
  for(auto &m:monitors){m->chrome.destroy(overlay);if(m->handle){overlay->ClearOverlayTexture(m->handle);overlay->DestroyOverlay(m->handle);}}
  if(placeholder)overlay->DestroyOverlay(placeholder);
  vr::VR_Shutdown();
  uploader.release();
  capture.reset();return 0;
}

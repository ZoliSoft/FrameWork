#pragma once
// Linux capture: one xdg-desktop-portal ScreenCast (or RemoteDesktop) session, PipeWire SHM
// frames, portal or EIS input. The Windows counterpart is screens_capture_windows.hpp.
#include "screens_session.hpp"
#include "screens_config.hpp"
#include "screens_frame.hpp"
#include "screens_source.hpp"
#include "screens_state.hpp"
#include "screens_eis.hpp"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <gio/gio.h>
#include <gio/gunixfdlist.h>
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#if __has_include(<spa/param/buffers.h>)
#include <spa/param/buffers.h>
#else
#include <spa/param/param.h>
#endif
#include <functional>
#include <mutex>
#include <thread>
#include <unistd.h>

// A virtual monitor's desktop output lives exactly as long as its portal session. SteamVR's
// compositor (SDL3 on X11) exits with BadRROutput when an output disappears while a RandR change
// for it still waits in its event queue, which takes the whole PC stream down. So while SteamVR
// runs, a virtual monitor that is removed (or whose capture ends) keeps its session and output,
// unseen; the helper closes them all when it exits with SteamVR (finish()).
class PortalParking {
 public:
  static PortalParking &get(){static PortalParking parking;return parking;}
  bool holding(){std::lock_guard<std::mutex> guard(mutex);return !finished;}
  // `release` ends what was parked; it runs at finish(), or now when SteamVR is already closing.
  void park(std::function<void()> release){
    {std::lock_guard<std::mutex> guard(mutex);if(!finished){held.push_back(std::move(release));return;}}
    release();
  }
  void finish(){
    std::vector<std::function<void()>> items;
    {std::lock_guard<std::mutex> guard(mutex);finished=true;items.swap(held);}
    for(auto &release:items)release();
  }
  static void closeSession(GDBusConnection *bus,const std::string &session){
    GError *error=nullptr;
    auto *value=g_dbus_connection_call_sync(bus,"org.freedesktop.portal.Desktop",session.c_str(),
        "org.freedesktop.portal.Session","Close",nullptr,nullptr,G_DBUS_CALL_FLAGS_NONE,500,nullptr,&error);
    if(value)g_variant_unref(value);
    if(error)g_error_free(error);
  }
 private:
  std::mutex mutex;bool finished=false;
  std::vector<std::function<void()>> held;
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
  bool holdsVirtual = !virtualSlot.isEmpty();  // the session owns a virtual output (PortalParking)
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
    Clock::time_point lastFrame{}, nextFrame{};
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
      if(source.type==4)holdsVirtual=true;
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
          // A removed virtual monitor's stream only pauses: its output must outlive SteamVR's
          // compositor (PortalParking).
          if(node.stream && node.s.kind=="virtual"){if(node.active){pw_thread_loop_lock(loop);pw_stream_set_active(node.stream,false);pw_thread_loop_unlock(loop);node.active=false;}}
          else if(node.stream){pw_thread_loop_lock(loop);spa_hook_remove(&node.listener);pw_stream_destroy(node.stream);node.stream=nullptr;pw_thread_loop_unlock(loop);}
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
            SPA_FORMAT_VIDEO_maxFramerate,SPA_POD_CHOICE_RANGE_Fraction(&rate,&minimum,&rate)))};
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
      // Paced on a schedule, not on the gap since the last frame: frames arrive with jitter, and
      // "a whole interval since the last one" dropped every early frame (120 FPS from a 120 Hz
      // display came out near 70).
      const auto interval = std::chrono::microseconds(1000000 / std::max(1, c.s.fps.load()));
      if (c.s.wanted && !c.s.quit && !c.s.retired && now + interval / 4 >= c.nextFrame) {
        c.nextFrame = std::max(c.nextFrame, now - interval) + interval;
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
        SPA_FORMAT_VIDEO_maxFramerate,SPA_POD_CHOICE_RANGE_Fraction(&rate,&minRate,&rate)))};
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
    if (bus && closedSubscription) { g_dbus_connection_signal_unsubscribe(bus, closedSubscription); closedSubscription = 0; }
    if (holdsVirtual && bus && !session.empty() && PortalParking::get().holding()) park();
    if (loopStarted) { pw_thread_loop_stop(loop); loopStarted = false; }
    for (auto &node:nodes) if (node->stream) { spa_hook_remove(&node->listener); pw_stream_destroy(node->stream); node->stream=nullptr; }
    if (core) { spa_hook_remove(&coreListener); pw_core_disconnect(core); core = nullptr; }
    if (pwContext) { pw_context_destroy(pwContext); pwContext = nullptr; }
    if (loop) { pw_thread_loop_destroy(loop); loop = nullptr; }
    if (bus && !session.empty()) { PortalParking::closeSession(bus, session); session.clear(); }
    if (bus) { g_object_unref(bus); bus = nullptr; }
    if (context) { g_main_context_pop_thread_default(context); g_main_context_unref(context); context = nullptr; }
  }
  // While SteamVR runs, a capture that owns a virtual output hands its portal session (with the
  // connection the portal ties it to) and its paused PipeWire streams to PortalParking, so neither
  // the session nor its consumer goes away and the output stays. Ended at finish(), in close()'s order.
  void park() noexcept {
    struct Parked {
      GDBusConnection *bus=nullptr;std::string session;pw_thread_loop *loop=nullptr;pw_context *pwContext=nullptr;
      pw_core *core=nullptr;bool loopStarted=false;std::vector<std::unique_ptr<Node>> nodes;
    };
    auto parked=std::make_shared<Parked>();
    if (loop && loopStarted) {
      pw_thread_loop_lock(loop);
      if (core) spa_hook_remove(&coreListener);  // its callback points at this Capture
      for (auto &node:nodes) if (node->stream && node->active) { pw_stream_set_active(node->stream, false); node->active = false; }
      pw_thread_loop_unlock(loop);
    } else if (core) spa_hook_remove(&coreListener);
    parked->bus=bus;bus=nullptr;parked->session=session;session.clear();
    parked->loop=loop;loop=nullptr;parked->pwContext=pwContext;pwContext=nullptr;parked->core=core;core=nullptr;
    parked->loopStarted=loopStarted;loopStarted=false;parked->nodes=std::move(nodes);nodes.clear();
    PortalParking::get().park([parked] {
      auto &p=*parked;
      if (p.loopStarted) pw_thread_loop_stop(p.loop);
      for (auto &node:p.nodes) if (node->stream) { spa_hook_remove(&node->listener); pw_stream_destroy(node->stream); node->stream=nullptr; }
      if (p.core) pw_core_disconnect(p.core);
      if (p.pwContext) pw_context_destroy(p.pwContext);
      if (p.loop) pw_thread_loop_destroy(p.loop);
      PortalParking::closeSession(p.bus, p.session);
      g_object_unref(p.bus);
      p.nodes.clear();
    });
  }
};

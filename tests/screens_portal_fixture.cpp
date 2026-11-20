// Isolated session-bus portal fixture: verifies monitor-only options, then cancels
// SelectSources. No real desktop portal or PipeWire server is contacted.
#include <gio/gio.h>
#include <gio/gunixfdlist.h>
#include <sys/socket.h>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <map>

static GDBusNodeInfo *info=nullptr;
static int sessionNumber=0;
static std::map<std::string,uint32_t> selectedTypes;

static void record(const std::string &text) {
  FILE *file = std::fopen(std::getenv("FRAMEWORK_TEST_PORTAL_LOG"), "a");
  if (file) { std::fprintf(file, "%s\n", text.c_str()); std::fclose(file); }
}
static std::map<std::string,bool> remoteSessions;
static void method(GDBusConnection *bus, const gchar *sender, const gchar *objectPath, const gchar *interface,
                   const gchar *name, GVariant *params, GDBusMethodInvocation *invocation, gpointer) {
  GVariant *options = nullptr;
  const char *session = nullptr;
  if(std::string(name)=="Register"){
    const char *app=nullptr;g_variant_get(params,"(&s@a{sv})",&app,&options);
    record(std::string("Register ")+app+" sender="+sender);g_variant_unref(options);
    g_dbus_method_invocation_return_value(invocation,nullptr);return;
  }
  if (std::string(name) == "Close") {
    if(std::getenv("FRAMEWORK_TEST_REMOVE_REUSE"))record(std::string("Close ")+objectPath);
    g_dbus_method_invocation_return_value(invocation, nullptr); return;
  }
  if(std::string(name).rfind("Notify",0)==0) {
    record(std::string(name));g_dbus_method_invocation_return_value(invocation,nullptr);return;
  }
  if (std::string(name) == "OpenPipeWireRemote") {
    int pair[2]; if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) std::abort();
    auto *fds = g_unix_fd_list_new();
    int index = g_unix_fd_list_append(fds, pair[0], nullptr);
    g_dbus_method_invocation_return_value_with_unix_fd_list(invocation, g_variant_new("(h)", index), fds);
    g_object_unref(fds); close(pair[0]); // peer stays open for the fixture lifetime
    return;
  }
  const bool create = std::string(name) == "CreateSession";
  if (create) g_variant_get(params, "(@a{sv})", &options);
  else if (std::string(name) == "Start") {
    const char *parent = nullptr;
    g_variant_get(params, "(&o&s@a{sv})", &session, &parent, &options);
  }
  else g_variant_get(params, "(&o@a{sv})", &session, &options);
  const char *token = nullptr;
  g_variant_lookup(options, "handle_token", "&s", &token);
  if (!token) { g_dbus_method_invocation_return_dbus_error(invocation, "org.test.Error", "no token"); return; }
  std::string owner(sender + 1); std::replace(owner.begin(), owner.end(), '.', '_');
  const std::string path = "/org/freedesktop/portal/desktop/request/" + owner + "/" + token;
  GVariantBuilder results; g_variant_builder_init(&results, G_VARIANT_TYPE_VARDICT);
  uint32_t code = 0;
  if (create) {
    record("CreateSession");
    const auto sessionPath="/org/freedesktop/portal/desktop/session/test/screens"+std::to_string(++sessionNumber);
    remoteSessions[sessionPath]=std::string(interface)=="org.freedesktop.portal.RemoteDesktop";
    static const GDBusInterfaceVTable sessionTable{method,nullptr,nullptr,{nullptr}};
    if(!g_dbus_connection_register_object(bus,sessionPath.c_str(),info->interfaces[1],&sessionTable,nullptr,nullptr,nullptr))std::abort();
    g_variant_builder_add(&results, "{sv}", "session_handle",
                          g_variant_new_string(sessionPath.c_str()));
  } else if(std::string(name)=="SelectDevices") {
    uint32_t types=0;g_variant_lookup(options,"types","u",&types);
    if(types!=3)std::abort();
    record("SelectDevices types=3");
    if(g_variant_lookup_value(options,"restore_token",G_VARIANT_TYPE_STRING))record("restore-requested");
  } else if (std::string(name) == "Start") {
    if(remoteSessions[session]) {
      if(std::string(interface)!="org.freedesktop.portal.RemoteDesktop")std::abort();
      record("RemoteDesktop.Start");g_variant_builder_add(&results,"{sv}","devices",g_variant_new_uint32(3));
    }
    GVariantBuilder streams; g_variant_builder_init(&streams, G_VARIANT_TYPE("a(ua{sv})"));
    if(selectedTypes[session]==4) {
      const int extra=sessionNumber-1;
      GVariantBuilder props;g_variant_builder_init(&props,G_VARIANT_TYPE_VARDICT);
      g_variant_builder_add(&props,"{sv}","source_type",g_variant_new_uint32(4));
      g_variant_builder_add(&props,"{sv}","mapping_id",g_variant_new_string(("Virtual-extra-"+std::to_string(extra)).c_str()));
      g_variant_builder_add(&props,"{sv}","size",std::getenv("FRAMEWORK_TEST_ULTRAWIDE")?g_variant_new("(ii)",3440,1440):g_variant_new("(ii)",1920,1080));
      g_variant_builder_add(&streams,"(ua{sv})",uint32_t(20+extra*10),&props);
    } else for (int n = 0; n < 2; ++n) {
      const int i = std::getenv("FRAMEWORK_TEST_REVERSE_SOURCES") ? 1-n : n;
      GVariantBuilder props; g_variant_builder_init(&props, G_VARIANT_TYPE_VARDICT);
      const char *value=std::getenv("FRAMEWORK_TEST_SOURCE_IDENTITY");
      const std::string mode=value ? value : "id";
      const char *name=i ? "display-b" : "display-a";
      if(mode=="id" || mode=="empty-id" || mode=="duplicate-id")
        g_variant_builder_add(&props,"{sv}","id",g_variant_new_string(mode=="empty-id" ? "" : mode=="duplicate-id" ? "duplicate" : name));
      if(mode=="mapping" || mode=="empty-id" || mode=="duplicate-id" || mode=="virtual" || (mode=="workspace" && !i))
        g_variant_builder_add(&props,"{sv}","mapping_id",g_variant_new_string(name));
      if(mode=="position")g_variant_builder_add(&props,"{sv}","position",g_variant_new("(ii)",i*2,0));
      if(mode=="position" || mode=="area" || mode=="workspace")
        g_variant_builder_add(&props,"{sv}","size",g_variant_new("(ii)",mode=="workspace" || i ? 4 : 2,2));
      if(mode=="virtual") {
        if(!i)g_variant_builder_add(&props,"{sv}","position",g_variant_new("(ii)",0,0));
        g_variant_builder_add(&props,"{sv}","size",g_variant_new("(ii)",std::getenv("FRAMEWORK_TEST_ULTRAWIDE")?3440:i?2560:3440,1440));
      }
      g_variant_builder_add(&props, "{sv}", "source_type", g_variant_new_uint32(mode=="virtual" && i ? 4 : 1));
      g_variant_builder_add(&streams, "(ua{sv})", uint32_t(i ? 20 : 10), &props);
    }
    g_variant_builder_add(&results, "{sv}", "streams", g_variant_builder_end(&streams));
    g_variant_builder_add(&results, "{sv}", "restore_token", g_variant_new_string("test-restore"));
  } else {
    uint32_t types = 0, persist = 0; gboolean multiple = true;
    g_variant_lookup(options, "types", "u", &types);
    g_variant_lookup(options, "multiple", "b", &multiple);
    g_variant_lookup(options, "persist_mode", "u", &persist);
    selectedTypes[session]=types;
    record("SelectSources types=" + std::to_string(types) + " multiple=" + std::to_string(multiple) +
           " persist=" + std::to_string(persist));
    code = std::getenv("FRAMEWORK_TEST_MULTI_PORTAL") ? 0 : 1;
    if(types==4 && std::getenv("FRAMEWORK_TEST_CANCEL_EXTRA"))code=1;
    if (g_variant_lookup_value(options, "restore_token", G_VARIANT_TYPE_STRING)) record("restore-requested");
  }
  g_dbus_method_invocation_return_value(invocation, g_variant_new("(o)", path.c_str()));
  g_dbus_connection_emit_signal(bus, sender, path.c_str(), "org.freedesktop.portal.Request", "Response",
                                g_variant_new("(ua{sv})", code, &results), nullptr);
  g_variant_unref(options);
}
static GVariant *property(GDBusConnection *, const gchar *, const gchar *, const gchar *, const gchar *name,
                          GError **, gpointer) {
  if(std::string(name)=="AvailableSourceTypes")
    return g_variant_new_uint32(std::getenv("FRAMEWORK_TEST_MONITOR_ONLY_PORTAL") ? 1 : 5);
  return g_variant_new_uint32(std::string(name)=="version"?2:7);
}
int main() {
  const char *xml = "<node><interface name='org.freedesktop.portal.ScreenCast'>"
      "<method name='CreateSession'><arg type='a{sv}' direction='in'/><arg type='o' direction='out'/></method>"
      "<method name='SelectSources'><arg type='o' direction='in'/><arg type='a{sv}' direction='in'/>"
      "<arg type='o' direction='out'/></method>"
      "<method name='Start'><arg type='o' direction='in'/><arg type='s' direction='in'/>"
      "<arg type='a{sv}' direction='in'/><arg type='o' direction='out'/></method>"
      "<method name='OpenPipeWireRemote'><arg type='o' direction='in'/><arg type='a{sv}' direction='in'/>"
      "<arg type='h' direction='out'/></method>"
      "<property name='AvailableSourceTypes' type='u' access='read'/>"
      "<property name='AvailableCursorModes' type='u' access='read'/></interface>"
      "<interface name='org.freedesktop.portal.Session'><method name='Close'/></interface>"
      "<interface name='org.freedesktop.portal.RemoteDesktop'>"
      "<property name='version' type='u' access='read'/>"
      "<method name='CreateSession'><arg type='a{sv}' direction='in'/><arg type='o' direction='out'/></method>"
      "<method name='SelectDevices'><arg type='o' direction='in'/><arg type='a{sv}' direction='in'/><arg type='o' direction='out'/></method>"
      "<method name='Start'><arg type='o' direction='in'/><arg type='s' direction='in'/><arg type='a{sv}' direction='in'/><arg type='o' direction='out'/></method>"
      "<method name='NotifyPointerMotionAbsolute'><arg type='o' direction='in'/><arg type='a{sv}' direction='in'/><arg type='u' direction='in'/><arg type='d' direction='in'/><arg type='d' direction='in'/></method>"
      "<method name='NotifyPointerButton'><arg type='o' direction='in'/><arg type='a{sv}' direction='in'/><arg type='i' direction='in'/><arg type='u' direction='in'/></method>"
      "<method name='NotifyPointerAxis'><arg type='o' direction='in'/><arg type='a{sv}' direction='in'/><arg type='d' direction='in'/><arg type='d' direction='in'/></method>"
      "<method name='NotifyKeyboardKeysym'><arg type='o' direction='in'/><arg type='a{sv}' direction='in'/><arg type='i' direction='in'/><arg type='u' direction='in'/></method>"
      "</interface><interface name='org.freedesktop.host.portal.Registry'>"
      "<method name='Register'><arg type='s' direction='in'/><arg type='a{sv}' direction='in'/></method>"
      "</interface></node>";
  info = g_dbus_node_info_new_for_xml(xml, nullptr);
  auto *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (!bus) return 2;
  static const GDBusInterfaceVTable table{method, property, nullptr, {nullptr}};
  if(!g_dbus_connection_register_object(bus,"/org/freedesktop/portal/desktop",info->interfaces[3],&table,nullptr,nullptr,nullptr))return 2;
  if(std::getenv("FRAMEWORK_TEST_REMOTE_DESKTOP") && !g_dbus_connection_register_object(bus,"/org/freedesktop/portal/desktop",info->interfaces[2],&table,nullptr,nullptr,nullptr))return 2;
  if (!g_dbus_connection_register_object(bus, "/org/freedesktop/portal/desktop", info->interfaces[0],
                                          &table, nullptr, nullptr, nullptr)) return 2;
  if (!g_dbus_connection_register_object(bus, "/org/freedesktop/portal/desktop/session/test/screens", info->interfaces[1],
                                          &table, nullptr, nullptr, nullptr)) return 2;
  g_bus_own_name_on_connection(bus, "org.freedesktop.portal.Desktop", G_BUS_NAME_OWNER_FLAGS_NONE,
      [](GDBusConnection *, const gchar *, gpointer) { record("ready"); }, nullptr, nullptr, nullptr);
  g_main_loop_run(g_main_loop_new(nullptr, false));
}

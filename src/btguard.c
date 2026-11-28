// btguard: stop libneurosdk2 from un-pairing your other Bluetooth devices.
//
// At startup the SDK runs removeAllKnowingDevices(), which calls BlueZ
// org.bluez.Adapter1.RemoveDevice on every known device -- including a paired
// mouse or keyboard. This file interposes the three GIO calls the SDK uses for
// D-Bus methods and refuses RemoveDevice for any device that is Paired, Bonded,
// Trusted or Connected. Unpaired cached entries (e.g. stale headband records)
// are still removed. Everything else passes through untouched.
//
// Use: link btguard.c into the program (done by the Makefile), or
//      LD_PRELOAD=./libbtguard.so for other programs (e.g. Python).
// Set BTGUARD_VERBOSE=1 to log decisions.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <gio/gio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef GVariant *(*conn_call_sync_t)(GDBusConnection *, const gchar *, const gchar *, const gchar *, const gchar *,
                                      GVariant *, const GVariantType *, GDBusCallFlags, gint, GCancellable *, GError **);
typedef GVariant *(*proxy_call_sync_t)(GDBusProxy *, const gchar *, GVariant *, GDBusCallFlags, gint, GCancellable *,
                                       GError **);
typedef void (*proxy_call_t)(GDBusProxy *, const gchar *, GVariant *, GDBusCallFlags, gint, GCancellable *,
                             GAsyncReadyCallback, gpointer);

static conn_call_sync_t real_conn_call_sync(void) {
    static conn_call_sync_t f;
    if (!f) f = (conn_call_sync_t)dlsym(RTLD_NEXT, "g_dbus_connection_call_sync");
    return f;
}

static int verbose(void) {
    static int v = -1;
    if (v < 0) { const char *e = getenv("BTGUARD_VERBOSE"); v = e && *e && *e != '0'; }
    return v;
}

static gboolean dev_bool(GDBusConnection *bus, const char *path, const char *prop) {
    GError *err = NULL;
    GVariant *r = real_conn_call_sync()(bus, "org.bluez", path, "org.freedesktop.DBus.Properties", "Get",
                                        g_variant_new("(ss)", "org.bluez.Device1", prop), G_VARIANT_TYPE("(v)"),
                                        G_DBUS_CALL_FLAGS_NONE, 2000, NULL, &err);
    if (!r) { g_clear_error(&err); return FALSE; }  // property missing (e.g. Bonded on old BlueZ)
    GVariant *v = NULL;
    g_variant_get(r, "(v)", &v);
    gboolean b = g_variant_is_of_type(v, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean(v);
    g_variant_unref(v);
    g_variant_unref(r);
    return b;
}

// Returns TRUE if this RemoveDevice call must be blocked.
static gboolean should_block(GDBusConnection *bus, const gchar *method, GVariant *params) {
    if (!method || strcmp(method, "RemoveDevice") != 0) return FALSE;
    if (!params || !g_variant_is_of_type(params, G_VARIANT_TYPE("(o)"))) return TRUE;  // unknown shape: be safe
    const gchar *path = NULL;
    g_variant_get(params, "(&o)", &path);
    gboolean keep = dev_bool(bus, path, "Paired") || dev_bool(bus, path, "Bonded") ||
                    dev_bool(bus, path, "Trusted") || dev_bool(bus, path, "Connected");
    if (keep || verbose())
        fprintf(stderr, "[btguard] RemoveDevice %s -> %s\n", path, keep ? "BLOCKED (paired/connected)" : "allowed");
    return keep;
}

static void drop(GVariant *params) {
    if (params) { g_variant_ref_sink(params); g_variant_unref(params); }
}

GVariant *g_dbus_connection_call_sync(GDBusConnection *c, const gchar *bus_name, const gchar *path, const gchar *iface,
                                      const gchar *method, GVariant *params, const GVariantType *reply_type,
                                      GDBusCallFlags flags, gint timeout, GCancellable *cancel, GError **error) {
    if (should_block(c, method, params)) { drop(params); return g_variant_new("()"); }
    return real_conn_call_sync()(c, bus_name, path, iface, method, params, reply_type, flags, timeout, cancel, error);
}

GVariant *g_dbus_proxy_call_sync(GDBusProxy *p, const gchar *method, GVariant *params, GDBusCallFlags flags,
                                 gint timeout, GCancellable *cancel, GError **error) {
    static proxy_call_sync_t real;
    if (!real) real = (proxy_call_sync_t)dlsym(RTLD_NEXT, "g_dbus_proxy_call_sync");
    if (should_block(g_dbus_proxy_get_connection(p), method, params)) { drop(params); return g_variant_new("()"); }
    return real(p, method, params, flags, timeout, cancel, error);
}

void g_dbus_proxy_call(GDBusProxy *p, const gchar *method, GVariant *params, GDBusCallFlags flags, gint timeout,
                       GCancellable *cancel, GAsyncReadyCallback cb, gpointer user) {
    static proxy_call_t real;
    if (!real) real = (proxy_call_t)dlsym(RTLD_NEXT, "g_dbus_proxy_call");
    if (should_block(g_dbus_proxy_get_connection(p), method, params)) {
        // Turn it into a harmless call that just fails, so the SDK's callback still runs.
        drop(params);
        real(p, "BtguardBlockedRemoveDevice", g_variant_new("()"), flags, timeout, cancel, cb, user);
        return;
    }
    real(p, method, params, flags, timeout, cancel, cb, user);
}

#include "bluetooth_status.hpp"
#include <gio/gio.h>

namespace retro {
namespace {
struct Request {
    GMainLoop* loop;
    GCancellable* cancel;
    GVariant* objects = nullptr;
};

void objectsLoaded(GObject* source, GAsyncResult* result, gpointer data)
{
    auto& request = *static_cast<Request*>(data);
    request.objects = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, nullptr);
    g_main_loop_quit(request.loop);
}

void busOpened(GObject*, GAsyncResult* result, gpointer data)
{
    auto& request = *static_cast<Request*>(data);
    auto* bus = g_bus_get_finish(result, nullptr);
    if (!bus) {
        g_main_loop_quit(request.loop);
        return;
    }
    g_dbus_connection_call(bus, "org.bluez", "/", "org.freedesktop.DBus.ObjectManager",
        "GetManagedObjects", nullptr, G_VARIANT_TYPE("(a{oa{sa{sv}}})"), G_DBUS_CALL_FLAGS_NO_AUTO_START,
        650, request.cancel, objectsLoaded, &request);
    g_object_unref(bus);
}

gboolean expired(gpointer data)
{
    auto& request = *static_cast<Request*>(data);
    g_cancellable_cancel(request.cancel);
    return G_SOURCE_REMOVE;
}
}

BluetoothStatus probeBluetoothReadOnly(bool liveMode, const std::string& printerPath)
{
    // A private event context and one deadline cover both bus acquisition and method call.
    auto* context = g_main_context_new();
    auto* loop = g_main_loop_new(context, FALSE);
    auto* cancel = g_cancellable_new();
    Request request{loop, cancel};
    auto* timer = g_timeout_source_new(750);
    g_source_set_callback(timer, expired, &request, nullptr);
    g_source_attach(timer, context);
    g_main_context_push_thread_default(context);
    g_bus_get(G_BUS_TYPE_SYSTEM, cancel, busOpened, &request);
    g_main_loop_run(loop); // Only the completion callback exits, preserving Request lifetime.
    g_main_context_pop_thread_default(context);
    g_source_destroy(timer);
    g_source_unref(timer);
    g_object_unref(cancel);
    g_main_loop_unref(loop);
    g_main_context_unref(context);
    if (!request.objects)
        return {AdapterState::NotChecked, liveMode ? PrinterState::NotChecked : PrinterState::QueueOnly};

    std::vector<BluetoothAdapter> adapters;
    std::vector<BluetoothDevice> devices;
    auto* objects = g_variant_get_child_value(request.objects, 0);
    GVariantIter iter;
    g_variant_iter_init(&iter, objects);
    const gchar* path = nullptr;
    GVariant* interfaces = nullptr;
    while (g_variant_iter_next(&iter, "{&o@a{sa{sv}}}", &path, &interfaces)) {
        if (auto* props = g_variant_lookup_value(interfaces, "org.bluez.Adapter1", G_VARIANT_TYPE_VARDICT)) {
            gboolean on = FALSE;
            const auto known = g_variant_lookup(props, "Powered", "b", &on);
            adapters.push_back({path, !known ? BluetoothAdapter::Power::Unknown :
                on ? BluetoothAdapter::Power::On : BluetoothAdapter::Power::Off});
            g_variant_unref(props);
        }
        if (!printerPath.empty() && printerPath == path) {
            if (auto* props = g_variant_lookup_value(interfaces, "org.bluez.Device1", G_VARIANT_TYPE_VARDICT)) {
                const gchar* adapter = nullptr;
                gboolean connected = FALSE, services = FALSE;
                g_variant_lookup(props, "Adapter", "&o", &adapter);
                const auto known = g_variant_lookup(props, "Connected", "b", &connected);
                g_variant_lookup(props, "ServicesResolved", "b", &services);
                devices.push_back({path, adapter ? adapter : "", bool(connected), bool(services), bool(known)});
                g_variant_unref(props);
            }
        }
        g_variant_unref(interfaces);
    }
    g_variant_unref(objects);
    g_variant_unref(request.objects);
    return classifyBluetooth(liveMode, printerPath, adapters, devices);
}
}

#include "devices.hpp"
#include <gio/gio.h>
#include <stdexcept>

namespace retro {
namespace {
class BluezGatt final : public Gatt {
public:
    BluezGatt()
    {
        GError* error = nullptr;
        bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, &error);
        if (!bus) fail(error);
    }
    ~BluezGatt() override { g_object_unref(bus); }

    void connect(const std::string& path) override
    {
        call(path, "org.bluez.Device1", "Connect", nullptr);
    }

    void write(const std::string& path, const std::vector<std::uint8_t>& data, bool withResponse) override
    {
        if (data.empty() || data.size() > 512) throw std::invalid_argument("Invalid GATT value size");
        if (!g_variant_is_object_path(path.c_str())) throw std::invalid_argument("Invalid BlueZ object path");
        auto* bytes = g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, data.data(), data.size(), 1);
        GVariantBuilder options;
        g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_add(&options, "{sv}", "type",
                              g_variant_new_string(withResponse ? "request" : "command"));
        call(path, "org.bluez.GattCharacteristic1", "WriteValue",
             g_variant_new("(@aya{sv})", bytes, &options));
    }

private:
    [[noreturn]] static void fail(GError* error)
    {
        const std::string message = error ? error->message : "BlueZ D-Bus failure";
        g_clear_error(&error);
        throw std::runtime_error(message);
    }

    void call(const std::string& path, const char* interface, const char* method, GVariant* parameters)
    {
        if (!g_variant_is_object_path(path.c_str())) throw std::invalid_argument("Invalid BlueZ object path");
        GError* error = nullptr;
        auto* response = g_dbus_connection_call_sync(bus, "org.bluez", path.c_str(), interface,
            method, parameters, G_VARIANT_TYPE_UNIT, G_DBUS_CALL_FLAGS_NONE, 10000, nullptr, &error);
        if (!response) fail(error);
        g_variant_unref(response);
    }

    GDBusConnection* bus = nullptr;
};
}
std::unique_ptr<Gatt> makeBluezGatt() { return std::make_unique<BluezGatt>(); }
}

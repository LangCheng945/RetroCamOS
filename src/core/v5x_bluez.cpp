#include "v5x.hpp"

#include <gio/gio.h>
#include <gio/gunixfdlist.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <utility>

namespace retro::v5x {
namespace {
using namespace std::chrono_literals;
using Variant = std::unique_ptr<GVariant, decltype(&g_variant_unref)>;

std::runtime_error dbusError(GError* error)
{
    const std::runtime_error result(error ? error->message : "BlueZ call failed");
    g_clear_error(&error);
    return result;
}

class BluezLink final : public Link {
public:
    explicit BluezLink(std::string devicePath)
        : device(std::move(devicePath)), connection(nullptr, &g_object_unref)
    {
        if (!g_variant_is_object_path(device.c_str()) || device.rfind("/org/bluez/hci", 0) != 0 ||
            device.find("/dev_") == std::string::npos)
            throw std::invalid_argument("MXW01 requires a BlueZ Device1 object path");
        GError* error = nullptr;
        connection.reset(g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, &error));
        if (!connection) throw dbusError(error);
    }

    ~BluezLink() override
    {
        if (notifyFd >= 0) close(notifyFd);
        if (dataFd >= 0) close(dataFd);
        if (connected) {
            try { invoke(device, "org.bluez.Device1", "Disconnect", nullptr, G_VARIANT_TYPE_UNIT); }
            catch (...) {} // Release the fds even if the adapter disappeared.
        }
    }

    void open()
    {
        invoke(device, "org.bluez.Device1", "Connect", nullptr, G_VARIANT_TYPE_UNIT);
        connected = true;
        for (int i = 0; i < 30; ++i) {
            enumerate();
            if (!cmdPath.empty() && !dataPath.empty()) break;
            std::this_thread::sleep_for(100ms);
        }
        if (cmdPath.empty() || dataPath.empty()) throw std::runtime_error("MXW01 AE30/AE01/AE03 not resolved");
        dataFd = acquire(dataPath, "AcquireWrite", &negotiatedMtu);
        if (negotiatedMtu < chunkBytes + 3)
            throw std::runtime_error("BlueZ did not negotiate enough ATT MTU for v4.11");
        if (!notifyPath.empty()) {
            try { notifyFd = acquire(notifyPath, "AcquireNotify", nullptr); }
            catch (const std::exception& error) { std::clog << "MXW01 AE02 unavailable: " << error.what() << '\n'; }
        }
    }

    unsigned mtu() const override { return negotiatedMtu; }

    void command(const std::vector<std::uint8_t>& bytes) override
    {
        GVariantBuilder options;
        g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_add(&options, "{sv}", "type", g_variant_new_string("command"));
        invoke(cmdPath, "org.bluez.GattCharacteristic1", "WriteValue",
               g_variant_new("(@aya{sv})",
                   g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, bytes.data(), bytes.size(), 1), &options),
               G_VARIANT_TYPE_UNIT);
    }

    void data(const std::vector<std::uint8_t>& bytes) override
    {
        pollfd descriptor{dataFd, POLLOUT, 0};
        if (poll(&descriptor, 1, 1000) != 1 || !(descriptor.revents & POLLOUT) ||
            send(dataFd, bytes.data(), bytes.size(), MSG_DONTWAIT | MSG_NOSIGNAL) != ssize_t(bytes.size()))
            throw std::runtime_error("MXW01 AE03 write failed");
    }

    void wait(std::chrono::milliseconds duration) override
    {
        const auto deadline = std::chrono::steady_clock::now() + duration;
        while (notifyFd >= 0 && std::chrono::steady_clock::now() < deadline) {
            pollfd descriptor{notifyFd, POLLIN, 0};
            const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
            if (left.count() <= 0 || poll(&descriptor, 1, int(left.count())) != 1) break;
            std::array<std::uint8_t, 512> bytes{};
            const auto length = recv(notifyFd, bytes.data(), bytes.size(), MSG_DONTWAIT);
            if (length <= 0) break;
            static constexpr char hex[] = "0123456789abcdef";
            std::string log = "MXW01 AE02 ";
            for (ssize_t i = 0; i < length; ++i) {
                log += hex[bytes[i] >> 4];
                log += hex[bytes[i] & 15];
            }
            std::clog << log << '\n';
        }
        std::this_thread::sleep_until(deadline);
    }

private:
    Variant invoke(const std::string& path, const char* interface, const char* method,
                   GVariant* input, const GVariantType* type)
    {
        GError* error = nullptr;
        Variant result(g_dbus_connection_call_sync(connection.get(), "org.bluez", path.c_str(),
            interface, method, input, type, G_DBUS_CALL_FLAGS_NONE, 10000, nullptr, &error), &g_variant_unref);
        if (!result) throw dbusError(error);
        return result;
    }

    void enumerate()
    {
        auto reply = invoke("/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", nullptr,
                            G_VARIANT_TYPE("(a{oa{sa{sv}}})"));
        Variant objects(g_variant_get_child_value(reply.get(), 0), &g_variant_unref);
        cmdPath.clear(); dataPath.clear(); notifyPath.clear();
        GVariantIter iter;
        g_variant_iter_init(&iter, objects.get());
        const char* path;
        GVariant* interfaces;
        while (g_variant_iter_next(&iter, "{&o@a{sa{sv}}}", &path, &interfaces)) {
            Variant properties(interfaces, &g_variant_unref);
            if (std::string(path).rfind(device + '/', 0) != 0) continue;
            Variant ch(g_variant_lookup_value(properties.get(), "org.bluez.GattCharacteristic1", nullptr), &g_variant_unref);
            const char *uuid, *service;
            if (!ch || !g_variant_lookup(ch.get(), "UUID", "&s", &uuid) ||
                !g_variant_lookup(ch.get(), "Service", "&o", &service) ||
                std::string(service).rfind(device + '/', 0) != 0) continue;
            Variant serviceInterfaces(nullptr, &g_variant_unref);
            GVariantIter search;
            g_variant_iter_init(&search, objects.get());
            const char* servicePath;
            GVariant* candidate;
            while (g_variant_iter_next(&search, "{&o@a{sa{sv}}}", &servicePath, &candidate)) {
                if (std::string(servicePath) == service) {
                    serviceInterfaces.reset(candidate);
                    break;
                }
                g_variant_unref(candidate);
            }
            if (!serviceInterfaces) continue;
            Variant svc(g_variant_lookup_value(serviceInterfaces.get(), "org.bluez.GattService1", nullptr), &g_variant_unref);
            const char* resolvedUuid;
            if (!svc || !g_variant_lookup(svc.get(), "UUID", "&s", &resolvedUuid) ||
                std::string(resolvedUuid) != serviceUuid) continue;
            if (std::string(uuid) == commandUuid) cmdPath = path;
            else if (std::string(uuid) == dataUuid) dataPath = path;
            else if (std::string(uuid) == notifyUuid) notifyPath = path;
        }
    }

    int acquire(const std::string& path, const char* method, unsigned* mtu)
    {
        GError* error = nullptr;
        GUnixFDList* resultFds = nullptr;
        GVariantBuilder options;
        g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
        Variant reply(g_dbus_connection_call_with_unix_fd_list_sync(connection.get(), "org.bluez", path.c_str(),
            "org.bluez.GattCharacteristic1", method, g_variant_new("(a{sv})", &options),
            G_VARIANT_TYPE("(hq)"), G_DBUS_CALL_FLAGS_NONE, 10000, nullptr, &resultFds, nullptr, &error),
            &g_variant_unref);
        std::unique_ptr<GUnixFDList, decltype(&g_object_unref)> fds(resultFds, &g_object_unref);
        if (!reply) throw dbusError(error);
        if (!fds) throw std::runtime_error("BlueZ returned no GATT fd");
        gint32 handle;
        guint16 actual;
        g_variant_get(reply.get(), "(hq)", &handle, &actual);
        const int fd = g_unix_fd_list_get(fds.get(), handle, &error);
        if (fd < 0) throw dbusError(error);
        if (mtu) *mtu = actual;
        return fd;
    }

    std::string device, cmdPath, dataPath, notifyPath;
    std::unique_ptr<GDBusConnection, decltype(&g_object_unref)> connection;
    unsigned negotiatedMtu = 0;
    int dataFd = -1, notifyFd = -1;
    bool connected = false;
};
}

std::unique_ptr<Link> connectBluez(const std::string& devicePath)
{
    auto link = std::make_unique<BluezLink>(devicePath);
    link->open();
    return link;
}
}

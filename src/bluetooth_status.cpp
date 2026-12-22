#include "bluetooth_status.hpp"
#include <algorithm>

namespace retro {
BluetoothStatus classifyBluetooth(bool liveMode, const std::string& printerPath,
                                  const std::vector<BluetoothAdapter>& adapters,
                                  const std::vector<BluetoothDevice>& devices)
{
    const auto device = std::find_if(devices.begin(), devices.end(), [&](const auto& d) {
        return !printerPath.empty() && d.path == printerPath;
    });
    const auto lastSlash = printerPath.rfind('/');
    const auto pathAdapter = lastSlash == std::string::npos ? std::string{} : printerPath.substr(0, lastSlash);
    const auto expectedAdapter = device != devices.end() && !device->adapter.empty()
        ? device->adapter : pathAdapter;
    const auto matches = [&](const auto& a) { return expectedAdapter.empty() || a.path == expectedAdapter; };
    const auto first = std::find_if(adapters.begin(), adapters.end(), matches);
    const auto powered = std::find_if(adapters.begin(), adapters.end(), [&](const auto& a) {
        return matches(a) && a.power == BluetoothAdapter::Power::On;
    });
    const auto unknown = std::find_if(adapters.begin(), adapters.end(), [&](const auto& a) {
        return matches(a) && a.power == BluetoothAdapter::Power::Unknown;
    });
    const auto adapter = first == adapters.end() ? AdapterState::NotDetected :
        powered != adapters.end() ? AdapterState::On :
        unknown != adapters.end() ? AdapterState::StateUnknown : AdapterState::Off;

    if (!liveMode) return {adapter, PrinterState::QueueOnly};
    if (printerPath.empty()) return {adapter, PrinterState::NoDeviceConfigured};
    if (adapter == AdapterState::Off) return {adapter, PrinterState::AdapterOff};
    if (device == devices.end()) return {adapter, PrinterState::NotSeen};
    if (adapter != AdapterState::On || !device->connectedKnown) return {adapter, PrinterState::NotChecked};
    if (!device->connected) return {adapter, PrinterState::NotConnected};
    return {adapter, device->servicesResolved ? PrinterState::GattReady : PrinterState::Connected};
}

const char* bluetoothLabel(AdapterState state)
{
    switch (state) {
        case AdapterState::NotChecked: return "NOT CHECKED";
        case AdapterState::NotDetected: return "NOT DETECTED";
        case AdapterState::Detected: return "DETECTED / POWER UNKNOWN";
        case AdapterState::StateUnknown: return "POWER UNKNOWN";
        case AdapterState::Off: return "POWER OFF";
        case AdapterState::On: return "POWER ON";
    }
    return "NOT CHECKED";
}

const char* printerLabel(PrinterState state)
{
    switch (state) {
        case PrinterState::QueueOnly: return "QUEUE ONLY";
        case PrinterState::NotChecked: return "NOT CHECKED";
        case PrinterState::NoDeviceConfigured: return "NO DEVICE SELECTED";
        case PrinterState::AdapterOff: return "BLUETOOTH OFF";
        case PrinterState::NotSeen: return "NOT IN BLUEZ CACHE";
        case PrinterState::NotConnected: return "NOT CONNECTED";
        case PrinterState::Connected: return "CONNECTED / GATT PENDING";
        case PrinterState::GattReady: return "CONNECTED / GATT READY";
    }
    return "NOT CHECKED";
}
}

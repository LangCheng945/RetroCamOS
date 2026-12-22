#pragma once
#include <string>
#include <vector>

namespace retro {
enum class AdapterState { NotChecked, NotDetected, Detected, StateUnknown, Off, On };
enum class PrinterState { QueueOnly, NotChecked, NoDeviceConfigured, AdapterOff, NotSeen,
                          NotConnected, Connected, GattReady };
struct BluetoothStatus {
    AdapterState adapter = AdapterState::NotChecked;
    PrinterState printer = PrinterState::QueueOnly;
};
struct BluetoothAdapter {
    std::string path;
    enum class Power { Unknown, Off, On } power = Power::Unknown;
};
struct BluetoothDevice {
    std::string path, adapter;
    bool connected = false, servicesResolved = false;
    bool connectedKnown = false;
};
// No discovery or connection is attempted. An address/name is never printed.
BluetoothStatus classifyBluetooth(bool liveMode, const std::string& printerPath,
                                  const std::vector<BluetoothAdapter>& adapters,
                                  const std::vector<BluetoothDevice>& devices);
const char* bluetoothLabel(AdapterState state);
const char* printerLabel(PrinterState state);
BluetoothStatus probeBluetoothReadOnly(bool liveMode, const std::string& printerPath);
}

#include "bluetooth_status.hpp"
#include <cstdlib>
#include <iostream>

using namespace retro;
int main()
{
    const auto check = [](BluetoothStatus status, AdapterState adapter, PrinterState printer, int line) {
        if (status.adapter == adapter && status.printer == printer) return;
        std::cerr << line << ": got " << bluetoothLabel(status.adapter) << " / "
                  << printerLabel(status.printer) << '\n';
        std::exit(1);
    };
    const std::string hci0 = "/org/bluez/hci0", hci1 = "/org/bluez/hci1";
    const std::string target = hci0 + "/dev_10_11_12_13_14_15", other = hci0 + "/dev_21_22_23_24_25_26";
    using Power = BluetoothAdapter::Power;
    const std::vector<BluetoothAdapter> on{{hci0, Power::On}}, off{{hci0, Power::Off}, {hci1, Power::On}};
#define CHECK(expr, adapter, printer) check(expr, AdapterState::adapter, PrinterState::printer, __LINE__)
    CHECK(classifyBluetooth(false, {}, {}, {}), NotDetected, QueueOnly);
    CHECK(classifyBluetooth(false, {}, on, {}), On, QueueOnly);
    CHECK(classifyBluetooth(true, {}, on, {}), On, NoDeviceConfigured);
    CHECK(classifyBluetooth(true, target, off, {}), Off, AdapterOff);
    CHECK(classifyBluetooth(true, target, {{hci0, Power::Unknown}}, {}), StateUnknown, NotSeen);
    CHECK(classifyBluetooth(true, target, on, {{other, hci0, true, true, true}}), On, NotSeen);
    CHECK(classifyBluetooth(true, target, on, {{target, hci0, false, true, true}}), On, NotConnected);
    CHECK(classifyBluetooth(true, target, on, {{target, hci0, true, false, true}}), On, Connected);
    CHECK(classifyBluetooth(true, target, on, {{target, hci0, true, true, true}}), On, GattReady);
    CHECK(classifyBluetooth(true, target, on, {{target, hci0, true, true, false}}), On, NotChecked);
#undef CHECK
}

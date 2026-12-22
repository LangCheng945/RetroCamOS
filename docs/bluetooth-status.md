# Bluetooth printer status

Use **Settings → Printer status → Refresh status**. The Linux framebuffer app queries
the BlueZ device cache and runtime adapter power via a read-only D-Bus query with a
750 ms cancellation deadline. The simulator does not access the host's Bluetooth.
If BlueZ cannot be queried, Linux can only report an adapter detected via sysfs,
without claiming its power is on. The boot check has the same read-only behavior:
it never discovers, pairs, connects, trusts, changes power, or prints.

Only the explicitly configured `--mxw01` device is matched; a different or merely
nearby device is never selected. A missing cache entry is not proof the printer
is out of range. A connection may exist before GATT services have resolved.
“GATT ready” means only that BlueZ resolved services, not that a printer has paper,
is error-free, or has accepted a job. The existing explicit Print action is unchanged.
The vendor profile has no exported device path for this view; it reports that no device
is selected rather than inferring one. Default operation keeps the PBM queue.

`ctest --test-dir build -R bluetooth_status --output-on-failure` exercises synthetic
states without reading a real Bluetooth adapter.

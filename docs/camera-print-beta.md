# Camera-source / MXW01 bench candidate

This private branch keeps the existing camera-switch implementation and packages the
CSI userspace runtime in the full Buildroot profile. The normal full image still
starts with a USB camera. MXW01 is opt-in; it is not automatically discovered or
connected by the app. The standard GitHub Actions image is **single-root**. It is
not the calibrated A/B test image and must not replace a known-working card.
A/B repacking and SPI/touch validation are separate work.

## Choose and check the camera

1. Power off before fitting or changing a CSI ribbon. Use the correct sensor
   overlay only if required and after confirming the module model. See [CSI camera](csi-camera.md).
2. On the full candidate, `rpicam-hello --list-cameras` should list the intended
   CSI sensor. If it does not appear, do not count a simulated preview as a pass.
3. In `/data/retrocam.env`, set `RETROCAM_CAMERA=/dev/video0` for USB startup
   (or `RETROCAM_CAMERA=csi` for CSI startup) and optionally
   `RETROCAM_USB_CAMERA=/dev/v4l/by-id/your-usb-camera-video-index0` using the
   actual stable device symlink. Restart `retrocam.service` as maintenance root.
4. On Camera, choose **Use CSI** or **Use USB**. The current source stays active
   if no valid new frame arrives. Verify both directions and one saved photo per
   source; if only one camera is connected, verify the working source survives
   the failed switch. Never hot-plug the CSI ribbon.

## Enable the physical print path only after confirming the device

Use a local maintenance shell. With the printer on and nearby, use BlueZ to
identify its actual address and adapter: `bluetoothctl list`, then
`bluetoothctl devices` and `bluetoothctl info <address>` (if not already
discovered, start an LE scan and stop it once found). The advertised name
`MXW01` is not a unique device ID. Confirm the address belongs to your own
printer, and use its current BlueZ **Device1 object path** rather than only its
name. It looks like `/org/bluez/hci0/dev_12_34_56_78_9A_BC` (dummy example).
Do not add an unverified address or enable automatic printing.

In `/data/retrocam.env`, set `RETROCAM_MXW01` to that verified object path.
Do not set `RETROCAM_BLE_PRINT=1` at the same time. Restart the RetroCam service.
Select a saved photo, open Print and send one test job with the printer loaded.
Pass means one correctly aligned paper output, not just a sent notification.
Check `journalctl -u retrocam.service -b` for device/service errors if needed.
To return to file-only printing, remove `RETROCAM_MXW01` and restart.

Desktop tests cover source handoff/rollback and the existing v5x packet parity
fixture. They do not prove CSI ribbon operation, Bluetooth connectivity, or paper
output on the Pi.

# System update and Cloudflare

Open **Settings → System update → Check for update**. The page displays the installed RetroCam version and the version published at the configured endpoint. Checks run in the background. With no endpoint set, the SDL simulator displays a labeled sample update.

## Connect a Cloudflare version endpoint

Create an R2 object or Worker route that returns one line of HTTPS text such as 2.2.0, with three numeric components. Use a route for the Pi 4B ARM64 release channel and set its URL in /data/retrocam.env. Example only:

```sh
RETROCAM_UPDATE_URL=https://updates.example.org/retrocam-os/arm64/stable/version
```

Restart retrocam.service to load the setting. A desktop build also accepts --update-url. The version check uses curl with the system CA store, an 8-second timeout and a 32-byte response limit. The endpoint must return the version directly, without redirects. Publish no credential or private URL in Git.

## Installation and rollback

This release provides a version check. Update bundle download, A/B installation, system health confirmation and rollback remain pending. The current image has one root partition.

For the installation phase, use the established RAUC signed-bundle workflow with a compatible Pi 4B boot selection design. Keep both boot/root pairs and the existing writable data separate. Verify updates before writing the inactive slot, test tryboot, and mark a slot good after the LVGL service and data mount pass health checks. Record boot failure, write interruption and power-loss tests on actual Pi hardware before enabling installation in the UI.

The optional [Worker example](../cloudflare/release-worker.mjs) reads the version object from a private R2 bucket and exposes only this public version route. Bind the bucket as RETROCAM_RELEASES, place the version line at object key retrocam-os/arm64/stable/version, and point RETROCAM_UPDATE_URL at the Worker. The example neither serves system bundles nor controls installed devices. It has not been deployed to the user's Cloudflare account.

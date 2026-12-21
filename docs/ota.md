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

The optional [Worker example](../cloudflare/release-worker.mjs) reads the version object from a private R2 bucket and exposes only this public version route. Bind the bucket as RETROCAM_RELEASES, place the version line at object key retrocam-os/arm64/stable/version, and point RETROCAM_UPDATE_URL at the Worker. The example neither serves system bundles nor controls installed devices.

## Deployment status (2026-12-22)

- **已部署並通過 HTTPS 端點驗證**：維護者 Cloudflare 帳號已建立私有 R2 bucket 與 `retrocam-ota` Worker（綁定 `RETROCAM_RELEASES`，`compatibility_date` `2026-12-21`，開啟 Observability Logs／Traces），並綁定自訂 HTTPS 網域。實際端點 URL、帳號 ID 與憑證資訊依 [AGENTS.md](../AGENTS.md) 不寫入公開 Git。
- **初始發布物件**：`retrocam-os/arm64/stable/version` = `2.1.0\n`（6 bytes）。
- **已實作但尚未實機驗證**：Pi 4B 實機 `/data/retrocam.env` 設定與 UI **Settings → System update → Check for update** 端到端驗收。
- **尚未實作**：`.raucb` 更新包下載路由、`manifest.json`、A/B 雙槽（`boot_a`/`root_a`/`boot_b`/`root_b` + 獨立 `/data`）、`tryboot` 切換、健康檢查（mark good）與自動回滾。

## A/B partition design review (2026-12-22)

### Current layout (`os/board/genimage.cfg`)

- **Partition table**: MBR, 3 primary partitions
  - `p1` (`0x0c`, bootable, offset `1M`, `96M`, FAT32 label `RETROBOOT`): `config.txt`, `cmdline.txt`, `start4.elf`, `fixup4.dat`, `overlays/`, `Image`, `bcm2711-rpi-4-b.dtb`
  - `p2` (`0x83`, ext4 ro): `rootfs.ext4` (`os/board/cmdline.txt` pins `root=/dev/mmcblk0p2`)
  - `p3` (`0x83`, ext4 rw, `128M`, label `RETRODATA`): writable user data (`camera/`, `ssh/`, `wifi/`, `bluetooth/`), mounted via `LABEL=RETRODATA /data` in `os/board/rootfs-overlay/etc/fstab`
- Already aligned with A/B best practices: rootfs is read-only (`ro`), and `/data` is already separated by filesystem label.

### Proposed target layout (MBR, 4 primary partitions + Pi 4B `tryboot`)

Using Raspberry Pi 4B `os_prefix` + `tryboot.txt` keeps the disk on MBR with 4 primary partitions (no GPT or extended partitions required):

| Partition | Type / Suggested size | Purpose |
| --- | --- | --- |
| `p1` | `0x0c` FAT32, `192M–256M` | `RETROBOOT`: shared firmware, `config.txt`, `tryboot.txt`, `slot-a/`, `slot-b/` (each with kernel, dtb, overlays, `cmdline.txt`) |
| `p2` | `0x83` ext4 `ro`, fixed size | `rootfs_a` (Slot A; size to be chosen after measuring actual `full` `rootfs.ext4` size with headroom) |
| `p3` | `0x83` ext4 `ro`, identical to `p2` | `rootfs_b` (Slot B) |
| `p4` | `0x83` ext4 `rw`, `128M` (expandable on device) | `RETRODATA` (preserved across updates and rollbacks) |

### Files to update when implementing A/B + RAUC

1. `os/board/genimage.cfg`: enlarge `boot.vfat`, split `rootfs_a` (`p2`) and `rootfs_b` (`p3`), move `data` to `p4`.
2. `os/board/cmdline.txt`: split into Slot A (`root=/dev/mmcblk0p2`) and Slot B (`root=/dev/mmcblk0p3`).
3. `os/board/config-min.txt` and `os/board/config-full.txt`: switch via `os_prefix=slot-a/` (or `slot-b/`) with `tryboot.txt`.
4. `os/board/post-image.sh`: populate `slot-a/` (and initial `slot-b/`), preserve `RETRODATA` permissions and `uid/gid 320`.
5. `scripts/check-image.py`: currently hardcoded for 3 partitions `(0x0C, 0x83, 0x83)` with `RETRODATA` at `p3`; must be updated to verify 4 partitions `(0x0C, 0x83, 0x83, 0x83)` with `RETRODATA` at `p4`.
6. Buildroot / RAUC: enable RAUC, add `/etc/rauc/system.conf`, `/etc/rauc/keyring.pem` (public key only), and a systemd health-check unit to run `mark-good` after `retrocam.service` and `/data` pass checks.
7. `os/board/rootfs-overlay/etc/fstab`: no structural change required (`LABEL=RETRODATA` follows `p4`).

> **Prerequisite before editing `os/`**: confirm actual `min`/`full` `rootfs.ext4` sizes from a Buildroot build artifact so fixed `p2`/`p3` slot sizes neither overflow `genimage` nor waste SD space. Note that `.github/workflows/retrocam.yml` runs full `min`/`full` builds on every push (timeout 180 min).

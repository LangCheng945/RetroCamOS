# 研究與驗證紀錄

## RetroCam OS 2.1.0

- **桌面自動測試**。CMake／CTest 有六項，涵蓋影像處理、舊核心像素及封包對照、更新版本比較，以及 SDL 相機、相簿、列印、JPEG 和視覺快門。SDL 視覺訊號為模擬輸入。
- **離線模型驗證**。以 OpenCV Zoo 示範素材驗證 MediaPipe 手掌與 YuNet 人臉各有正偵測樣本。模型來源、授權與雜湊見 [模型清單](models/README.md)。單張測圖是行為檢查。
- **AArch64 交叉編譯驗證**。先前精簡設定的執行檔在 QEMU user mode 能載入並進入 framebuffer 初始化。真實 Pi 周邊與開機請另行測試。
- **HTTPS 與更新規則**。已用本機測試端點確認版本查詢接受明確信任的 CA、拒絕未受信任的憑證。Worker 範例使用 R2 測試替身測試回應。裝置部署與實際更新伺服器仍需驗收。

## 2026-12-22 · Cloudflare OTA 版本檢查端點部署驗證

- **基準版本**：`83184da`（`RetroCam OS 2.1.0`）。
- **變更內容**：於維護者 Cloudflare 帳號建立私有 R2 bucket（`retrocam-releases`）、上傳 `retrocam-os/arm64/stable/version`（`2.1.0\n`，6 bytes）、以 `cloudflare/release-worker.mjs` 部署 Worker（`retrocam-ota`，綁定 `RETROCAM_RELEASES`，`compatibility_date` `2026-12-21`，開啟 Observability Logs／Traces），並綁定自訂 HTTPS 網域。實際網域、帳號 ID 與憑證 ID 依 `AGENTS.md` 去識別化，不寫入公開 Git。
- **驗證環境**：Windows PowerShell `curl.exe --max-time 8`（不跟隨 redirect）。
- **驗證結果（遠端端點檢查通過）**：
  - `GET /retrocam-os/arm64/stable/version` → `200 OK`、`Content-Type: text/plain; charset=utf-8`、`Cache-Control: no-store`、`Content-Length: 6`、內容 `2.1.0\n`。
  - `GET /other` → `404 Not Found`。
  - `POST /retrocam-os/arm64/stable/version` → `405 Method Not Allowed`、`Allow: GET`。
- **狀態標記**：
  - Cloudflare 版本檢查端點部署與 HTTP 協定檢查：**已通過模擬／遠端端點測試**（非 Pi 實機）。
  - Pi 4B 實機 `RETROCAM_UPDATE_URL` 與 UI 版本檢查：**已實作但尚未驗證**。
  - A/B 雙槽、RAUC 簽章 bundle 下載、`tryboot` 切換與自動回滾：**尚未實作**。
- **AI 協助範圍**：由 Antigravity 透過 Cloudflare MCP 部署 R2／Worker／自訂網域並執行 HTTPS 驗證，同步更新專案紀錄文件。

## 2026-12-22 · A/B 分區設計盤點

- **基準版本**：`2898903`。
- **盤點範圍**：`os/board/genimage.cfg`、`cmdline.txt`、`config-min.txt`、`config-full.txt`、`post-image.sh`、`post-build.sh`、`rootfs-overlay/etc/fstab`、`scripts/check-image.py`、`.github/workflows/retrocam.yml`。
- **關鍵發現**：
  - 現有映像為 MBR 3 個主分區（`p1` `96M` FAT32 `RETROBOOT`、`p2` ext4 `ro` rootfs、`p3` `128M` ext4 `rw` `RETRODATA`）。
  - `rootfs` 已為唯讀、`data` 已用 `LABEL=RETRODATA` 獨立掛載，適合升級為 MBR 4 個主分區（`boot`、`rootfs_a`、`rootfs_b`、`data`）搭配 Pi 4B `os_prefix` + `tryboot.txt`。
  - `scripts/check-image.py` 目前寫死驗證 3 個分區與 `p3` 的 `RETRODATA` label，改為 A/B 時必須同步調整。
  - `.github/workflows/retrocam.yml` 在每次 `push` 都會觸發 `min`/`full` Buildroot 建置（timeout 180 分鐘）；修改 `os/` 前應先確認實際 `rootfs.ext4` 大小再固定 A/B slot 容量。
- **狀態標記**：A/B 雙槽實作與 RAUC 整合：**尚未實作**（本次為靜態設計盤點）。
- **AI 協助範圍**：由 Antigravity 檢視既有 Buildroot 與 CI 設定並整理修改清單至 `docs/ota.md`、`HANDOFF.md`、`CHANGELOG.md` 與本紀錄。

## 新增試驗

記錄公開 Git 提交、硬體型號、受測映像雜湊、環境、樣本、步驟與結果。請分開標示實機通過、模擬通過、已實作待驗證及尚未實作。效能方法見 [基準測試](BENCHMARK.md)，協議及 Linux 待驗項目見 [印表機協議](PRINTER_PROTOCOL.md)。

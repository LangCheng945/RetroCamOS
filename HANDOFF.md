# RetroCam OS 接手入口

這個儲存庫專門維護 Raspberry Pi 4B ARM64 的 RetroCam OS。相機程式、LVGL 模擬器、Buildroot 外部套件、模型與 GitHub Actions 位於同一專案根目錄。公開版本從 2.1.0 程式快照起始。

## 接手自查

1. 閱讀 [README](README.md)、[架構](ARCHITECTURE.md)、[印表機協議](PRINTER_PROTOCOL.md) 與 [已知問題](KNOWN_ISSUES.md)。
2. 依 README 安裝相依項目，執行 CMake 建置與 CTest。使用 ./build/retrocam --vision-demo 可預覽手掌快門和人臉追蹤。
3. 透過 scripts/build-os.sh 建置 min 或 full SD 映像。GitHub Actions 在成功後會提供產物。映像驗證與實機清單見 [OS 手冊](docs/retrocam-os.md)。
4. 相機辨識在 src/vision.cpp，版本檢查在 src/update.cpp，Cloudflare 範例在 cloudflare/release-worker.mjs。MXW01 相容演算法與傳輸位於 src/core。
5. **Cloudflare OTA 版本檢查現況（2026-12-22）**：已部署私有 R2 bucket、Worker 與自訂 HTTPS 網域並寫入初始版本 `2.1.0`（實際端點與帳號資訊依規範不提交至公開 Git）；HTTP 回應（200／404／405、無 redirect、`no-store`）已通過遠端驗證。更新版本號只需覆寫 R2 物件 `retrocam-os/arm64/stable/version`（`x.y.z`、`<= 32` bytes）。
6. **A/B 分區設計盤點（2026-12-22）**：已完成 `os/board/*` 與 `scripts/check-image.py` 檢視，建議維持 MBR 4 個主分區搭配 Pi 4B `os_prefix` + `tryboot.txt`，改動清單與前提（先確認 `full` 的實際 `rootfs.ext4` 大小）已記錄於 [OTA 手冊](docs/ota.md)。
7. 有待實機驗收的項目包括 Pi 開機、實際 MXW01 出紙、UVC 取像、觸控校正、eduroam、視覺辨識效能，以及 Pi 上以 `RETROCAM_UPDATE_URL` 實際執行版本檢查。完整 OTA 安裝（`manifest.json` + `.raucb` 下載、A/B 雙槽、`tryboot`、健康檢查與回滾）仍待實作。

更動後更新 [更新紀錄](CHANGELOG.md) 與 [研究與驗證紀錄](RESEARCH_LOG.md)。依 [工作規範](AGENTS.md) 保存測試條件與結果，保護校園帳密、個人裝置資料、私有發布端點與簽署金鑰。

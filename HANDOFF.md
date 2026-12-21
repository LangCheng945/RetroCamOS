# RetroCam OS 接手入口

這個儲存庫專門維護 Raspberry Pi 4B ARM64 的 RetroCam OS。相機程式、LVGL 模擬器、Buildroot 外部套件、模型與 GitHub Actions 位於同一專案根目錄。公開版本從 2.1.0 程式快照起始。

## 接手自查

1. 閱讀 [README](README.md)、[架構](ARCHITECTURE.md)、[印表機協議](PRINTER_PROTOCOL.md) 與 [已知問題](KNOWN_ISSUES.md)。
2. 依 README 安裝相依項目，執行 CMake 建置與 CTest。使用 ./build/retrocam --vision-demo 可預覽手掌快門和人臉追蹤。
3. 透過 scripts/build-os.sh 建置 min 或 full SD 映像。GitHub Actions 在成功後會提供產物。映像驗證與實機清單見 [OS 手冊](docs/retrocam-os.md)。
4. 相機辨識在 src/vision.cpp，版本檢查在 src/update.cpp，Cloudflare 範例在 cloudflare/release-worker.mjs。MXW01 相容演算法與傳輸位於 src/core。
5. 有待實機驗收的項目包括 Pi 開機、實際 MXW01 出紙、UVC 取像、觸控校正、eduroam 與視覺辨識效能。完整 OTA 安裝與 A/B 回滾仍待實作。

更動後更新 [更新紀錄](CHANGELOG.md) 與 [研究與驗證紀錄](RESEARCH_LOG.md)。依 [工作規範](AGENTS.md) 保存測試條件與結果，保護校園帳密、個人裝置資料、私有發布端點與簽署金鑰。

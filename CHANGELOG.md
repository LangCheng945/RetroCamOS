# 版本更新

## Unreleased

- 盤點 `os/board/*`、`scripts/check-image.py` 與 `.github/workflows/retrocam.yml`，於 [OTA 手冊](docs/ota.md)、[接手入口](HANDOFF.md) 與 [研究與驗證紀錄](RESEARCH_LOG.md) 記錄 A/B 雙槽（MBR 4 分區 + Pi 4B `tryboot`）目標設計與修改清單（尚未修改建置設定）。
- 部署 Cloudflare OTA 版本檢查端點（私有 R2 bucket、`retrocam-ota` Worker、自訂 HTTPS 網域，初始發布版本 `2.1.0`），並完成遠端 HTTPS 回應驗證；更新 [OTA 手冊](docs/ota.md)、[接手入口](HANDOFF.md)、[已知問題](KNOWN_ISSUES.md) 與 [研究與驗證紀錄](RESEARCH_LOG.md)。實際端點與帳號資訊依規範不寫入公開 Git。

## 2.1.0 · RetroCam OS 獨立發布

- Raspberry Pi 4B ARM64 Buildroot 外部專案、精簡及完整設定、systemd 服務和 GitHub Actions。
- LVGL 相機介面、SDL 模擬、JPEG／PPM、384px PBM、MXW01 相容模式、手掌快門與人臉追蹤。
- 完整版包含 eduroam 的 EAP 支援。系統更新頁可檢查 HTTPS 版本，A/B 安裝與回滾仍待實作。

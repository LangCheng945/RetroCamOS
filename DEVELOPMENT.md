# 開發與建置紀錄

RetroCam OS 以 Buildroot 2025.02.10 和 Raspberry Pi Linux 6.6 為基準，使用 systemd、LVGL、SDL2、OpenCV 和 BlueZ。公開儲存庫從 2.1.0 程式快照起始。

- 精簡映像提供 HDMI、Ethernet、SSH 和模擬相機。
- 完整映像加入 UVC、影像模型、BlueZ、Wi-Fi／EAP 與 SPI 顯示觸控配置。
- 系統映像驗證器檢查 FAT32 開機分割區、唯讀 ext4 根分割區及獨立的 RETRODATA 分割區。建置流程亦檢查相機執行檔的共享函式庫依賴。

桌面與映像建置指令見 [README](README.md)。開機與周邊驗收見 [OS 手冊](docs/retrocam-os.md)。測試結果見 [研究與驗證紀錄](RESEARCH_LOG.md)。

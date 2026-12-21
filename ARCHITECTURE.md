# RetroCam 架構與資料流

RetroCam OS 入口仍是 systemd 與 LVGL。相機後端以 Video4Linux 或模擬產生 RGB888。顯示採 Linux framebuffer 或 SDL2，觸控由 evdev 接入。完整部署與分割區結構見 [OS 手冊](docs/retrocam-os.md)。

拍攝將當前 RGB 影格保留為列印來源。啟用 JPEG 時以 OpenCV 品質 80 儲存彩色影格。保留 PPM 的操作在既有濾鏡後存檔。保留記憶體影格使儲存錯誤仍可獨立列印，也讓目前拍攝的 JPEG 與列印共用轉碼前像素。較早的 JPEG 由相簿解碼後列印。

RetroCam Core 由 retrocam_core 靜態程式庫提供。imaging.hpp 包含現有像素處理、Floyd–Steinberg、Sierra、MSB-first Raster 及預覽 API。core/v5x.hpp 提供預先縮放 luma 與 RGB 兩個入口，以及不依賴 BlueZ 的列印流程介面。legacy 目錄保留 v4.11 與 GitHub v4.10 完全一致的 Core 原始檔。

- Early Floyd 是從 0913cam 實驗版移植的整數誤差擴散與提亮，獨立保留供 PBM／預覽及歷史對照。
- MXW01 核心入口使用 384px luma，依序執行分段 gamma、增益、CLAHE、銳化及 Sierra-3。高度須為 8 的倍數。
- RGB 入口依 Linux RGB 亮度轉換後再縮放。為讓 8×8 CLAHE 的 tile 可完整分配，UI 輸入高度就近取 8 的倍數。這項 Linux 轉接不代表舊相機 YUYV 與新相機端到端同像素。
- 舊 Core 產出的 LSB-first 點陣轉成 MSB-first Raster 供 LVGL、PBM 與預覽共用。列印時將每 byte 轉回舊順序後切片。
- BlueZ 實作在 core/v5x_bluez.cpp，以 AE30 為範圍解析特徵值。現有外接印表機 profile 介面保留。

歷史來源與選擇見 [接手盤點](HANDOFF.md)，傳輸細節見 [印表機協議](PRINTER_PROTOCOL.md)。

## 視覺與更新檢查

LVGL 使用者執行緒最多保留一個辨識工作。工作每約 250 ms 取一張 RGB 影格，在背景跑 MediaPipe 手掌分數與 YuNet。以位置重疊和低通平滑選擇主要人臉。畫面位置框使用 LVGL overlay。手掌的停留／放開狀態機和一般拍照共用同一保存入口。只有完整版需要 OpenCV DNN 與 objdetect；最小版可保留資料模型以外的既有流程。

Update 模組使用獨立非同步工作查詢發行版本，沒有變更分割區、安裝軟體或重啟的權限。版本文字只供 UI 比對。可驗證的更新包與可回退的安裝交由後續受控的更新服務。

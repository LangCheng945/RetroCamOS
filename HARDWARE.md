# 硬體與相容性

| 裝置 | 版本與證據 |
| --- | --- |
| ESP32-S3 CAM MINI | 舊版 Arduino-ESP32 2.0.17、4 MB、Huge APP、OPI PSRAM。11/27 交接記錄 MXW01 曾實際出紙。 |
| ST7735S | 舊版 TFT CLK 39、MOSI 40、CS 11、DC 46，RST 依使用者回報接 EN。與舊版 SD 共用 CLK/MOSI，SD MISO 48、CS 47。快門 GPIO0。 |
| Raspberry Pi 4B ARM64 | 採 Buildroot、唯讀根及獨立資料分割區。SPI ILI9486 與 XPT2046 的參考接線見 OS 手冊。舊 ESP32 腳位不適用於 Pi。 |
| MXW01、384px | 歷史 v4.11 實機證據僅適用於交接紀錄的印表機與修正韌體。Linux 確認項目包括 Data characteristic 寫入、MTU、實際出紙、過程斷線和重連。 |

本輪無 GPIO、I²C 或 SPI 實體操作。Linux 真實相機與印表機尚待實驗室驗收。

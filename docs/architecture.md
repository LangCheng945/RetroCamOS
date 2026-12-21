# RetroCam 2.0 技術架構

## 模組與資源管理

- `imaging` 使用連續 RGB888 緩衝與逐列擴散誤差，提供可獨立編譯測試的影像 API。
- `devices` 管理照片、PBM spool、模擬資料及硬體介面。照片以 PPM 儲存，暫存檔與目的檔同目錄，以 rename 發布完整檔案。功能適用於本程式產生的 P6 PPM。
- `camera` 使 V4L2 擷取在背景執行緒執行，保留最新一張最多 640×480 的 RGB 影像，裝置開啟或讀取失敗時會重試。未指定裝置時使用合成畫面。
- `main` 在主執行緒管理 LVGL 與操作流程。480×24 RGB565 部分更新緩衝大小為 23,040 bytes。預覽以約 12 Hz 更新，顯示依原始比例縮放。照片、預覽與列印點陣緩衝依用途保留，未設定實機記憶體數字。
- `platform` 封裝輸入與顯示。SDL2 以 480×320 視窗模擬觸控與畫面。Linux framebuffer 可直接寫入 RGB565 或 XRGB8888，支援 line stride 與 framebuffer offset。evdev 讀取 ABS_X、ABS_Y 和 BTN_TOUCH。
- `bluez` 以 GIO 連到系統 D-Bus 的 BlueZ，與相機及 GUI 分開。實機 BLE 的裝置規格由外接 profile 提供。

## 影像處理與 PBM

Gamma 使用 `255 × (p/255)^(1/γ)` 的 256 格 LUT，預設 γ 為 1.8。均衡化以亮度 CDF 計算映射，將亮度差加回 RGB 並截到 0–255。全等亮度會保留原圖。銳化採用中心權重 5 與四鄰居權重 -1，邊界保留原像素。

Floyd–Steinberg 使用 7、3、5、1 權重除以 16。Sierra 使用三列、權重合計 32 的擴散核心。兩種演算法均由左至右掃描，閾值 128，超出影像的權重丟棄。

列印點陣先等比例縮至 384px 寬，再套用所選抖色。每列 48 bytes，每 byte 最左像素為 bit 7，1 表示黑點。PBM 的 P4 標頭後接逐列點陣。此格式可供檢視、單元測試及協議層轉碼；實際傳到裝置的資料格式依廠商協議。

## BLE

`Gatt::connect` 呼叫 BlueZ Device1.Connect，`Gatt::write` 呼叫 GattCharacteristic1.WriteValue，接受已解析的 D-Bus object path 和明確的 request/command 模式。單次 D-Bus 呼叫逾時為 10 秒。處理配對、服務解析與連線狀態；選擇 characteristic、確認 MTU 限制、分包、命令、流量控制與回覆的責任由廠商 profile 定義。現有傳輸介面可支援以寫入為主的協議；需要 Notify 或讀取的裝置須依正式文件擴充 `Gatt`。

有正式規格後，新增實作 `retro::makePrinterProtocol()` 的 C++ 來源，回傳 `PrinterProtocol`。用 `-DRETROCAM_PRINTER_PROFILE=/path/to/profile.cpp` 建置並以 `--ble-print` 執行。只有完成 profile 建置後，列印頁才可提交 BLE 工作。工作在背景執行，一次送一份。未提供 profile 時，`--ble-print` 會回報錯誤且完全不啟動 BLE。對應機型的紙盡、熱頭狀態、重連與列印結果仍需驗收。

## Raspberry Pi OS 部署

ARM64 原生建置需要 CMake、GIO 和 OpenCV 的開發檔。跨編譯時設定 `RETROCAM_TOOLCHAIN_FILE`，其 sysroot 必須包含目標 ARM64 的開發檔。可用 CMake 的 `RETROCAM_UVC`、`RETROCAM_BLUEZ` 選項調整依賴。完成後以 `scripts/deploy-arm64.sh /path/to/retrocam` 從 Pi 安裝和啟用服務。

`/etc/retrocam.env` 可設定 `RETROCAM_FB=/dev/fb1`、`RETROCAM_CAMERA=/dev/video0`、`RETROCAM_TOUCH=/dev/input/event0` 和 `RETROCAM_BATTERY=/sys/class/power_supply/BAT0/capacity`。電池供電裝置須由其驅動提供 0–100 的百分比。可在 `RETROCAM_TOUCH_ARGS` 傳入校正與座標變換，例如 `"--xmin 220 --xmax 3900 --ymin 230 --ymax 3870 --swap --invert-x"`，數值應由各自面板量測。Power off 透過受 systemd 監控的 runtime 檔案請求正常關機。

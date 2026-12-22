# RetroCam 2.0 / RetroCam OS

RetroCam 2.0 是為 Raspberry Pi 4B 設計的 480×320 相機介面。RetroCam OS 是同一套程式的 Buildroot ARM64 映像設定，採用 systemd、Linux framebuffer、evdev 和唯讀根檔案系統。桌面模擬器使用 SDL2，包含合成相機畫面、82% 模擬電量與 PBM 列印佇列。

## 桌面模擬器

在 Debian 或 Ubuntu 安裝相依套件並編譯。

```sh
sudo apt-get install build-essential cmake pkg-config libsdl2-dev libopencv-dev libglib2.0-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/retrocam --data ./data
```

預設下載已固定版本及 SHA-256 的 LVGL 9.3.0。離線可傳入 `-DRETROCAM_LVGL_SOURCE=/path/to/lvgl-9.3.0`。加入 `--camera /dev/video0` 可在 SDL 視窗使用 OpenCV 的 V4L2 相機。ESC 或關閉視窗可結束程式。

- **Camera** 顯示預覽並將濾鏡後的照片寫入 `data/photos/`。
- **Album** 從新至舊瀏覽已保存的照片，並將所選照片帶入列印頁。
- **Print** 預覽實際的 384px 點陣、切換 Floyd–Steinberg 或 Sierra，並在模擬模式輸出 `data/spool/*.pbm`。
- **Filters** 切換原圖、Gamma、直方圖均衡化、銳化、Floyd–Steinberg 或 Sierra。選擇會立即反映在相機畫面。
- **Settings** 顯示後端、資料目錄和印表機模式，提供二次確認的結束或關機操作。

### Wi-Fi 觸控介面預覽（選用）

```sh
./build/retrocam --wifi-demo --data ./data
ctest --test-dir build -R sdl_wifi_demo --output-on-failure
```

在 **Settings → Wi-Fi demo** 點選模擬掃描結果或手動輸入 SSID。鍵盤可切換小寫、大寫、數字與兩組符號，另有空白與退格；密碼預設遮蔽並可手動顯示。取消、離開頁面及模擬完成時會清除輸入的密碼。請只使用假資料。

這是 **SDL 離線原型**：掃描結果和連線狀態均為模擬，無法偵測或連接實際網路，不會修改或保存網路設定、也不影響離線拍照。實機觸控、網路後端、重開機連線及繁中介面未完成。

BLE 真實列印須提供特定型號的正式 GATT 及列印資料協議。預設程式採用 PBM spool。串接方式請見 [BLE 協議介面](docs/architecture.md#ble)。

## RetroCam OS

下列指令在 x86_64 Linux 建置 ARM64 SD 映像。先建置 `min`，燒錄到 Pi 4B 並用 HDMI、Ethernet 和模擬相機確認開機。再建置 `full` 與逐一啟用外接硬體。

```sh
sudo apt-get install build-essential bc bison flex cpio rsync unzip wget file patch gettext python3 libncurses-dev libssl-dev libelf-dev gawk curl
./scripts/build-os.sh min
./scripts/build-os.sh full
```

成功後 `build-os-<profile>/images/` 包含 `retrocam-os.img` 和 `retrocam-os.img.sha256`。GitHub Actions 成功時會發布對應的壓縮映像及檢查碼。映像驗證、燒錄、SSH 初始設定、面板線路與實機驗收步驟均列在 [RetroCam OS 手冊](docs/retrocam-os.md)。

使用 Raspberry Pi OS ARM64 時，可改用 `scripts/build-arm64.sh` 與 `scripts/deploy-arm64.sh` 部署應用程式。請參考 [技術架構](docs/architecture.md) 和 [開發紀錄](DEVELOPMENT.md)。

## 舊版 Core 與 MXW01

相容模式使用 v4.11 WifiSetup 的高速點陣演算法和 11/27 已核對的命令序列。在列印頁可切換至 MXW01 Sierra 或 Early Floyd 並輸出 PBM。開啟真實傳輸須指定已辨識的 BlueZ Device1 object path：

```sh
./build/retrocam --jpeg --mxw01 /org/bluez/hci0/dev_XX_XX_XX_XX_XX_XX
```

JPEG 功能需要 OpenCV imgcodecs。新相簿可同時讀取舊 PPM 與本機 JPEG。OS 可在 /data/retrocam.env 設定 RETROCAM_JPEG=1 與 RETROCAM_MXW01。請選擇一種列印 profile。

[交接盤點](HANDOFF.md) · [架構](ARCHITECTURE.md) · [MXW01 協議](PRINTER_PROTOCOL.md) · [硬體](HARDWARE.md) · [基準測試](BENCHMARK.md) · [已知問題](KNOWN_ISSUES.md) · [更新紀錄](CHANGELOG.md) · [研究紀錄](RESEARCH_LOG.md)

## 手掌快門、人臉追蹤與系統更新

使用 USB 相機時，點相機頁的 **Palm** 或 **Face** 啟用。Palm 偵測到手掌持續約 600 ms 以上、且至少有三次連續觀測才拍照，移開手後才會重新待命。Face 在取景畫面標示並平滑追蹤一張臉，照片不會加上定位框。前者是手掌存在偵測，手勢分類與身分辨識未啟用。完整 Pi 版會安裝模型；桌面可用 **--camera /dev/video0 --models ./models**。

沒有相機時，可執行 **./build/retrocam --vision-demo**，再點 Palm 或 Face。此模式使用模擬訊號。進入 **Settings → System update** 可檢查 HTTPS 版本來源。Cloudflare 設定與 A/B 安裝狀態見 [更新手冊](docs/ota.md)，模型與授權見 [模型紀錄](models/README.md)。

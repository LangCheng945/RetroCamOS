# RetroCam OS 實機手冊

## 版本與開機流程

`os/` 是獨立 BR2_EXTERNAL。基準使用 Buildroot 2025.02.10、Raspberry Pi Linux 6.6 系列、Bootlin AArch64 glibc 工具鏈與 systemd。兩版本均提供 HDMI KMS framebuffer、OpenSSH、Ethernet DHCP 與 LVGL 開機畫面。精簡版以模擬相機啟動。完整設定新增 USB UVC/OpenCV、Wi-Fi/BT 韌體、BlueZ、GPIO/I2C 工具、SPI LCD/觸控驅動和 Device Tree Overlay。

韌體從 FAT 啟動分割區讀取 Pi 4B DTB 與 `Image`。核心以唯讀模式掛載第 2 分割區，systemd 依標籤將第 3 分割區掛載到 `/data`。相機檔案、PBM、SSH 主機金鑰、Wi-Fi 設定和 BlueZ 資料放在可寫分割區。服務以 `retrocam` 帳號啟動 LVGL，先顯示 RetroCam OS 標題再開啟取景器。主機無 HDMI 時須提供可用 SPI framebuffer。HDMI framebuffer 比 480×320 大時，應用畫面會顯示在左上角。加上核心參數 `systemd.mask=retrocam.service loglevel=7` 可保留 HDMI 除錯主控台。

## 驗證與燒錄


1. 從成功的 Buildroot 建置資料夾或 GitHub Actions 取回映像及 SHA-256。壓縮檔先用 `sha256sum -c retrocam-os.img.xz.sha256` 比對，解壓後用 `sha256sum -c retrocam-os.img.sha256` 確認原始映像。
2. 用 `python3 scripts/check-image.py retrocam-os.img` 驗證 MBR、FAT、兩個 ext4 分割區和 RETRODATA 標籤。這項驗證只涵蓋映像版面與檔案系統簽章。
3. 用 Raspberry Pi Imager 的 **Use custom** 將原始映像燒錄至 SD 卡。選對 SD 卡，燒錄會清除該卡原有資料。
4. 重新插卡，以 Linux 掛載 RETRODATA，將維護者的公開金鑰寫入 `ssh/authorized_keys`。目錄應為 root 擁有且權限 0700，檔案權限 0600。開機後 sshd 會在資料分割區產生主機金鑰。Ethernet 連上 DHCP 網路後，使用路由器提供的 IP 及 `ssh root@<ip>` 登入。SSH 僅使用公鑰。
5. 需要 Wi-Fi 時，在資料分割區準備 `wifi/wpa_supplicant.conf`，含正確的國家代碼、網路設定與 0600 權限。使用完整版本，並從 `ip link` 確認介面名稱。若映像上名稱不同於 `wlan0`，請調整 wpa_supplicant 單元名稱及 drop-in 再建置。
   校園網路使用 802.1X 時，依 [eduroam 設定手冊](eduroam.md) 安裝正式 CA 與校方連線設定。

## SPI 面板及 XPT2046

完整映像將 Overlay 放在 `overlays/retrocam-panel.dtbo`。目前採用下列參考線路。只有確認模組電壓、背光供電與腳位後，才在開機分割區 `config.txt` 取消 `dtoverlay=retrocam-panel` 的註解。不同產品的 ILI9486 模組可能有不同初始化順序或 SPI 介面電路，應依模組規格調整 Overlay 或驅動。

| 訊號 | Pi SoC GPIO | 40-pin 接頭 |
| --- | ---: | ---: |
| SPI0 SCLK | 11 | 23 |
| SPI0 MOSI | 10 | 19 |
| SPI0 MISO | 9 | 21 |
| LCD CS0 | 8 | 24 |
| XPT2046 CS1 | 7 | 26 |
| LCD D/C | 24 | 18 |
| LCD RESET，低有效 | 25 | 22 |
| XPT2046 PENIRQ，下降緣 | 17 | 11 |

面板以 16 MHz、RGB565、90° 參考設定運行，觸控以 2 MHz 運行。若需要外部上拉，依面板規格使用 3.3 V 邏輯範疇。SPI0 的 CE0 和 CE1 已由面板及觸控使用。其他 SPI 裝置應使用另一匯流排或重新定義 chip select。服務優先選擇 ILI9486 framebuffer，並使用 udev 建立的 `/dev/input/retrocam-touch`。請量測四角後在 `/data/retrocam.env` 設定 raw 軸範圍、交換及反轉參數，再重新啟動服務。

## 實機驗收清單

- [ ] Pi 4B HDMI 先燒錄精簡版。確認可看到開機標題及取景畫面，服務復原與 Ethernet SSH 可用。
- [ ] `findmnt /` 顯示 `ro`，`findmnt /data` 顯示 `rw`。確認重新開機後照片、print spool 和 SSH 主機金鑰保留。
- [ ] 完整版未啟用 Overlay 時先驗證 HDMI、UART 除錯需求與 Wi-Fi DHCP。確認 `bluetoothctl show` 找得到內建控制器，掃描和配對狀態可持久保存。
- [ ] 核對面板腳位後啟用 Overlay，確認 `/sys/class/graphics/fb*/name`、RGB 色序、480×320 方向、刷新時閃爍及觸控四角校正。
- [ ] 確認 `/dev/video0` 為 UVC 裝置，測試預覽、拍照、拔插恢復、相簿與五種濾鏡。
- [ ] 檢查 I2C 裝置、GPIO 線路和空閒 SPI 匯流排，避免與面板共用已分配的輸出腳位。
- [ ] 用 384px 測試圖檢查模擬 PBM 的 MSB 順序與黑白極性。取得型號與協議後再驗證真實 BLE 列印、分包、連續列印、缺紙與重連。
- [ ] 完成正式照片寫入後，從設定頁確認關機。等待 systemd 完成關閉與卸載，再切斷電源。檢查資料分割區重開後正常。

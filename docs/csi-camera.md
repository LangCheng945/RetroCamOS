# 排線鏡頭（CSI）試驗後端

這個分支新增 Linux 的 opt-in 取像方式，不改 USB 預設、不修改已發布的映像，也不變更觸控校準。CSI 取像透過系統相容的 `rpicam-vid` / libcamera，以 640×480、12 fps 讀取 RGB 預覽用畫面；目前照片也來自預覽，不代表已實作感光元件的全解析度拍照。

## 在已有相機工具的 Pi 上驗證

1. 關機拔電後才插拔排線。依實際模組型號選用對應的相機設定；目前手上的感光元件型號還未驗證，不能直接認定是 OV5647 或 IMX219。
2. 在已有相機工具的 Raspberry Pi OS 先執行 `rpicam-hello --list-cameras`，確定列出實際感光元件。若只是指令不存在，不能判定鏡頭損壞。[Raspberry Pi 官方相機文件](https://www.raspberrypi.com/documentation/accessories/camera-software.html)
3. 在這個分支編譯 RetroCam 後執行 `./build/retrocam --camera csi --data ./data`。若是在部署後使用可寫資料分割區，則在 `/data/retrocam.env` 設 `RETROCAM_CAMERA=csi`，再重新啟動服務。回復 USB 時改回 `RETROCAM_CAMERA=/dev/video0`。
4. 確認實際燈光變化與取景畫面一致，拍一張並回相簿查看照片。若未拿到首張影像，應顯示錯誤而非 POST 的 OK。拔插測試前必須斷電。

## RetroCam OS 完整版的實驗套件

舊版已發布的映像沒有相機工具。本分支在 Buildroot 2025.02.10 的 full profile 啟用 `BR2_PACKAGE_LIBCAMERA_APPS`（套件現名 rpicam-apps 1.5.0）及 `BR2_PACKAGE_LIBCAMERA_PIPELINE_RPI_VC4`（libcamera 0.4.0）；精簡版不新增相機套件。全版預設仍使用 USB，設定 `RETROCAM_CAMERA=csi` 才走 CSI。沒有另外設定相機感光元件時不要假設它已啟用。若確認自動偵測無效且型號相符，在 boot FAT 的 `config.txt` 使用 `camera_auto_detect=0` 加**一個**對應 overlay，如 `dtoverlay=ov5647` 或 `dtoverlay=imx219`；搭配 A/B bench image 必須讓正常與試開機兩份設定一致。

影像編譯完成後先驗 `rpicam-hello --list-cameras`，再驗非 root 的 RetroCam service 能取得畫面。若 root 查得到但 app 查不到，檢查實際 media、v4l2 與 DMA heap 讀寫權限，不要改成用 root 跑相機程式。這個分支的預設 Buildroot 仍是原本單根分割區版面；要併入 A/B 試燒交付物須另做 A/B 組裝及驗證。

Linux 模擬驗證：`sh tests/csi-camera.sh`。測試分段管線資料、640×480 I420 紅色畫面的轉換、找不到擷取工具時的提示、來源卡住後的回復，並確認原本模擬模式沒有被改變。USB 真機、SPI 畫面及 CSI 感光元件仍須在 Pi 驗收。

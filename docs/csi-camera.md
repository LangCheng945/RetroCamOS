# 排線鏡頭（CSI）試驗後端

這個分支新增 Linux 的 opt-in 取像方式，不改 USB 預設、不修改已發布的映像，也不變更觸控校準。CSI 取像透過系統相容的 `rpicam-vid` / libcamera，以 640×480、12 fps 讀取 RGB 預覽用畫面；目前照片也來自預覽，不代表已實作感光元件的全解析度拍照。

## 在已有相機工具的 Pi 上驗證

1. 關機拔電後才插拔排線。依實際模組型號選用對應的相機設定；目前手上的感光元件型號還未驗證，不能直接認定是 OV5647 或 IMX219。
2. 在已有相機工具的 Raspberry Pi OS 先執行 `rpicam-hello --list-cameras`，確定列出實際感光元件。若只是指令不存在，不能判定鏡頭損壞。[Raspberry Pi 官方相機文件](https://www.raspberrypi.com/documentation/accessories/camera-software.html)
3. 在這個分支編譯 RetroCam 後執行 `./build/retrocam --camera csi --data ./data`。若是在部署後使用可寫資料分割區，則在 `/data/retrocam.env` 設 `RETROCAM_CAMERA=csi`，再重新啟動服務。回復 USB 時改回 `RETROCAM_CAMERA=/dev/video0`。
4. 確認實際燈光變化與取景畫面一致，拍一張並回相簿查看照片。若未拿到首張影像，應顯示錯誤而非 POST 的 OK。拔插測試前必須斷電。

## RetroCam OS 映像仍缺的部分

已發版的 Buildroot 映像未包含相容的 `rpicam-vid` 工具；不能只增加 `RETROCAM_CAMERA=csi` 就使用。要產生可燒錄的完整支援映像，還須整合相容的 libcamera VC4 pipeline、IPA/調校檔和 capture 工具，確認相機裝置節點的服務權限，及依實際模組核對核心與 boot 設定。不能直接把其他 Linux 發行版的可執行檔單獨複製進系統替代這些相依套件。

Linux 模擬驗證：`sh tests/csi-camera.sh`。測試分段管線資料、640×480 I420 紅色畫面的轉換、找不到擷取工具時的提示、來源卡住後的回復，並確認原本模擬模式沒有被改變。USB 真機、SPI 畫面及 CSI 感光元件仍須在 Pi 驗收。

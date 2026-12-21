# MXW01 高速點陣協議

來源為 v4.11 WifiSetup 的 initPrinterCommands、printV5xData 及 endPrintCommand，搭配 11/27 交接文件中的 AE01 修正。服務與 characteristic 均使用 Bluetooth base UUID 0000xxxx-0000-1000-8000-00805f9b34fb。

| UUID | 角色 |
| --- | --- |
| AE30 | 印表機服務 |
| AE01 | Write Without Response 控制 |
| AE03 | Write Without Response 資料 |
| AE02 | Web 原型選用的原始通知診斷。可觀察資料，不據此推測 ACK 或重送。 |

| 步驟 | v4.11 預設高速點陣 |
| --- | --- |
| 初始化 | 2221a70000000000、2221b10001000000ff、2221a10001000000ff、2221a200010080017fff。每條命令後 300 ms。 |
| 開始 | 2221a9000400 + big-endian 高度兩 bytes + 30000000。命令延遲後再等 1200 ms。 |
| 資料 | 每列 48 bytes，1 是黑點，最左為 bit 0。每 480 bytes 送一包，尾包用實際剩餘長度。每包後等 60 ms。 |
| 結束 | 2221ad000100000000，命令延遲後再等 3000 ms。 |

舊 ESP32 明確要求 MTU 503。Linux 使用 BlueZ AcquireWrite 取得實際 ATT MTU。低於 483 時，在送出第一條命令前結束，維持已知的 480-byte 分片。AE02 在支援 AcquireNotify 時選用，僅診斷。動態通知流量控制、灰階印刷、濃度實驗及 QR 疊圖不在本次移植範圍。

在已知裝置上先用 BlueZ 配對並辨識 Device1 object path，再用 **--mxw01** 搭配該路徑。OS 可將 RETROCAM_MXW01 設在 /data/retrocam.env。沒有指定時仍以 PBM 模擬。連線、特徵值、MTU 或資料送出失敗會回報錯誤並釋放本次連線，不自動重送。畫面「sent」只表示應用程式送完序列，實際紙本須驗收。

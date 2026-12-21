# RetroCam 開發規範

- 開始前讀 HANDOFF.md、ARCHITECTURE.md、PRINTER_PROTOCOL.md 與 KNOWN_ISSUES.md，核對工作樹、Git 提交和來源版本。
- ESP32 廣泛取像、相機 GPIO、Wi-Fi 及周邊程式保持原樣。Pi OS 以現有 Buildroot BR2_EXTERNAL、systemd 與 LVGL 為基準。
- 舊 Core 的來源、輸入、位元順序和測試樣本應可逐一追溯。不要把歷史停用實驗或函式名稱作為已確認的協議。需要更改實機列印協議時，先取得可核查的資料。
- 未取得確認前，不可改動面板或其他周邊占用的 GPIO。讀取診斷時不主動掃描匯流排或改變腳位模式。
- 保護 Wi-Fi 設定、憑證、私用 URL、裝置地址及未同意公開的照片。只提交必要程式碼、公開規格與去識別化測試資料。
- 每次提交更新 HANDOFF.md、CHANGELOG.md、RESEARCH_LOG.md 及相關技術文件。記錄資料來源、Git SHA、測試指令、測試環境、AI 協助範圍及原始證據位置。
- 每項結果標示已通過實機測試、已通過模擬測試、已實作但尚未驗證、尚未實作其中之一。編譯與靜態檢查另外記錄。勿將韌體歷史案例視為目前 Linux 版本的結果。

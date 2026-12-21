# RetroCam OS 的 eduroam 設定

完整映像在 Buildroot 2025.02.10 啟用 wpa_supplicant 的 EAP／802.1X。精簡映像仍以 Ethernet 為主。既有 systemd Wi-Fi 服務從 /data/wifi/wpa_supplicant.conf 讀取設定，將校園網路設定放在資料分割區，可在後續系統更新中保留。

## 取得校方設定

使用校方 IT 或 [eduroam CAT](https://cat.eduroam.org/) 提供的設定。確認外層 EAP 類型、內層認證方式、帳號 realm、CA 憑證，以及預期的 RADIUS 伺服器網域。只有校方指定 PEAP 加 GTC 時，才使用下面的範例。若校方指定 TTLS、PEAP 加 MSCHAPv2 或 EAP-TLS，依官方文件更改相應欄位。EAP-TLS 所需的客戶端憑證與私鑰也應保留在 Pi 上。

## 首次安裝

1. 用 Ethernet 或另一個已知 Wi-Fi 取得維護連線，並確認系統時間正確。若沒有可用網路，用可信的本地時間來源先校時，讓 TLS 可以檢查憑證有效期限。
2. 將校方 CA 安裝到 /data/wifi。用 root 放置 wpa_supplicant.conf，目錄權限設為 0700，設定與私鑰檔設為 0600。若已有 Wi-Fi 設定，可依校方規則追加 network 區塊並保留原有網路作為維護備援。
3. 維持 CA 和伺服器網域驗證。Wi-Fi 帳密只在本機設定，勿寫入 Git、映像或 Cloudflare 更新包。

以下欄位都是佔位值。請用正式資料替換，校方若未要求 anonymous_identity，可省略該行。

```ini
country=TW
ctrl_interface=DIR=/run/wpa_supplicant

network={
    ssid="eduroam"
    key_mgmt=WPA-EAP
    eap=PEAP
    identity="YOUR_ACCOUNT@YOUR_REALM"
    anonymous_identity="anonymous@YOUR_REALM"
    password="REPLACE_ON_DEVICE"
    ca_cert="/data/wifi/eduroam-ca.pem"
    domain_suffix_match="radius.example.edu"
    phase2="auth=GTC"
}
```

開始測試時，保持 Ethernet 或本地 console 可用，執行以下指令。這些指令假設 Wi-Fi 介面沿用映像預設的 wlan0。

```sh
systemctl restart wpa_supplicant@wlan0.service
wpa_cli -i wlan0 get_capability eap
wpa_cli -i wlan0 status
ip address show wlan0
ip route
journalctl -u wpa_supplicant@wlan0.service -b --no-pager
```

## 驗收與 OTA

先確認 RSSI 與 SSID，再確認 wpa_state 為 COMPLETED、EAP 狀態成功、取得 IP，且能解析 DNS 並透過 HTTPS 存取更新來源。測試期間可保留 Ethernet 管理連線，但應確認更新流量實際走 wlan0。校園網路可能依各校政策限制目的地，能連上 eduroam 後仍需分開測試 Cloudflare 的可達性。

日誌與截圖送出前，遮蔽帳號、realm 及裝置識別資訊。正式驗收需使用 Pi 4B 和目標校園網路。這份變更提供 802.1X 編譯支援及設定方法；A/B OTA 安裝與實機 eduroam 驗證各自有獨立驗收項目。

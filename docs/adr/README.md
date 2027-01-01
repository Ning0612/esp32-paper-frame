# Architecture Decision Records

會影響硬體接線、partition、持久資料格式、跨 task ownership、安全邊界或
對外 API 的決策，使用 ADR 固定。小型實作細節留在程式與測試，不為每個
函式建立 ADR。

## 與其他文件的權威關係

已接受且未被取代的 ADR 是跨模組、硬體、持久格式與安全決策的權威來源；
新 ADR 取代舊決策時，必須保留歷史檔案並明確標示 `Supersedes`。目前 API、
WebUI、儲存、天氣、認證與 binary format 的操作契約位於 `docs/` 主題文件；
`docs/archive/IMPLEMENTATION_PLAN.md` 只做追溯，`hardware/VALIDATION.md` 只做證據
紀錄，`docs/archive/Guild.md` 只保留原始需求 provenance。

## 開源公開範圍

ADR 是本專案的公開設計決策歷史，建議保留在開源 repository。公開 ADR 應
說明已接受、被取代或拒絕的決策、影響範圍與理由，讓貢獻者理解「為什麼」
而不只看到目前的實作。

ADR 不應包含密碼、API key、session token、Wi-Fi credential、真實裝置識別、
私人路徑或未脫敏的內部 log。原始討論、私人測試紀錄與尚未形成決策的草稿
應留在 repository 外；被取代的 ADR 可保留，但必須標明 superseded 與取代它的
文件。開源貢獻流程請見根目錄的 `CONTRIBUTING.md`。

## 命名

```text
NNNN-short-imperative-title.md
```

編號遞增且不重用。已接受 ADR 不原地改寫結論；若決策改變，以新 ADR
取代並在兩份文件互相連結。

## 必要段落

```markdown
# ADR-NNNN：標題

- Status: proposed | accepted | superseded
- Date: YYYY-MM-DD
- Supersedes: none | ADR-NNNN

## Context
## Decision
## Consequences
## Verification
```

## Index

- [ADR-0001：建立專案技術與授權基線](0001-project-foundations.md)
- [ADR-0002：固定 ESP32-S3-N16R8 開發 profile](0002-esp32-s3-n16r8-profile.md)
- [ADR-0003：固定 Phase 2 顯示器接線與 driver contract](0003-fix-phase2-display-integration.md)
- [ADR-0004：凍結 imagefs-preserving partition layout](0004-freeze-image-preserving-partitions.md)（layout 與其 SHA-256 仍有效；`webfs` 的用途已由 ADR-0016 改為 reserved）
- [ADR-0005：WeatherWorker HTTPS 契約與狀態列渲染基線](0005-weather-worker-and-status-bar.md)（「字型與圖示授權」的圖示部分已被 ADR-0013 取代；「Rate limit / 更新頻率」子決策與 location/language 欄位已被 ADR-0014 取代）
- [ADR-0006：感測器 driver 來源與在場/離席判定機制](0006-sensor-drivers-and-presence.md)（單一光敏電阻的判定與 `GET /api/v1/sensors` 的 `light` schema 已被 ADR-0018 取代）
- [ADR-0007：PBKDF2 迭代次數與同步登入決策（G6 收斂）](0007-auth-pbkdf2-iterations-and-sync-login.md)
- [ADR-0008：OTA 韌體來源、TLS 信任、Rollback 確認時機與 Release 慣例](0008-ota-github-releases-and-rollback.md)（Context 第 1 條「OTA 不做 webfs」已被 ADR-0016 取代）
- [ADR-0009：PFR1 Payload 壓縮與 PFC1 目錄容量上限](0009-pfr1-payload-compression-and-catalog-cap.md)（`kCatalogMaxEntries` 部分已被 ADR-0010 取代）
- [ADR-0010：撤銷 PFC1 目錄容量上限拉高，維持 48 筆](0010-revert-catalog-cap-raise-ram-constraint.md)
- [ADR-0011：PFR1 壓縮功能的 PSRAM／flash cache-disable 交錯安全性調查](0011-psram-flash-cache-disable-safety.md)
- [ADR-0012：RAM 重構後重新拉高 PFC1 目錄容量上限至 64 筆](0012-raise-catalog-cap-after-ram-reclaim.md)（取代 ADR-0010 的 `kCatalogMaxEntries` 部分）
- [ADR-0013：天氣圖示改用轉檔自第三方 OFL-1.1 素材的點陣圖](0013-weather-icon-bitmaps-from-third-party-ofl-source.md)（取代 ADR-0005「字型與圖示授權」的圖示部分）
- [ADR-0014：天氣更新改為面板刷新觸發，WebUI 改用地圖選點](0014-weather-panel-refresh-cadence-and-map-picker.md)（取代 ADR-0005「Rate limit / 更新頻率」子決策與 location/language 欄位）
- [ADR-0015：開機首張真實圖片等待 NTP／天氣就緒或逾時](0015-first-image-waits-for-ntp-and-weather.md)（Update 2026-08-23：空圖庫的 welcome frame 在取得區網 IP 後重畫一次）
- [ADR-0016：WebUI 資產 gzip 後編入 app image，webfs 分割區轉為 reserved](0016-embed-webui-assets-in-firmware.md)（取代 ADR-0008 Context 第 1 條）
- [ADR-0017：設定載入的降級邊界與中央記錄的寫入規則](0017-config-degradation-boundaries.md)
- [ADR-0018：光敏電阻擴充為兩個獨立通道，兩顆都變暗才判定為暗](0018-dual-photoresistor-channels.md)（取代 ADR-0006 的單一光敏判定與 `light` schema；增修 ADR-0003 的 G2 保留腳位表）
- [ADR-0019：把「畫面已上到面板」與「面板已進入 deep sleep」分開回報](0019-separate-frame-displayed-from-panel-slept.md)（取代 ADR-0003 Verification 的「成功 result 只能在 driver 回報 deep sleep 後發布」；driver 行為本身不變）
- [ADR-0020：光敏電阻 ADC 飽和只是診斷資訊，不再排除離席判定](0020-light-clip-is-diagnostic-not-presence-gate.md)（取代 ADR-0006／ADR-0018 的「saturated 不得觸發離席」條款，`saturated` 列舉值拆分為 `low_clipped`／`high_clipped`）
- [ADR-0021：採用 Open-Meteo 合併請求與四天預報](0021-use-open-meteo-weather.md)（部分取代 ADR-0005、0014、0015）
- [ADR-0022：僅取用目前天氣並恢復單列狀態列](0022-show-current-weather-only.md)（部分取代 ADR-0021）

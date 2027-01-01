# ADR-0021：採用 Open-Meteo 合併請求與四天預報

- Status: partially superseded by [ADR-0022](0022-show-current-weather-only.md)（請求欄位、預報快取與面板配置）
- Date: 2027-01-01
- Supersedes: [ADR-0005](0005-weather-worker-and-status-bar.md) 的來源、快取欄位與狀態列配置、[ADR-0014](0014-weather-panel-refresh-cadence-and-map-picker.md) 的金鑰與設定版本、[ADR-0015](0015-first-image-waits-for-ntp-and-weather.md) 的空金鑰處理

## Context

相框需要和 [pico-paper-clock 的天氣模組](https://github.com/Ning0612/pico-paper-clock/blob/a25fb4daa81106bbaef577b508f2b43dc22d2757/src/weather.py)
共用相同的資料來源與預報語意。相框有固定高度的狀態列，另有室內感測器、
攝氏／華氏選項與既有的圖片格式。

## Decision

以一次免金鑰的 Open-Meteo HTTPS 請求取得目前天氣和五天預報。
依 Pico 的 WMO 分組選擇相框既有點陣圖示，保留 Dashboard 的室外濕度欄位。
面板按當地日期取未來最多四天，將日期與 IP 分行，保留原有的圖片區域。
沿用相框的面板刷新觸發、TLS 信任和重試機制。完整欄位與錯誤分類見
[天氣契約](../WEATHER.md)。

## Consequences

天氣開關取代金鑰。新機預設停用，升級時保留有效 v2 設定的啟用狀態。
停用視為首次天氣工作已結束，輪播不必為此等到逾時。儲存 v3 後降回舊版
需要重新設定天氣。已啟用的裝置升級後將把座標送給新的資料提供者。

## Verification

以 `pio test -e native` 檢查 URL、WMO 分組、整包解析、換日、降級與
設定相容性，以 `pio run` 建置韌體。實機驗證另見
[硬體驗證紀錄](../hardware/VALIDATION.md)。

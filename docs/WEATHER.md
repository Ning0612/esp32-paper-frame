# 天氣資料與顯示契約

在 WebUI「天氣與時間」勾選「啟用天氣與預報」，選擇座標、單位與 NTP
伺服器後儲存。不需要 API 金鑰。啟用後裝置會把座標送至
[Open-Meteo](https://open-meteo.com/)，地圖選點的 OSM 圖磚請求則由瀏覽器發出。
停用天氣不影響時間同步或圖片輪播。若時間同步服務已啟動，更換 NTP
伺服器後需重新開機才會套用。天氣頁「服務狀態」的「重新整理」可讀取
最新狀態，不會觸發新的天氣請求。

## 取用與快取

`pf_weather` 以 ESP-IDF 憑證套件驗證 HTTPS，向
`https://api.open-meteo.com/v1/forecast` 發出一次 GET。單次網路讀寫逾時為
5 秒，分段回應的總時間可能更長。回應緩衝區可容納 4095 個資料位元組。

| 參數 | 值 |
| --- | --- |
| `latitude`、`longitude` | 微度轉成十進位度，保留六位小數 |
| `current` | `temperature_2m,weather_code,relative_humidity_2m` |
| `daily` | `weather_code,temperature_2m_mean,precipitation_probability_max` |
| `forecast_days` | 5，通常包含今天 |
| `timezone` | UTC 用 `UTC`，整點用反號的 `Etc/GMT`，例如 UTC+8 用 `Etc/GMT-8`。非整點用 `auto` 依座標決定，可能與裝置的固定偏移不同 |
| `temperature_unit` | `metric` 用 `celsius`，`imperial` 用 `fahrenheit` |

目前溫度、WMO 天氣碼和五筆按日期遞增的完整預報一起更新。濕度缺值時
Dashboard 回傳 `null`。如同 Pico，預報中個別降雨機率為 `null` 時顯示 0%，
缺陣列或筆數不足則拒絕整包。狀態 API 的 `observed_at_epoch_s` 沿用成功抓取時間。

| WMO 天氣碼 | 狀態 | 既有圖示代號 |
| --- | --- | --- |
| 0 | Clear | 01d |
| 1、2、3 及其他未知數字碼 | Clouds | 03d |
| 45、48 | Fog | 50d |
| 51、53、55、56、57 | Drizzle | 09d |
| 61、63、65、66、67、80、81、82 | Rain | 10d |
| 71、73、75、77、85、86 | Snow | 13d |
| 95、96、99 | Thunderstorm | 11d |

沿用 [ADR-0014](adr/0014-weather-panel-refresh-cadence-and-map-picker.md)
的面板觸發方式。首次等待 SNTP 同步或逾時，之後在面板接受刷新、儲存天氣
設定或更換時區時喚醒。取得資料不會額外觸發全刷。相同設定下抓取失敗時，
保留上次成功的整包資料，從 10 秒開始指數退避，最多左移 6 位（640 秒）。
成功後停止自動重試。快取超過一小時在狀態列加紅色星號。

更換座標、溫度單位或時區時清除舊快取。儲存天氣設定時，若裝置正在連線
或送出 GET，會先等待這個階段結束，最多重試 100 次，每次間隔 50 毫秒。
若仍忙碌，回傳 HTTP 503 `weather_config_busy`，保留原設定，請稍後重試。
儲存天氣或時區設定都不必等待回應標頭或本文。停用時，裝置先清除快取，
再回覆儲存成功。停用成功後不再送出天氣請求，也不會發布之前的回應。

| `last_failure` | 意義 | 網際網路可達性 |
| --- | --- | --- |
| `disabled` | 已停用，清除快取，不發出請求 | 不變 |
| `network` | 沒有 HTTP 回應，或本機準備失敗 | 連線失敗為 unreachable，本機錯誤不變 |
| `http_error` | 非 200、傳輸中斷但已收到狀態碼，或回應過大 | reachable |
| `parse_error` | 格式錯誤、資料不完整或無法記錄時間 | reachable |
| `none` | 初始狀態或成功 | 成功後為 reachable |

## 面板

40 像素高的橫向與直向狀態列共用同一份快取。左半部顯示當地日期、星期、
IP、目前天氣圖示與室外溫度，有室內讀值時另列 DHT22 的攝氏溫度與濕度。
右半部四格依裝置當地日期，從左到右對應明天至第四天。缺少某天的預報時，
該格留白。各格顯示圖示、日均溫（截去小數）與當日最高降雨機率。
日期未同步或四格都沒有預報時，回到單列配置。圖庫與照片尺寸不變。

## 設定相容性

`GET /api/v1/weather/config` 的 `data.weather` 含 `configured`、`enabled`、
`latitude_e6`、`longitude_e6`、`units` 和 `ntp_server`。POST 以表單傳後四項
及 `enabled=1` 或 `enabled=0`，省略開關時保留原狀。舊的 `api_key` 欄位會被
拒絕。成功回應為 `{"ok":true,"data":{"saved":true}}`。

NVS 的 `pf_weather/settings` 保持相同大小與 CRC32 計算範圍。首次設定預設停用。
讀取有效 v2 時，舊金鑰非空表示已啟用，座標、單位與 NTP 保留。金鑰不進入
執行期設定，也不送給 Open-Meteo。下一次儲存天氣設定時寫入 v3，
原保留欄位記錄開關，舊金鑰區域填零。降回 v2 韌體會因版本不符使用預設值。
設計取捨見 [ADR-0021](adr/0021-use-open-meteo-weather.md)。

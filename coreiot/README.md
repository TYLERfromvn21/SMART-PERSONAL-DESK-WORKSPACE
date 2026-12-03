# Cau hinh CoreIOT (ThingsBoard)  ->  T11, T12, T13, T14

> Giao dien CoreIOT co the khac mot chut tuy phien ban; cac buoc duoi day theo ThingsBoard 3.x/4.x.

## 1. Tao 2 thiet bi
| Thiet bi | Dung cho | Token dan vao |
|---|---|---|
| `smart-desk-node` | YoloUNO | `firmware/include/config.h` -> `COREIOT_TOKEN` |
| `smart-desk-actuator` | YoloUNO 2 (relay ao, qua Gateway) | bien moi truong `COREIOT_TOKEN` khi chay `gateway/gateway.py` |

Devices -> (+) Add device -> vao thiet bi -> **Copy access token**. Luu lai **Device ID** (copy ID) cua ca hai cho app Flutter.

## 2. Khoa du lieu (telemetry)
**smart-desk-node**: `temperature, humidity, light, distance, motion, presence, posture (good|too_close|absent), posture_conf, sit_minutes, pomodoro_min, break_alert, fan, fan_auto, rgb_auto, rssi, uptime`
(+ `ble_link`, `relay1..relay4` = relay ao cua YoloUNO 2 nhan qua BLE)
**smart-desk-actuator**: `online, temperature, humidity, light, distance, motion, relay1..relay4`

## 3. RPC (lenh dieu khien)
`smart-desk-node`: `setFan(true|false)`, `setFanAuto(bool)`, `setRgb("#RRGGBB"|"auto"|{r,g,b})`, `showMessage({"text":"...","secs":10})`, `resetPomodoro`, `setPomodoro(minutes)`, `setRelay1..setRelay4(bool)` / `allOff` (qua BLE toi YoloUNO 2), `getState`
`smart-desk-actuator`: `setRelay1..setRelay4(bool)`, `getRelay1..getRelay4`, `setRelay({"channel":1,"state":true})`, `allOff`, `allOn`, `getState` (xem `gateway/README.md`)

## 4. Dashboard (T11)
Dashboards -> Create -> them 2 entity alias: `desk` (device smart-desk-node) va `act` (smart-desk-actuator).
| Widget | Alias | Khoa |
|---|---|---|
| Latest values / Cards (Nhiet do, Do am, Anh sang) | desk | temperature, humidity, light |
| Time-series line chart | desk | temperature, humidity, distance |
| Value card + mau theo gia tri (posture) | desk | posture, sit_minutes, break_alert |
| Switch control (RPC) "Quat" | desk | method `setFan` (kieu: boolean) |
| Switch control "Den ban" | act | method `setRelay1` |
| Switch control "Quat lon" | act | method `setRelay2` |
| Alarms table | desk | tat ca alarm |
Chup anh dashboard + video dieu khien lam bang chung T11.

## 5. RuleChain (T12) - tao Rule Chain ten `SmartDesk`
Rule Chains -> (+) -> tao `SmartDesk`; sau do dat lam **rule chain cua Device profile** (Device profiles -> default -> Default rule chain) hoac noi tu Root Rule Chain bang node *Rule chain*.

Luong chinh:
`Input -> Message Type Switch -> [Post telemetry] -> 4 nhanh Script Filter song song`

| Nhanh | Script Filter (file trong `rule_chain_scripts/`) | Neu True |
|---|---|---|
| Nong -> bat quat | `fan_on_filter.js` | Script Transform `rpc_fan_on.js` -> node **rpc call request** |
| Mat -> tat quat | `fan_off_filter.js` | Script Transform `rpc_fan_off.js` -> **rpc call request** |
| Phong toi -> bat den (relay 1) | `dark_filter.js` | Transform `rpc_lamp_on.js` -> **change originator** (Entity by name: `smart-desk-actuator`; neu khong co tuy chon nay thi dung Related entity) -> **rpc call request** |
| Ngoi lau / ngoi qua gan -> nhac | `break_filter.js` | **Create alarm** (xem muc 6) |

Meo: cac script loc dung chinh gia tri `fan` trong telemetry nen khong gui lenh lap lai.
Dat `LOCAL_AUTO_DEFAULT=false` trong `config.h` de quat chi do RuleChain dieu khien.

## 6. Canh bao (T13)
1. Node **Create alarm**: type `BREAK_NEEDED`, severity `WARNING`, details: `{"sit_minutes": msg.sit_minutes}`.
   Tuong tu `TOO_CLOSE` (dieu kien `msg.posture == 'too_close'`) va `HIGH_TEMP` (`msg.temperature >= 35`).
2. Tu quan he **Created** noi toi node **Send email** (hoac **REST API call** sang Telegram):
   - URL: `https://api.telegram.org/bot<BOT_TOKEN>/sendMessage`
   - Body: `{"chat_id":"<CHAT_ID>","text":"Ban da ngoi ${sit_minutes} phut, hay nghi!"}`
3. (Tuy chon) node **Clear alarm** khi dieu kien het.
Email can cau hinh SMTP: System settings -> Mail server.

## 7. OTA (T14)
1. Doi `FW_VERSION` trong `config.h` (vd `1.0.1`), chay `pio run`.
2. File: `firmware/.pio/build/yolo_uno/firmware.bin`.
3. CoreIOT: **OTA updates** -> Add package: Title = `smart-desk-fw`, Version = `1.0.1`, Type Firmware, upload file .bin.
4. Devices -> `smart-desk-node` -> **Device profile** (hoac tung thiet bi) -> gan Assigned firmware = package vua tao.
5. Thiet bi tu tai ve (xem Serial `[OTA]`), trang thai `fw_state` di tu DOWNLOADING -> UPDATED.
Lan dau flash bang cap USB ban `1.0.0`, sau do moi cap nhat qua OTA.

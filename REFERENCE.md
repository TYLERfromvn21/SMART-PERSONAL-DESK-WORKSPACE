# Smart Desk reference

See [DEMO.md](DEMO.md) for wiring, flash commands, and live or mock demos.

## CoreIOT setup

Create two devices in **Devices**. Use the `smart-desk-node` token in the Desk Node firmware or simulator and the `smart-desk-actuator` token in the PC Gateway.

### Dashboard (T11)

Create or import a dashboard and bind the single-entity aliases `desk` to `smart-desk-node` and `act` to `smart-desk-actuator`. [ThingsBoard widget configuration](https://thingsboard.io/docs/user-guide/widgets/)

| Widget | Alias | Telemetry or RPC |
|---|---|---|
| Cards and charts | `desk` | `temperature`, `humidity`, `light`, `distance`, `posture`, `sit_minutes`, `break_alert` |
| Fan buttons | `desk` | `setFan(true)` and `setFan(false)` |
| Lamp and Sensor Node fan switches | `act` | `getRelay1` / `setRelay1` and `getRelay2` / `setRelay2` |
| Alarms table | `desk` | Desk Node alarms |

### Rule Chain and alarms (T12–T13)

Keep **Post telemetry → Save Time Series** in the Root Rule Chain. Add a parallel **Post telemetry** connection to a **Rule Chain** node targeting `SmartDesk`. At its input, filter telemetry with `return metadata.deviceName === "smart-desk-node";`. Connect the **True** output to the branches below using the [rule scripts](coreiot/rule_chain_scripts/). [ThingsBoard Rule Engine](https://thingsboard.io/docs/user-guide/rule-engine/)

| Condition | Filter | True branch |
|---|---|---|
| Temperature ≥ 30 °C, fan off | `fan_on_filter.js` | `rpc_fan_on.js` → **RPC Call Request** |
| Temperature ≤ 28.5 °C, fan on | `fan_off_filter.js` | `rpc_fan_off.js` → **RPC Call Request** |
| Light < 20%, desk occupied | `dark_filter.js` | `rpc_lamp_on.js` → **Change Originator** → **RPC Call Request** |
| Light ≥ 30%, or vacant desk with a light reading | `lamp_off_filter.js` | `rpc_lamp_off.js` → **Change Originator** → **RPC Call Request** |
| Sitting timer reached | `break_filter.js` | **Create Alarm** → `BREAK_NEEDED` |
| Close posture | `return msg.posture === "too_close";` | **Create Alarm** → `TOO_CLOSE` |
| Temperature ≥ 35 °C | `return msg.temperature >= 35;` | **Create Alarm** → `HIGH_TEMP` |

Use `WARNING` severity for the alarms. Target `smart-desk-actuator` as the originator for the lamp commands and set `LOCAL_AUTO_DEFAULT=false` on the Desk Node for cloud fan control. The simulator's `hot` scenario targets about 32 °C. [ThingsBoard related-device RPC flow](https://thingsboard.io/docs/recipes/send-rpc-to-related-device/)

### Optional Gateway API mode (T15)

Create `smart-desk-gateway` with **Is gateway** enabled. Set `COREIOT_MODE` to `gateway` and `COREIOT_TOKEN` to that device's token before starting the Gateway. Set a different `SUBDEVICE_NAME` if `smart-desk-actuator` is already in use. [Gateway configuration](gateway/config.py)

## TinyML data and training (T04)

`yolo_uno_tinyml` classifies posture on the ESP32-S3 using median distance and PIR motion fraction from 20 samples at about 5 Hz. Inference runs every five samples after the first window. Sequence gaps or intervals outside 100–300 ms restart the window. Two matching predictions confirm a posture change. A steady window spans about 3800 ms in the serial log.

The [bundled weights](firmware2/include/posture_model_weights.h) classified 600/600 held-out synthetic windows. Measure field accuracy with independent real recordings. Run `python tinyml/train_posture.py --synthetic` to regenerate the bundled weights.

### Collect and retrain

Close the Sensor Node serial monitor and replace `COM5` with its port.

```powershell
pio run -d firmware -e collect -t upload --upload-port COM5
python -m pip install -r tinyml/requirements.txt
python tinyml/collect_csv.py COM5 good 30
python tinyml/collect_csv.py COM5 too_close 30
python tinyml/collect_csv.py COM5 absent 30
```

The collector writes each clip to the current directory. Repeat for 3–5 minutes per class near 5 Hz. Put whole clips from separate sessions in `tinyml/data/train` and `tinyml/data/test`, with all three labels in each directory. The trainer prints a held-out confusion matrix and replaces the weights header.

```powershell
python tinyml/train_posture.py --train-dir tinyml/data/train --test-dir tinyml/data/test
```

Reflash the Sensor Node with its BLE environment and the Desk Node with `yolo_uno_tinyml`. Confirm `training=recorded_csv` on Serial. Record the dataset source and test results in the report.

### Optional Edge Impulse export

Use a time-series impulse at 5 Hz with a 4000 ms window and 1000 ms increase, `dist` then `motion`, **Flatten**, and **Classification (Keras)**. Export an Arduino library into `firmware2/lib/`, set `EI_HEADER` in `firmware2/include/config.h`, and upload with `pio run -d firmware2 -e yolo_uno_ei -t upload --upload-port COM6`. [Edge Impulse CSV format](https://docs.edgeimpulse.com/tools/specifications/data-acquisition/csv)

## Protocols and troubleshooting

| Area | Reference |
|---|---|
| BLE | Sensor Node advertises as `YOLO-UNO-SENSOR-1`. The [contract](firmware/include/ble_contract.h) defines UUIDs, the JSON payload, and relay commands such as `R1=1` and `ALL=0`. |
| Relay outputs | R1 uses onboard LED GPIO 48, R2 uses D7, R3 uses the onboard RGB LED, and R4 stores state only. [Pin and MQTT topic configuration](firmware/include/node_config.h) |
| Local MQTT | Broker listens on port 1883. Topics end in `/telemetry`, `/status`, and `/cmd` under `smartdesk/actuator/`. Inspect messages with `docker exec desk-mosquitto mosquitto_sub -t "smartdesk/#" -v`. |
| CoreIOT | Desk Node telemetry and RPC. [State serialization](firmware2/src/global.cpp), [MQTT and RPC](firmware2/src/net_task.cpp), [Gateway actuator RPC](gateway/gateway.py) |
| N06 | SQLite stores `events` and `samples`. GET endpoints include `/api/live`, `/api/events`, `/api/samples`, `/api/stats`, and `/api/export.csv`. [App routes and detector](dashboard/dashboard/app.py), [thresholds](dashboard/dashboard/config.py) |

If a sensor stops responding, check its shield pin labels and `[SENSOR]` values. For the light sensor, check A0/A1 and `LIGHT_INVERT`. If the Gateway cannot see the Sensor Node, verify its `LOCAL_MQTT_HOST` and LAN access to port 1883. If it cannot see the Desk Node, test the Desk Node's `/api/state` URL directly.

For offline N06 charts, download Chart.js from the `dashboard/dashboard/` directory while Internet access is available.

```powershell
curl.exe -fL -o static/chart.umd.min.js https://cdn.jsdelivr.net/npm/chart.js@4.4.1/dist/chart.umd.min.js
```

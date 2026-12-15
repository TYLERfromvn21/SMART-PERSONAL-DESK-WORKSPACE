# Smart Desk demo

Run PowerShell commands from the repository root unless a block changes directories. Use a separate terminal for each server and serial monitor. For mock tests, jump to [Gateway](#pc-gateway-t08), [CoreIOT](#coreiot-t11t13), or [Event dashboard](#event-dashboard-n06).

## 1. Wire and flash both boards

Power off before wiring and verify the shield labels and module ratings. Level-shift any 5 V ultrasonic ECHO signal before connecting it to an ESP32-S3 GPIO. [ESP32-S3 electrical characteristics](https://documentation.espressif.com/esp32_s3_datasheet_en.pdf#page=64)

| Board | Module | Signal pins |
|---|---|---|
| Sensor Node | DHT20 | SDA GPIO 11, SCL GPIO 12 |
| Sensor Node | Ultrasonic sensor | TRIG D3 (GPIO 6), ECHO D4 (GPIO 7) |
| Sensor Node | PIR | D5 (GPIO 8) |
| Sensor Node | Analog light sensor | A0 (GPIO 1) |
| Desk Node | Optional I2C LCD | SDA GPIO 11, SCL GPIO 12, address `0x21` |
| Desk Node | Optional mini fan | D7 (GPIO 10) |

In a PlatformIO terminal, connect each board separately and use `pio device list` to identify its port. The examples use `COM5` for the Sensor Node and `COM6` for the Desk Node. If VS Code installed PlatformIO but PowerShell cannot find it, run `$env:Path = "$env:USERPROFILE\.platformio\penv\Scripts;$env:Path"`.

```powershell
pio device list
if (-not (Test-Path firmware/include/config.h)) {
    Copy-Item config.example.h firmware/include/config.h
}
```

- **Sensor Node** ([config example](config.example.h)). Set `WIFI_SSID`, `WIFI_PASS`, and `LOCAL_MQTT_HOST` for the Gateway demo. Use the PC's LAN IPv4 address from `ipconfig`.
- **Desk Node** ([config.h](firmware2/include/config.h)). Set `WIFI_SSID` and `WIFI_PASS` for the local web server. Set `COREIOT_TOKEN` to the `smart-desk-node` token for CoreIOT.

Use the same LAN for the PC and Wi-Fi-enabled boards. Keep credentials out of commits and close serial monitors before uploading.

```powershell
pio run -d firmware -e yolo1_sensor_wifi -t upload --upload-port COM5
pio run -d firmware2 -e yolo_uno_tinyml -t upload --upload-port COM6
```

Use `yolo1_sensor` instead of `yolo1_sensor_wifi` for BLE-only tests. Run each monitor in its own terminal, then reset the board if you need startup logs.

```powershell
pio device monitor -d firmware -e yolo1_sensor_wifi --port COM5
pio device monitor -d firmware2 -e yolo_uno_tinyml --port COM6
```

## 2. Demo BLE, TinyML, and the local web server

Open <http://smartdesk.local> or the IP printed in the Desk Node's `[WEB]` serial log. Use the same URL below.

```powershell
$deskUrl = "http://smartdesk.local"
Invoke-RestMethod "$deskUrl/api/state"
Invoke-RestMethod "$deskUrl/api/relay?ch=1&on=1"
Invoke-RestMethod "$deskUrl/api/relay?ch=1&on=0"
```

| Task | Action and evidence |
|---|---|
| **T03 — BLE** | Move a target in front of the ultrasonic sensor. Show the changing distance and `ble_link: true` in `/api/state`. Toggle R1 with the commands above and show the Sensor Node LED and `[RELAY] BLE` log. |
| **T04 — TinyML** | Hold a target at 50–70 cm for `good`, then 20–25 cm for `too_close`, then clear the beam for `absent`. Hold each state for at least six seconds. Capture `[AI] TinyML mode`, the three predictions, confidence, and `inference_ms` on the Desk Node. The bundled model was trained on synthetic windows. |
| **T07 — On-device web and sensor assembly** | Show the wiring, `[SENSOR] DHT20 OK`, and changing sensor readings in the local page. Turn on the fan or send a short ASCII message to the LCD. |

## OTA firmware update (T14)

1. Flash the Desk Node over USB once with its Wi-Fi credentials and CoreIOT device token. Confirm MQTT connects and note the running version and next OTA slot size in its boot log.
2. Increase `FW_VERSION` in `firmware2/include/config.h`, keeping `FW_TITLE` unchanged. Run `pio run -d firmware2 -e yolo_uno_tinyml` and use `firmware2/.pio/build/yolo_uno_tinyml/firmware.bin`. Use the same firmware environment as the installed build.
3. In CoreIOT, create an OTA firmware package using the exact firmware title and new version. Choose **MD5** for the package checksum and assign the package to `smart-desk-node`. Keep the Desk Node powered and connected while it downloads.
4. Capture `DOWNLOADING → DOWNLOADED → VERIFIED → UPDATING`, the restart, and `UPDATED` with the new `current_fw_version`. Check BLE and the local web page again after the restart.

## PC Gateway (T08)

Start Docker Desktop first. For the CoreIOT bridge, enable the commented token line with the `smart-desk-actuator` token. Set `DESK_URL` to the Desk Node IP if its hostname does not resolve.

```powershell
docker compose -f gateway/docker-compose.yml up -d
python -m pip install -r gateway/requirements.txt
$env:DESK_URL = "http://smartdesk.local"
# $env:COREIOT_TOKEN = "<smart-desk-actuator token>"
python gateway/gateway.py
```

Open <http://localhost:8080>. The recorded Gateway demo uses the **Smart Desk - IoT Gateway** dashboard, with **Connections**, **Sensor Node - virtual relays**, **Desk Node**, and **Gateway event log**. Use that name for footage showing this page. For a relay-control demonstration, show the Sensor Node online, then toggle R1 and capture the LED or the board's `[RELAY] MQTT` log.

For mock data, run `python gateway/sim_node.py` in a separate terminal. Show changing Sensor Node readings and toggle R1 to see the simulator acknowledge the command. Stop the simulator before using the real Sensor Node.

## CoreIOT (T11–T13)

Set up the tenant before the demo. See [CoreIOT setup](REFERENCE.md#coreiot-setup). With real boards connected, use `smart-desk-node` for Desk Node telemetry and `smart-desk-actuator` for the Gateway's relay controls.

| Task | Action and evidence |
|---|---|
| **T11 — Dashboard** | Show telemetry cards and charts updating, then toggle R1 from a widget and show the Sensor Node LED respond. |
| **T12 — Rule Chain** | While seated, cover the light sensor below 20% and uncover it to reach 30%. Show the lamp turn on and off through the Gateway. The fan rule switches on at 30 °C and off at 28.5 °C. |
| **T13 — Alarms** | Hold the close posture for `TOO_CLOSE`. For `BREAK_NEEDED`, set the sitting timer to one minute on the local web page, reset it, and remain seated. Show the alarm and matching telemetry. |

To feed the tenant without the Desk Node, run the simulator in its own terminal.

```powershell
python -m pip install -r gateway/requirements.txt
$env:COREIOT_TOKEN = "<smart-desk-node token>"
python coreiot/sim_desk_node.py
```

Type `hot` or `cool` for the fan rule, `close` for the posture alarm, and `good` followed by `break` for the break alarm. For `dark` and `bright`, run the Gateway and Sensor Node simulator with the actuator token set in the Gateway terminal. Stop the Desk Node simulator before using the real board.

## Event dashboard (N06)

The separate N06 interface on port 8090 combines event history and charts with live Gateway diagnostics, Sensor Node readings, and desk and relay controls. Start the Gateway first for real data and controls. Cite N06 only for evidence captured on that interface.

```powershell
Set-Location dashboard/dashboard
python -m pip install -r requirements.txt
```

Choose one mode and run the commands in that directory.

| Mode | PowerShell environment values |
|---|---|
| Real readings | `$env:MOCK = "0"` and `$env:DB_PATH = "smartdesk_events.db"` |
| Mock | `$env:MOCK = "1"` and `$env:DB_PATH = "smartdesk_mock.db"` |

```powershell
python app.py
```

At <http://localhost:8090>, check **Data source: Gateway** in real mode. Start from `good`, move closer for `TOO_CLOSE`, and return for `POSTURE_RECOVERED`. Capture the filtered event log and export CSV. The Gateway defaults to `http://localhost:8080`. Set `GATEWAY_URL` for another address or `DESK_URL` for direct fallback.

In mock mode, click **+ Test event** to verify recording and CSV export immediately.

## Measurement capture and report

Run the measurement tool from the repository root. Install `pyserial`, `requests`, and `matplotlib` in the Python environment used for the tool.

```powershell
python -m pip install pyserial requests matplotlib
python -m serial.tools.list_ports
```

Build and flash the current Sensor Node firmware (`yolo1_sensor` or `yolo1_sensor_wifi`) and Desk Node firmware (`yolo_uno_tinyml`). Use the port names on your PC and close any serial monitors using those ports.

```powershell
python measurements.py capture --task "BLE and TinyML" --sensor COM5 --desk COM6 --duration 180 --interactive
```

Type `good`, `too_close`, or `absent` when the intended posture is in place. Hold it for the time printed by the tool. The default is 5 seconds to settle and up to 8 more seconds to find two consecutive matching predictions. `--label good` records an initial label when starting without interactive input. To measure OTA, start capture before assigning the update in CoreIOT. Build the update with a new `FW_VERSION` and this measurement instrumentation. Keep capture running through reboot and version confirmation. Increase `--duration` and `--ota-timeout` as needed.

```powershell
python measurements.py video --video trial-01.mp4 --trial-id V1 --dashboard Gateway --start 3.200 --end 3.633
python measurements.py power readings.csv
python measurements.py synthetic
python measurements.py report
```

Video times are seconds on one recording and refer to the physical stimulus and the matching change on the selected dashboard. The power CSV header is `trial_id,voltage_v,current_a,timestamp_s`. The timestamp column is optional, and an absent voltage or current can be left blank. Power readings appear in the raw and per-trial exports. The synthetic command evaluates the current built-in model weights on generated samples. It leaves the weights file intact.

Each recording creates a numbered directory such as `measurement_runs/Test 1` with `settings.json` and `raw_events.jsonl`. The report includes a settings snapshot, raw events, per-trial outcomes, summary statistics, class counts, confusion matrices, and charts for the available measurements. Use `python measurements.py report --help` for the target keys and pass `--target "METRIC=VALUE"` once per target you want recorded. Use `--root PATH` before the command to start an independent set of numbered runs.

Gateway footage can support a video estimate when the stimulus and display change are both visible. The N06 timing rows remain blank when there are no paired N06 observations. The report describes the BLE observation windows and OTA version matching.

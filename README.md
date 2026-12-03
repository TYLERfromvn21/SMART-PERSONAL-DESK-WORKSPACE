# Smart Personal Workspace Desk

IoT course project (HCMUT, Semester 261). A smart study desk that monitors the environment and sitting habits, warns about sitting too close to the screen or for too long, automates the fan and lamp, and can be monitored and controlled remotely.

## System architecture

```
 YoloUNO 1 - Desk Node (firmware2/)  --WiFi/MQTT--------------------------->  CoreIOT "smart-desk-node"
  LCD, RGB LED, fan, local web server (T07), TinyML (T04), OTA (T14)            |  Dashboard (T11)
        ^  BLE (T03): sensor data up, relay commands down                       |  RuleChain (T12), Alerts (T13)
        v                                                                       |  RPC (remote control)
 YoloUNO 2 - Sensor/Actuator Node (firmware/)                                   |
  ultrasonic, PIR, DHT20, light, 4 virtual relays                               |
        --WiFi/MQTT (local)--> Mosquitto --> Gateway on PC (T08/T10) --MQTT---->+  "smart-desk-actuator"
                                               |                                   (or gateway API, T15)
                                               +--> Event Dashboard (N06): detects, records and reviews events
```

## Repository structure

| Folder | Content | Criteria | Owner |
|---|---|---|---|
| `firmware2/` | YoloUNO 1 desk node (FreeRTOS tasks, LCD, local web server, OTA, MQTT to CoreIOT, BLE central) | T04, T07, T14 | Member A |
| `firmware/` | YoloUNO 2 sensor/actuator node: sensors, BLE peripheral, virtual relays, optional MQTT to the gateway | T03 | Member B |
| `ble/` | BLE link documentation: contract, commands, test steps | T03 | Member B |
| `gateway/` | Python IoT Gateway (Mosquitto + Flask): aggregates data, bridges to CoreIOT, monitoring and control UI | T08, T10 (T15) | Member B |
| `tinyml/` | Data collection and Edge Impulse training/export for posture classification | T04 | Member B |
| `coreiot/` | CoreIOT dashboard setup, RuleChain scripts, alerts, OTA package steps | T11, T12, T13 | Member C |
| `dashboard/` | Custom web dashboard that detects, records and reviews events (Flask + SQLite) | N06 (bonus) | Member C |

## Team roles and criteria

| Role | Responsibilities | Criteria | Points |
|---|---|---|---|
| **Member A: Firmware** | Sensors, LCD, RGB LED and fan on the YoloUNO; local web server; MQTT to CoreIOT; OTA | T07, T14 | 1.0 + 2.0 = 3.0 |
| **Member B: BLE, AI, Gateway** | Second YoloUNO as BLE sensor/actuator node with virtual relays; collecting data and training the TinyML model; Gateway and its monitoring UI | T03, T04, T08 | 1.5 + 1.0 + 1.0 = 3.5 |
| **Member C: Cloud and Dashboard** | CoreIOT dashboard, RuleChain, threshold alerts; custom event dashboard | T11, T12, T13, N06 | 1.0 + 1.0 + 0.5 = 2.5, plus 1.0 bonus |

Total: 3.0 + 3.5 + 2.5 = **8.0** points, plus the N06 bonus (capped at 1.0).
T08 (Gateway) and T04 (running the model on the device) are implemented anyway as a safety margin.

Shared work between roles:
- **T04**: B trains and exports the model, A integrates it into the firmware (`tinyml/README.md`, step B3).
- **N06**: the dashboard reads from the Gateway, so B should have the Gateway running before C tests with real data. C can develop with `MOCK=1` in the meantime.

## Getting started (every team member)

```
git clone https://github.com/<account>/<repo>.git
cd <repo>
git config user.name  "Your Name"
git config user.email "your-github-email@example.com"
```

Create your own firmware config from the repository root (it holds your WiFi password and device token, so it is **not** committed):

```
# Windows (PowerShell / cmd)
copy config.example.h firmware\include\config.h
# macOS / Linux
cp config.example.h firmware/include/config.h
```
Then edit `firmware/include/config.h`: `WIFI_SSID`, `WIFI_PASS`, `COREIOT_TOKEN`.
For the Gateway, pass the token through an environment variable instead of writing it into a file:
```
set COREIOT_TOKEN=your_actuator_device_token        # PowerShell: $env:COREIOT_TOKEN="..."
```
Share real tokens through the team chat, never through the repository.

## Run order (test each step before moving on)

1. **CoreIOT**: create two devices (`smart-desk-node`, `smart-desk-actuator`) and copy their tokens (`coreiot/README.md`, section 1).
2. **Firmware (desk node, YoloUNO 1)**: `cd firmware2 && pio run -t upload && pio device monitor`.
   - `[SENSOR] DHT20 OK ...` on Serial and a rotating LCD means sensors and display work.
   - Open `http://smartdesk.local` (or the IP printed on Serial) to check the local web server (T07).
   - Telemetry should appear on CoreIOT under Latest telemetry.
3. **CoreIOT dashboard, RuleChain, alerts**: `coreiot/README.md`, sections 4 to 6.
4. **BLE sensor/actuator node (YoloUNO 2)**: `ble/README.md`. `cd firmware && pio run -e yolo1_sensor_wifi -t upload`; the desk node logs `[BLE] connected to sensor`.
5. **Gateway**: `gateway/README.md`. `cd gateway && docker compose up -d && pip install -r requirements.txt && python gateway.py`, then open http://localhost:8080 (no board yet: `python sim_node.py`).
6. **Event dashboard**: `cd dashboard && pip install -r requirements.txt && python app.py`, then open http://localhost:8090.
   Try it without hardware: `MOCK=1 python app.py` (PowerShell: `$env:MOCK="1"; python app.py`).
7. **TinyML**: `tinyml/README.md`. **OTA**: `coreiot/README.md`, section 7.

## Git workflow for the team

Everyone works in the same repository, each person mostly inside their own folders, so merges rarely conflict.

Daily routine:
```
git pull                                   # get the latest code
git checkout -b feature/short-name         # one branch per feature, e.g. feature/ota
# ... work and test inside your own folders ...
git add firmware/                          # add only your own folders
git commit -m "firmware: add OTA update via CoreIOT"
git push -u origin feature/short-name
```
Then open a **Pull Request** into `main` on GitHub. A teammate reviews it and merges. `main` should always be in a working state.

Rules:
- **Do not use `git add .`.** Add only the folders you own, so you never push secrets or someone else's files.
- **Never commit `firmware/include/config.h`** (it is in `.gitignore`). Edit `config.example.h` only when you add a new setting, and keep placeholder values in it.
- **Commit often, with clear messages** (`folder: what changed`). The course grades the commit history to confirm each member's contribution, so do not let one person commit for the whole team and do not rewrite history with force pushes.
- **Shared files** are this `README.md` and `firmware/include/global.h` (when a field is added to `DeskState`). Tell the team before editing them and run `git pull` right before you start.
- **If Git reports a conflict:** open the file, keep the correct parts, delete the `<<<<<<<`, `=======` and `>>>>>>>` lines, then `git add` and `git commit`.
- If a secret was committed by mistake: run `git rm --cached firmware/include/config.h`, commit, and **rotate the leaked token** in CoreIOT (Devices, Manage credentials).

## Pin check (do this before debugging sensors)

The GPIO numbers in `config.h` follow the shield labels (D3=6, D4=7, D5=8, D7=10, A0=1). Only I2C (11/12), the NeoPixel (45) and the LED (48) were confirmed by the original sample code.
If a sensor does not react, open the Serial Monitor, watch the `[SENSOR] ... Light= Dist= PIR=` line, wave a hand or cover the light sensor, and change the pin accordingly:
- Ultrasonic: try swapping `TRIG` and `ECHO`.
- A Grove port labelled `D4-D3`: the signal may be the first or the second pin of the pair.
- Light sensor: try A0 and A1 (GPIO 1 and 2), and toggle `LIGHT_INVERT`.

## Changes compared with the original sample code

- `glob_temperature` and `glob_humidity` became a mutex-protected `DeskState g_state` (`global.h`).
- One FreeRTOS task per function, communicating through the shared state and a queue (`tasks.h`).
- A dedicated mutex for the I2C bus, shared by the DHT20 and the LCD.
- The LCD no longer calls `clear()` every cycle (no flicker) and shows several pages and warnings.
- Task stack sizes raised to 3 to 12 KB (2 KB is too small once WiFi and MQTT are used).
- The `DHT20` and `LiquidCrystal_I2C` libraries are kept as provided, in `firmware/lib/`.

## Notes for the report

- State clearly which parts reuse the provided samples (DHT20, LiquidCrystal_I2C, the FreeRTOS structure) and which parts the team wrote.
- State the extent to which AI tools were used for programming and writing.
- Include the self-assessment table: T03, T04, T05, T07, T08, T10, T11, T12, T13, T14 (T15 if the gateway API mode is demonstrated), plus N06, with evidence (screenshots, logs, video, source code) for each.
- Include the task assignment table based on the roles above.

# BLE link between the two YoloUNO boards (T03)

Tasmota is no longer used (not enough boards). Instead, the sensors sit on a second YoloUNO that talks to the desk
node over Bluetooth Low Energy, and it also carries 4 **virtual relays** (no relay board needed).

```
YoloUNO 2  (firmware/, env yolo1_sensor[_wifi])          YoloUNO 1  (firmware2/, env yolo_uno)
BLE peripheral "YOLO-UNO-SENSOR-1"                        BLE central, WiFi/MQTT -> CoreIOT "smart-desk-node"
  ultrasonic, PIR, DHT20, light  ── NOTIFY JSON line ─────>  ai_task (posture), LCD, web, telemetry
  4 virtual relays               <── WRITE "R1=1" ────────   RPC setRelay1..4 / web /api/relay
  (optional) WiFi/MQTT ──> Mosquitto ──> gateway/ ──> CoreIOT "smart-desk-actuator"
```

| Role | Code |
|---|---|
| Contract (name, UUIDs, payload, commands) | `firmware/include/ble_contract.h`, mirrored in `firmware2/include/config.h` |
| Peripheral: advertising, notify, command characteristic | `firmware/src/ble_sender.cpp` |
| Sensor JSON line | `firmware/src/node_payload.cpp` |
| Virtual relays + command parser | `firmware/src/relays.cpp`, settings in `firmware/include/node_config.h` |
| Optional WiFi/MQTT link to the gateway | `firmware/src/gateway_link.cpp` |
| Central: scan, connect, reassemble lines, send commands | `firmware2/src/ble_task.cpp` |

## GATT service (Nordic UART style UUIDs)

| Characteristic | UUID | Direction | Content |
|---|---|---|---|
| Service | `6E400001-B5A3-F393-E0A9-E50E24DCCA9E` | | |
| Command | `6E400002-...` | central -> peripheral, WRITE | `R<n>=1`, `R<n>=0`, `ALL=1`, `ALL=0` |
| Notify | `6E400003-...` | peripheral -> central, NOTIFY | one JSON object per line, split in 20-byte chunks |

Notify line, every 200 ms:
```
{"seq":42,"distance_cm":56.3,"motion":1,"temperature_c":29.4,"humidity_pct":63.0,"light_pct":48,"relays":5}
```
`null` = sensor not available, `relays` = bitmask (bit0 = relay 1; `5` = relays 1 and 3 on).

## Virtual relays (YoloUNO 2)

| Relay | Output | Meaning in the demo |
|---|---|---|
| 1 | onboard LED (GPIO 48) | desk lamp |
| 2 | D7 (GPIO 10), the mini fan module if plugged in | fan |
| 3 | onboard RGB LED (white) | ambient light |
| 4 | none (state only) | spare |

Change the pins in `firmware/include/node_config.h`, or override `RELAY1_PIN`... in your `config.h`.

## Build and flash

```
cd firmware                                   # YoloUNO 2
copy ..\config.example.h include\config.h     # first time only, then edit it
pio run -e yolo1_sensor -t upload             # BLE only
pio run -e yolo1_sensor_wifi -t upload        # BLE + WiFi/MQTT to the gateway (set WIFI_*, LOCAL_MQTT_HOST)
pio device monitor

cd ../firmware2                               # YoloUNO 1
pio run -e yolo_uno -t upload && pio device monitor
```

## Test (and evidence for the report)

1. Power both boards. The desk node logs:
   ```
   [BLE] scanning for YOLO-UNO-SENSOR-1
   [BLE] connected to sensor
   [BLE] subscribed to sensor notifications
   [BLE] relay command characteristic found
   ```
   and YoloUNO 2 logs `[BLE] central connected`.
2. Cover the ultrasonic sensor: `distance` changes on the desk node's web page (`http://smartdesk.local`) and in
   CoreIOT telemetry of `smart-desk-node`, although the sensor is wired to the other board.
3. Relay over BLE, from the desk node's web server: `http://smartdesk.local/api/relay?ch=1&on=1`
   (or CoreIOT RPC `setRelay1(true)` on `smart-desk-node`). YoloUNO 2 logs `[RELAY] BLE: R1=1 -> relays=0x1`
   and its onboard LED turns on; `relay1=true` appears in `smart-desk-node` telemetry within ~1 s.
4. Unplug YoloUNO 2: the desk node logs `[BLE] sensor disconnected`, `ble_link` becomes `false` and the
   relay keys disappear (no stale state); plug it back in and it reconnects by itself.
5. Without the desk node, any BLE app (nRF Connect) can connect to `YOLO-UNO-SENSOR-1`, enable notifications on
   `6E400003` and write `R3=1` (UTF-8 text) to `6E400002` to check the peripheral alone.

Screenshot the Serial logs of both boards and the CoreIOT telemetry for the report, and film steps 2 to 4.

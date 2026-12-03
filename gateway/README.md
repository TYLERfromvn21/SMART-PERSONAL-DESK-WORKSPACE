# Local IoT Gateway on the PC (T08, T10, optional T15)

```
YoloUNO 2 (env yolo1_sensor_wifi) --MQTT--> Mosquitto (docker) <--> gateway.py --MQTT--> CoreIOT
YoloUNO 1 desk node  <--HTTP poll / commands------------------------+    |  ^
                                                       web UI :8080 <----+  +-- RPC (setRelay1..4, allOff, ...)
```

- **Aggregates**: sensor + relay telemetry of YoloUNO 2 (local MQTT) and the desk node state (HTTP `/api/state`).
- **Sends to CoreIOT**: the YoloUNO 2 data as device `smart-desk-actuator` (every 10 s, immediately on a change).
- **Receives commands from CoreIOT** (RPC) and distributes them on the local network (MQTT to YoloUNO 2).
- **Monitoring and control UI** (T10): `http://localhost:8080` - connection status, both boards, relay buttons,
  desk node commands (also "lamp via BLE": gateway -> desk node -> BLE -> YoloUNO 2) and an event log.
- `/api/state` keeps the old `tasmota` key as an alias of `actuator`, so `dashboard/` (N06) works unchanged.

## Run

```
cd gateway
docker compose up -d                     # Mosquitto on port 1883
pip install -r requirements.txt
$env:COREIOT_TOKEN="<smart-desk-actuator token>"     # cmd: set COREIOT_TOKEN=...
$env:DESK_URL="http://192.168.1.23"                 # if smartdesk.local does not resolve
python gateway.py                        # open http://localhost:8080
```
Allow Python through the Windows firewall (private network) so YoloUNO 2 can reach port 1883, and put the PC's IP
in `LOCAL_MQTT_HOST` of `firmware/include/config.h` (`ipconfig` shows it).

No hardware yet? `python sim_node.py` simulates YoloUNO 2 with the same topics and relay commands.

## MQTT topics (local broker)

| Topic | Direction | Payload |
|---|---|---|
| `smartdesk/actuator/telemetry` | node -> gateway | same JSON as the BLE line (`ble/README.md`) |
| `smartdesk/actuator/status` | node -> gateway | `online` / `offline` (retained, last will) |
| `smartdesk/actuator/cmd` | gateway -> node | `R1=1`, `R2=0`, `ALL=0` |

Check by hand: `docker exec desk-mosquitto mosquitto_sub -t "smartdesk/#" -v` and
`docker exec desk-mosquitto mosquitto_pub -t smartdesk/actuator/cmd -m R1=1`.

## CoreIOT side

Telemetry of `smart-desk-actuator`: `online, temperature, humidity, light, distance, motion, relay1..relay4`.

| RPC method | Params | Effect |
|---|---|---|
| `setRelay1` .. `setRelay4` | `true` / `false` | switch one relay (Switch widget "set value" method) |
| `getRelay1` .. `getRelay4` | - | returns the relay state (Switch widget "get value" method) |
| `setRelay` | `{"channel":1,"state":true}` | same, one method |
| `allOff` / `allOn` | - | every relay |
| `getState` | - | latest telemetry |

### Mode `device` (default, T08)
Create a normal device `smart-desk-actuator`, copy its access token into `COREIOT_TOKEN`.

### Mode `gateway` (T15: IoT Gateway on CoreIOT synchronised with the local gateway)
1. CoreIOT: Devices -> Add device `smart-desk-gateway`, tick **Is gateway**, copy its token.
2. `$env:COREIOT_MODE="gateway"; $env:COREIOT_TOKEN="<gateway token>"; python gateway.py`
3. The gateway uses the ThingsBoard Gateway API: `v1/gateway/connect` / `disconnect` when YoloUNO 2 goes
   online / offline, `v1/gateway/telemetry` for its data, `v1/gateway/rpc` for commands. CoreIOT creates the
   sub-device `smart-desk-actuator` by itself (rename with `SUBDEVICE_NAME`); the gateway device also gets its
   own telemetry `node_online, desk_online, local_mqtt`.
4. Evidence: the gateway device's "Relations" / sub-device list, sub-device telemetry, a dashboard switch on the
   sub-device toggling the LED on YoloUNO 2, and the online/offline state following the board.

If a normal device named `smart-desk-actuator` already exists from mode `device`, delete it (or set another
`SUBDEVICE_NAME`) so the gateway owns the sub-device.

All settings: `config.py` (each one can be overridden by an environment variable).

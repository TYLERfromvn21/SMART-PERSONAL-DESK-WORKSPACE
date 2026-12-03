"""
IoT Gateway on the PC (T08 + T10, optionally T15)

  YoloUNO 2 (sensors + 4 virtual relays) --MQTT local (Mosquitto)--> [Gateway] --MQTT--> CoreIOT
        ^  BLE                                                          |   ^
  YoloUNO 1 desk node <------------------- HTTP poll / commands --------+   +-- RPC from CoreIOT / web UI -> relay command

Run:  python gateway.py   ->  open http://localhost:8080
"""
import json, re, threading, time, logging
from collections import deque
import requests
import paho.mqtt.client as mqtt
from flask import Flask, jsonify, request, render_template
import config as cfg

logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
log = logging.getLogger("gateway")

TOPIC_TELEMETRY = f"{cfg.NODE_TOPIC_PREFIX}/telemetry"
TOPIC_STATUS = f"{cfg.NODE_TOPIC_PREFIX}/status"
TOPIC_CMD = f"{cfg.NODE_TOPIC_PREFIX}/cmd"
GATEWAY_MODE = cfg.COREIOT_MODE == "gateway"
CHANNELS = [str(ch) for ch in range(1, cfg.RELAY_COUNT + 1)]

lock = threading.RLock()
state = {
    "actuator": {"online": False, "last_seen": None, "last_seen_ts": 0.0,
                 "temperature": None, "humidity": None, "light": None, "distance": None, "motion": None,
                 "relays": {ch: None for ch in CHANNELS}},
    "desk": {"online": False, "data": {}},
    "cloud": {"connected": False, "mode": cfg.COREIOT_MODE,
              "device": cfg.SUBDEVICE_NAME},
    "local_mqtt": {"connected": False},
}
events = deque(maxlen=60)
last_push = 0.0


# ------------------------------------------------------------------ helpers
def add_event(text):
    log.info(text)
    with lock:
        events.appendleft({"time": time.strftime("%H:%M:%S"), "text": text})


def to_bool(v):
    if isinstance(v, bool):
        return v
    return str(v).strip().upper() in ("ON", "1", "TRUE")


def node_telemetry():
    """Telemetry of the node as CoreIOT sees it (device 'smart-desk-actuator')."""
    with lock:
        a = state["actuator"]
        d = {"online": a["online"]}
        for key in ("temperature", "humidity", "light", "distance", "motion"):
            if a[key] is not None:
                d[key] = a[key]
        for ch, v in a["relays"].items():
            if v is not None:
                d[f"relay{ch}"] = v
    return d


def gateway_telemetry():
    """Telemetry of the gateway device itself (gateway mode only)."""
    with lock:
        return {"node_online": state["actuator"]["online"], "desk_online": state["desk"]["online"],
                "local_mqtt": state["local_mqtt"]["connected"]}


def push_cloud(force=False):
    global last_push
    if not state["cloud"]["connected"]:
        return
    if not force and time.time() - last_push < cfg.CLOUD_PUSH_SEC:
        return
    last_push = time.time()
    if GATEWAY_MODE:
        ts = int(time.time() * 1000)
        cloud.publish("v1/gateway/telemetry",
                      json.dumps({cfg.SUBDEVICE_NAME: [{"ts": ts, "values": node_telemetry()}]}), qos=1)
        cloud.publish("v1/devices/me/telemetry", json.dumps(gateway_telemetry()), qos=1)
    else:
        cloud.publish("v1/devices/me/telemetry", json.dumps(node_telemetry()), qos=1)


def send_node_command(command, source):
    """Relay command to YoloUNO 2 over local MQTT: 'R1=1', 'ALL=0' (same syntax as the BLE command)."""
    info = local.publish(TOPIC_CMD, command, qos=1)
    ok = info.rc == mqtt.MQTT_ERR_SUCCESS
    add_event(f"{source}: {command} -> node" + ("" if ok else " (local MQTT not connected)"))
    return ok


def set_relay(channel, on, source):
    if str(channel) not in CHANNELS:
        return False
    return send_node_command(f"R{int(channel)}={1 if on else 0}", source)


def set_node_online(online, reason):
    with lock:
        a = state["actuator"]
        if a["online"] == online:
            return
        a["online"] = online
        if online:
            a["last_seen_ts"] = time.time()   # start the watchdog from now
        else:
            a["relays"] = {ch: None for ch in CHANNELS}   # unknown while offline
    add_event(f"YoloUNO 2 {'ONLINE' if online else 'OFFLINE'} ({reason})")
    if GATEWAY_MODE and state["cloud"]["connected"]:
        topic = "v1/gateway/connect" if online else "v1/gateway/disconnect"
        cloud.publish(topic, json.dumps({"device": cfg.SUBDEVICE_NAME, "type": cfg.SUBDEVICE_TYPE}), qos=1)
    push_cloud(force=True)


# ------------------------------------------------------------------ local MQTT (YoloUNO 2)
local = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="desk-gateway-local")


def on_local_connect(c, u, flags, rc, props):
    ok = not rc.is_failure
    state["local_mqtt"]["connected"] = ok
    add_event(f"local MQTT {'connected' if ok else 'failed'} ({rc})")
    if ok:
        c.subscribe(TOPIC_TELEMETRY, qos=0)
        c.subscribe(TOPIC_STATUS, qos=1)


def on_local_disconnect(c, u, flags, rc, props):
    state["local_mqtt"]["connected"] = False


def on_local_message(c, u, msg):
    payload = msg.payload.decode(errors="ignore").strip()
    if msg.topic == TOPIC_STATUS:
        set_node_online(payload.lower() == "online", f"status '{payload}'")
        return
    if msg.topic != TOPIC_TELEMETRY:
        return
    try:
        js = json.loads(payload)
    except json.JSONDecodeError:
        log.warning("bad telemetry from node: %s", payload)
        return
    if not isinstance(js, dict):
        return

    changed = []
    with lock:
        a = state["actuator"]
        a["last_seen"] = time.strftime("%H:%M:%S")
        a["last_seen_ts"] = time.time()
        a["temperature"] = js.get("temperature_c")
        a["humidity"] = js.get("humidity_pct")
        a["light"] = js.get("light_pct")
        a["distance"] = js.get("distance_cm")
        if js.get("motion") is not None:
            a["motion"] = bool(js["motion"])
        bits = js.get("relays")
        if isinstance(bits, int):
            for i, ch in enumerate(CHANNELS):
                on = bool(bits & (1 << i))
                if a["relays"][ch] is not None and a["relays"][ch] != on:
                    changed.append(f"relay{ch}={'ON' if on else 'OFF'}")
                a["relays"][ch] = on
    set_node_online(True, "telemetry")
    if changed:
        add_event("node reports " + ", ".join(changed))
    push_cloud(force=bool(changed))


local.on_connect = on_local_connect
local.on_disconnect = on_local_disconnect
local.on_message = on_local_message


# ------------------------------------------------------------------ CoreIOT MQTT
cloud = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="desk-gateway-cloud")
cloud.username_pw_set(cfg.COREIOT_TOKEN)


def handle_rpc(method, params, source):
    """RPC methods of 'smart-desk-actuator'. Returns the RPC response body."""
    m = re.fullmatch(r"setRelay(\d)", method)              # setRelay1..4   params: true/false
    if m:
        ok = set_relay(m.group(1), to_bool(params), source)
        return {"ok": ok} if ok else {"error": "bad channel or local MQTT down"}
    m = re.fullmatch(r"getRelay(\d)", method)              # getRelay1..4 -> bool (Switch widget "get value")
    if m:
        with lock:
            return bool(state["actuator"]["relays"].get(m.group(1)))
    if method == "setRelay" and isinstance(params, dict):  # params: {"channel":1,"state":true}
        ok = set_relay(params.get("channel", 1), to_bool(params.get("state")), source)
        return {"ok": ok}
    if method in ("allOff", "allOn"):
        ok = send_node_command("ALL=1" if method == "allOn" else "ALL=0", source)
        return {"ok": ok}
    if method == "getState":
        return node_telemetry()
    return {"error": "unknown method"}


def on_cloud_connect(c, u, flags, rc, props):
    ok = not rc.is_failure
    state["cloud"]["connected"] = ok
    add_event(f"CoreIOT {'connected' if ok else 'connection refused'} ({rc}), mode={cfg.COREIOT_MODE}")
    if not ok:
        return
    if GATEWAY_MODE:
        c.subscribe("v1/gateway/rpc", qos=1)
        if state["actuator"]["online"]:
            c.publish("v1/gateway/connect",
                      json.dumps({"device": cfg.SUBDEVICE_NAME, "type": cfg.SUBDEVICE_TYPE}), qos=1)
    else:
        c.subscribe("v1/devices/me/rpc/request/+", qos=1)
    push_cloud(force=True)


def on_cloud_disconnect(c, u, flags, rc, props):
    state["cloud"]["connected"] = False


def on_cloud_message(c, u, msg):
    try:
        body = json.loads(msg.payload)
    except json.JSONDecodeError:
        return
    if GATEWAY_MODE and msg.topic == "v1/gateway/rpc":
        # {"device":"smart-desk-actuator","data":{"id":1,"method":"setRelay1","params":true}}
        device, data = body.get("device"), body.get("data") or {}
        if device != cfg.SUBDEVICE_NAME or "method" not in data:   # not ours, or a reply echoed back
            return
        result = handle_rpc(data.get("method", ""), data.get("params"), "CoreIOT RPC (gateway)")
        c.publish("v1/gateway/rpc", json.dumps({"device": device, "id": data.get("id"), "data": result}), qos=1)
    elif msg.topic.startswith("v1/devices/me/rpc/request/"):
        req_id = msg.topic.rsplit("/", 1)[1]
        result = handle_rpc(body.get("method", ""), body.get("params"), "CoreIOT RPC")
        c.publish(f"v1/devices/me/rpc/response/{req_id}", json.dumps(result), qos=1)


cloud.on_connect = on_cloud_connect
cloud.on_disconnect = on_cloud_disconnect
cloud.on_message = on_cloud_message


# ------------------------------------------------------------------ background loops
def desk_poll_loop():
    while True:
        try:
            r = requests.get(f"{cfg.DESK_URL}/api/state", timeout=2)
            data = r.json()
            with lock:
                was_online = state["desk"]["online"]
                state["desk"] = {"online": True, "data": data}
            if not was_online:
                add_event("Desk node (YoloUNO 1) ONLINE")
        except Exception:
            with lock:
                was_online = state["desk"]["online"]
                state["desk"]["online"] = False
            if was_online:
                add_event("Desk node (YoloUNO 1) OFFLINE")
        time.sleep(cfg.DESK_POLL_SEC)


def periodic_loop():
    while True:
        time.sleep(1)
        with lock:
            a = state["actuator"]
            stale = a["online"] and time.time() - a["last_seen_ts"] > cfg.NODE_TIMEOUT_SEC
        if stale:
            set_node_online(False, f"no telemetry for {cfg.NODE_TIMEOUT_SEC}s")
        push_cloud()


# ------------------------------------------------------------------ Web UI (T10)
app = Flask(__name__)


@app.get("/")
def index():
    return render_template("index.html")


@app.get("/api/state")
def api_state():
    with lock:
        out = json.loads(json.dumps(state))
        out["actuator"].pop("last_seen_ts", None)
        out["events"] = list(events)
    out["tasmota"] = out["actuator"]   # legacy key, still read by dashboard/ (N06)
    return jsonify(out)


@app.post("/api/relay")
def api_relay():
    """{"channel":1,"state":true}  or  {"channel":"all","state":false}"""
    b = request.get_json(force=True)
    if b.get("channel") == "all":
        ok = send_node_command("ALL=1" if to_bool(b.get("state")) else "ALL=0", "web UI")
    else:
        ok = set_relay(b.get("channel"), to_bool(b.get("state")), "web UI")
    return jsonify(ok=ok), (200 if ok else 400)


@app.post("/api/desk")
def api_desk():
    """Forward a command to the desk node: {"cmd":"fan","value":1} | fan_auto | reset | ble_relay {"channel":1}"""
    b = request.get_json(force=True)
    cmd, val = b.get("cmd"), b.get("value", 1)
    paths = {"fan": f"/api/fan?on={int(val)}", "fan_auto": f"/api/fan_auto?on={int(val)}", "reset": "/api/reset",
             "ble_relay": f"/api/relay?ch={b.get('channel', 1)}&on={int(val)}"}
    path = paths.get(cmd)
    if not path:
        return jsonify(ok=False, error="unknown cmd"), 400
    try:
        r = requests.get(cfg.DESK_URL + path, timeout=2)
        add_event(f"web UI: {cmd}={val} -> desk node (HTTP {r.status_code})")
        return jsonify(ok=r.ok), (200 if r.ok else 502)
    except Exception as e:
        add_event(f"web UI: {cmd} -> desk node failed")
        return jsonify(ok=False, error=str(e)), 502


def main():
    if cfg.COREIOT_MODE not in ("device", "gateway"):
        raise SystemExit("COREIOT_MODE must be 'device' or 'gateway'")
    if cfg.COREIOT_TOKEN.startswith("PASTE_"):
        log.warning("COREIOT_TOKEN is not set: CoreIOT will refuse the connection")
    local.connect_async(cfg.LOCAL_MQTT_HOST, cfg.LOCAL_MQTT_PORT, 30)
    local.loop_start()
    cloud.connect_async(cfg.COREIOT_HOST, cfg.COREIOT_PORT, 30)
    cloud.loop_start()
    threading.Thread(target=desk_poll_loop, daemon=True).start()
    threading.Thread(target=periodic_loop, daemon=True).start()
    log.info("CoreIOT mode: %s | Web UI: http://localhost:%s", cfg.COREIOT_MODE, cfg.WEB_PORT)
    app.run(host=cfg.WEB_HOST, port=cfg.WEB_PORT, debug=False, threaded=True)


if __name__ == "__main__":
    main()

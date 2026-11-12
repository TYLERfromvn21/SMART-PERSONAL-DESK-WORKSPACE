"""
IoT Gateway tren PC (T08 + T10)

  Tasmota (4 relay + DHT20) --MQTT local--> [Gateway] --MQTT--> CoreIOT
                                              |  ^
                      Desk Node (YoloUNO) --HTTP  |  RPC tu CoreIOT / giao dien web -> lenh relay

Chay:  python gateway.py   ->  mo http://localhost:8080
"""
import json, re, threading, time, logging
import requests
import paho.mqtt.client as mqtt
from flask import Flask, jsonify, request, render_template
import config as cfg

logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
log = logging.getLogger("gateway")

lock = threading.Lock()
state = {
    "tasmota": {"online": False, "temperature": None, "humidity": None,
                "relays": {"1": None, "2": None, "3": None, "4": None}, "last_seen": None},
    "desk": {"online": False, "data": {}},
    "cloud": {"connected": False},
    "local_mqtt": {"connected": False},
}
last_push = 0.0


# ------------------------------------------------------------------ helpers
def find_temp_hum(obj):
    """Tim Temperature/Humidity trong JSON SENSOR cua Tasmota (ten khoa phu thuoc cam bien: AHT2X, SI7021...)"""
    if isinstance(obj, dict):
        if "Temperature" in obj and "Humidity" in obj:
            return obj["Temperature"], obj["Humidity"]
        for v in obj.values():
            r = find_temp_hum(v)
            if r:
                return r
    return None


def to_bool(v):
    return str(v).strip().upper() in ("ON", "1", "TRUE")


def cloud_telemetry():
    with lock:
        t = state["tasmota"]
        d = {"online": t["online"]}
        if t["temperature"] is not None:
            d["temperature"] = t["temperature"]
        if t["humidity"] is not None:
            d["humidity"] = t["humidity"]
        for ch, v in t["relays"].items():
            if v is not None:
                d[f"relay{ch}"] = v
    return d


def push_cloud(force=False):
    global last_push
    if not state["cloud"]["connected"]:
        return
    if force or time.time() - last_push >= cfg.CLOUD_PUSH_SEC:
        cloud.publish("v1/devices/me/telemetry", json.dumps(cloud_telemetry()))
        last_push = time.time()


def set_relay(channel: int, on: bool):
    topic = f"cmnd/{cfg.TASMOTA_TOPIC}/POWER{channel}"
    local.publish(topic, "ON" if on else "OFF")
    log.info("relay %s -> %s", channel, "ON" if on else "OFF")


# ------------------------------------------------------------------ local MQTT (Tasmota)
local = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="desk-gateway-local")


def on_local_connect(c, u, flags, rc, props):
    log.info("local MQTT connected (%s)", rc)
    state["local_mqtt"]["connected"] = True
    c.subscribe(f"tele/{cfg.TASMOTA_TOPIC}/#")
    c.subscribe(f"stat/{cfg.TASMOTA_TOPIC}/#")
    # yeu cau Tasmota gui lai trang thai hien tai
    c.publish(f"cmnd/{cfg.TASMOTA_TOPIC}/STATE", "")


def on_local_disconnect(c, u, flags, rc, props):
    state["local_mqtt"]["connected"] = False


def on_local_message(c, u, msg):
    parts = msg.topic.split("/")          # tele|stat / <topic> / <suffix>
    if len(parts) < 3:
        return
    kind, suffix = parts[0], parts[2]
    payload = msg.payload.decode(errors="ignore")
    changed = False
    with lock:
        t = state["tasmota"]
        t["last_seen"] = time.strftime("%H:%M:%S")
        if suffix == "LWT":
            t["online"] = payload.lower() == "online"
            changed = True
        elif suffix == "SENSOR":
            try:
                r = find_temp_hum(json.loads(payload))
                if r:
                    t["temperature"], t["humidity"] = r
                    t["online"] = True
            except json.JSONDecodeError:
                pass
        elif suffix in ("STATE", "RESULT"):
            try:
                js = json.loads(payload)
                for k, v in js.items():
                    m = re.fullmatch(r"POWER([1-4])?", k)
                    if m:
                        ch = m.group(1) or "1"
                        t["relays"][ch] = to_bool(v)
                        changed = True
            except json.JSONDecodeError:
                pass
        else:
            m = re.fullmatch(r"POWER([1-4])?", suffix)
            if m and kind == "stat":
                t["relays"][m.group(1) or "1"] = to_bool(payload)
                changed = True
    push_cloud(force=changed)


local.on_connect = on_local_connect
local.on_disconnect = on_local_disconnect
local.on_message = on_local_message


# ------------------------------------------------------------------ CoreIOT MQTT
cloud = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="desk-gateway-cloud")
cloud.username_pw_set(cfg.COREIOT_TOKEN)


def on_cloud_connect(c, u, flags, rc, props):
    ok = (rc == 0) or (hasattr(rc, "is_failure") and not rc.is_failure)
    state["cloud"]["connected"] = ok
    log.info("CoreIOT connected: %s (%s)", ok, rc)
    if ok:
        c.subscribe("v1/devices/me/rpc/request/+")
        push_cloud(force=True)


def on_cloud_disconnect(c, u, flags, rc, props):
    state["cloud"]["connected"] = False


def on_cloud_message(c, u, msg):
    if not msg.topic.startswith("v1/devices/me/rpc/request/"):
        return
    req_id = msg.topic.rsplit("/", 1)[1]
    try:
        body = json.loads(msg.payload)
    except json.JSONDecodeError:
        return
    method, params = body.get("method", ""), body.get("params")
    log.info("RPC %s %s", method, params)
    result = {}

    m = re.fullmatch(r"setRelay([1-4])", method)          # setRelay1..4  params: true/false
    if m:
        set_relay(int(m.group(1)), to_bool(params))
    elif method == "setRelay" and isinstance(params, dict):  # params: {"channel":1,"state":true}
        set_relay(int(params.get("channel", 1)), to_bool(params.get("state")))
    elif method == "allOff":
        for ch in range(1, 5):
            set_relay(ch, False)
    elif method == "getState":
        pass
    else:
        result["error"] = "unknown method"
    result.update(cloud_telemetry())
    c.publish(f"v1/devices/me/rpc/response/{req_id}", json.dumps(result))


cloud.on_connect = on_cloud_connect
cloud.on_disconnect = on_cloud_disconnect
cloud.on_message = on_cloud_message


# ------------------------------------------------------------------ Desk node poller
def desk_poll_loop():
    while True:
        try:
            r = requests.get(f"{cfg.DESK_URL}/api/state", timeout=2)
            with lock:
                state["desk"] = {"online": True, "data": r.json()}
        except Exception:
            with lock:
                state["desk"]["online"] = False
        time.sleep(cfg.DESK_POLL_SEC)


def periodic_push_loop():
    while True:
        time.sleep(1)
        push_cloud()


# ------------------------------------------------------------------ Web UI (T10)
app = Flask(__name__)


@app.get("/")
def index():
    return render_template("index.html")


@app.get("/api/state")
def api_state():
    with lock:
        return jsonify(state)


@app.post("/api/relay")
def api_relay():
    b = request.get_json(force=True)
    set_relay(int(b["channel"]), bool(b["state"]))
    return jsonify(ok=True)


@app.post("/api/desk")
def api_desk():
    """Chuyen tiep lenh toi Desk Node: {"cmd":"fan","value":1} | fan_auto | reset"""
    b = request.get_json(force=True)
    cmd, val = b.get("cmd"), b.get("value", 1)
    path = {"fan": f"/api/fan?on={int(val)}", "fan_auto": f"/api/fan_auto?on={int(val)}", "reset": "/api/reset"}.get(cmd)
    if not path:
        return jsonify(ok=False), 400
    try:
        requests.get(cfg.DESK_URL + path, timeout=2)
        return jsonify(ok=True)
    except Exception as e:
        return jsonify(ok=False, error=str(e)), 502


def main():
    try:
        local.connect_async(cfg.LOCAL_MQTT_HOST, cfg.LOCAL_MQTT_PORT, 30)
        local.loop_start()
        cloud.connect_async(cfg.COREIOT_HOST, cfg.COREIOT_PORT, 30)
        cloud.loop_start()
    except Exception as e:
        log.error("MQTT start error: %s", e)
    threading.Thread(target=desk_poll_loop, daemon=True).start()
    threading.Thread(target=periodic_push_loop, daemon=True).start()
    log.info("Web UI: http://localhost:%s", cfg.WEB_PORT)
    app.run(host=cfg.WEB_HOST, port=cfg.WEB_PORT, debug=False)


if __name__ == "__main__":
    main()

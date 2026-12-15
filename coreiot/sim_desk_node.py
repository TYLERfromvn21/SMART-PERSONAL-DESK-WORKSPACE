"""
Simulated Desk Node for testing the CoreIOT dashboard, RuleChain and alarms without hardware.
Sends the same telemetry keys as the real firmware (firmware2/src/global.cpp) to device "smart-desk-node"
and answers its RPC commands (setFan, setRgb, resetPomodoro, ...), so dashboard switches and RuleChain RPCs work.

  python -m pip install -r gateway/requirements.txt
  $env:COREIOT_TOKEN="<smart-desk-node access token>"
  python coreiot/sim_desk_node.py

While it runs, type a scenario and press Enter to trigger your rules:
  hot     temperature rises to ~32 C       -> fan_on_filter  -> setFan(true)  (the fan then cools the room)
  cool    temperature falls to ~27 C       -> fan_off_filter -> setFan(false)
  dark    light 10 % while someone sits    -> dark_filter    -> lamp on
  bright  light back to 60 %
  close   posture too_close (25 cm)        -> TOO_CLOSE alarm
  good    posture good (55 cm)
  absent  nobody at the desk (150 cm)      -> sitting timer resets after 60 s
  break   jump the sitting timer to the limit -> break_alert = true -> BREAK_NEEDED alarm
  reset   reset the sitting timer (same as RPC resetPomodoro)
  status  print the current state          quit  stop
"""
import json, os, random, threading, time
import paho.mqtt.client as mqtt

HOST = os.getenv("COREIOT_HOST", "app.coreiot.io")
PORT = int(os.getenv("COREIOT_PORT", "1883"))
TOKEN = os.getenv("COREIOT_TOKEN", "")
PERIOD = 5   # seconds, same as TELEMETRY_MS in the firmware

lock = threading.Lock()
s = {"temperature": 27.0, "humidity": 62.0, "light": 60, "distance": 55.0, "motion": False,
     "posture": "good", "sit_seconds": 0, "absent_seconds": 0, "pomodoro_min": 2,
     "fan": False, "fan_auto": False, "rgb_auto": True, "rgb": "#00FF40",
     "lcd_msg": "", "uptime": 0}
scenario = {"room": "normal", "light": "bright", "posture": "good"}


def telemetry():
    """Same keys and rounding as state_to_json() in firmware2/src/global.cpp."""
    present = s["posture"] in ("good", "too_close")
    return {
        "temperature": round(s["temperature"], 1), "humidity": round(s["humidity"], 1),
        "light": s["light"], "distance": round(s["distance"], 1), "motion": s["motion"],
        "presence": present, "posture": s["posture"], "posture_conf": 90.0,
        "sit_minutes": round(s["sit_seconds"] / 60, 1), "pomodoro_min": s["pomodoro_min"],
        "break_alert": present and s["sit_seconds"] >= s["pomodoro_min"] * 60,
        "fan": s["fan"], "fan_auto": s["fan_auto"], "rgb_auto": s["rgb_auto"],
        "rssi": random.randint(-65, -50), "uptime": s["uptime"],
    }


def step():
    """Advance the fake room by one telemetry period."""
    target = 32.0 if scenario["room"] == "hot" else 27.0
    if s["fan"]:
        target -= 4.0                                   # the fan cools the room, so RuleChain can turn it off again
    s["temperature"] += max(-0.6, min(0.6, (target - s["temperature"]) * 0.3)) + random.uniform(-0.1, 0.1)
    s["humidity"] = min(90.0, max(40.0, s["humidity"] + random.uniform(-0.5, 0.5)))
    s["light"] = max(0, min(100, (10 if scenario["light"] == "dark" else 60) + random.randint(-3, 3)))
    s["posture"] = scenario["posture"]
    base = {"good": 55.0, "too_close": 25.0, "absent": 150.0}[s["posture"]]
    s["distance"] = base + random.uniform(-3, 3)
    present = s["posture"] != "absent"
    s["motion"] = present and random.random() < 0.4
    if present:
        s["sit_seconds"] += PERIOD
        s["absent_seconds"] = 0
    else:
        s["absent_seconds"] += PERIOD
        if s["absent_seconds"] >= 60:                   # BREAK_RESET_SEC in the firmware
            s["sit_seconds"] = 0
    s["uptime"] += PERIOD


# ------------------------------------------------------------------ RPC (same methods as firmware2/src/net_task.cpp)
def handle_rpc(method, p):
    def as_bool(v):
        return v if isinstance(v, bool) else str(v).strip().lower() in ("1", "true", "on")

    if method == "setFan":
        s["fan"], s["fan_auto"] = as_bool(p), False
    elif method == "setFanAuto":
        s["fan_auto"] = as_bool(p)
    elif method == "resetPomodoro":
        s["sit_seconds"] = 0
    elif method == "setPomodoro":
        s["pomodoro_min"] = max(1, min(240, int(p)))
    elif method == "setRgb":
        if p == "auto":
            s["rgb_auto"] = True
        else:
            s["rgb_auto"], s["rgb"] = False, p
    elif method == "showMessage":
        s["lcd_msg"] = p.get("text", "") if isinstance(p, dict) else str(p)
    elif method == "getFan":                            # for a Switch widget "get value" method
        return s["fan"]
    elif method != "getState":
        return {"error": "unknown method", **telemetry()}
    return telemetry()


def on_connect(c, u, flags, rc, props):
    if rc.is_failure:
        print(f"CoreIOT refused the connection ({rc}): check COREIOT_TOKEN")
        return
    print("connected to CoreIOT as smart-desk-node")
    c.subscribe("v1/devices/me/rpc/request/+")


def on_message(c, u, msg):
    req_id = msg.topic.rsplit("/", 1)[1]
    try:
        body = json.loads(msg.payload)
    except json.JSONDecodeError:
        return
    method, params = body.get("method", ""), body.get("params")
    with lock:
        result = handle_rpc(method, params)
        tele = telemetry()
    print(f"\n  <- RPC {method}({json.dumps(params)})")
    c.publish(f"v1/devices/me/rpc/response/{req_id}", json.dumps(result))
    c.publish("v1/devices/me/telemetry", json.dumps(tele))   # show the effect immediately


# ------------------------------------------------------------------ console commands
def console():
    actions = {
        "hot": ("room", "hot"), "cool": ("room", "normal"), "dark": ("light", "dark"),
        "bright": ("light", "bright"), "close": ("posture", "too_close"), "good": ("posture", "good"),
        "absent": ("posture", "absent"),
    }
    while True:
        try:
            cmd = input().strip().lower()
        except EOFError:
            return
        with lock:
            if cmd in actions:
                key, value = actions[cmd]
                scenario[key] = value
                print(f"  scenario: {scenario}")
            elif cmd == "break":
                s["sit_seconds"] = s["pomodoro_min"] * 60
                print("  sitting timer at the limit -> break_alert on next telemetry")
            elif cmd == "reset":
                s["sit_seconds"] = 0
                print("  sitting timer reset")
            elif cmd == "status":
                print(" ", telemetry())
            elif cmd in ("quit", "exit"):
                os._exit(0)
            elif cmd:
                print("  commands: hot cool dark bright close good absent break reset status quit")


def main():
    if not TOKEN:
        raise SystemExit('Set the token first:  $env:COREIOT_TOKEN="<smart-desk-node access token>"')
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=f"sim-desk-node-{random.randint(0, 9999)}")
    client.username_pw_set(TOKEN)
    client.on_connect = on_connect
    client.on_message = on_message
    client.connect_async(HOST, PORT, 30)
    client.loop_start()
    threading.Thread(target=console, daemon=True).start()
    print(__doc__.split("While it runs,")[1])
    while True:
        with lock:
            step()
            tele = telemetry()
        if client.is_connected():
            client.publish("v1/devices/me/telemetry", json.dumps(tele))
            print(f"  -> T={tele['temperature']}C light={tele['light']}% posture={tele['posture']} "
                  f"sit={tele['sit_minutes']}/{tele['pomodoro_min']}min break={tele['break_alert']} fan={tele['fan']}")
        time.sleep(PERIOD)


if __name__ == "__main__":
    main()

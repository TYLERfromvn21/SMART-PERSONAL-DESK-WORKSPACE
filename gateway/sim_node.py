"""
Simulated Sensor Node (env yolo1_sensor_wifi) for testing the gateway / dashboard without hardware.
Speaks exactly the same MQTT topics and relay commands as firmware/src/gateway_link.cpp.

From the repository root:  python gateway/sim_node.py            (broker from LOCAL_MQTT_HOST, default localhost)
"""
import json, math, random, time
import paho.mqtt.client as mqtt
import config as cfg

TOPIC_TELEMETRY = f"{cfg.NODE_TOPIC_PREFIX}/telemetry"
TOPIC_STATUS = f"{cfg.NODE_TOPIC_PREFIX}/status"
TOPIC_CMD = f"{cfg.NODE_TOPIC_PREFIX}/cmd"
relays = 0
seq = 0
dirty = True


def apply_command(text):
    """Same grammar as relays_apply_command() in the firmware: R<n>=0|1, ALL=0|1."""
    global relays, dirty
    cmd = "".join(text.split()).upper()
    key, _, val = cmd.partition("=")
    if val not in ("0", "1"):
        print("invalid command", repr(text)); return
    on = val == "1"
    if key == "ALL":
        relays = (1 << cfg.RELAY_COUNT) - 1 if on else 0
    elif len(key) == 2 and key[0] == "R" and key[1].isdigit() and 1 <= int(key[1]) <= cfg.RELAY_COUNT:
        mask = 1 << (int(key[1]) - 1)
        relays = relays | mask if on else relays & ~mask
    else:
        print("unknown target", repr(text)); return
    dirty = True
    print(f"[RELAY] MQTT: {cmd} -> relays=0x{relays:X}")


def on_connect(c, u, flags, rc, props):
    print("connected", rc)
    c.publish(TOPIC_STATUS, "online", qos=1, retain=True)
    c.subscribe(TOPIC_CMD, qos=1)


client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="desk-actuator-sim")
client.will_set(TOPIC_STATUS, "offline", qos=1, retain=True)
client.on_connect = on_connect
client.on_message = lambda c, u, m: apply_command(m.payload.decode(errors="ignore"))
client.connect(cfg.LOCAL_MQTT_HOST, cfg.LOCAL_MQTT_PORT, 15)
client.loop_start()

last = 0.0
try:
    while True:
        if dirty or time.time() - last >= 2:
            t = time.time()
            payload = {"seq": seq, "distance_cm": round(55 + 25 * math.sin(t / 20) + random.uniform(-2, 2), 1),
                       "motion": random.random() < 0.3, "temperature_c": round(29 + math.sin(t / 60), 1),
                       "humidity_pct": round(62 + random.uniform(-1, 1), 1),
                       "light_pct": int(40 + 30 * math.sin(t / 45)), "relays": relays}
            payload["motion"] = int(payload["motion"])
            client.publish(TOPIC_TELEMETRY, json.dumps(payload, separators=(",", ":")))
            seq += 1; dirty = False; last = time.time()
        time.sleep(0.05)
except KeyboardInterrupt:
    client.publish(TOPIC_STATUS, "offline", qos=1, retain=True).wait_for_publish(2)
    client.disconnect()

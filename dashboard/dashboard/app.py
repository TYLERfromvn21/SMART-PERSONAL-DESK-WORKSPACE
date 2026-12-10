"""
Smart Desk - Custom Dashboard (N06): detect, record, and review events.

  Gateway (/api/state) ──poll──> [Detector] ──> SQLite (events, samples) ──> REST API ──> Web dashboard

Run:  pip install -r requirements.txt && python app.py   ->   http://localhost:8090
Simulate without hardware:  MOCK=1 python app.py
"""
import csv, io, logging, math, random, sqlite3, threading, time
import requests
from flask import Flask, jsonify, request, render_template, Response
import config as cfg

logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
log = logging.getLogger("dashboard")

# ============================================================== SQLite
db_lock = threading.Lock()
conn = sqlite3.connect(cfg.DB_PATH, check_same_thread=False)
conn.row_factory = sqlite3.Row
conn.execute("PRAGMA journal_mode=WAL")
conn.executescript("""
CREATE TABLE IF NOT EXISTS events(
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  ts REAL NOT NULL, type TEXT NOT NULL, severity TEXT NOT NULL,
  message TEXT NOT NULL, value REAL);
CREATE INDEX IF NOT EXISTS idx_events_ts ON events(ts);
CREATE INDEX IF NOT EXISTS idx_events_type ON events(type);
CREATE TABLE IF NOT EXISTS samples(
  ts REAL NOT NULL, temperature REAL, humidity REAL, light REAL, distance REAL,
  posture TEXT, presence INTEGER, sit_minutes REAL, fan INTEGER, tas_temp REAL, tas_hum REAL);
CREATE INDEX IF NOT EXISTS idx_samples_ts ON samples(ts);
""")
conn.commit()


def db_exec(sql, args=()):
    with db_lock:
        cur = conn.execute(sql, args)
        conn.commit()
        return cur


def db_query(sql, args=()):
    with db_lock:
        return [dict(r) for r in conn.execute(sql, args).fetchall()]


def add_event(etype, severity, message, value=None, ts=None):
    db_exec("INSERT INTO events(ts,type,severity,message,value) VALUES(?,?,?,?,?)",
            (ts or time.time(), etype, severity, message, value))
    log.info("EVENT %-16s %-8s %s", etype, severity, message)


# ============================================================== Data sources
live = {"snapshot": None, "updated": None, "source": "none"}
_mock = {"t0": time.time(), "sit": 0.0}


def mock_snapshot():
    """Generate synthetic readings for testing without hardware."""
    t = time.time() - _mock["t0"]
    temp = 28.5 + 3.5 * math.sin(t / 90.0) + random.uniform(-0.2, 0.2)
    light = max(0, min(100, 50 + 45 * math.sin(t / 150.0) + random.uniform(-2, 2)))
    phase = int(t / 40) % 6                      # good, good, too_close, good, absent, absent
    posture = ["good", "good", "too_close", "good", "absent", "absent"][phase]
    present = posture != "absent"
    _mock["sit"] = _mock["sit"] + cfg.POLL_SEC / 60.0 if present else 0.0
    dist = {"good": 60, "too_close": 25, "absent": 400}[posture] + random.uniform(-3, 3)
    return {
        "gateway_online": True, "desk_online": True, "tas_online": True,
        "temperature": round(temp, 1), "humidity": round(60 - (temp - 28) * 2, 1),
        "light": round(light), "distance": round(dist, 1), "posture": posture,
        "presence": present, "sit_minutes": round(_mock["sit"], 2),
        "break_alert": _mock["sit"] >= 1.0, "fan": temp >= cfg.TEMP_HIGH,
        "relays": {"1": light < cfg.DARK_LIGHT, "2": temp >= cfg.TEMP_HIGH, "3": False, "4": False},
        "tas_temp": round(temp - 0.5, 1), "tas_hum": round(60 - (temp - 28) * 2, 1),
    }


def fetch_snapshot():
    """Normalize readings to a dictionary. The detector skips fields set to None."""
    if cfg.MOCK:
        return mock_snapshot(), "mock"
    try:
        response = requests.get(cfg.GATEWAY_URL + "/api/state", timeout=2)
        response.raise_for_status()
        raw = response.json()
        d, t = raw.get("desk", {}), raw.get("actuator", {})
        data = d.get("data") or {}
        return {
            "gateway_online": True,
            "desk_online": bool(d.get("online")), "tas_online": bool(t.get("online")),
            "temperature": data.get("temperature"), "humidity": data.get("humidity"),
            "light": data.get("light"), "distance": data.get("distance"),
            "posture": data.get("posture"), "presence": data.get("presence"),
            "sit_minutes": data.get("sit_minutes"), "break_alert": data.get("break_alert"),
            "fan": data.get("fan"),
            "relays": {k: v for k, v in (t.get("relays") or {}).items()},
            "tas_temp": t.get("temperature"), "tas_hum": t.get("humidity"),
            "pomodoro_min": data.get("pomodoro_min"),
            "ble_link": data.get("ble_link") if d.get("online") else None,
            "local_mqtt": raw.get("local_mqtt"),
            "coreiot": raw.get("cloud"),
            "sensor": {key: t.get(key) for key in ("last_seen", "light", "distance", "motion")},
            "gateway_events": raw.get("events", []),
        }, "gateway"
    except Exception:
        pass
    try:
        data = requests.get(cfg.DESK_URL + "/api/state", timeout=2).json()
        return {
            "gateway_online": False, "desk_online": True, "tas_online": None,
            "temperature": data.get("temperature"), "humidity": data.get("humidity"),
            "light": data.get("light"), "distance": data.get("distance"),
            "posture": data.get("posture"), "presence": data.get("presence"),
            "sit_minutes": data.get("sit_minutes"), "break_alert": data.get("break_alert"),
            "fan": data.get("fan"), "relays": {}, "tas_temp": None, "tas_hum": None,
            "pomodoro_min": data.get("pomodoro_min"), "ble_link": data.get("ble_link"),
        }, "desk"
    except Exception:
        return {"gateway_online": False, "desk_online": None, "tas_online": None,
                "relays": {}}, "none"


# ============================================================== Event detection
class Debounce:
    """Confirm a change after n consecutive readings to filter out noise."""
    def __init__(self, n=2):
        self.n, self.value, self.cand, self.cnt = n, None, None, 0

    def update(self, v):
        if v is None:
            return None
        if self.value is None:
            self.value = v
            return None
        if v == self.value:
            self.cand, self.cnt = None, 0
            return None
        if v == self.cand:
            self.cnt += 1
        else:
            self.cand, self.cnt = v, 1
        if self.cnt >= self.n:
            old, self.value, self.cand, self.cnt = self.value, v, None, 0
            return old, v
        return None


class Detector:
    def __init__(self):
        self.d = {k: Debounce(n) for k, n in {
            "gateway": 3, "desk": 3, "tasmota": 3, "posture": 2, "presence": 2, "break": 2,
            "fan": 2, "temp": 2, "light": 2, "r1": 1, "r2": 1, "r3": 1, "r4": 1}.items()}
        self.temp_state = None
        self.light_state = None
        self.sit_start = None

    def _hyst_temp(self, t):
        if t is None:
            return None
        if t >= cfg.TEMP_HIGH:
            self.temp_state = "hot"
        elif t <= cfg.TEMP_OK:
            self.temp_state = "normal"
        return self.temp_state

    def _hyst_light(self, l):
        if l is None:
            return None
        if l < cfg.DARK_LIGHT:
            self.light_state = "dark"
        elif l >= cfg.BRIGHT_LIGHT:
            self.light_state = "bright"
        return self.light_state

    def process(self, s):
        # --- Connectivity ---
        c = self.d["gateway"].update(s.get("gateway_online"))
        if c:
            add_event("GATEWAY_ONLINE" if c[1] else "GATEWAY_OFFLINE", "info" if c[1] else "critical",
                      "Gateway reconnected" if c[1] else "Gateway connection lost")
        c = self.d["desk"].update(s.get("desk_online"))
        if c:
            add_event("DESK_ONLINE" if c[1] else "DESK_OFFLINE", "info" if c[1] else "critical",
                      "Desk Node (YoloUNO) is online" if c[1] else "Desk Node (YoloUNO) connection lost")
        c = self.d["tasmota"].update(s.get("tas_online"))
        if c:
            add_event("TASMOTA_ONLINE" if c[1] else "TASMOTA_OFFLINE", "info" if c[1] else "critical",
                      "BLE relay board is online" if c[1] else "BLE relay board connection lost")

        # --- Posture ---
        c = self.d["posture"].update(s.get("posture") if s.get("posture") != "unknown" else None)
        if c:
            old, new = c
            if new == "too_close":
                add_event("TOO_CLOSE", "warning", f"Sitting too close to the screen ({s.get('distance')} cm)", s.get("distance"))
            elif old == "too_close" and new == "good":
                add_event("POSTURE_RECOVERED", "info", "Sitting posture returned to normal")

        # --- Presence and sitting sessions ---
        c = self.d["presence"].update(s.get("presence"))
        if c:
            if c[1]:
                self.sit_start = time.time()
                add_event("SIT_START", "info", "Sitting session started")
            else:
                dur = time.time() - self.sit_start if self.sit_start else None
                msg = f"Left the desk after {dur/60:.1f} min" if dur else "Left the desk"
                add_event("SIT_END", "info", msg, dur)
                self.sit_start = None

        # --- Break reminders ---
        c = self.d["break"].update(s.get("break_alert"))
        if c:
            if c[1]:
                add_event("BREAK_NEEDED", "warning", f"Time for a break after sitting for {s.get('sit_minutes')} min", s.get("sit_minutes"))
            else:
                add_event("BREAK_TAKEN", "info", "Break taken. Sitting timer reset.")

        # --- Fan ---
        c = self.d["fan"].update(s.get("fan"))
        if c:
            add_event("FAN_ON" if c[1] else "FAN_OFF", "info", "Fan turned on" if c[1] else "Fan turned off")

        # --- Temperature (hysteresis) ---
        c = self.d["temp"].update(self._hyst_temp(s.get("temperature")))
        if c:
            if c[1] == "hot":
                add_event("HIGH_TEMP", "critical", f"High temperature ({s.get('temperature')} °C)", s.get("temperature"))
            else:
                add_event("TEMP_NORMAL", "info", f"Temperature back to normal ({s.get('temperature')} °C)", s.get("temperature"))

        # --- Light level ---
        c = self.d["light"].update(self._hyst_light(s.get("light")))
        if c:
            add_event("DARK" if c[1] == "dark" else "BRIGHT", "info",
                      f"Room is dark ({s.get('light')} %)" if c[1] == "dark" else f"Room is bright ({s.get('light')} %)",
                      s.get("light"))

        # --- relay ---
        relays = s.get("relays") or {}
        for ch in ("1", "2", "3", "4"):
            c = self.d["r" + ch].update(relays.get(ch))
            if c:
                add_event("RELAY_ON" if c[1] else "RELAY_OFF", "info", f"Relay {ch} {'turned on' if c[1] else 'turned off'}")


detector = Detector()


def poll_loop():
    last_sample = 0
    while True:
        snap, source = fetch_snapshot()
        live.update(snapshot=snap, updated=time.time(), source=source)
        try:
            detector.process(snap)
            has_data = snap.get("temperature") is not None or snap.get("distance") is not None
            if has_data and time.time() - last_sample >= cfg.SAMPLE_SEC:
                last_sample = time.time()
                db_exec("INSERT INTO samples VALUES(?,?,?,?,?,?,?,?,?,?,?)", (
                    time.time(), snap.get("temperature"), snap.get("humidity"), snap.get("light"),
                    snap.get("distance"), snap.get("posture"), 1 if snap.get("presence") else 0,
                    snap.get("sit_minutes"), 1 if snap.get("fan") else 0,
                    snap.get("tas_temp"), snap.get("tas_hum")))
        except Exception as e:
            log.exception("poll error: %s", e)
        time.sleep(cfg.POLL_SEC)


# ============================================================== REST API
app = Flask(__name__)


@app.get("/")
def index():
    return render_template("index.html", mock=cfg.MOCK)


@app.get("/api/live")
def api_live():
    return jsonify(live)


@app.get("/api/events")
def api_events():
    hours = float(request.args.get("hours", 24))
    types = [t for t in request.args.get("type", "").split(",") if t]
    sev = request.args.get("severity", "")
    limit = min(int(request.args.get("limit", 100)), 1000)
    sql, args = "SELECT * FROM events WHERE 1=1", []
    if hours > 0:
        sql += " AND ts >= ?"; args.append(time.time() - hours * 3600)
    if types:
        sql += f" AND type IN ({','.join('?' * len(types))})"; args += types
    if sev:
        sql += " AND severity = ?"; args.append(sev)
    sql += " ORDER BY ts DESC LIMIT ?"; args.append(limit)
    return jsonify(db_query(sql, args))


@app.get("/api/samples")
def api_samples():
    minutes = float(request.args.get("minutes", 60))
    rows = db_query("SELECT * FROM samples WHERE ts >= ? ORDER BY ts", (time.time() - minutes * 60,))
    step = max(1, math.ceil(len(rows) / 300))      # Downsample for smoother charts.
    return jsonify(rows[::step])


@app.get("/api/stats")
def api_stats():
    lt = time.localtime()
    start = time.mktime((lt.tm_year, lt.tm_mon, lt.tm_mday, 0, 0, 0, 0, 0, -1))
    cnt = lambda t: db_query("SELECT COUNT(*) n FROM events WHERE ts>=? AND type=?", (start, t))[0]["n"]
    sit = db_query("SELECT COUNT(*) n FROM samples WHERE ts>=? AND presence=1", (start,))[0]["n"]
    temp = db_query("SELECT AVG(temperature) a, MAX(temperature) m FROM samples WHERE ts>=?", (start,))[0]
    longest = db_query("SELECT MAX(value) v FROM events WHERE ts>=? AND type='SIT_END'", (start,))[0]["v"]
    total = db_query("SELECT COUNT(*) n FROM events WHERE ts>=?", (start,))[0]["n"]
    return jsonify({
        "sit_minutes": round(sit * cfg.SAMPLE_SEC / 60, 1),
        "longest_sit_minutes": round(longest / 60, 1) if longest else 0,
        "too_close": cnt("TOO_CLOSE"), "breaks": cnt("BREAK_NEEDED"), "high_temp": cnt("HIGH_TEMP"),
        "offline": cnt("DESK_OFFLINE") + cnt("TASMOTA_OFFLINE") + cnt("GATEWAY_OFFLINE"),
        "avg_temp": round(temp["a"], 1) if temp["a"] is not None else None,
        "max_temp": round(temp["m"], 1) if temp["m"] is not None else None,
        "events_total": total,
    })


@app.get("/api/export.csv")
def api_export():
    rows = db_query("SELECT * FROM events ORDER BY ts")
    buf = io.StringIO()
    w = csv.writer(buf)
    w.writerow(["time", "type", "severity", "message", "value"])
    for r in rows:
        w.writerow([time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(r["ts"])), r["type"], r["severity"], r["message"], r["value"]])
    return Response("\ufeff" + buf.getvalue(), mimetype="text/csv",
                    headers={"Content-Disposition": "attachment; filename=smartdesk_events.csv"})


@app.post("/api/test_event")
def api_test_event():
    """Record a test event for demos without hardware."""
    add_event("TEST", "warning", "Test event from the dashboard")
    return jsonify(ok=True)


@app.post("/api/control")
def api_control():
    """Forward a control command to the gateway: {"target":"relay","channel":1,"state":true} | {"target":"desk","cmd":"fan","value":1}"""
    b = request.get_json(force=True)
    if cfg.MOCK:
        return jsonify(ok=True, mock=True)
    try:
        if b.get("target") == "relay":
            r = requests.post(cfg.GATEWAY_URL + "/api/relay", json={"channel": b["channel"], "state": b["state"]}, timeout=3)
        else:
            command = {"cmd": b["cmd"], "value": b.get("value", 1)}
            if "channel" in b:
                command["channel"] = b["channel"]
            r = requests.post(cfg.GATEWAY_URL + "/api/desk", json=command, timeout=3)
        return jsonify(ok=r.ok), (200 if r.ok else 502)
    except Exception as e:
        return jsonify(ok=False, error=str(e)), 502


if __name__ == "__main__":
    threading.Thread(target=poll_loop, daemon=True).start()
    log.info("Dashboard: http://localhost:%s  (source: %s)", cfg.WEB_PORT, "MOCK" if cfg.MOCK else cfg.GATEWAY_URL)
    app.run(host=cfg.WEB_HOST, port=cfg.WEB_PORT, debug=False)

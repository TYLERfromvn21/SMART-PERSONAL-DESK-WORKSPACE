"""Capture Smart Desk observations and generate measurement reports."""

import argparse
import csv
import hashlib
import json
import math
import os
import queue
import re
import sys
import threading
import time
from datetime import datetime, timezone
from pathlib import Path
from uuid import uuid4

from measurement_report import LABELS, SUMMARY_METRICS, create_report

ROOT = Path(__file__).resolve().parent
SERIAL_PREFIX = b"[MEASURE] "
RUN_NAME = re.compile(r"Test (\d+)")
CONFIG_FIELDS = {
    "FW_TITLE", "FW_VERSION", "SAMPLE_PERIOD_MS", "AI_WINDOW", "AI_STRIDE",
    "MAX_DIST_CM", "ABSENT_CM", "TOO_CLOSE_CM", "POMODORO_MIN_DEFAULT",
    "BREAK_RESET_SEC", "FAN_ON_TEMP", "FAN_OFF_TEMP", "OTA_CHUNK_SIZE",
    "OTA_TIMEOUT_MS", "TELEMETRY_MS", "BLE_SENSOR_NAME", "BLE_NOTIFY_CHUNK_BYTES",
    "DESK_POLL_SEC", "POLL_SEC", "SAMPLE_SEC", "NODE_MQTT_PUBLISH_MS",
    "TEMP_HIGH", "TEMP_OK", "DARK_LIGHT", "BRIGHT_LIGHT",
}


def default_settings():
    settings = {}
    for relative in (
        "config.example.h", "firmware/include/config.h", "firmware/include/node_config.h",
        "firmware/include/ble_contract.h", "firmware2/include/config.h",
        "gateway/config.py", "dashboard/dashboard/config.py",
    ):
        path = ROOT / relative
        if not path.is_file():
            continue
        values = {}
        for line in path.read_text(encoding="utf-8-sig").splitlines():
            match = re.match(r"\s*(?:#define\s+)?([A-Z_]+)\s*(?:=\s*)?(.+)", line)
            if match and match[1] in CONFIG_FIELDS:
                values[match[1]] = re.split(r"//|\s+#", match[2], maxsplit=1)[0].strip()
        settings[relative] = values
    model = ROOT / "firmware2/include/posture_model_weights.h"
    settings["posture_model_sha256"] = hashlib.sha256(model.read_bytes()).hexdigest()
    return settings


def new_run(root, kind, settings):
    snapshot = default_settings()
    root.mkdir(parents=True, exist_ok=True)
    numbers = [int(match[1]) for path in root.iterdir() if (match := RUN_NAME.fullmatch(path.name))]
    number = max(numbers, default=0) + 1
    while True:
        directory = root / f"Test {number}"
        try:
            directory.mkdir()
            break
        except FileExistsError:
            number += 1
    run = dict(run_id=uuid4().hex, test=directory.name, category=kind,
               created_utc=datetime.now(timezone.utc).isoformat(),
               settings=settings, repository_defaults=snapshot)
    pending_settings = directory / "settings.json.tmp"
    pending_settings.write_text(json.dumps(run, indent=2) + "\n", encoding="utf-8")
    pending_settings.replace(directory / "settings.json")
    print(f"{run['test']} [{kind}] - {directory}", flush=True)
    return run, directory / "raw_events.jsonl"


def write_event(stream, run, event):
    stream.write(json.dumps({**event, "run_id": run["run_id"], "test": run["test"],
                             "category": run["category"]}, allow_nan=False) + "\n")
    stream.flush()


def pc_event(event_type, source="capture_pc", timestamp=None, **fields):
    now = time.monotonic_ns() if timestamp is None else timestamp
    return dict(fields, event_type=event_type, source=source,
                timestamp=now, unit="ns", pc_monotonic_ns=now)


def serial_worker(serial, source, port, baud, events, stop):
    while not stop.is_set():
        try:
            with serial.Serial(port, baudrate=baud, timeout=0.25) as link:
                events.put(pc_event("serial_open", source, port=port))
                pending = b""
                while not stop.is_set():
                    chunk = link.read_until(size=1024)
                    received = time.monotonic_ns()
                    if not chunk:
                        continue
                    pending += chunk
                    if not pending.endswith(b"\n") and len(pending) <= 2048:
                        continue
                    line, pending = pending, b""
                    marker = line.find(SERIAL_PREFIX)
                    if marker < 0:
                        continue
                    raw = line[marker + len(SERIAL_PREFIX):]
                    try:
                        event = json.loads(raw, parse_constant=reject_nonfinite)
                        if (not isinstance(event, dict) or not isinstance(event.get("event_type"), str)
                                or type(event.get("timestamp")) is not int or event.get("unit") != "us"):
                            raise ValueError("Invalid event schema")
                        events.put(dict(event, source=source, port=port, pc_monotonic_ns=received))
                    except (UnicodeError, ValueError):
                        events.put(pc_event("serial_parse_error", source, received, port=port,
                                            detail=raw.decode(errors="replace").strip()))
                events.put(pc_event("serial_close", source, port=port))
        except (OSError, serial.SerialException) as error:
            events.put(pc_event("serial_error", source, port=port, detail=str(error)))
            stop.wait(1)


def reject_nonfinite(value):
    raise ValueError(f"Non-finite JSON value {value}")


def read_labels(commands, stop):
    print("Hold a posture, type good, too_close, or absent, then press Enter. Type q to finish.",
          flush=True)
    pending = b""
    while not stop.is_set():
        try:
            data = os.read(sys.stdin.fileno(), 512)
        except OSError:
            return
        if not data:
            if pending:
                commands.put(pending.decode(errors="replace").strip().lower())
            return
        *lines, pending = (pending + data).split(b"\n")
        for line in lines:
            commands.put(line.decode(errors="replace").strip().lower())


def capture(args):
    import serial

    ports = {"sensor_serial": args.sensor, "desk_serial": args.desk}
    ports = {source: port for source, port in ports.items() if port}
    if not ports:
        raise ValueError("Specify --sensor or --desk.")
    if args.sensor and args.desk and args.sensor.casefold() == args.desk.casefold():
        raise ValueError("Use different serial ports for the Sensor Node and Desk Node.")
    if (args.interactive or args.label) and not args.desk:
        raise ValueError("Posture trials require --desk.")
    settings = dict(task=args.task, ports=ports, baud=args.baud, duration_s=args.duration,
                    ble_guard_s=args.ble_guard, ai_settle_s=args.settle, ai_timeout_s=args.ai_timeout,
                    ota_timeout_s=args.ota_timeout, initial_posture_label=args.label,
                    interactive_labels=args.interactive)
    run, raw = new_run(args.root, "hardware", settings)
    events, commands = queue.Queue(), queue.Queue()
    stop = threading.Event()
    workers = [
        threading.Thread(target=serial_worker, args=(serial, source, port, args.baud, events, stop),
                         daemon=True)
        for source, port in ports.items()
    ]
    if args.interactive:
        threading.Thread(target=read_labels, args=(commands, stop), daemon=True).start()
    if args.label:
        commands.put(args.label)

    trial_number, label_available = 0, 0
    pending_updates = set()
    source_errors = {}
    with raw.open("w", encoding="utf-8") as stream:
        start_event = pc_event("capture_start")
        write_event(stream, run, start_event)
        deadline = start_event["timestamp"] + args.duration * 1e9
        for worker in workers:
            worker.start()
        try:
            while time.monotonic_ns() < deadline:
                try:
                    event = events.get(timeout=0.1)
                    write_event(stream, run, event)
                    event_type = event["event_type"]
                    if event_type == "ota_start":
                        pending_updates.add(event["attempt_id"])
                    finished = (event_type in {"ota_boot", "ota_failure"}
                                and event["attempt_id"] in pending_updates)
                    if finished:
                        pending_updates.remove(event["attempt_id"])
                    if event_type in {"serial_open", "ota_start"} or finished:
                        print(event_type, event.get("port", ""),
                              event.get("target_version", ""), event.get("status", ""), flush=True)
                    if event_type == "serial_open":
                        source_errors.pop(event["port"], None)
                    elif event_type == "serial_error":
                        key = event["port"]
                        if source_errors.get(key) != event["detail"]:
                            print(f"{key}: {event['detail']}", flush=True)
                            source_errors[key] = event["detail"]
                except queue.Empty:
                    pass
                if commands.empty():
                    continue
                label = commands.get_nowait()
                now = time.monotonic_ns()
                if label == "q":
                    break
                if label not in LABELS:
                    print("Enter good, too_close, absent, or q.", flush=True)
                elif now < label_available:
                    print("A trial is still in progress. Keep the posture until the trial window ends.", flush=True)
                else:
                    trial_number += 1
                    trial_id = f"Posture {trial_number}"
                    label_available = now + (args.settle + args.ai_timeout) * 1e9
                    write_event(stream, run, pc_event("posture_label", "manual", now,
                                                      trial_id=trial_id, label=label))
                    print(f"{run['test']} - {trial_id}: {label}. Hold for {args.settle + args.ai_timeout:g} s.",
                          flush=True)
        except KeyboardInterrupt:
            pass
        finally:
            end = pc_event("capture_end")
            stop.set()
            for worker in workers:
                worker.join(timeout=3)
            while not events.empty():
                write_event(stream, run, events.get_nowait())
            write_event(stream, run, end)
    print(f"Saved {raw}")


def save_manual(args, category, settings, observations):
    run, raw = new_run(args.root, category, settings)
    with raw.open("w", encoding="utf-8") as stream:
        for event in observations:
            write_event(stream, run, event)
    print(f"Saved {raw}")


def video(args):
    if args.end < args.start:
        raise ValueError("The end time must be at or after the start time in the same video.")
    observations = [
        dict(event_type=event_type, source="manual_video", video_id=args.video,
             trial_id=args.trial_id, dashboard=args.dashboard, timestamp=timestamp, unit="s")
        for event_type, timestamp in (("video_stimulus", args.start), ("video_display", args.end))
    ]
    save_manual(args, "video", {"video": args.video, "dashboard": args.dashboard}, observations)


def power(args):
    observations, ids = [], set()
    with args.csv_file.open(newline="", encoding="utf-8-sig") as stream:
        reader = csv.DictReader(stream)
        if not {"trial_id", "voltage_v", "current_a"}.issubset(reader.fieldnames or []):
            raise ValueError("Power CSV needs trial_id, voltage_v, current_a, and optional timestamp_s.")
        for line, row in enumerate(reader, start=2):
            trial_id = (row["trial_id"] or "").strip()
            if not trial_id or trial_id in ids:
                raise ValueError(f"Power CSV line {line}: use a unique trial_id for each reading.")
            ids.add(trial_id)
            values = {}
            for key in ("voltage_v", "current_a", "timestamp_s"):
                value = (row.get(key) or "").strip()
                parse = nonnegative if key == "timestamp_s" else finite
                values[key] = parse(value) if value else None
            observations.append(dict(event_type="power_reading", source="manual_meter", trial_id=trial_id,
                                     timestamp=values["timestamp_s"], unit="s",
                                     voltage_v=values["voltage_v"], current_a=values["current_a"]))
    if not observations:
        raise ValueError("The power CSV has no readings.")
    save_manual(args, "hardware", {"power_input": str(args.csv_file)}, observations)


def synthetic(args):
    from tinyml.train_posture import DISTANCE_SCALE, SEED, WINDOW, WEIGHTS_HEADER, synthetic_windows

    if args.seed == SEED:
        raise ValueError("Choose a seed different from the synthetic training seed.")
    model = WEIGHTS_HEADER.read_text(encoding="ascii")
    body = model.split("kWeights[][3] = {", 1)[-1].split("};", 1)[0]
    weights = [[float(value.strip().rstrip("f")) for value in row.split(",")]
               for row in re.findall(r"\{([^{}]+)\}", body)]
    if (len(weights) != len(LABELS) or any(len(row) != 3 for row in weights)
            or not re.search(rf"kWindowSamples = {WINDOW};", model)
            or float(re.search(r"kDistanceScale = ([\d.]+)f;", model)[1]) != DISTANCE_SCALE):
        raise ValueError("The firmware model header does not match the synthetic feature generator.")
    model_source = re.search(r'kSource\[\] = "([^"]+)";', model)[1]
    observations = []
    for index, (features, label) in enumerate(synthetic_windows(args.seed, args.per_class), start=1):
        logits = [sum(value * weight for value, weight in zip(features, row)) for row in weights]
        prediction = LABELS[max(range(len(LABELS)), key=logits.__getitem__)]
        observations.append(pc_event("synthetic_prediction", "synthetic_host", trial_id=f"Window {index}",
                                     label=LABELS[label], prediction=prediction, features=features,
                                     model_source=model_source))
    save_manual(args, "synthetic", dict(seed=args.seed, per_class=args.per_class,
                                        model_source=model_source), observations)


def finite(text):
    value = float(text)
    if not math.isfinite(value):
        raise argparse.ArgumentTypeError("Enter a finite number.")
    return value


def nonnegative(text):
    value = finite(text)
    if value < 0:
        raise argparse.ArgumentTypeError("Enter a finite, non-negative number.")
    return value


def positive(text):
    value = nonnegative(text)
    if value == 0:
        raise argparse.ArgumentTypeError("Enter a number greater than zero.")
    return value


def positive_int(text):
    value = int(text)
    if value <= 0:
        raise argparse.ArgumentTypeError("Enter a positive integer.")
    return value


def report(args):
    targets = {}
    for entry in args.target:
        metric, delimiter, target = entry.partition("=")
        if not delimiter or metric not in SUMMARY_METRICS or not target.strip():
            raise ValueError(f"Invalid target {entry!r}. Use METRIC=VALUE from report --help.")
        targets[metric] = target.strip()
    test = f"Test {args.test}" if args.test is not None else None
    output = args.root / "report"
    if test:
        output /= test
    create_report(args.root, args.output or output, targets, test=test)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT / "measurement_runs", help="directory for numbered runs")
    commands = parser.add_subparsers(required=True)
    command = commands.add_parser("capture", help="capture hardware serial events")
    command.add_argument("--sensor", help="Sensor Node serial port, e.g. COM5")
    command.add_argument("--desk", help="Desk Node serial port, e.g. COM6")
    command.add_argument("--task", help="optional test description saved with the run settings")
    command.add_argument("--baud", type=positive_int, default=115200)
    command.add_argument("--duration", type=positive, default=60, help="capture duration in seconds")
    command.add_argument("--ble-guard", type=nonnegative, default=2, help="BLE window guard at each end in seconds")
    command.add_argument("--settle", type=nonnegative, default=5, help="posture settling time in seconds")
    command.add_argument("--ai-timeout", type=positive, default=8, help="seconds after settling to get a stable prediction")
    command.add_argument("--ota-timeout", type=positive, default=120, help="seconds from update start to boot confirmation")
    command.add_argument("--interactive", action="store_true", help="record manual labels during capture")
    command.add_argument("--label", choices=LABELS, help="record one initial manual label")
    command.set_defaults(action=capture)

    command = commands.add_parser("video", help="record a physical stimulus and display change from one video")
    command.add_argument("--video", required=True, help="video filename or stable identifier")
    command.add_argument("--trial-id", required=True)
    command.add_argument("--dashboard", choices=("Gateway", "N06"), default="Gateway",
                         help="dashboard shown in the video (default: Gateway)")
    command.add_argument("--start", required=True, type=nonnegative, help="stimulus video time in seconds")
    command.add_argument("--end", required=True, type=nonnegative, help="display change video time in seconds")
    command.set_defaults(action=video)

    command = commands.add_parser("power", help="import manual voltage and current readings")
    command.add_argument("csv_file", type=Path)
    command.set_defaults(action=power)

    command = commands.add_parser("synthetic", help="evaluate firmware weights on generated posture windows")
    command.add_argument("--seed", type=int, default=2026)
    command.add_argument("--per-class", type=positive_int, default=200)
    command.set_defaults(action=synthetic)

    command = commands.add_parser("report", help="export raw events, CSVs, English Markdown, and PNG charts")
    command.add_argument("--test", type=positive_int, help="report only the specified test number")
    command.add_argument("--output", type=Path, help="report directory (default: ROOT/report or ROOT/report/Test N)")
    command.add_argument("--target", action="append", default=[], metavar="METRIC=VALUE",
                         help="repeat to enter targets. Metric keys: " + ", ".join(SUMMARY_METRICS))
    command.set_defaults(action=report)
    args = parser.parse_args()
    try:
        args.action(args)
    except (OSError, ValueError, argparse.ArgumentTypeError, ImportError) as error:
        parser.exit(1, f"Error: {error}\n")


if __name__ == "__main__":
    main()

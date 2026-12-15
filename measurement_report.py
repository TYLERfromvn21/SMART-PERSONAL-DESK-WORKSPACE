"""Calculate and export Smart Desk measurements from saved observations."""

import csv
import json
from collections import Counter, defaultdict
from pathlib import Path
from statistics import mean

LABELS = ("good", "too_close", "absent")
PREDICTIONS = (*LABELS, "unknown", "timeout")
METRICS = {
    "sensor_latency": ("Sensor → N06 dashboard latency", "ms"),
    "gateway_latency": ("Gateway ingress → N06 browser render latency", "ms"),
    "video_latency": ("physical stimulus-to-display latency, video estimate", "ms"),
    "ble_loss": ("BLE packet loss", "%"),
    "accuracy": ("AI model accuracy", "%"),
    "ota_time": ("OTA update time", "s"),
    "ota_download": ("OTA download duration", "s"),
    "inference_time": ("TinyML inference time", "ms"),
    "alert_response": ("Break alert → first orange NeoPixel command", "ms"),
    "ble_reconnect": ("BLE disconnect → first valid packet after reconnect", "s"),
    "voltage": ("Supply voltage", "V"),
    "current": ("Supply current", "A"),
    "power": ("Electrical power", "W"),
}
CATEGORIES = {
    "hardware": ("Real hardware", tuple(key for key in METRICS
                                       if key not in {"video_latency", "voltage", "current", "power"})),
    "video": ("Video estimates", ("video_latency",)),
    "synthetic": ("Synthetic tests", ("accuracy",)),
}
SUMMARY_METRICS = {key: METRICS[key] for _, keys in CATEGORIES.values() for key in keys}
MASK32 = 0xFFFFFFFF
SERIAL_MEASUREMENT_FIELDS = {
    "ble_tx": {"sample_id": str, "tx_count": int},
    "ble_rx": {"sample_id": str, "receiver_id": str, "link_id": int, "rx_count": int},
    "ble_rx_counter": {"receiver_id": str, "rx_count": int},
    "ble_disconnect": {"receiver_id": str, "link_id": int},
    "ai_prediction": {
        "ai_session": str, "inference_count": int, "inference_us": int, "model_source": str,
        "prediction": str, "seq": int, "stride": int, "window_ms": int,
    },
    "ota_start": {"attempt_id": str, "target_version": str, "version": str},
    "ota_download": {"attempt_id": str, "target_version": str, "version": str, "download_ms": int},
    "ota_boot": {"attempt_id": str, "target_version": str, "version": str, "status": str},
    "ota_failure": {"attempt_id": str, "target_version": str, "status": str},
    "break_alert_start": {"alert_id": str},
    "break_alert_output": {"alert_id": str},
}


def trial(metric, trial_id, value=None, status=None, **fields):
    unit = METRICS.get(metric, ("", "%"))[1]
    return dict(fields, metric=metric, trial_id=trial_id, value=value, unit=unit,
                status=status or ("measured" if value is not None else "Not measured"))


def by_type(events):
    groups = defaultdict(list)
    for event in events:
        groups[event["event_type"]].append(event)
    return groups


def event_for_calculation(event):
    fields = SERIAL_MEASUREMENT_FIELDS.get(event["event_type"])
    if fields is None or all(type(event.get(key)) is expected for key, expected in fields.items()):
        return event
    # Corrupted serial output can still be valid JSON. Preserve it in the raw export.
    return dict(event, event_type="serial_parse_error", detail="Incomplete serial measurement")


def n06_latency(groups):
    renders = defaultdict(list)
    for event in groups["n06_render"]:
        renders[event["clock_id"], event["sample_id"]].append(event)
    for ingress in groups["gateway_ingress"]:
        sample_id = ingress["sample_id"]
        clock_id = ingress["clock_id"]
        for render in renders[clock_id, sample_id]:
            # The Gateway probe time lies somewhere inside the browser's request interval.
            anchor = render["timestamp"] + render["probe_gateway_ms"] - ingress["timestamp"]
            lower = anchor - render["probe_end_ms"]
            upper = anchor - render["probe_start_ms"]
            if upper >= max(0, lower):
                lower = max(0, lower)
                yield trial("gateway_latency", sample_id, (lower + upper) / 2,
                            clock_id=clock_id, browser_id=render["browser_id"],
                            lower_ms=lower, upper_ms=upper,
                            probe_round_trip_ms=render["probe_end_ms"] - render["probe_start_ms"])
                break
        else:
            yield trial("gateway_latency", sample_id, detail="No matching visible render with a valid clock probe")


def serial_spans(events, source, end):
    start = None
    for event in events:
        if event["source"] != source:
            continue
        timestamp = event.get("pc_monotonic_ns", end)
        if timestamp > end:
            break
        if event["event_type"] == "serial_open":
            start = timestamp
        elif event["event_type"] in {"serial_error", "serial_close"} and start is not None:
            yield start, timestamp
            start = None
    if start is not None:
        yield start, end


def counters_contiguous(events, count_key, session_key):
    previous = {}
    for event in events:
        session = session_key(event)
        count = event[count_key]
        if session in previous:
            step = 0 if event["event_type"] == "ble_rx_counter" else 1
            if ((count - previous[session]) & MASK32) != step:
                return False
        previous[session] = count
    return True


def ble_losses(events, settings, end):
    if not {"sensor_serial", "desk_serial"}.issubset(settings.get("ports", {})):
        return
    guard = int(settings["ble_guard_s"] * 1e9)
    relevant = [event for event in events
                if event["event_type"] in {"ble_tx", "ble_rx", "ble_rx_counter", "serial_parse_error"}]
    sensor_spans = list(serial_spans(events, "sensor_serial", end))
    desk_spans = list(serial_spans(events, "desk_serial", end))
    total_expected = total_received = measured_windows = window_number = 0
    for sensor_start, sensor_end in sensor_spans:
        for desk_start, desk_end in desk_spans:
            start, stop = max(sensor_start, desk_start), min(sensor_end, desk_end)
            if stop - start <= 2 * guard:
                continue
            window_number += 1
            observations = [event for event in relevant if start <= event["pc_monotonic_ns"] < stop]
            groups = by_type(observations)
            tx = [event for event in groups["ble_tx"] if event["source"] == "sensor_serial"]
            rx = [event for event in observations if event["source"] == "desk_serial"
                  and event["event_type"] in {"ble_rx", "ble_rx_counter"}]
            fields = dict(window_start_pc_ns=start + guard, window_end_pc_ns=stop - guard)
            window = f"BLE window {window_number}"
            if (groups["serial_parse_error"] or not rx
                    or not counters_contiguous(rx, "rx_count", lambda event: event["receiver_id"])
                    or not counters_contiguous(tx, "tx_count", lambda event: event["sample_id"][:16])):
                yield trial("ble_window", window, **fields,
                            detail="Receiver instrumentation unavailable or serial observations are incomplete")
                continue
            expected = {event["sample_id"] for event in tx
                        if start + guard <= event["pc_monotonic_ns"] < stop - guard}
            matching = [event["sample_id"] for event in rx if event.get("sample_id") in expected]
            received = len(set(matching))
            fields.update(expected=len(expected), received=received, duplicates=len(matching) - received)
            if not expected:
                yield trial("ble_window", window, **fields, detail="No transmitted samples in the guarded window")
                continue
            measured_windows += 1
            total_expected += len(expected)
            total_received += received
            yield trial("ble_window", window, 100 * (len(expected) - received) / len(expected), **fields)
    loss = 100 * (total_expected - total_received) / total_expected if total_expected else None
    yield trial("ble_loss", "Run total", loss, expected=total_expected if measured_windows else None,
                received=total_received if measured_windows else None, measured_windows=measured_windows,
                observation_windows=window_number)


def ble_reconnects(groups):
    first_received = {}
    for event in groups["ble_rx"]:
        if event["link_id"]:
            first_received.setdefault((event["receiver_id"], event["link_id"]), event)
    pending = {}
    disconnects = {(event["receiver_id"], event["link_id"]): event
                   for event in groups["ble_disconnect"]}
    links = sorted(first_received.keys() | disconnects.keys())
    for receiver_id, link_id in links:
        key = receiver_id, link_id
        receive = first_received.get(key)
        if receive and receiver_id in pending:
            start = pending.pop(receiver_id)
            duration = (receive["timestamp"] - start["timestamp"]) / 1e6
            if duration >= 0:
                yield trial("ble_reconnect", f"{receiver_id}:{start['link_id']}", duration,
                            next_link_id=link_id)
        if key in disconnects and receive:
            # Failed reconnects may disconnect again before delivering any samples.
            pending.setdefault(receiver_id, disconnects[key])
    for receiver_id, event in pending.items():
        yield trial("ble_reconnect", f"{receiver_id}:{event['link_id']}",
                    detail="No subsequent valid packet from this receiver boot")


def posture_trials(groups, settings, end):
    predictions = groups["ai_prediction"]
    for event in predictions:
        yield trial("inference_time", f"{event['ai_session']}:{event['inference_count']}",
                    event["inference_us"] / 1000, prediction=event["prediction"],
                    model_source=event["model_source"])

    for label in groups["posture_label"]:
        start = label["timestamp"]
        ready = start + settings["ai_settle_s"] * 1e9
        deadline = ready + settings["ai_timeout_s"] * 1e9
        previous = None
        prediction = "timeout"
        fields = {"label": label["label"]}
        for event in predictions:
            received = event["pc_monotonic_ns"]
            if received < ready or received < start + event["window_ms"] * 1e6:
                continue
            if received > min(deadline, end):
                break
            prediction = "unknown"
            known = event["prediction"] in LABELS
            if (known and previous and event["prediction"] == previous["prediction"]
                    and event["ai_session"] == previous["ai_session"]
                    and ((event["inference_count"] - previous["inference_count"]) & MASK32) == 1
                    and ((event["seq"] - previous["seq"]) & MASK32) == event["stride"]):
                prediction = event["prediction"]
                fields.update(inference_id=f"{event['ai_session']}:{event['inference_count']}",
                              model_source=event["model_source"])
                break
            previous = event if known else None
        if prediction in LABELS:
            yield trial("accuracy", label["trial_id"], 100 * (prediction == label["label"]),
                        prediction=prediction, **fields)
        elif end < deadline:
            yield trial("accuracy", label["trial_id"], status="interrupted", **fields)
        else:
            yield trial("accuracy", label["trial_id"], 0, status=prediction, prediction=prediction, **fields)


def ota_trials(groups, settings, end):
    downloads = {}
    for event in groups["ota_download"]:
        key = event["attempt_id"], event["target_version"]
        downloads.setdefault(key, event)
    for (attempt, target), event in downloads.items():
        yield trial("ota_download", attempt, event["download_ms"] / 1000,
                    target_version=target, old_version=event["version"])

    attempts = defaultdict(list)
    for event in groups["ota_failure"] + groups["ota_boot"]:
        attempts[event["attempt_id"], event["target_version"]].append(event)
    observed_starts = set()
    for start in groups["ota_start"]:
        attempt = start["attempt_id"]
        target = start["target_version"]
        key = attempt, target
        observed_starts.add(key)
        started = start["pc_monotonic_ns"]
        deadline = started + settings["ota_timeout_s"] * 1e9
        fields = dict(target_version=target, old_version=start["version"])
        status = "timeout" if end >= deadline else "interrupted"
        detail = "No matching version confirmation within the window"
        duration = None
        for event in sorted(attempts[key], key=lambda item: item["pc_monotonic_ns"]):
            finished = event["pc_monotonic_ns"]
            if not started <= finished <= min(end, deadline):
                continue
            status, detail = event["status"], event.get("detail")
            if event["event_type"] == "ota_boot":
                fields["confirmed_version"] = event["version"]
                if status == "success" and event["version"] == target and target != start["version"]:
                    duration = (finished - started) / 1e9
                elif status == "success":
                    status = "version_mismatch"
            break
        yield trial("ota_time", attempt, duration, status=status, detail=detail, **fields)
    for (attempt, target), event in downloads.items():
        if (attempt, target) not in observed_starts:
            yield trial("ota_time", attempt, status="start_not_observed", target_version=target,
                        old_version=event["version"], detail="No update start observed by the capture PC")


def calculate(run, events):
    groups = by_type(events)
    if run["category"] == "video":
        starts = {(event["video_id"], event["trial_id"]): event for event in groups["video_stimulus"]}
        for event in groups["video_display"]:
            start = starts.get((event["video_id"], event["trial_id"]))
            if start and event["timestamp"] >= start["timestamp"]:
                yield trial("video_latency", event["trial_id"], (event["timestamp"] - start["timestamp"]) * 1000,
                            video_id=event["video_id"], dashboard=run["settings"].get("dashboard"))
        return
    if run["category"] == "synthetic":
        for event in groups["synthetic_prediction"]:
            yield trial("accuracy", event["trial_id"], 100 * (event["label"] == event["prediction"]),
                        label=event["label"], prediction=event["prediction"], model_source=event["model_source"])
        return
    for event in groups["power_reading"]:
        voltage, current = event["voltage_v"], event["current_a"]
        yield trial("voltage", event["trial_id"], voltage)
        yield trial("current", event["trial_id"], current)
        watts = voltage * current if voltage is not None and current is not None else None
        yield trial("power", event["trial_id"], watts)
    if not groups["capture_start"]:
        return
    # A capture interrupted before its final event can still contribute its saved observations.
    end = (groups["capture_end"][-1]["timestamp"] if groups["capture_end"]
           else max(event["pc_monotonic_ns"] for event in events))
    events = sorted((event_for_calculation(event) for event in events if event["pc_monotonic_ns"] <= end),
                    key=lambda event: event["pc_monotonic_ns"])
    groups = by_type(events)
    settings = run["settings"]
    yield from n06_latency(groups)
    yield from ble_losses(events, settings, end)
    yield from ble_reconnects(groups)
    yield from posture_trials(groups, settings, end)
    yield from ota_trials(groups, settings, end)

    outputs = {event["alert_id"]: event for event in groups["break_alert_output"]}
    for start in groups["break_alert_start"]:
        alert_id = start["alert_id"]
        output = outputs.get(alert_id)
        elapsed = (output["timestamp"] - start["timestamp"]) / 1000 if output else -1
        yield trial("alert_response", alert_id, elapsed if elapsed >= 0 else None)


def write_table(path, rows, fields):
    extra = sorted({key for row in rows for key in row} - set(fields))
    with path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, [*fields, *extra])
        writer.writeheader()
        for row in rows:
            writer.writerow({key: json.dumps(value, ensure_ascii=False) if isinstance(value, (dict, list))
                             else value for key, value in row.items()})


def summaries(trials, targets):
    for category, (_, metrics) in CATEGORIES.items():
        for metric in metrics:
            matching = [row for row in trials if row["category"] == category and row["metric"] == metric]
            measured = [row for row in matching if row["value"] is not None]
            values = [row["value"] for row in measured]
            average = mean(values) if values else None
            expected = received = None
            if values and metric == "ble_loss":
                expected = sum(row["expected"] for row in measured)
                received = sum(row["received"] for row in measured)
                average = 100 * (expected - received) / expected
            if values and metric == "accuracy":
                by_run = defaultdict(list)
                for row in measured:
                    by_run[row["run_id"]].append(row["value"])
                values = [mean(run_values) for run_values in by_run.values()]
            name, unit = METRICS[metric]
            yield dict(category=category, metric_key=metric, metric=f"{name} ({unit})", unit=unit,
                       trials=len(measured), recorded=len(matching), mean=average,
                       min=min(values) if values else None, max=max(values) if values else None,
                       expected=expected, received=received, target=targets.get(metric),
                       status="measured" if measured else "Not measured")


def confusion_tables(output, trials):
    matrices = {}
    class_rows, cells = [], []
    for category in ("hardware", "synthetic"):
        pairs = Counter((row["label"], row["prediction"]) for row in trials
                        if row["metric"] == "accuracy" and row["category"] == category
                        and row["value"] is not None)
        if pairs:
            matrices[category] = [[pairs[label, prediction] for prediction in PREDICTIONS] for label in LABELS]
            for label in LABELS:
                total = sum(pairs[label, prediction] for prediction in PREDICTIONS)
                correct = pairs[label, label]
                predicted = sum(pairs[actual, label] for actual in LABELS)
                class_rows.append(dict(category=category, label=label, trials=total, correct=correct,
                                       predicted=predicted, accuracy_pct=100 * correct / total if total else None))
                for prediction in PREDICTIONS:
                    cells.append(dict(category=category, actual=label, predicted=prediction,
                                      count=pairs[label, prediction]))
    write_table(output / "class_counts.csv", class_rows,
                ["category", "label", "trials", "correct", "predicted", "accuracy_pct"])
    write_table(output / "confusion_matrix.csv", cells, ["category", "actual", "predicted", "count"])
    return matrices


def draw_charts(output, trials, matrices):
    designs = {
        "gateway_latency": ("n06_latency", "Matched render trial"),
        "video_latency": ("video_latency", "Video trial"),
        "ble_loss": ("ble_loss_by_run", "Run"),
        "inference_time": ("inference_time", "Inference"),
        "ota_time": ("ota_duration", "Successful OTA trial"),
    }
    series = {metric: [row for row in trials if row["metric"] == metric and row["value"] is not None]
              for metric in designs}
    if not any(series.values()) and not matrices:
        return
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    for metric, rows in series.items():
        if not rows:
            continue
        filename, xlabel = designs[metric]
        fig, ax = plt.subplots(figsize=(8, 4), layout="constrained")
        positions = list(range(1, len(rows) + 1))
        values = [row["value"] for row in rows]
        if metric == "ble_loss":
            ax.bar(positions, values, color="#217571")
            if len(rows) <= 25:
                ax.set_xticks(positions, [row["test"] for row in rows], rotation=30)
            ax.set_ylim(0, 100)
        else:
            ax.scatter(positions, values, s=16, color="#217571")
            if metric == "gateway_latency":
                ax.vlines(positions, [row["lower_ms"] for row in rows],
                          [row["upper_ms"] for row in rows], alpha=0.35, color="#217571")
            ax.set_ylim(bottom=0)
        name, unit = METRICS[metric]
        ax.set(title=name, xlabel=xlabel, ylabel=unit)
        ax.grid(axis="y", alpha=0.25)
        fig.savefig(output / f"{filename}.png", dpi=150)
        plt.close(fig)

    for category, matrix in matrices.items():
        fig, ax = plt.subplots(figsize=(7, 4), layout="constrained")
        image = ax.imshow(matrix, cmap="Blues")
        ax.set(title=f"TinyML confusion matrix · {CATEGORIES[category][0]}", xlabel="Predicted", ylabel="Actual")
        ax.set_xticks(range(len(PREDICTIONS)), PREDICTIONS, rotation=20)
        ax.set_yticks(range(len(LABELS)), LABELS)
        for row, counts in enumerate(matrix):
            for column, count in enumerate(counts):
                color = "white" if image.norm(count) > 0.55 else "#172a36"
                ax.text(column, row, str(count), ha="center", va="center", color=color)
        fig.colorbar(image, ax=ax, label="Trials")
        fig.savefig(output / f"confusion_matrix_{category}.png", dpi=150)
        plt.close(fig)


def markdown(output, summary):
    lines = ["# Smart Desk measurement report", ""]
    for category, (title, _) in CATEGORIES.items():
        lines.extend([f"## {title}", "", "*Summary of measurement results*", "",
                      "| No. | Metric | No. of trials | Mean | Min / Max | Target |",
                      "| ---: | --- | ---: | ---: | --- | --- |"])
        for number, row in enumerate((row for row in summary if row["category"] == category), start=1):
            target = (row["target"] or "").replace("|", r"\|").replace("<", "&lt;").replace(">", "&gt;")
            metric = row["metric"]
            if row["mean"] is None:
                lines.append(f"| {number} | {metric} — Not measured | 0 | | | {target} |")
            else:
                lines.append(f"| {number} | {metric} | {row['trials']} | {row['mean']:.3f} | "
                             f"{row['min']:.3f} / {row['max']:.3f} | {target} |")
        lines.append("")

    lines.extend([
        "## Measurement methods", "",
        "- The Smart Desk - IoT Gateway dashboard used in the recorded demo is served on port 8080. "
        "The N06 event dashboard is a separate interface. Gateway footage documents the behavior visible "
        "in that recording. The N06 rows require N06 timing data. Acquisition-to-render also requires clock alignment.",
        "- Video estimates use the physical stimulus and display change from one recording. "
        "Per-trial results identify the dashboard shown. "
        "Accuracy depends on the recording frame rate and timestamp selection.",
        "- A BLE packet is one application sample carried by one or more BLE notifications. "
        "Expected packets are unique sender attempts inside guarded intervals with both serial ports open. "
        "Received packets are unique matching sample IDs anywhere in the corresponding unguarded interval. "
        "Boot nonces and 64-bit acquisition sequences distinguish resets and 32-bit wraps. "
        "Counter gaps and incomplete serial records invalidate the window. "
        "Disconnected time without send attempts has no expected packets. "
        "The mean is total missing divided by total expected. The range covers measured runs.",
        "- TinyML real trials use two consecutive matching known inferences after the operator's "
        "settling period. The first stable pair yields one prediction. Unstable or unknown results and "
        "full-window timeouts count as incorrect. Interrupted trials have no score. "
        "Accuracy is the overall fraction correct and its range covers measured runs.",
        "- OTA time uses the capture PC's monotonic clock from reception of update start to reception "
        "of a successful boot confirmation carrying the same attempt ID and target version. Serial "
        "buffering and USB re-enumeration can add delay. The board measures its download separately, "
        "including downloads completed during capture when the PC missed the start event. "
        "Failed, timed-out, and interrupted attempts appear in per-trial data.",
        "- Reconnect timing uses the Desk Node clock from disconnection to the first valid sample "
        "on a later link during the same boot. Break alert response ends when firmware sends the first "
        "orange frame to the NeoPixel. Power in watts requires voltage and current from the same reading.",
        "",
    ])
    (output / "summary.md").write_text("\n".join(lines), encoding="utf-8")


def read_runs(root, test=None):
    paths = [root / test / "settings.json"] if test else root.glob("Test */settings.json")
    directories = sorted(paths,
                         key=lambda path: int(path.parent.name.split()[-1])
                         if path.parent.name.split()[-1].isdigit() else 0)
    for path in directories:
        run = json.loads(path.read_text(encoding="utf-8"))
        raw = path.with_name("raw_events.jsonl")
        events = []
        if raw.is_file():
            # Capture can still be writing. Only parse complete newline-terminated records.
            with raw.open(encoding="utf-8") as stream:
                events = [json.loads(line) for line in stream if line.endswith("\n")]
        yield run, events


def create_report(root: Path, output: Path, targets, *, test=None):
    if test and not (root / test / "settings.json").is_file():
        raise ValueError(f"{test} was not found in {root}")
    output.mkdir(parents=True, exist_ok=True)
    raw, trials, settings = [], [], []
    for run, events in read_runs(root, test):
        settings.append(run)
        raw.extend(events)
        metadata = {key: run[key] for key in ("run_id", "test", "category")}
        trials.extend(dict(row, **metadata) for row in calculate(run, events))
    summary = list(summaries(trials, targets))
    write_table(output / "raw_events.csv", raw,
                ["run_id", "test", "category", "event_type", "source", "timestamp", "unit", "pc_monotonic_ns",
                 "sample_id", "trial_id", "attempt_id", "receiver_id", "link_id", "alert_id", "clock_id"])
    write_table(output / "trials.csv", trials,
                ["run_id", "test", "category", "metric", "trial_id", "value", "unit", "status",
                 "expected", "received"])
    write_table(output / "summary.csv", summary,
                ["category", "metric_key", "metric", "unit", "trials", "recorded", "mean", "min", "max",
                 "target", "status", "expected", "received"])
    (output / "run_settings.json").write_text(json.dumps(settings, indent=2) + "\n", encoding="utf-8")
    markdown(output, summary)
    draw_charts(output, trials, confusion_tables(output, trials))
    print(f"Report for {len(settings)} numbered runs saved to {output}")

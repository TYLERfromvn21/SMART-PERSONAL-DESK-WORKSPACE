"""
Record labelled posture data from the sensor board (firmware env `collect`, prints "dist,motion" at 5 Hz) to CSV.

  python collect_csv.py COM5 good 60          # port, label, seconds
  python collect_csv.py COM5 too_close 60
  python collect_csv.py COM5 absent 60

Files are written to tinyml/data/<label>.<unix_time>.csv. Edge Impulse takes the label from the part of the file
name before the first '.', so `edge-impulse-uploader --category split data/*.csv` labels every file automatically.
"""
import argparse, os, sys, time
import serial

LABELS = ("good", "too_close", "absent")
SAMPLE_MS = 200   # firmware SAMPLE_PERIOD_MS


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port", help="serial port, e.g. COM5 or /dev/ttyACM0")
    ap.add_argument("label", choices=LABELS)
    ap.add_argument("seconds", type=int)
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "data"))
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    path = os.path.join(args.out, f"{args.label}.{int(time.time())}.csv")
    rows = bad = 0
    with serial.Serial(args.port, 115200, timeout=1) as ser, open(path, "w", newline="") as out:
        ser.reset_input_buffer()
        out.write("timestamp,dist,motion\n")
        t0 = time.time()
        while time.time() - t0 < args.seconds:
            line = ser.readline().decode(errors="ignore").strip()
            parts = line.split(",")
            if len(parts) != 2:
                continue
            try:
                dist, motion = float(parts[0]), int(parts[1])
            except ValueError:
                bad += 1
                continue
            # evenly spaced timestamps (ms) so Edge Impulse sees a clean 5 Hz series
            out.write(f"{rows * SAMPLE_MS},{dist:.1f},{motion}\n")
            rows += 1
            if rows % 25 == 0:
                print(f"\r{args.label}: {rows} samples ({rows * SAMPLE_MS / 1000:.0f}s)", end="", flush=True)
    print(f"\nsaved {rows} samples to {path}" + (f" ({bad} malformed lines skipped)" if bad else ""))
    if rows == 0:
        print("no data: is the board flashed with `pio run -e collect` and the port correct?", file=sys.stderr)


if __name__ == "__main__":
    main()

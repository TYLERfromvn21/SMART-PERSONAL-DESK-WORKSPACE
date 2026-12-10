"""Record labeled Sensor Node samples as an Edge Impulse CSV."""

import argparse
import csv
import re
import time
from pathlib import Path

import serial


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="Sensor Node serial port, such as COM5")
    parser.add_argument("label", choices=("good", "too_close", "absent"))
    parser.add_argument("seconds", type=int)
    args = parser.parse_args()
    if args.seconds < 4:
        parser.error("recording duration must be at least 4 seconds")

    pattern = re.compile(rb"\[T04\],([0-9]{1,10}),([0-9]{1,3}\.[0-9]),([01])\r?\n")
    rows = []
    with serial.Serial(args.port, 115200, timeout=0.25) as source:
        source.reset_input_buffer()
        deadline = time.monotonic() + args.seconds
        while time.monotonic() < deadline:
            match = pattern.fullmatch(source.readline())
            if not match:
                continue
            timestamp, dist, motion = match.groups()
            if int(timestamp) > 0xFFFFFFFF or float(dist) > 400:
                continue
            rows.append((int(timestamp), dist.decode("ascii"), motion.decode("ascii")))

    if len(rows) < 20:
        parser.exit(1, f"Only {len(rows)} valid samples received. Check the Sensor Node and record again.\n")

    intervals = [right[0] - left[0] for left, right in zip(rows, rows[1:])]
    shortest, longest = min(intervals), max(intervals)
    if shortest < 100 or longest > 300:
        parser.exit(1, f"Sample intervals were {shortest}–{longest} ms. Record a continuous clip again.\n")

    path = Path(f"{args.label}_{time.time_ns()}.csv")
    start = rows[0][0]
    with path.open("x", newline="", encoding="ascii") as output:
        writer = csv.writer(output)
        writer.writerow(("timestamp", "dist", "motion"))
        writer.writerows((timestamp - start, dist, motion) for timestamp, dist, motion in rows)

    rate = 1000 * len(intervals) / sum(intervals)
    print(f"Saved {path} ({len(rows)} samples, {rate:.2f} Hz, intervals {shortest}–{longest} ms)")


if __name__ == "__main__":
    main()

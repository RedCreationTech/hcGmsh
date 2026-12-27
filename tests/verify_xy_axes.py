"""Verify the E07V dual-axis trace and optionally its recorded plot geometry."""
import argparse
import csv
from decimal import Decimal
import hashlib
import json
import subprocess

from verify_material_xy import ROOT, points

ARTIFACTS = ROOT / "docs/p0-e07v"


def axes():
    with (ARTIFACTS / "xy-axes.csv").open(encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    keys = [(row["viewport"], row["axis"]) for row in rows]
    if keys != [("1", "x"), ("1", "y"), ("2", "x"), ("2", "y")]:
        raise ValueError("Unexpected order of viewport axes")
    if [r["title"] for r in rows] != ["Plastic strain", "屈服应力 (Pa)", "塑性应变", "屈服应力 (Pa)"]:
        raise ValueError("Titles no longer distinguish the two views")
    for row, count in zip(rows[::2], (4, 5)):
        ticks = list(map(Decimal, row["labels"].split("|")))
        if ticks != [i * Decimal(".02") for i in range(count)]:
            raise ValueError(f"Unexpected X ticks in {row}")
    stress = list(range(200_000_000, 400_000_001, 50_000_000))
    if rows[1]["labels"].split("|") != list(map(str, stress)):
        raise ValueError("Expected decimal Y labels")
    if rows[3]["labels"].split("|") != [f"{v / 1e6:.1f}e+6" for v in stress]:
        raise ValueError("Expected engineering Y labels")
    print("Axis trace PASS: X limits 0.06 and 0.08, same Y scale, decimal and engineering labels")


def video(rows):
    timeline = json.loads((ARTIFACTS / "timeline.json").read_text(encoding="utf-8"))
    movie = ARTIFACTS / "E07V.mp4"
    if hashlib.sha256(movie.read_bytes()).hexdigest() != timeline["sha256"]:
        raise ValueError("Recording and timeline differ")
    time = timeline["rows"][-2]["end"] - 0.6
    frame = subprocess.check_output([
        "ffmpeg", "-v", "error", "-ss", str(time), "-i", str(movie),
        "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
    ])
    # Grid bounds measured on this particular 1368 x 804 capture.
    if len(frame) != 1368 * 804 * 3:
        raise ValueError("Unexpected frame dimensions")

    def blue(x, y):
        offset = 3 * (y * 1368 + x)
        r, g, b = frame[offset:offset + 3]
        return b - r > 50 and b - g > 20

    for origin, limit in [(401, 0.06), (936, 0.08)]:
        for strain, stress, _ in rows:
            if float(strain) > limit:
                continue
            x = round(origin + 257 * float(strain) / limit)
            y = round(610 - 404 * (float(stress) - 2e8) / 2e8)
            if sum(blue(u, v) for u in range(x-8, x+9) for v in range(y-8, y+9)) < 10:
                raise ValueError(f"Curve missing at ({x}, {y}) for X max {limit}, time {time:.2f}s")
    # No continuation beyond 0.06 in the left plot's legend margin.
    if any(blue(u, v) for u in range(668, 745) for v in range(314, 348)):
        raise ValueError("Curve extends beyond the left plot")
    print(f"Axis capture PASS at {time:.2f}s: 5 left and 6 right positions, left curve clipped")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--video", action="store_true", help="Also check E07V.mp4 with ffmpeg")
    args = parser.parse_args()
    axes()
    if args.video:
        video(points())

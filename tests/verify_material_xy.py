"""Check E07T source units, XY point order and optionally the published overlay."""
import argparse
import csv
from decimal import Decimal
import hashlib
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
ARTIFACTS = ROOT / "docs/p0-e07t"


def points():
    deck = (ROOT / "tests/fixtures/cae/e07-xy.inp").read_text(encoding="utf-8")
    block = deck.split("*Plastic\n")[1].split("*Step")[0]
    source = [list(map(Decimal, line.split(","))) for line in block.splitlines()]
    with (ARTIFACTS / "xy-pairs.csv").open(encoding="utf-8") as f:
        reader = csv.reader(f)
        if next(reader) != ["strain", "Steel-A_Pa", "Steel-B_Pa"]:
            raise ValueError("Unexpected curve names or units")
        rows = [list(map(Decimal, row)) for row in reader]
    if len(rows) != 6 or len(source) != 6:
        raise ValueError("Expected six pairs in each curve")
    for i, ((stress, strain), (x, a, b)) in enumerate(zip(source, rows), 1):
        if x != strain or a != stress * 1000000 or a - b != 30000000:
            raise ValueError(f"Mismatch at point {i}: {x}, {a}, {b}")
    print("XY PASS 6 ordered strain points, Steel-A matches MPa input in Pa, "
          "Steel-B delta -30000000 Pa at every point")
    return rows


def overlay(rows):
    """Sample the recorded chart at expected point coordinates, not a new render."""
    movie = ARTIFACTS / "E07T.mp4"
    timeline = json.loads((ARTIFACTS / "timeline.json").read_text(encoding="utf-8"))
    if hashlib.sha256(movie.read_bytes()).hexdigest() != timeline["sha256"]:
        raise ValueError("Recording and timeline differ")
    chapter, = (r for r in timeline["rows"] if r["id"] == "E07T-08")
    time = chapter["end"] - 0.9
    frame = subprocess.check_output([
        "ffmpeg", "-v", "error", "-ss", str(time), "-i", str(movie),
        "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
    ])
    # These axes refer only to the published 1368 x 804 E07T capture.
    if len(frame) != 1368 * 804 * 3:
        raise ValueError("Unexpected frame dimensions")

    def matches(u, v, blue):
        offset = (v * 1368 + u) * 3
        r, g, b = frame[offset:offset + 3]
        return (b - r > 50 and b - g > 20) if blue else (r - b > 55 and r - g > 50)

    for strain, a, b in rows:
        x = round(401 + float(strain) * 714 / 0.08)
        for stress, blue in [(a, True), (b, False)]:
            y = round(610 - (float(stress) - 220e6) * 404 / 120e6)
            hits = sum(matches(u, v, blue) for u in range(x - 8, x + 9)
                       for v in range(y - 8, y + 9))
            if hits < 10:
                raise ValueError(f"Missing curve near ({x}, {y}) at {time:.2f}s")
    print(f"Overlay frame PASS at {time:.2f}s: 12/12 expected positions "
          "match the curve colors within 8 px")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--video", action="store_true", help="Also check the E07T MP4 with ffmpeg")
    args = parser.parse_args()
    data = points()
    if args.video:
        overlay(data)

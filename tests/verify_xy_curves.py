"""Check E07X curve settings and optionally inspect the recorded tiled views."""
import argparse
import csv
import hashlib
import json
import subprocess

from verify_material_xy import ROOT, points

ARTIFACTS = ROOT / "docs/p0-e07x"


def trace():
    count = len(points())
    expected = [["viewport", "series", "legend", "line_color", "markers"]]
    for view, legend, markers in (("1", "Shifted", (count + 1) // 2), ("2", "Steel-C", 0)):
        expected.append([view, "Steel-A", "Steel-A", "#c06512", str(count)])
        expected.append([view, "Steel-C", legend, "#167456", str(markers)])
    with (ARTIFACTS / "xy-curves.csv").open(encoding="utf-8", newline="") as f:
        if list(csv.reader(f)) != expected:
            raise ValueError("Unexpected style, marker count or legend after renaming")
    print("Curve trace PASS: independent legends and markers, manual and automatic colors")


def capture():
    timeline = json.loads((ARTIFACTS / "timeline.json").read_text(encoding="utf-8"))
    movie = ARTIFACTS / "E07X.mp4"
    if hashlib.sha256(movie.read_bytes()).hexdigest() != timeline["sha256"]:
        raise ValueError("Recording and timeline differ")
    time = timeline["rows"][-2]["end"] - .45
    frame = subprocess.check_output([
        "ffmpeg", "-v", "error", "-ss", str(time), "-i", str(movie),
        "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
    ])
    if len(frame) != 1368 * 804 * 3:
        raise ValueError("Unexpected frame dimensions")

    # Centers on the 1368 x 804 recording, in order of increasing strain.
    # Sample the plot interior so the legend's symbol cannot pass the check.
    for offset in (0, 536):
        for i, (x, y) in enumerate(((401, 610), (433, 475), (465, 408),
                                    (530, 358), (594, 324), (658, 307))):
            purple = 0
            for v in range(y - 9, y + 10):
                for u in range(x + offset - 9, x + offset + 10):
                    start = (v * 1368 + u) * 3
                    r, g, b = frame[start:start + 3]
                    purple += r > 120 and b > 75 and r - g > 45 and b - g > 22
            if (purple >= 30) != (not offset and i % 2 == 0):
                raise ValueError(f"Unexpected symbol at x={x + offset}, y={y}, pixels={purple}")
    print(f"Curve capture PASS at {time:.2f}s: left points 1, 3, 5 marked, right none")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--video", action="store_true", help="Also check E07X.mp4 with ffmpeg")
    args = parser.parse_args()
    trace()
    if args.video:
        capture()

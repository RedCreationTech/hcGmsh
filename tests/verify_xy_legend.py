"""Compare the E07W chart legend with the original material and optional MP4."""
import argparse
from decimal import Decimal
import hashlib
import json
import re
import subprocess

from verify_material_xy import ROOT, points

ARTIFACTS = ROOT / "docs/p0-e07w"


def legend():
    rows = points()
    text = (ARTIFACTS / "xy-legend.txt").read_text(encoding="utf-8").splitlines()
    if len(text) != 7 or text[0] != "Steel (Pa)":
        raise ValueError("Expected the title and two curves with min/max values")
    for column, name in enumerate(("Steel-A", "Steel-B"), 1):
        index = 1 + 3 * (column - 1)
        if text[index] != name:
            raise ValueError(f"Unexpected curve at line {index + 1}")
        for offset, label, choose in ((1, "Min", min), (2, "Max", max)):
            match = re.fullmatch(label + r"\s+(\S+)\s+@ X = (\S+)", text[index + offset])
            row = choose(rows, key=lambda p: p[column])
            if not match or tuple(map(Decimal, match.groups())) != (row[column], row[0]):
                raise ValueError(f"Incorrect {label} for {name}")
    print("Legend PASS: both minima and maxima match the four source pairs in Pa")


def frames():
    timeline = json.loads((ARTIFACTS / "timeline.json").read_text(encoding="utf-8"))
    movie = ARTIFACTS / "E07W.mp4"
    if hashlib.sha256(movie.read_bytes()).hexdigest() != timeline["sha256"]:
        raise ValueError("Recording and timeline differ")
    # The last two tiling stages of this 1368 x 804 recording show the
    # duplicated view and the restored pair with only the left grid enabled.
    for stage, wanted in [(-3, (True, True)), (-2, (True, False))]:
        time = timeline["rows"][stage]["end"] - .35
        frame = subprocess.check_output([
            "ffmpeg", "-v", "error", "-ss", str(time), "-i", str(movie),
            "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
        ])
        if len(frame) != 1368 * 804 * 3:
            raise ValueError("Unexpected frame dimensions")

        def blue(x, y):
            p = (y * 1368 + x) * 3
            r, g, b = frame[p:p+3]
            return b > 125 and b - r > 35 and b - g > 14

        for (left, right), active in zip(((402, 790), (940, 1323)), wanted):
            # Long vertical runs are grid lines. The two stress curves are
            # sloped, with less than 20 blue pixels per column.
            columns = sum(sum(blue(x, y) for y in range(300, 605)) > 80
                          for x in range(left, right))
            if (active and columns < 2) or (not active and columns):
                raise ValueError(f"Unexpected blue line count {columns} at {time:.2f}s, x={left}")
        print(f"Legend capture PASS at {time:.2f}s: grid left={wanted[0]}, right={wanted[1]}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--video", action="store_true", help="Also check E07W.mp4 with ffmpeg")
    args = parser.parse_args()
    legend()
    if args.video:
        frames()

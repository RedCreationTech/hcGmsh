"""Compare E06H movie pixels to two sampling schedules from the archived history."""
import csv
import hashlib
import json
from pathlib import Path
import subprocess

DOCS = Path(__file__).resolve().parents[1] / "docs"
ROOT = DOCS / "p0-e06h"


def run():
    with (DOCS / "p0-e05b/history.csv").open(encoding="utf-8") as stream:
        samples = [(float(row["time"]), float(row["ux_right"]))
                   for row in csv.DictReader(stream)]
    with (ROOT / "tracker.csv").open(encoding="utf-8") as stream:
        records = list(csv.DictReader(stream))
    timeline = json.loads((ROOT / "timeline.json").read_text(encoding="utf-8"))
    movie = ROOT / "E06H.mp4"
    if hashlib.sha256(movie.read_bytes()).hexdigest() != timeline["sha256"]:
        raise ValueError("Recording and timeline differ")
    # Last unobstructed pause in each of these chapters.
    expected = [(9, 2.75, 1, 1), (10, 2.75, 0, 1), (11, 2.75, 1, 0),
                (12, 3., 1, 1), (13, 3.25, 1, 1), (15, 2.75, 1, 1)]
    if len(records) != len(expected) or len(samples) != 7:
        raise ValueError("Missing frames or checkpoints")
    for row, (chapter, t, line, symbol) in zip(records, expected):
        if [float(row[k]) for k in ("time", "field", "line", "symbols")] != [t, 3, line, symbol]:
            raise ValueError(row)
        cue = timeline["rows"][chapter - 1]["end"] - .65
        rgb = subprocess.check_output([
            "ffmpeg", "-v", "error", "-ss", str(cue), "-i", str(movie),
            "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
        ])
        if len(rgb) != 1368 * 804 * 3:
            raise ValueError("Unexpected capture size")
        x, y, w, h = (float(row[k]) for k in ("x", "y", "width", "height"))

        def ink(u, v):
            start = (v * 1368 + u) * 3
            r, g, b = rgb[start:start + 3]
            return r > 110 and r - g > 64 and b - g > 26 and r > b + 14

        def column(time):
            return round(x + w * time / samples[-1][0])

        line_x = column(t)
        count = sum(any(ink(u, v) for u in range(line_x - 2, line_x + 3))
                    for v in range(round(y + 64 + .1*h), round(y + 64 + .6*h)))
        if (count > h * .12) != bool(line):
            raise ValueError(f"Tracker line at {cue}s, {count} rows")
        nearest = {min(series, key=lambda p: abs(p[0] - t))
                   for series in (samples, samples[::2])}
        peak = max(p[1] for p in samples)
        # Inspect both sides of the tie, including the unselected sample.
        for point in samples[2:5]:
            cx = column(point[0])
            cy = round(y + 64 + h * (1 - point[1] / peak))
            seen = sum(ink(u, v) for u in range(cx - 6, cx + 7)
                       for v in range(cy - 6, cy + 7))
            if (seen >= 38) != (symbol and point in nearest):
                raise ValueError(f"Marker at {cue}s, sample {point}, {seen} pixels")
        print(f"E06H PASS clip {cue:.2f}s, cursor {t}s, line {line}, "
              f"markers {sorted(nearest) if symbol else []}")


if __name__ == "__main__":
    run()

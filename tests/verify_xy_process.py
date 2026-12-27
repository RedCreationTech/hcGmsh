"""Reconstruct E06J curves from Thermal/Run and check the rendered peak."""
from collections import defaultdict
import csv
import hashlib
import json
from math import isclose
from pathlib import Path
from statistics import mean, linear_regression
import subprocess

DOCS = Path(__file__).resolve().parents[1] / "docs"
ROOT = DOCS / "p0-e06j"


def check_series():
    with (DOCS / "p0-e05b/history.csv").open(encoding="utf8") as f:
        u = [(float(r["time"]), float(r["ux_right"])) for r in csv.DictReader(f)]
    t, y = zip(*u)
    if t != tuple(range(7)):
        raise ValueError("Unexpected source grid")
    curves = defaultdict(list)
    with (ROOT / "process.csv").open(encoding="utf8") as f:
        for r in csv.DictReader(f):
            curves[r["name"]].append((float(r["time"]), float(r["value"])))

    slope, intercept = linear_regression(t, y)
    ema = [u[0]]
    for i, value in u[1:]:
        ema.append((i, .75 * value + .25 * ema[-1][1]))
    grid = [(k / 2, (y[k//2] + y[(k+1)//2]) / 2) for k in range(13)]
    expected = {
        "U": u,
        "Fit": [(i, intercept + slope*i) for i in (0, 6)],
        "Mean": [(i, 11e-4 / 6) for i in (0, 6)],
        "Linear": [(i, 11e-4 / 6) for i in (0, 6)],
        "Grid": grid,
        "Clip": [grid[i] for i in (3, 4, 6, 8, 9)],
        "Fixed": [(1.5, 139e-4 / 36), (4.5, 1e-3 / 36)],
        "Avg": [(i, mean(y[max(i-1, 0):i+2])) for i in range(7)],
        "EMA": ema,
    }
    if set(curves) != set(expected) | {"Spline"}:
        raise ValueError(curves.keys())

    def equal(a, b):
        if not isclose(a, b, abs_tol=1e-13, rel_tol=1e-11):
            raise ValueError((a, b))

    for name, data in expected.items():
        if len(curves[name]) != len(data):
            raise ValueError(name)
        for (x, v), (a, b) in zip(curves[name], data):
            equal(x, a)
            equal(v, b)

    # Independent spline check using finite differences on each quarter grid.
    spline = curves["Spline"]
    if len(spline) != 25:
        raise ValueError("Missing spline points")
    for k, (x, v) in enumerate(spline):
        equal(x, k/4)
        if k % 4 == 0:
            equal(v, y[k//4])
    prev = None
    for i in range(6):
        a, b, c, d, e = [p[1] for p in spline[4*i:4*i+5]]
        equal(a - 4*b + 6*c - 4*d + e, 0)
        left = (-11*a+18*b-9*c+2*d, 2*a-5*b+4*c-d)
        if prev is None:
            equal(left[1], 0)
        else:
            equal(left[0], prev[0])
            equal(left[1], prev[1])
        prev = (11*e-18*d+9*c-2*b, 2*e-5*d+4*c-b)
    equal(prev[1], 0)
    print("E06J PASS 72 points including spline knots, continuity and natural endpoints")
    return curves


def check_video(curves):
    info = json.loads((ROOT / "timeline.json").read_text(encoding="utf8"))
    movie = ROOT / "E06J.mp4"
    if hashlib.sha256(movie.read_bytes()).hexdigest() != info["sha256"]:
        raise ValueError("Recording and timeline differ")
    cue = info["rows"][-2]["end"] - .75
    pixels = subprocess.check_output([
        "ffmpeg", "-v", "error", "-ss", str(cue), "-i", str(movie),
        "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
    ])
    if len(pixels) != 1368 * 804 * 3:
        raise ValueError("Unexpected recording dimensions")
    # Plot bounds recorded by the GUI tour, plus the 64 px subtitle strip.
    x = round(937 + 257 * 2 / 6)
    for name, channel in (("U", 2), ("Avg", 0), ("EMA", 1)):
        y = round(206 + 394 * (1 - curves[name][2][1] / .0004))
        hits = 0
        for i in range(x-5, x+6):
            for j in range(y-5, y+6):
                k = (j*1368 + i) * 3
                rgb = pixels[k:k+3]
                if rgb[channel] > max(rgb[:channel] + rgb[channel+1:]) + 12:
                    hits += 1
        if hits < 4:
            raise ValueError((name, x, y, hits))
        print(f"E06J PASS {cue:.2f}s {name} t=2, {hits} colored pixels")


if __name__ == "__main__":
    check_video(check_series())

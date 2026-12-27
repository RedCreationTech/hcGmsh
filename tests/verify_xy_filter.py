"""Compare E06K against analytical frequency responses and the displayed traces."""
from collections import defaultdict
import csv
import hashlib
import json
from math import isfinite, sin, pi, tan
from pathlib import Path
import subprocess

DOCS = Path(__file__).resolve().parents[1] / "docs"
ROOT = DOCS / "p0-e06k"


def gains(f):
    # Squared magnitudes for forward + reverse, independent of the time-domain
    # implementation. Use the fourth Chebyshev polynomial, not filter poles.
    def t4(x):
        return 8*x**4 - 8*x**2 + 1

    v = pi*f/32
    x = tan(v)/tan(pi*2/32)
    return {
        "Clean": 1 if f == .5 else 0,
        "Mix": 1,
        "CFC": 1/(1+x**4),
        "BW": 1/(1+x**8),
        "TypeI": 1/(1+(.2*t4(x))**2),
        "TypeII": 1/(1+(.03**-2-1)/t4(1/x)**2),
        "Sine": 1/(1+(sin(v)/sin(pi*2/32))**12),
        "Thin": 1/(1+(tan(v)/tan(pi/12))**8),
    }


def check_data(path):
    curves = defaultdict(dict)
    with path.open(encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            name = row["name"]
            t, y = float(row["time"]), float(row["value"])
            if not isfinite(y) or t in curves[name]:
                raise ValueError(row)
            curves[name][t] = y

    with (DOCS / "p0-e05b/history.csv").open(encoding="utf-8") as stream:
        if curves["U"] != {float(r["time"]): float(r["ux_right"])
                           for r in csv.DictReader(stream)}:
            raise ValueError("Original history changed")
    lo, hi = gains(.5), gains(7.5)
    if set(curves) != set(lo) | {"U", "T", "Lag"}:
        raise ValueError(curves.keys())
    for name, values in curves.items():
        rate = {"Thin": 8, "U": 1}.get(name, 32)
        if list(values) != [k/rate for k in range(6*rate+1)]:
            raise ValueError(f"Incorrect sample grid for {name}")
    if any(t != y for t, y in curves["T"].items()):
        raise ValueError("Time integral or resampling failed")
    for name in lo:
        # Keep transients at both projected boundaries out of the steady-state
        # frequency comparison. Clean and Mix are known over the whole record.
        error = max(abs(y - lo[name]*sin(pi*t) - .4*hi[name]*sin(15*pi*t))
                    for t, y in curves[name].items()
                    if name in ("Clean", "Mix") or 2 <= t <= 4)
        tolerance = {"Clean": 1e-12, "Mix": 1e-12, "TypeI": .005,
                     "Sine": .002, "TypeII": .002}.get(name, .0002)
        if error > tolerance:
            raise ValueError((name, error))
        print(f"E06K PASS {name}, {len(curves[name])} points, max steady-state error {error:.3g}")
    for name, delay in (("BW", 0), ("Lag", 7)):
        peak = max((t for t in curves[name] if 2 <= t <= 3), key=curves[name].get)
        if abs((peak-2.5)*32-delay) > 1:
            raise ValueError((name, peak))
    alias = curves["Mix"][2.5]
    thin = curves["Thin"][2.5]
    if abs(alias-.6) > 1e-12 or abs(thin-1) > .0001:
        raise ValueError((alias, thin))
    print(f"E06K PASS 1793 samples, peak delay and anti-alias at 2.5s: {alias:g} -> {thin:.8f}")
    return curves


def check_movie(curves):
    info = json.loads((ROOT/"timeline.json").read_text(encoding="utf-8"))
    movie = ROOT / "E06K.mp4"
    if hashlib.sha256(movie.read_bytes()).hexdigest() != info["sha256"]:
        raise ValueError("Video differs from the recorded timeline")
    cue = info["rows"][-2]["end"] - .75
    pixels = subprocess.check_output([
        "ffmpeg", "-v", "error", "-ss", str(cue), "-i", str(movie),
        "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
    ])
    if len(pixels) != 1368*804*3:
        raise ValueError("Unexpected frame size")
    low, high = min(curves["Mix"].values()), max(curves["Mix"].values())
    # GUI plot bounds in the recorded viewport, plus the 64 px heading.
    for name, channel in (("Mix", 2), ("Thin", 0)):
        for t in (1.5, 2.5, 3.5, 4.5):
            x = round(937 + 257*t/6)
            y = round(206 + 394*(high-curves[name][t])/(high-low))
            hits = 0
            for i in range(x-4, x+5):
                for j in range(y-4, y+5):
                    k = (j*1368+i)*3
                    rgb = pixels[k:k+3]
                    if rgb[channel] > max(rgb[:channel] + rgb[channel+1:]) + 30:
                        hits += 1
            if hits < 3:
                raise ValueError((name, t, x, y, hits))
        print(f"E06K PASS clip {cue:.2f}s, {name} four extrema located")


if __name__ == "__main__":
    check_movie(check_data(ROOT/"filter.csv"))

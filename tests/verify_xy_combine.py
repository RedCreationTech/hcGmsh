"""Check E06I against the source history and actual video frames. Requires ffmpeg."""
import csv
import hashlib
import json
import math
from pathlib import Path
import subprocess

DOCS = Path(__file__).resolve().parents[1] / "docs"
ROOT = DOCS / "p0-e06i"


def read(path):
    with path.open(encoding="utf-8", newline="") as stream:
        return [{k: float(v) for k, v in row.items()} for row in csv.DictReader(stream)]


def run():
    source = read(DOCS / "p0-e05b/history.csv")
    if [s["time"] for s in source] != list(range(7)):
        raise ValueError("Expected Thermal / Run history for t=0..6")
    if max(abs(source[i]["sxx_mean"]) for i in (1, 5)) >= .001:
        raise ValueError("Unexpected original stress")
    even = [s["sxx_mean"] for s in source[::2]]
    stress = [(even[t//2] + even[(t+1)//2])/2 for t in range(7)]
    ux = [s["ux_right"] for s in source]
    timeline = json.loads((ROOT / "timeline.json").read_text(encoding="utf-8"))
    movie = ROOT / "E06I.mp4"
    if hashlib.sha256(movie.read_bytes()).hexdigest() != timeline["sha256"]:
        raise ValueError("Recording and timeline differ")
    rows = read(ROOT / "combine.csv")
    expected = [(10+t, t, 1) for t in range(1, 7)] + [(18, 1, 2), (19, 5, 2)]
    if len(rows) != len(expected):
        raise ValueError("Missing checkpoint")
    for row, (chapter, t, count) in zip(rows, expected):
        for key, value in dict(t=t, field=t, curves=count, ux=ux[t],
                               stress=stress[t], half=.5*stress[t]).items():
            if not math.isclose(row[key], value, rel_tol=1.e-12, abs_tol=1.e-14):
                raise ValueError((t, key, row[key], value))
        cue = timeline["rows"][chapter - 1]["end"] - .65
        pixels = subprocess.check_output([
            "ffmpeg", "-v", "error", "-ss", str(cue), "-i", str(movie),
            "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
        ])
        if len(pixels) != 1368 * 804 * 3:
            raise ValueError("Unexpected recording dimensions")
        x, y, w, h = (row[key] for key in ("x", "y", "w", "h"))
        left = round(x + w * ux[t] / max(ux))
        top = round(y + 64)

        def magenta(i, j):
            start = (j * 1368 + i) * 3
            r, g, b = pixels[start:start + 3]
            return r > 110 and r - g > 64 and b - g > 26 and r > b + 14

        line = sum(any(magenta(i, j) for i in range(left-2, left+3))
                   for j in range(top+6, top+round(h)-6))
        if (line > h * .5) != (count == 1):
            raise ValueError(f"Wrong vertical line at {cue}s, {line} rows")

        def marked(value):
            center = round(top + h * (max(stress)-value)/(max(stress)-min(stress)))
            # Ignore the central three columns where the time line is drawn.
            return sum(magenta(left+dx, center+dy) for dx in range(-7, 8)
                       for dy in range(-6, 7) if abs(dx) >= 3) >= 32

        if not marked(stress[t]) or (count == 2 and not marked(stress[t]/2)):
            raise ValueError(f"Missing symbol at {cue}s")
        if t in (1, 5) and marked(stress[6-t]):
            raise ValueError("Stale marker at the same X and a different time")
        print(f"E06I PASS clip {cue:.2f}s, F{t}, U {ux[t]:g} m, "
              f"combined S {stress[t]:g} Pa, {count} marker(s), line {count==1}")


if __name__ == "__main__":
    run()

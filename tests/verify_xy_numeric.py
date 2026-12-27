"""Reconstruct E06L from the paired CSV and check every recorded projection."""
import cmath
import csv
import hashlib
import json
import math
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1] / "docs" / "p0-e06l"


def read(name):
    with (ROOT / name).open(encoding="utf8", newline="") as f:
        return list(csv.DictReader(f))


def run():
    data = {float(r["frequency"]): complex(float(r["U1.real"]), float(r["U1.imag"]))
            for r in read("sweep.csv")}
    if list(data) != list(range(10, 100, 10)):
        raise ValueError("Expected frequency grid 10..90 Hz")
    forms = {
        "Real": lambda z: z.real,
        "Mag": abs,
        "Phase": lambda z: math.degrees(cmath.phase(z)),
        "Imag": lambda z: z.imag,
        "Minus90": lambda z: (z * -1j).real,
        "Angle45": lambda z: (z * cmath.exp(1j * math.pi / 4)).real,
        "Min": lambda z: -abs(z),
        "Max": abs,
        "MaxAbs": abs,
    }
    curves = {key: {x: form(z) for x, z in data.items()}
              for key, form in forms.items()}
    rows = read("numeric.csv")
    if [(r["name"], float(r["frequency"])) for r in rows] != [
        (name, x) for name in forms for x in data
    ]:
        raise ValueError("Missing projection or reordered frequency")
    for row in rows:
        expected = curves[row["name"]][float(row["frequency"])]
        if not math.isclose(float(row["value"]), expected, abs_tol=1.e-11):
            raise ValueError(row)
    print("E06L PASS 81 XY coordinates from paired frequency components")
    meta = json.loads((ROOT / "timeline.json").read_text(encoding="utf8"))
    movie = ROOT / "E06L.mp4"
    if hashlib.sha256(movie.read_bytes()).hexdigest() != meta["sha256"]:
        raise ValueError("Video and chapter table differ")

    def verify(chapter, names):
        cue = meta["rows"][chapter-1]["end"] - .65
        pixels = subprocess.check_output([
            "ffmpeg", "-v", "error", "-ss", str(cue), "-i", str(movie),
            "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
        ])
        if len(pixels) != 1368 * 804 * 3:
            raise ValueError("Unexpected frame size")
        # The options dialog must leave the rotated Y title visible.
        if 3 <= chapter <= 9:
            ink = sum(max(pixels[k:k+3]) < 160
                      for j in range(332, 474) for i in range(299, 320)
                      for k in [(j * 1368 + i) * 3])
            if ink < 55:
                raise ValueError(f"Y title occluded at {cue:.2f}s ({ink} pixels)")
        values = [v for name in names for v in curves[name].values()]
        low, high = min(values), max(values)
        # The tour records the plot area at (401,142), under a 64 px title.
        for name, channel in zip(names, (2, 0)):
            for freq in (20, 40, 60, 70):
                x = round(401 + 715*(freq-10)/80)
                y = round(206 + 394*(high-curves[name][freq])/(high-low))
                hits = 0
                for i in range(x-5, x+6):
                    for j in range(y-5, y+6):
                        offset = (j*1368+i)*3
                        rgb = pixels[offset:offset+3]
                        if rgb[channel] > max(rgb[:channel]+rgb[channel+1:])+35:
                            hits += 1
                if hits < 4:
                    raise ValueError((name, freq, cue, x, y, hits))
        print(f"E06L PASS {cue:.2f}s {', '.join(names)}, 20/40/60/70 Hz")

    for i, key in enumerate(forms, 2):
        verify(i, [key])
    verify(len(meta["rows"])-1, ["Real", "MaxAbs"])


if __name__ == "__main__":
    run()

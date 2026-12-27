"""Independently check E07AB clocks, original archives and recorded XY markers."""
import csv
import hashlib
import json
import math
import subprocess
from pathlib import Path

from verify_linked_fields import read_field, SOURCES

DOCS = Path(__file__).resolve().parents[1] / "docs"
ROOT = DOCS / "p0-e07ab"


def rows(path):
    with path.open(encoding="utf-8") as stream:
        return list(csv.DictReader(stream))


def fields():
    sources = [DOCS / "p0-e05b", ROOT, DOCS / "p0-e07d"]
    data = [read_field(p / "field.e") for p in sources]
    original = DOCS / "p0-e05c"
    times, values = read_field(original / "field.e")
    assert data[1] == ([t * 1000 for t in times], values)
    seconds, millis = rows(original / "history.csv"), rows(ROOT / "history.csv")
    assert len(seconds) == len(millis) == 7
    for a, b in zip(seconds, millis):
        assert float(a.pop("time")) * 1000 == float(b.pop("time")) and a == b
    states = {"initial": [6, 6, 4], "by-frame": [1, 1, 1]}
    for state, t in (("auto", 1), ("end", 6), ("minimum", 1), ("maximum", 5),
                     ("tie", 2.5), ("nearest", 2.75), ("frozen", 5), ("rejoined", 5)):
        frames = [min(range(len(x)), key=lambda i: abs(x[i] / factor - t))
                  for (x, _), factor in zip(data, [1, 1000])]
        if state == "frozen":
            frames[1] = states["nearest"][1]
        states[state] = frames + [1]
    seen = set()
    for r in rows(ROOT / "linked.csv"):
        n = int(r["viewport"]) - 1
        key = r["state"], n
        assert (r["model"], r["job"], r["job_id"]) == SOURCES[str(n+1)][:3]
        assert key not in seen
        seen.add(key)
        frame = int(r["frame"])
        stamps, arrays = data[n]
        assert states[r["state"]][n] == frame and float(r["time"]) == stamps[frame]
        assert r["field"].startswith("disp")
        displacement = arrays["disp_z" if n == 2 else "disp_x"][frame]
        for name, f in (("min", min), ("max", max)):
            assert math.isclose(float(r[name]), f(displacement), rel_tol=1e-6, abs_tol=1e-15)
    assert len(seen) == 3 * len(states)
    print(f"E07AB PASS {len(seen)} field readings, original nodal arrays and history samples")


def trackers():
    traces = rows(ROOT / "tracker.csv")
    checkpoints = [("start", 1), ("millis", 2.75), ("last", 5),
                   ("mixed", 1), ("overlay", 3.25), ("peer", 4.25)]
    assert len(traces) == len(checkpoints)
    seconds = rows(DOCS / "p0-e05b/history.csv")
    millis = rows(ROOT / "history.csv")
    for r, (state, t) in zip(traces, checkpoints):
        mixed = state in ("mixed", "overlay")
        assert state == r["state"] and float(r["seconds"]) == t
        assert r["unit"] == ("s" if mixed else "ms")
        assert float(r["cursor"]) == t * (1 if mixed else 1000)
        i = min(range(len(seconds)), key=lambda k: abs(float(seconds[k]["time"]) - t))
        assert i == int(r["field_frame"])
        assert float(r["stored_ms"]) == float(millis[i]["time"]) == 1000 * i
        assert float(r["stored_s"]) == float(seconds[i]["time"]) == i
    print("E07AB PASS 6 XY clocks, individual and overlay units, original sample times")


def pixels():
    timeline = json.loads((ROOT / "timeline.json").read_text(encoding="utf-8"))
    video = ROOT / "E07AB.mp4"
    assert hashlib.sha256(video.read_bytes()).hexdigest() == timeline["sha256"]
    # Stop just before Done in the field-driven case. The other two hold
    # the cursor through the end of the chapter.
    traces = {r["state"]: r for r in rows(ROOT / "tracker.csv")}
    for state, chapter in (("millis", 15), ("overlay", 18), ("peer", 19)):
        r = traces[state]
        cue = timeline["rows"][chapter-1]["end"] - (1.25 if chapter != 15 else .6)
        rgb = subprocess.check_output(["ffmpeg", "-v", "error", "-ss", str(cue),
                                       "-i", str(video), "-frames:v", "1", "-pix_fmt",
                                       "rgb24", "-f", "rawvideo", "-"])
        assert len(rgb) == 1368 * 804 * 3
        x, y, w, h = [float(r[k]) for k in ("x", "y", "width", "height")]
        y += 64  # caption strip
        def ink(u, v):
            pos = 3 * (v * 1368 + u)
            red, green, blue = rgb[pos:pos+3]
            return red > 110 and red - green > 64 and blue - green > 26 and red > blue + 14

        t = float(r["seconds"])
        column = round(x + w*t/6)
        line = sum(any(ink(u, v) for u in range(column-2, column+3))
                   for v in range(round(y+.15*h), round(y+.65*h)))
        assert line > .18*h, (state, "line", cue, line)
        sources = [ROOT]
        if state == "overlay":
            sources.append(DOCS / "p0-e05b")
        series = [[float(a["ux_right"]) for a in rows(src / "history.csv")]
                  for src in sources]
        lo = min(map(min, series))
        hi = max(map(max, series))
        frame = int(r["field_frame"])
        for values in series:
            u = round(x + w*frame/6)
            v = round(y + h*(hi-values[frame])/(hi-lo))
            count = sum(ink(i, j) for i in range(u-6, u+7) for j in range(v-6, v+7))
            assert count >= 35, (state, "marker", cue, u, v, count)
        print(f"E07AB PASS {state} clip {cue:.2f}s, cursor {t}s, {len(series)} markers at F{frame}")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O for all checks.")
    fields()
    trackers()
    pixels()

"""Recheck E06Q world lengths and projected lengths without the GUI."""
import csv
import math
from pathlib import Path

folder = Path(__file__).resolve().parents[1] / "docs/p0-e06q"
with (folder / "arrows.csv").open() as f:
    rows = list(csv.DictReader(f))
states = ["default", "model", "warp", "zoom", "screen", "unzoom", "uniform",
          "component", "separate", "separate", "shared", "shared"]
assert [r["state"] for r in rows] == states
assert [int(r["view"]) for r in rows] == [0]*9+[1, 0, 1]


def close(a, b):
    assert math.isclose(float(a), b, abs_tol=1e-6), (a, b)


for index, row in enumerate(rows):
    state = row["state"]
    uniform = state == "uniform"
    component = state in {"component", "separate"}
    span = float(row["span"])
    close(row["dscale"], 1 if index < 2 else 3)
    close(row["dx"], 0 if component else .4)
    close(row["dy"], .8)
    close(row["dz"], 0)
    peak = 1 if uniform else .8 if component else math.hypot(.4, .8)
    close(row["peak"], peak)
    assert float(row["spectrum"]) == int(not uniform)
    assert int(row["colors"]) == (8 if index >= 7 else 12)
    if uniform:
        assert 0 < int(row["count"]) < 32
    else:
        assert int(row["count"]) == 32
    basis = span if state in {"screen", "unzoom", "uniform"} else 8
    size = .06 if index in {0, 9} else .09 if state == "shared" else .12
    close(row["scale"], size*basis/peak)
    close(row["world"], size*basis)
    close(row["pixels"], size*basis/span)

assert float(rows[3]["pixels"]) > float(rows[2]["pixels"])
assert float(rows[5]["world"]) > float(rows[4]["world"])
print("E06Q PASS 12 viewport samples, size independent of warp, model/screen zoom, component, density, color intervals and link scope")

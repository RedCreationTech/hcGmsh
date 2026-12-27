"""Independently compare E06R viewport samples to the analytical beam."""
import csv
import math
from collections import defaultdict
from pathlib import Path

samples = defaultdict(list)
with (Path(__file__).resolve().parents[1] / "docs/p0-e06r/shapes.csv").open() as f:
    for row in csv.DictReader(f):
        samples[row["stage"], int(row["view"]), int(row["layer"])].append(row)

expected = {}
for stage in ("original", "priority", "unsynced", "deformed", "superimpose",
              "offset", "primary", "contours", "first", "return", "symbols", "mix", "single",
              "separate", "linked", "restored", "wire"):
    for view in range(2 if stage in ("separate", "linked", "restored", "wire") else 1):
        original = stage in ("original", "priority", "unsynced") or (stage == "separate" and view == 1)
        contour = stage in ("primary", "contours", "first", "return", "mix", "single", "separate", "restored") and not original
        arrows = {"symbols": 72, "mix": 36}.get(stage, 0)
        expected[stage, view, 0] = (not original, 0, 1, contour, arrows)
        if stage in ("superimpose", "offset", "contours", "first", "return", "symbols", "restored", "wire"):
            initial = stage == "superimpose"
            expected[stage, view, 1] = (False, 0 if initial else .001, .3 if initial else 1, contour, arrows)
assert expected.keys() == samples.keys(), expected.keys() ^ samples.keys()
for key, rows in samples.items():
    warp, offset, opacity, contour, arrows = expected[key]
    assert [int(r["node"]) for r in rows] == list(range(36))
    assert sorted(float(r["x"]) for r in rows) == sorted(list(range(9))*4)
    for r in rows:
        assert int(r["frame"]) == int(key[0] != "first") and int(r["arrows"]) == arrows, r
        assert int(r["colors"]) == int(r["legend"]) == int(contour), r
        assert math.isclose(float(r["opacity"]), opacity), r
        for axis in "xyz":
            delta = offset + ((.3 if key[0] == "first" else .6) * float(r["x"]) / 8 if warp and axis == "y" else 0)
            if key[0] == "wire" and key[2]:
                delta = {"x": .1, "y": -.2, "z": .05}[axis]
            assert math.isclose(float(r["d"+axis]), delta, abs_tol=1e-6), r
print(f"E06R PASS {len(samples)*36} node samples, original and deformed geometry, offset, opacity, overlay, priority and link scope")

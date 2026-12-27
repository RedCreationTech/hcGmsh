"""E06AF. Check glyph masks, lookup bounds and label text against E06S's analytical cube."""
from collections import Counter, defaultdict
import csv
from itertools import product
import math
from pathlib import Path

root = Path(__file__).resolve().parents[1] / "docs/p0-e06af"
groups = defaultdict(list)
with (root / "limits.csv").open() as f:
    for row in csv.DictReader(f):
        groups[row["stage"], int(row["view"])].append(row)

stages = ["direct", "band", "scientific", "fixed", "invalid", "cancel", "half",
          "compression", "disp", "engineering", "copy", "independent"]
assert list(groups) == [(stage, view) for stage in stages
                        for view in range(2 if stage in stages[-2:] else 1)]
total = visible = labels = 0
for (stage, view), rows in groups.items():
    tensor = stage in stages[:8]
    frame = 0 if stage == "half" else 1
    auto = stage in ("disp", "direct") or (stage == "independent" and view == 1)
    labelled = not auto and stage != "band"
    low, high = ((-9.6, 4.8) if stage == "direct" else
                 (-9.6, -8) if stage == "compression" else
                 (2, 4) if tensor else (0, .3) if auto else (.15, .25))
    expected = Counter()
    for x, y, z in product(range(3 if tensor else 4), repeat=3):
        if not tensor and all(0 < i < 3 for i in (x, y, z)):
            continue
        a = (frame + 1) * (1 + .1*x)
        values = [2*a, -4*a, a]*2 if tensor else [.1*x]
        for val in values:
            expected[x, y, z, round(val, 5)] += 1
    for r in rows:
        assert int(r["frame"]) == frame
        for col, bound in zip(("low", "high"), (low, high)):
            assert math.isclose(float(r[col]), bound, abs_tol=1.e-6), (stage, r)
        x, y, z = (float(r[k]) for k in "xyz")
        y -= .05*(1+frame)*x
        indices = [round(u - .5*tensor) for u in (x, y, z)]
        assert all(abs(u - i - .5*tensor) < 1.e-5 for u, i in zip((x, y, z), indices))
        val = round(float(r["value"]), 5)
        key = (*indices, val)
        assert expected[key] > 0, (stage, key)
        expected[key] -= 1
        show = (val != 0 and (auto or low < val <= high or
                             (stage == "compression" and val == low)))
        assert bool(int(r["shown"])) == show, (stage, r)
        label = ""
        if show and labelled:
            label = (f"{val:.2e}" if stage == "scientific" else
                     f"{val:.1f}" if tensor else f"{1000*val:.2f}e-3")
        assert r["label"] == label, (stage, r, label)
        assert (int(r["pixels"]) > 0) == labelled
        total += 1
        visible += show
        labels += bool(label)
    assert not +expected, (stage, expected)
print(f"E06AF PASS {len(groups)} viewport states, {total} glyphs, "
      f"{visible} visible, {labels} formatted labels, masks, LUT and text layer")

"""Check every rendered point of the E06M beam against its analytic response."""
from collections import Counter
import csv
import math
from pathlib import Path
import sys

base = Path(__file__).resolve().parents[1] / "docs" / "p0-e06m"
path = Path(sys.argv[1]) if len(sys.argv) > 1 else base / "harmonic.csv"
states = [("real", 0), ("magnitude", 0)]
states += [("half", angle) for angle in range(0, 181, 30)]
states += [("restored", 0)]
states += [("full", angle) for angle in range(-180, 181, 90)]
states += [("done", 0)]
with path.open(encoding="utf-8") as f:
    rows = list(csv.DictReader(f))
assert len(rows) == 36 * len(states)
for index, (state, angle) in enumerate(states):
    step = rows[36 * index:36 * (index + 1)]
    assert Counter(float(row["x"]) for row in step) == Counter({x: 4 for x in range(9)})
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    scalar, dy, dz, pressure = 3*c - 4*s, .6*c, -.8*s, 5*c + 12*s
    if state in ("magnitude", "restored", "done"):
        scalar, dy, dz, pressure = 5, .6, .8, 13
    for row in step:
        assert (row["state"], float(row["angle"]), int(row["frame"])) == (state, angle, 1)
        t = float(row["x"]) / 8
        expected = dict(S=scalar*t, dy=dy*t, dz=dz*t, T=293,
                        P_min=min(pressure, pressure/8), P_max=max(pressure, pressure/8))
        for key, value in expected.items():
            assert math.isclose(float(row[key]), value, abs_tol=2e-6), (state, angle, key, value, row)
print(f"E06M PASS {len(states)} states, {len(rows)} rendered points, S, warped Y/Z, T, P ranges, fixed solver frame 1")

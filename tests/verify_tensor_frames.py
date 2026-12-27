"""E06U. Analytical checks for the mock ODB, surface contours and actual glyphs."""
import csv
from collections import defaultdict
import json
import math
from pathlib import Path
import re
import subprocess

folder = Path(__file__).resolve().parents[1] / "docs/p0-e06u"
fixture = json.loads((folder / "axes.odb.mock.json").read_text())
angles = fixture["tensor_angles"]
raw = subprocess.check_output(["ncdump", "-p", "9,17", folder / "odb.e"], text=True).split("data:")[-1]
names = re.findall(r'"([^"]+)"', re.search(r"name_elem_var\s*=([^;]+);", raw)[1])


def close(a, b):
    assert math.isclose(float(a), b, rel_tol=2e-6, abs_tol=2e-6), (a, b)


def column(key, instance):
    index = names.index(key) + 1
    values = re.search(r"\bvals_elem_var%deb%d\s*=\s*([^;]+);" % (index, instance+1), raw)
    seq = [float(v) for v in values[1].split(",")]
    assert len(seq) == 6
    return seq


# The cached file must preserve original components throughout UI operations.
assert len(angles) == 6
for instance in (0, 1):
    for t, pair in enumerate(angles):
        a = math.radians(pair[instance])
        c, s = math.cos(a), math.sin(a)
        scale = (t+1)*(instance+1)
        for kind, field in (("E", "E"), ("T", "S")):
            for row, expected in (("a", (c, s, 0)), ("b", (-s, c, 0))):
                if t == 1 and instance == 1:
                    expected = (expected[2], expected[0], expected[1])
                for axis, value in zip("XYZ", expected):
                    close(column(f"__gmp_{kind}{row}.{field}{axis}", instance)[t], value)
        for key, value in zip(("11", "22", "33", "12", "13", "23"), (2, -4, 1, 4, 0, 0)):
            close(column("E"+key, instance)[t], scale*(2 if key == "12" else 1)*value)
            close(column("S"+key+".real", instance)[t], scale*value)
            close(column("S"+key+".imag", instance)[t], -.5*scale*value)

groups = defaultdict(list)
with (folder / "bases.csv").open() as f:
    for r in csv.DictReader(f):
        instance = int(float(r["x"]) > 2.2)
        groups[r["stage"], instance].append(r)
stages = ("principal", "local", "global", "reject", "plate", "cancel",
          "rotatedPrincipal", "stress", "imag", "reset", "next", "broken")
assert set(groups) == {(stage, i) for stage in stages for i in (0, 1)}
for (stage, i), rows in groups.items():
    t = int(stage in ("next", "broken"))
    local = math.radians(angles[t][i])
    target = local
    if stage in ("global", "reject"):
        target = 0
    elif stage in ("plate", "cancel", "rotatedPrincipal", "stress", "imag"):
        target = math.radians(fixture["reference_angle"])
    # Closed form for [[2,4],[4,-4]] after rotating by local-target.
    delta = 2*(local-target)
    c, s = math.cos(delta), math.sin(delta)
    xx, yy, xy = -1+3*c-4*s, -1-3*c+4*s, 3*s+4*c
    scale = (i+1)*(t+1)
    stress = -.5 if stage in ("imag", "reset", "next", "broken") else 1.
    theta = target
    expected = (xx, yy, 1.)
    if stage in ("principal", "rotatedPrincipal", "stress"):
        theta = local + math.atan2(1, 2)
        expected = (4., 1., -6.)
    elif stress < 0:
        expected = (stress*xx,)
    assert len(rows) == len(expected)*2
    c, s = math.cos(theta), math.sin(theta)
    axes = ((c, s, 0.), (-s, c, 0.), (0., 0., 1.))
    if stage in ("principal", "rotatedPrincipal", "stress"):
        axes = axes[0], axes[2], axes[1]
    if t == 1 and i == 1:
        axes = tuple((z, x, y) for x, y, z in axes)
    for k, value in enumerate(expected):
        directions = []
        for r in rows[2*k:2*k+2]:
            assert int(r["frame"]) == t
            for key, ref in zip("xyz", (1+2.3*i, .5, .5)):
                close(r[key], ref)
            for key, ref in zip(("E11", "E22", "E12", "S11", "S12"),
                                (xx, yy, 2*xy, stress*xx, stress*xy)):
                close(r[key], scale*ref)
            close(r["value"], value*scale)
            vector = [float(r["n"+j]) for j in "xyz"]
            sign = math.copysign(1., sum(x*y for x, y in zip(axes[k], vector)))
            for x, y in zip(axes[k], vector):
                close(x, sign*y)
            directions.append(sign)
        assert sum(directions) == 0
print(f"E06U PASS 6 raw frames, 2 instances, {len(stages)} states, "
      f"{sum(map(len, groups.values()))//2} arrow pairs, local/global/datum, engineering shear and complex stress")

"""Check the E06V mock nodal fields, renderer input and symbol mapper independently."""
import csv
from collections import defaultdict
import json
import math
from pathlib import Path
import re
import subprocess

folder = Path(__file__).resolve().parents[1] / "docs/p0-e06v"
spec = json.loads((folder / "vectors.odb.mock.json").read_text())
assert spec["reference_angle"] == 45 and sum(map(len, spec["steps"].values())) == 6
raw = subprocess.check_output(["ncdump", "-p", "9,17", folder / "odb.e"], text=True).split("data:")[-1]
names = re.findall(r'"([^"]+)"', re.search(r"name_nod_var\s*=([^;]+);", raw)[1])
u, real, imag = (.05, -.025, .04), (3., 4., -2.), (2., -1., 5.)


def close(a, b):
    assert math.isclose(float(a), b, rel_tol=2e-6, abs_tol=2e-6), (a, b)


for prefix, vector in (("U", u), ("RF.real", real), ("RF.imag", imag)):
    for axis, val in zip("XYZ", vector):
        i = names.index(prefix + axis) + 1
        seq = re.search(r"\bvals_nod_var%d\s*=([^;]+);" % i, raw)[1].split(",")
        assert len(seq) == 96
        for n, sample in enumerate(seq):
            close(sample, val * (1 + n // 16) * (1 + (n % 16) // 8))

x, y, z = (1, 0, 0), (0, 1, 0), (0, 0, 1)
c = math.sqrt(.5)
tilted = ((c, c, 0), z, (c, -c, 0))
axes = {"initial": (x, y, z), "default": (x, y, z),
        "typed": (y, z, x), "resultant": (y, z, x),
        "plate": ((c, c, 0), (-c, c, 0), z)}
stages = ("initial", "typed", "resultant", "plate", "picked", "cancel",
          "reaction", "phase90", "zero", "half", "next", "default")
seen = defaultdict(set)
with (folder / "vectors.csv").open() as f:
    rows = list(csv.DictReader(f))
assert len(rows) == 16 * len(stages)
for r in rows:
    stage = r["stage"]
    frame = int(stage in ("next", "default"))
    assert int(r["frame"]) == frame
    pos = [float(r[k]) for k in "xyz"]
    seen[stage].add(tuple(round(v, 4) for v in pos))
    a = (frame + 1) * (1 + int(pos[0] > 2.2)) * {"zero": 0, "half": .5}.get(stage, 1)
    basis = axes.get(stage, tilted)
    force = tuple(-v for v in imag) if stage == "phase90" else real
    component = int(stage in ("picked", "cancel"))
    field = force if stage in stages[6:] else u
    value = a * sum(t*b for t, b in zip(field, basis[component]))
    if stage == "resultant":
        value = a * math.hypot(*u)
    close(r["value"], value)
    for j, key in enumerate("xyz"):
        close(r["w"+key], pos[j] + 4*a*u[j])
        close(r["u"+key], a * sum(t*b for t, b in zip(u, basis[j])))
        close(r["f"+key], a * sum(t*b for t, b in zip(force, basis[j])))
        close(r["n"+key], a*u[j] if stage == "resultant" else value*basis[component][j])
nodes = {(i, j, k) for i in (0, 2, 2.3, 4.3) for j in (0, 1) for k in (0, 1)}
assert set(seen) == set(stages) and all(points == nodes for points in seen.values())
print(f"E06V PASS 6 frames, 2 instances, {len(seen)} stages, {len(rows)} world vectors and anchors")

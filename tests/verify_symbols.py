"""Compare the actual glyph inputs with the two complex fields in the fixture."""
import collections
import csv
import math
from pathlib import Path
import re
import subprocess

folder = Path(__file__).resolve().parents[1] / "docs/p0-e06p"
data = subprocess.check_output(["ncdump", "-p", "9,17", folder / "symbols.e"], text=True).split("data:")[-1]


def values(key):
    return [float(x) for x in re.search(r"\b" + key + r"\s*=([^;]+);", data)[1].split(",")]


names = re.findall(r'"([^"]+)"', re.search(r"name_nod_var\s*=([^;]+);", data)[1])
xs = values("coordx")
assert len(xs) == 36
fields = {name: values("vals_nod_var" + str(i))[36:] for i, name in enumerate(names, 1)}
phases = {f"phase{i}": i for i in range(0, 181, 30)}
states = ["initial", *phases, "component", "independent", "linked", "zero", "half", "one", "switched"]
groups = collections.defaultdict(list)
with (folder / "symbols.csv").open() as handle:
    for row in csv.DictReader(handle):
        groups[row["state"], int(row["view"])].append(row)
assert set(groups) == {(s, v) for s in states for v in (0, 1)}
for (state, view), rows in groups.items():
    assert sorted(float(r["x"]) for r in rows) == sorted(xs)
    angle = phases.get(state, 90 if state == "component" or (state == "independent" and view == 1) else 0)
    factor = {"zero": 0, "half": .5}.get(state, 1)
    deformed = view == 0 or state in ("linked", "zero", "half", "one", "switched")
    only_z = state == "component" or (state == "independent" and view == 0)
    for row in rows:
        assert int(row["raw"]) == 1
        # All four nodes in each cross section have identical vector fields.
        node = xs.index(float(row["x"]))
        theta = math.radians(angle)

        def project(name):
            return [factor * (fields[name + ".real" + a][node] * math.cos(theta)
                              - fields[name + ".imag" + a][node] * math.sin(theta)) for a in "XYZ"]

        delta = project("disp") if deformed else [0.] * 3
        flux = project("Flux")
        if only_z:
            flux[:2] = [0., 0.]
        expected = delta + flux + [flux[2] if only_z else math.hypot(*flux)]
        for key, value in zip(["dx", "dy", "dz", "vx", "vy", "vz", "value"], expected):
            assert math.isclose(float(row[key]), value, abs_tol=2e-6), (state, view, node, key, row[key], value)
print(f"E06P PASS {len(states)} states, two viewports, {len(groups)*36} arrow origins, directions and color values")

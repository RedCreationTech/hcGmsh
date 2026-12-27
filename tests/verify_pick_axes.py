"""Verify the E06AC viewport selection against the original Exodus nodal fields."""
import csv
import math
import re
import subprocess
from collections import defaultdict
from pathlib import Path

root = Path(__file__).resolve().parents[1] / "docs/p0-e06ac"
data = subprocess.check_output(["ncdump", "-p", "9,17", root / "odb.e"], text=True).split("data:")[-1]


def column(key):
    return list(map(float, re.search(r"\b" + key + r"\s*=([^;]+);", data)[1].split(",")))


names = re.findall(r'"([^"]+)"', re.search(r"name_nod_var\s*=([^;]+);", data)[1])
fields = {key: column("vals_nod_var%d" % (i+1)) for i, key in enumerate(names)}
mesh = list(zip(*(column("coord"+k) for k in "xyz")))
assert len(set(mesh)) == 16


def check(a, b):
    assert math.isclose(float(a), b, abs_tol=4e-6, rel_tol=4e-6), (tag, xyz, a, b)


def compare(seq, expected):
    assert len(seq) == len(expected)
    for a, b in zip(seq, expected):
        check(a, b)


seen = defaultdict(set)
with (root / "vectors.csv").open() as stream:
    for row in csv.DictReader(stream):
        tag = row["stage"]
        assert int(row["frame"]) == 0
        xyz = tuple(float(row[k]) for k in "xyz")
        i = min(range(len(mesh)), key=lambda j: math.dist(xyz, mesh[j]))
        assert math.dist(xyz, mesh[i]) < 1e-6 and i not in seen[tag]
        seen[tag].add(i)
        u = tuple(fields["U"+k][i] for k in "XYZ")
        rf = tuple(fields["RF.real"+k][i] for k in "XYZ")
        compare([row["u"+k] for k in "xyz"], u)
        compare([row["f"+k] for k in "xyz"], rf)
        compare([row["w"+k] for k in "xyz"], [x+4*d for x, d in zip(xyz, u)])
        value, direction = u[0], (1, 0, 0)
        if tag in {"tube", "retained"}:
            # Tube is parallel to global X. Use true displacement for the radial difference.
            y, z = xyz[1]+.5, xyz[2]-.25
            r = math.hypot(y+u[1], z+u[2])
            value = r-math.hypot(y, z)
            direction = (0, (y+u[1])/r, (z+u[2])/r)
        check(row["value"], value)
        compare([row["n"+k] for k in "xyz"], [value*d for d in direction])

assert list(seen) == ["raw", "cancel", "pending", "tube", "retained"]
assert all(len(nodes) == 16 for nodes in seen.values())
print("E06AC PASS 80 node samples, pending and canceled picks, radial change, arrows, warp and RF")

"""Reconstruct the two input orientations and compare with E06AE render data."""
import csv
import math
from pathlib import Path
import re
import subprocess
from collections import defaultdict


root = Path(__file__).resolve().parents[1] / "docs/p0-e06ae"


def read_mesh(path):
    data = subprocess.check_output(["ncdump", "-p", "9,17", path], text=True).split("data:")[-1]

    def column(key):
        return list(map(float, re.search(r"\b" + key + r"\s*=([^;]+);", data)[1].split(",")))

    names = re.findall(r'"([^"]+)"', re.search(r"name_nod_var\s*=([^;]+);", data)[1])
    points = list(zip(*(column("coord"+k) for k in "xyz")))
    fields = {key: column("vals_nod_var%d" % (i+1)) for i, key in enumerate(names)}
    assert len(set(points)) == 16 and all(len(col) == 96 for col in fields.values())
    return points, fields


def basis(x, y, z, stage):
    # Use the original mesh, not the converter's saved directions.
    global_axes = [(1,0,0), (0,1,0), (0,0,1)]
    if stage in ("global", "cycle", "missing", "unsupported"):
        return global_axes
    east = x > 2.2
    if z:
        if y:
            return global_axes if east else [(0,0,1), (1,0,0), (0,1,0)]
        quarter = [(0,1,0), (-1,0,0), (0,0,1)]
        if stage == "edited":
            return quarter if east else global_axes
        return [(-1,0,0), (0,-1,0), (0,0,1)] if east else quarter
    if y and not east:
        return global_axes
    theta = math.atan2(y+.5, x-1)
    phi = math.atan2(1, math.hypot(y+.5, x-1)) if east and not y else 0
    c, s, a, b = math.cos(theta), math.sin(theta), math.cos(phi), math.sin(phi)
    return [(a*c,a*s,b), (-s,c,0), (-b*c,-b*s,a)]


def check(value, expected):
    assert math.isclose(float(value), expected, abs_tol=4e-6, rel_tol=4e-6), (stage, p, value, expected)


points, original = read_mesh(root / "odb.e")
other, edited = read_mesh(root / "edited.e")
assert points == other and original.keys() == edited.keys()
changed = {j % 16 for k in original for j, (a,b) in enumerate(zip(original[k], edited[k])) if a != b}
assert {points[i] for i in changed} == {v for v in points if v[1] == 0 and v[2] == 1}
assert all(edited[k] == original[k] for k in original if not k.startswith("__gmp_N"))
expected = {"global": 0, "split": 0, "same": 0, "edited": 1,
            "cycle": 2, "missing": 3, "unsupported": 4, "restored": 0}
seen = defaultdict(set)
with (root / "fields.csv").open() as stream:
    for row in csv.DictReader(stream):
        stage = row["stage"]
        assert int(row["snapshot"]) == expected[stage]
        p = tuple(float(row[k]) for k in "xyz")
        i = min(range(16), key=lambda j: math.dist(points[j], p))
        assert math.dist(points[i], p) < 1.e-6 and i not in seen[stage]
        seen[stage].add(i)
        target = basis(*points[i], stage)
        for key, name in (("U", "u"), ("RF.real", "rf")):
            vector = [original[key+k][16+i] for k in "XYZ"]
            for j, axis in enumerate(target, 1):
                check(row[name+str(j)], sum(a*b for a,b in zip(axis, vector)))
        # The stored NT axes are +Y, -X, +Z.
        x, y, z = target[0]
        direction = (y,-x,z)
        check(row["nt11"], sum(direction[j]*direction[k] *
                               original["NT%d%d" % (1+min(j,k),1+max(j,k))][16+i]
                               for j in range(3) for k in range(3)))
assert list(seen) == list(expected) and all(len(ids)==16 for ids in seen.values())
print("E06AE PASS 128 node records, 8 states, 4 changed nodes, U/RF/NT11, cache reuse and recovery")

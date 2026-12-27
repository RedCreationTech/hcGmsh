"""E06W: use planar complex arithmetic to check 3D triads and renderer samples."""
import cmath
import csv
import json
import math
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[1] / "docs/p0-e06w"
degrees = json.loads((root / "motion.odb.mock.json").read_text())["rotation_degrees"]
assert degrees == [0, 15, 30, -15, None, 10]
stages = {"three0": 0, "three1": 1, "unit": 1, "reference": 1, "referenceNext": 2,
          "three2": 2, "three3": 3, "degenerate": 4, "recovered": 5, "circle0": 0,
          "circle1": 1, "single0": 0, "single1": 1, "single2": 2, "flat": 2, "default": 1}


def check(actual, expected):
    assert math.isclose(float(actual), expected, abs_tol=2e-6, rel_tol=2e-6), (stage, actual, expected)


def angle(i, east):
    return math.radians(degrees[i] or 0) * (-1 if east else 1)


def displacement(i, p, east):
    if degrees[i] is None and not east:
        return p.imag*(1-1j) + i*(.03-.02j)
    return (cmath.exp(1j*angle(i, east))-1)*p + i*(.03-.02j)


def force(east):
    return (-1+2j, 1) if east else (3+4j, -2)


def column(name):
    index = names.index(name)+1
    return list(map(float, re.search(r"\bvals_nod_var%d\s*=([^;]+);" % index, raw)[1].split(",")))


stage = "odb"
raw = subprocess.check_output(["ncdump", "-p", "9,17", root / "odb.e"], text=True).split("data:")[-1]
names = re.findall(r'"([^"]+)"', re.search(r"name_nod_var\s*=([^;]+);", raw)[1])
fields = [column(k + axis) for k in ("U", "UR", "RF") for axis in "XYZ"]
assert all(len(field) == 96 for field in fields)
for n, vals in enumerate(zip(*fields)):
    i, node = divmod(n, 16)
    east = node >= 8
    u = displacement(i, (0, 2, 2+1j, 1j)[node % 4], east)
    f, z = force(east)
    for a, b in zip(vals, (u.real, u.imag, .01*i, 0, 0, angle(i, east), f.real, f.imag, z)):
        check(a, b)

scales, turns = {}, {}
with (root / "triads.csv").open() as f:
    for row in csv.DictReader(f):
        stage = row["stage"]
        assert stage not in turns
        i = stages[stage]
        check(row["frame"], i)
        scale = 4 if stage in ("three0", "three1") else 2 if stage in list(stages)[10:] else 1
        check(row["scale"], scale)
        scales[stage] = k = 0 if stage == "flat" else scale
        single = stage.startswith("single") or stage == "flat"
        circle = stage.startswith("circle")
        a = angle(i, single)
        rotation = cmath.exp(1j*a)
        offset = (-2-1j)/math.sqrt(5) if circle else 1
        turns[stage] = 1 if stage.startswith("reference") or stage in ("default", "degenerate") else offset*rotation
        if stage in ("default", "degenerate"):
            check(row["visible"], 0)
            continue
        check(row["visible"], 1)
        # Displayed plane undergoes a similarity transform, including its circumcenter.
        stretch = 1+k*(rotation-1)
        center = k*i*(.03-.02j) + (2.3 if single else (1+.5j)*stretch if circle else 0)
        axis = cmath.exp(1j*a*k) if single else offset*stretch/abs(stretch)
        for key, expected in zip(("x", "y", "z", "xx", "xy", "xz", "yx", "yy", "yz", "zx", "zy", "zz"),
                                 (center.real, center.imag, 1+k*i*.01, axis.real, axis.imag, 0,
                                  -axis.imag, axis.real, 0, 0, 0, 1)):
            check(row[key], expected)
assert turns.keys() == stages.keys()

seen = {s: set() for s in stages}
with (root / "motion.csv").open() as f:
    rows = list(csv.DictReader(f))
assert len(rows) == len(stages)*16
for row in rows:
    stage = row["stage"]
    i, k, b = stages[stage], scales[stage], turns[stage]
    check(row["frame"], i)
    x, y, z = (round(float(row[key]), 5) for key in "xyz")
    seen[stage].add((x, y, z))
    east = x > 2.1
    u = displacement(i, complex(x-2.3*east, y), east)
    p = complex(x, y)+k*u
    f, fz = force(east)
    u, f = u/b, f/b
    arrow = b*f.real
    for key, expected in zip(("wx", "wy", "wz", "ux", "uy", "uz", "fx", "fy", "fz", "nx", "ny", "nz", "value"),
                             (p.real, p.imag, z+.01*i*k, u.real, u.imag, .01*i, f.real, f.imag, fz,
                              arrow.real, arrow.imag, 0, f.real)):
        check(row[key], expected)
nodes = {(x, y, z) for x in (0, 2, 2.3, 4.3) for y in (0, 1) for z in (0, 1)}
assert all(v == nodes for v in seen.values())
print(f"E06W PASS 2 instances, 6 frames, {len(turns)} triad states, {len(rows)} node and glyph samples")

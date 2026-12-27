"""Recompute E06AA angle differences from the source Exodus vectors, using complex ratios."""
import cmath
import csv
import math
import re
import subprocess
from collections import defaultdict
from pathlib import Path

root = Path(__file__).resolve().parents[1] / "docs/p0-e06aa"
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


def angular(p, seam):
    x, y, z = p
    return (complex(x-2.15, y+.01), z) if seam else (complex(y+.5, z-.25), x-1)


def readings(file, stages):
    seen = defaultdict(set)
    with (root / file).open() as stream:
        for row in csv.DictReader(stream):
            stage = row["stage"]
            if file == "vectors.csv" and stage == "sphere":
                stage = "sphereGlyph"
            frame = int(row["frame"])
            assert frame == int(stage in {"next", "coord1", "coord2", "coord3", "reaction", "sphereGlyph", "reset"})
            p = tuple(float(row[k]) for k in "xyz")
            i = min(range(len(mesh)), key=lambda j: math.dist(p, mesh[j]))
            assert math.dist(p, mesh[i]) < 1e-6 and i not in seen[stage]
            seen[stage].add(i)

            def vec(name):
                return tuple(fields[name+k][16*frame+i] for k in "XYZ")

            yield stage, p, vec("U"), vec("COORD"), vec("RF.real"), row
    assert list(seen) == stages and all(len(nodes) == 16 for nodes in seen.values())


def relative(p, q, seam=False):
    a, h = angular(p, seam)
    b, k = angular(q, seam)
    return abs(b)-abs(a), cmath.phase(b/a), k-h


def sphere(p):
    a, h = angular(p, False)
    return math.hypot(abs(a), h), cmath.phase(a), cmath.phase(complex(abs(a), h))


bounds = defaultdict(list)
cuts = 0
labels = ["seam", "magnitude", "tube1", "tube2", "tube3", "sphere", "next",
          "coord1", "coord2", "coord3", "reaction"]
for tag, xyz, u, coords, rf, row in readings("contours.csv", labels):
    q = tuple(x+d for x, d in zip(xyz, u))
    compare(coords, q)
    if tag == "seam":
        expected = relative(xyz, q, True)[1]
        if abs(cmath.phase(angular(q, True)[0])-cmath.phase(angular(xyz, True)[0])) > math.pi:
            cuts += 1
            assert abs(float(row["value"])) < math.pi
    elif tag == "magnitude":
        expected = math.hypot(*u)
    elif tag.startswith("tube"):
        expected = relative(xyz, q)[int(tag[-1])-1]
    elif tag.startswith("coord"):
        expected = sphere(coords)[int(tag[-1])-1]
    elif tag == "reaction":
        expected = rf[0]
    else:
        expected = sphere(q)[2]-sphere(xyz)[2]
    check(row["value"], expected)
    bounds[tag].append((expected, float(row["low"]), float(row["high"])))
assert cuts == 4
for tag, rows in bounds.items():
    values = [x for x, _, _ in rows]
    for _, lo, hi in rows:
        if max(values)-min(values) > 1e-6:
            compare([lo, hi], [min(values), max(values)])

states = ["raw", "tangent", "seam", "reject", "cancel", "sphereGlyph", "reset"]
for tag, xyz, u, coords, rf, row in readings("vectors.csv", states):
    q = tuple(x+d for x, d in zip(xyz, u))
    compare([row["w"+k] for k in "xyz"], [x+4*d for x, d in zip(xyz, u)])
    if tag in {"raw", "reset"}:
        direction = (1, 0, 0) if tag == "raw" else (0, 0, 1)
        value = u[0] if tag == "raw" else u[2]
    elif tag == "sphereGlyph":
        _, theta, phi = sphere(q)
        direction = (math.cos(phi), -math.sin(phi)*math.cos(theta), -math.sin(phi)*math.sin(theta))
        value = phi-sphere(xyz)[2]
    else:
        a = angular(q, True)[0]
        c, s = a.real/abs(a), a.imag/abs(a)
        direction = (-s, c, 0)
        value = relative(xyz, q, True)[1]
        if tag == "tangent":
            def rotate(p):
                x, y, z = p
                return c*x+s*y, -s*x+c*y, z
            u, rf = rotate(u), rotate(rf)
            value = u[1]
    compare([row["u"+k] for k in "xyz"], u)
    compare([row["f"+k] for k in "xyz"], rf)
    compare([row["n"+k] for k in "xyz"], [value*d for d in direction])
    check(row["value"], value)
print("E06AA PASS 176 contour and 112 symbol samples, 4 crossings, physical warp, RF and magnitude")

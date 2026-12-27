"""Independently invert each prescribed Z/X rotation, then check the rendered E06AB samples."""
from collections import defaultdict
import cmath
import csv
import json
import math
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[1] / "docs/p0-e06ab"
angles = json.loads((root / "rigid.odb.mock.json").read_text())["rotation_degrees"]
assert angles == [0, 15, 0, -15, None, 10]
raw = subprocess.check_output(["ncdump", "-p", "9,17", root / "odb.e"], text=True).split("data:")[-1]


def column(key):
    return list(map(float, re.search(r"\b"+key+r"\s*=([^;]+);", raw)[1].split(",")))


names = re.findall(r'"([^"]+)"', re.search(r"name_nod_var\s*=([^;]+);", raw)[1])
fields = {name: column("vals_nod_var%d" % (i+1)) for i, name in enumerate(names)}
mesh = list(zip(*(column("coord"+k) for k in "xyz")))
assert len(set(mesh)) == 16
stages = dict(original=1, off=1, primary=1, both=1, cancel=1, unit=1, zero=1, half=1, translation=2,
              strain=3, degenerate=4, recovered=5, circle=1, single=1, reset=1, default=1)
unit = [(1., 0., 0.), (0., 1., 0.), (0., 0., 1.)]


def check(a, b):
    assert len(a) == len(b)
    assert all(math.isclose(float(x), y, rel_tol=3e-6, abs_tol=3e-6) for x, y in zip(a, b)), (stage, a, b)


def add(a, b, scale=1.):
    return tuple(x+y*scale for x, y in zip(a, b))


def turn(v, t, about_x=False):
    x, y, z = v
    pair = complex(y, z) if about_x else complex(x, y)
    p = pair*cmath.exp(1j*t)
    return (x, p.real, p.imag) if about_x else (p.real, p.imag, z)


def read(row, prefix):
    return tuple(float(row[prefix+k]) for k in "xyz")


def field(name):
    return tuple(fields[name+k][16*frame+node] for k in "XYZ")


triads = {}
with (root / "triads.csv").open() as stream:
    for row in csv.DictReader(stream):
        stage = row["stage"]
        assert stage not in triads
        triads[stage] = row
assert list(triads) == list(stages)
seen = defaultdict(set)
stretched = []
with (root / "vectors.csv").open() as stream:
    for row in csv.DictReader(stream):
        stage = row["stage"]
        frame = stages[stage]
        triad = triads[stage]
        assert int(row["frame"]) == int(triad["frame"]) == frame
        x_axis = frame == 5
        scale = 4 if stage in ("original", "off", "primary", "both", "cancel") else 1
        assert float(triad["scale"]) == scale
        p = read(row, "")
        node = min(range(16), key=lambda i: math.dist(mesh[i], p))
        assert node not in seen[stage]
        seen[stage].add(node)
        p = mesh[node]
        check(read(row, ""), p)
        u, f = field("U"), field("RF")
        q = add(p, u)
        check(field("COORD"), q)
        single = stage in ("single", "reset")
        raw_axes = stage in ("original", "degenerate", "default")
        rigid = not raw_axes and stage not in ("off", "reset")
        corrected = rigid and stage != "primary"
        t = math.radians(angles[frame] or 0) * (-1 if single else 1)
        a = math.atan2(-1, -2) if stage == "circle" else 0.
        # Both specimens have the same prescribed translation. The east
        # specimen rotates around x=2.3 in the opposite direction.
        shift = (.03*frame, -.02*frame, .01*frame)
        pivot = (2.3 if single else 0., 0., 0.)
        residual = add(turn(add(q, add(pivot, shift), -1), -t, x_axis), add(pivot, p, -1))
        if stage == "translation" or (corrected and not single and node < 8 and stage != "strain"):
            check(residual, (0., 0., 0.))
        if stage == "strain" and node < 8:
            expected = .08 if p[:2] == (2., 1.) else 0.
            check(residual, (expected, 0., 0.))
            if expected:
                stretched.append(node)
        factor = {"zero": 0., "half": .5}.get(stage, 1.)
        delta = residual if corrected else u
        check(read(row, "w"), add(p, delta, scale*factor))
        actual = 0. if raw_axes else t
        local = turn(residual, -a) if rigid else turn(u, -actual, x_axis)
        local = tuple(factor*d for d in local)
        check(read(row, "u"), local)
        check(read(row, "f"), turn(turn(f, -actual, x_axis), -a))
        component = 1 if stage in ("recovered", "circle", "single", "reset", "default") else 0
        value = local[component]
        check([row["value"]], [value])
        direction = turn(turn(unit[component], a), 0. if corrected else actual, x_axis)
        check(read(row, "n"), tuple(value*d for d in direction))
        visible = stage not in ("default", "degenerate")
        assert int(triad["visible"]) == int(visible)
        if visible:
            anchor = (1., .5, 1.) if stage == "circle" else (pivot[0], 0., 1.)
            check(read(triad, ""), anchor if corrected else add(anchor, shift, scale))
            # Three picked nodes use scaled displacements. UR uses the
            # rotation angle at the picked node.
            angle = 0 if corrected else cmath.phase(1+scale*(cmath.exp(1j*t)-1))
            for k, axis in enumerate(unit):
                check(read(triad, "xyz"[k]), turn(turn(axis, a), angle, x_axis))
assert list(seen) == list(stages) and all(len(s) == 16 for s in seen.values())
assert len(stretched) == 2

# E is specified in the instance axes. Mohr's circle gives the three
# direct components and engineering shear in the west instance frame.
centers = defaultdict(list)
with (root / "centers.csv").open() as stream:
    for row in csv.DictReader(stream):
        assert row["stage"] == "strain" and int(row["frame"]) == 3
        centers[int(float(row["x"]) > 2.2)].append(row)
stage = "centers"
for side in (0, 1):
    rows = centers[side]
    assert len(rows) == 6
    k = 4*(1+side)
    theta = math.radians(-30*side)
    mean = -k
    dev = k*(3*math.cos(2*theta)+4*math.sin(2*theta))
    shear = k*(4*math.cos(2*theta)-3*math.sin(2*theta))
    direct = (mean+dev, mean-dev, k)
    # Average the eight independently restored vertices at the center.
    corners = []
    frame = 3
    for node in range(8*side, 8*side+8):
        corners.append(turn(add(field("COORD"), (.09, -.06, .03), -1), math.radians(15)))
    center = tuple(sum(x)/len(corners) for x in zip(*corners))
    for i, r in enumerate(rows):
        check(read(r, ""), center)
        check(read(r, "n"), [(-1 if i%2 else 1)*v for v in unit[i//2]])
        check([r["value"], r["E11"], r["E22"], r["E12"], r["S11"], r["S12"]],
              [direct[i//2], direct[0], direct[1], 2*shear, direct[0], shear])
print("E06AB PASS 16 triads, 256 nodal vectors and glyphs, 12 tensor glyphs, 2 local extensions, 6 frames, UR and fallback")

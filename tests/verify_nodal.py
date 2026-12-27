"""Check E06AD fixed nodal transforms and unchanged element directions against Exodus."""
import csv
from collections import defaultdict
import json
import math
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[1] / "docs/p0-e06ad"
fixture = json.loads((root / "nodal.odb.mock.json").read_text())
data = subprocess.check_output(["ncdump", "-p", "9,17", root / "odb.e"], text=True).split("data:")[-1]
names = re.findall(r'"([^"]+)"', re.search(r"name_nod_var\s*=([^;]+);", data)[1])
element = re.findall(r'"([^"]+)"', re.search(r"name_elem_var\s*=([^;]+);", data)[1])
raw = {}
for field in ("U", "RF.real", "RF.imag"):
    for axis in "XYZ":
        key = field + axis
        column = re.search(r"\bvals_nod_var%d\s*=([^;]+);" % (names.index(key)+1), data)[1]
        raw[key] = list(map(float, column.split(",")))
        assert len(raw[key]) == 96


def vector(field, part, frame):
    return [raw[field+k][16*frame+part*8] for k in "XYZ"]


def cell(key, part):
    index = element.index(key) + 1
    column = re.search(r"\bvals_elem_var%deb%d\s*=\s*([^;]+);" % (index, part+1), data)
    return float(column[1].split(",")[1])


def close(a, b):
    assert math.isclose(float(a), b, rel_tol=4e-6, abs_tol=4e-6), (stage, a, b)


def dot(a, b):
    return sum(i*j for i, j in zip(a, b))


def axes(stage, xyz):
    x, y, z = xyz
    east = x > 2.2
    identity = [(1,0,0), (0,1,0), (0,0,1)]
    if stage in ("global", "cancel", "reset"):
        return identity
    if stage == "plate":
        a = math.sqrt(.5)
        return [(a,a,0), (-a,a,0), (0,0,1)]
    # Derive independently from the geometric groups in nodal.inp, without
    # taking either the ODB node label or the bridge's axis arrays as truth.
    if z:
        if y:
            return identity if east else [(0,0,1), (1,0,0), (0,1,0)]
        return [(-1,0,0), (0,-1,0), (0,0,1)] if east else [(0,1,0), (-1,0,0), (0,0,1)]
    if y and not east:
        return identity
    theta = math.atan2(y+.5, x-1)
    phi = math.atan2(1, math.hypot(y+.5, x-1)) if east and not y else 0
    c, s, a, b = math.cos(theta), math.sin(theta), math.cos(phi), math.sin(phi)
    return [(a*c,a*s,b), (-s,c,0), (-b*c,-b*s,a)]


states = ("global","cancel","local","second","third","next","retained","plate","rf","harmonic","reset")
samples = defaultdict(list)
with (root / "vectors.csv").open() as handle:
    for r in csv.DictReader(handle):
        stage = r["stage"]
        frame = int(r["frame"])
        assert frame == int(stage in states[5:])
        xyz = tuple(float(r[k]) for k in "xyz")
        samples[stage].append(tuple(round(x,5) for x in xyz))
        part = int(xyz[0] > 2.2)
        u = vector("U", part, frame)
        rf = vector("RF.real", part, frame)
        if stage == "harmonic":
            rf = [-x for x in vector("RF.imag", part, frame)]
        basis = axes(stage, xyz)
        k = {"second":1, "third":2}.get(stage,0)
        value = dot(basis[k], rf if stage in ("rf","harmonic") else u)
        close(r["value"], value)
        for i, key in enumerate("xyz"):
            close(r["w"+key], xyz[i]+4*u[i])
            close(r["u"+key], dot(basis[i],u))
            close(r["f"+key], dot(basis[i],rf))
            close(r["n"+key], value*basis[k][i])
nodes = {(x,y,z) for x in (0,2,2.3,4.3) for y in (0,1) for z in (0,1)}
assert tuple(samples) == states
assert all(len(rows) == 16 and set(rows) == nodes for rows in samples.values())

centers = defaultdict(list)
with (root / "centers.csv").open() as handle:
    for r in csv.DictReader(handle):
        assert r["frame"] == "1"
        centers[r["stage"], int(float(r["x"]) > 2.2)].append(r)
assert set(centers) == {(s,i) for s in ("nodal","default") for i in (0,1)}
for (stage, part), rows in centers.items():
    xyz = (1+part*2.3, .5, .5)
    angle = math.radians(fixture["tensor_angles"][1][part])
    c, s = math.cos(angle), math.sin(angle)
    source = [(c,s,0), (-s,c,0), (0,0,1)]
    if part:
        source = [(z,x,y) for x,y,z in source]
    target = source
    rotation = [[dot(a,b) for b in source] for a in target]

    def coefficient(field, a, b):
        total = 0
        for i in range(3):
            for j in range(3):
                key = field + str(1+min(i,j)) + str(1+max(i,j))
                raw_value = cell(key + (".real" if field=="S" else ""),part)
                scale = .5 if field=="E" and i!=j else 1
                total += rotation[a][i]*rotation[b][j]*scale*raw_value
        return total*(2 if field=="E" and a!=b else 1)

    assert len(rows)==6
    for n,r in enumerate(rows):
        j = n//2
        for k,key in enumerate("xyz"):
            close(r[key],xyz[k])
            close(r["n"+key], (-1 if n%2 else 1)*target[j][k])
        close(r["value"],coefficient("E",j,j))
        for field,a,b in ("E11","E22","E12","S11","S12"):
            close(r[field+a+b],coefficient(field,int(a)-1,int(b)-1))
stage = "nodal tensor"
seen = defaultdict(int)
with (root / "tensors.csv").open() as handle:
    for r in csv.DictReader(handle):
        xyz = tuple(round(float(r[k]),5) for k in "xyz")
        target = axes("local", xyz)
        index = seen[xyz]
        seen[xyz] += 1
        # 90-degree storage axes (+Y, -X, +Z). In world coordinates the
        # second frame has the following symmetric tensor.
        tensor = [(-8,-8,2), (-8,4,6), (2,6,2)]
        for i, j in ((0,0),(1,1),(2,2),(0,1),(0,2),(1,2)):
            value = dot(target[i], [dot(a,target[j]) for a in tensor])
            close(r["NT%d%d"%(1+i,1+j)], value)
            if i == j == index//2:
                close(r["value"], value)
        for k, component in zip("xyz", target[index//2]):
            close(r["n"+k], (-1 if index%2 else 1)*component)
assert set(seen) == nodes and set(seen.values()) == {6}
print("E06AD PASS 176 nodal samples, R/C/S, two placements, RF phase, warp, 96 nodal tensor arrows, 24 centroid glyphs and E/S components")

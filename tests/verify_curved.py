"""Check E06Z renderer samples using spherical angles and the raw Exodus arrays."""
import csv
from collections import defaultdict
import json
import math
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[1] / "docs/p0-e06z"
fixture = json.loads((root / "curved.odb.mock.json").read_text())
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


def axes(stage, xyz, u):
    if stage == "default":
        return [(1,0,0), (0,1,0), (0,0,1)]
    x, y, z = (a + (0 if stage.endswith("Rest") else b) for a, b in zip(xyz, u))
    tilted = stage in ("tube", "sphere", "harmonic")
    if stage == "track":
        u0 = vector("U",0,0)
        x, y, z = x-u0[0], y-u0[1], z-(1+u0[2])
        if abs(z) < 1e-12:
            z = 0
    if tilted:
        x, y, z = y+.5, z-.25, x-1
    elif stage.startswith("ball"):
        x, y, z = x-2.15, y-.5, z-.25
    theta = math.atan2(y, x) if x or y else 0
    phi = math.atan2(z, math.hypot(x, y)) if stage in ("sphere","harmonic","ball","ballRest","track") else 0
    c, s = math.cos(theta), math.sin(theta)
    a, b = math.cos(phi), math.sin(phi)
    rows = [(a*c, a*s, b), (-s,c,0), (-b*c,-b*s,a)]
    return [(k,i,j) for i,j,k in rows] if tilted else rows


states = ("default","ringRest","ring","hoop","ball","ballRest","track","tube","sphere","harmonic")
samples = defaultdict(list)
with (root / "vectors.csv").open() as handle:
    for r in csv.DictReader(handle):
        stage = r["stage"]
        frame = int(r["frame"])
        assert frame == int(stage in ("sphere", "harmonic"))
        xyz = tuple(float(r[k]) for k in "xyz")
        samples[stage].append(tuple(round(x,5) for x in xyz))
        part = int(xyz[0] > 2.2)
        u = vector("U", part, frame)
        rf = vector("RF.real", part, frame)
        if stage == "harmonic":
            rf = [-x for x in vector("RF.imag", part, frame)]
        basis = axes(stage, xyz, u)
        k = {"hoop":1, "ball":2, "ballRest":2, "track":2, "tube":2}.get(stage,0)
        value = dot(basis[k], rf if frame else u)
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
assert set(centers) == {(s,i) for s in ("sphere","ring","ballRest","default") for i in (0,1)}
for (stage, part), rows in centers.items():
    xyz = (1+part*2.3, .5, .5)
    angle = math.radians(fixture["tensor_angles"][1][part])
    c, s = math.cos(angle), math.sin(angle)
    source = [(c,s,0), (-s,c,0), (0,0,1)]
    if part:
        source = [(z,x,y) for x,y,z in source]
    target = source if stage == "default" else axes(stage,xyz,vector("U",part,1))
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
print("E06Z PASS 10 vector states, 160 nodal samples, 48 centroid glyphs and 4 tensor states")

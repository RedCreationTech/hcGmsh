"""E06X. Check the rendered sets and result directions independently."""
from collections import defaultdict
import csv
import json
import math
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[1] / "docs/p0-e06x"
spec = json.loads((root / "manager.odb.mock.json").read_text())
assert spec["reference_angle"] == 45 and spec["reference_origin"] == [3.4, .5, 1.25]
c = math.sqrt(.5)
origins = {"A": (.3, .5, 1.25), "B": (1.5, .5, 1.25), "D": spec["reference_origin"]}
bases = {"A": ((0, 1, 0), (-1, 0, 0), (0, 0, 1)),
         "B": ((0, 0, 1), (1, 0, 0), (0, 1, 0)),
         "D": ((c, c, 0), (-c, c, 0), (0, 0, 1)),
         "G": ((1, 0, 0), (0, 1, 0), (0, 0, 1))}
expected = {"applied": "A", "renamed": "A", "datum": "AD", "add": "AD", "all": "ABD",
            "multi": "ABD", "intersect": "AB", "either": "A", "replace": "D",
            "empty": "", "cleared": "", "other": "B", "plate": "D"}
titles = {("datum", "D"): "Plate-45", ("multi", "A"): "Beam-Y", ("multi", "B"): "Joint"}


def close(value, reference):
    assert math.isclose(float(value), reference, rel_tol=2e-6, abs_tol=2e-6), (value, reference)


with (root / "display.csv").open() as f:
    groups = defaultdict(list)
    for row in csv.DictReader(f):
        stage, axis = row["stage"], row["id"]
        groups[stage].append(axis)
        if axis == "none":
            continue
        for key, value in zip("xyz", origins[axis]):
            close(row[key], value)
        for i, direction in zip("xyz", bases[axis]):
            for j, value in zip("xyz", direction):
                close(row[i+j], value)
        title = titles.get((stage, axis), "")
        assert row["title"] == title and int(row["red"]) == bool(title)
    assert groups.keys() == expected.keys()
    for key, ids in expected.items():
        assert sorted(groups[key]) == (list(ids) or ["none"]), key

data = subprocess.check_output(["ncdump", "-p", "9,17", root / "odb.e"], text=True).split("data:")[-1]
names = re.findall(r'"([^"]+)"', re.search(r"name_nod_var\s*=([^;]+);", data)[1])
raw = {}
for name in ["UX", "UY", "UZ", "RF.realX", "RF.realY", "RF.realZ"]:
    values = re.search(r"\bvals_nod_var%d\s*=([^;]+);" % (names.index(name)+1), data)[1]
    raw[name] = list(map(float, values.split(",")))
    assert len(raw[name]) == 96

states = dict.fromkeys(("applied", "renamed", "intersect", "hidden", "returned", "cancel"), "A")
states.update(deleted="G", plate="D")
seen = defaultdict(set)
with (root / "manager.csv").open() as f:
    rows = list(csv.DictReader(f))
for row in rows:
    stage = row["stage"]
    basis = bases[states[stage]]
    assert int(row["frame"]) == 0
    xyz = tuple(round(float(row[key]), 5) for key in "xyz")
    seen[stage].add(xyz)
    index = 8 if xyz[0] > 2.2 else 0
    for prefix, field in (("u", "U"), ("f", "RF.real")):
        world = [raw[field+j][index] for j in "XYZ"]
        for key, direction in zip("xyz", basis):
            close(row[prefix+key], sum(a*b for a, b in zip(direction, world)))
    close(row["value"], float(row["ux"]))
    for key, pos, axis in zip("xyz", xyz, basis[0]):
        close(row["w"+key], pos+4*raw["U"+key.upper()][index])
        close(row["n"+key], axis*float(row["value"]))
assert len(rows) == 16 * len(states) and seen.keys() == states.keys()
nodes = {(x, y, z) for x in (0, 2, 2.3, 4.3) for y in (0, 1) for z in (0, 1)}
assert all(s == nodes for s in (seen[k] for k in states))
print(f"E06X PASS {len(expected)} display sets, {len(states)} field states, {len(rows)} vector and glyph samples")

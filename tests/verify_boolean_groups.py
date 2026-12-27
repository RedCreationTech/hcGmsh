"""Recompute the display groups from the geometry and loads of the two-instance fixture."""
from collections import defaultdict
import csv
import json
import math
from pathlib import Path
import struct
from xml.etree import ElementTree

folder = Path(__file__).resolve().parents[1] / "docs/p0-e06ak"
fixture = json.loads((folder.parent / "p0-e06ai/nodes.odb.mock.json").read_text())
rules = ElementTree.parse(folder / "groups.xml").getroot()
assert len(rules) == 3
groups = {g.attrib["name"]: sorted(m.text for m in g) for g in rules}
assert set(groups) == {"Chain", "Joint", "Union"}


def rule(field, nodes, mode, lo, hi):
    return "R:" + json.dumps(dict(field=field, nodes=nodes, component=0, mode=mode, min=lo, max=hi),
                             sort_keys=True, separators=(",", ":"))


band_rule = rule("P:TEMP", True, 0, 310, 312)
west_keys = sorted(f"N:{j}:West-1" for j in [*range(101, 159, 3), 901])
assert len(groups["Chain"]) == 1 and groups["Chain"][0].startswith("D:")
assert json.loads(groups["Chain"][0][2:]) == [
    [band_rule], west_keys, "intersect", [rule("P:TEMP", True, 3, 0, 311)], "remove",
    ["N:901:West-1"], "either"]
assert groups["Union"] == groups["Chain"] + [band_rule]
assert len(groups["Joint"]) == 1 and groups["Joint"][0].startswith("D:")
assert json.loads(groups["Joint"][0][2:]) == [
    [rule("C:PRESS", False, 0, 10.49, 10.51)],
    [rule("P:TEMP", True, 0, 296, 300)], "intersect"]

# Check every extrapolated contribution, independent of the odbAccess return order.
expected = [amp*(base + cell + dx)
            for step in ("Load", "Release") for _, amp in fixture["steps"][step]
            for base in (10, 20) for cell in range(4)
            for dx in (-.25, .25, .25, -.25)*2]
raw = (folder / "contributions.bin").read_bytes()
assert struct.unpack(f">{len(expected)}d", raw) == tuple(expected)
points = {(i, j) for i in (1, 2) for j in range(1, 22)}
mesh = {(i, j) for i, j in points if j <= 20}
west = {(1, j) for j in range(1, 22)}
orphan = {(1, 21)}


def sets(frame):
    amp = fixture["steps"]["Load"][frame][1]
    band = {(i, j) for i, j in points if 310 <= 290+amp*i*j <= 312}
    selected = band & west
    remain = selected - {(i, j) for i, j in points if 290+amp*i*j < 311}
    return band, selected, remain, remain ^ orphan


def cells(frame, hot):
    # Complement the set of bricks before expanding their shared vertices.
    amp = fixture["steps"]["Load"][frame][1]
    result = set()
    for part in (1, 2):
        for cell in range(4):
            corners = {(part, j) for j in range(4*cell+1, 4*cell+9)}
            if any(290+amp*i*j > 328 for i, j in corners) == hot:
                result.update(corners)
    return result


b1, w1, r1, c1 = sets(1)
b2, w2, r2, c2 = sets(2)
joint = {(1, j) for j in range(1, 13) if 296 <= 290+j <= 300}
states = {
    "mesh": mesh, "band": b1, "west": w1, "remove": r1, "zero": c1,
    "live": c2, "undo": r2, "undo2": w2, "redo": r2, "redo2": c2,
    "union": b2 | c2, "again": c1, "replay": b1 | c1, "independent": b2 | c2,
    "all": mesh, "inverseAll": set(), "restored": mesh,
    "last": cells(1, True), "invert": cells(1, False),
    "cold": cells(2, False), "hot": cells(2, True), "raw": set(), "pending": set(),
    "joint": joint, "plot": joint, "off": set(), "on": joint,
    "xml": c2, "xmlUnion": b2 | c2, "xmlEmpty": set(),
    "xmlJoint": joint, "previous": b1 | c1, "final": joint,
    "nodeInverse": points-joint, "twice": joint, "copy": joint, "rightAll": mesh,
    "leftUndo": points-joint, "rightAgain": mesh, "rightUndo": joint,
    "leftAgain": points-joint, "leftRedo": joint}
later = {"live", "undo", "undo2", "redo", "redo2", "union", "independent", "all",
         "inverseAll", "restored", "hot", "cold", "xml", "xmlUnion", "xmlEmpty"}
samples = defaultdict(list)
with (folder / "values.csv").open() as f:
    for row in csv.DictReader(f):
        samples[row["stage"]].append(row)
assert list(samples) == list(states)
count = 0
for stage, rows in samples.items():
    frame = 2 if stage in later else 1
    assert all(int(r["frame"]) == frame for r in rows)
    if not states[stage]:
        assert len(rows) == 1 and rows[0]["kind"] == "empty"
        continue
    kind = "mesh" if stage in ("mesh", "all", "restored", "last", "invert", "cold", "hot", "rightAll", "rightAgain") else "node"
    values = {}
    for i, j in states[stage]:
        k = j-1
        x, y, z = (1, .5, 1.6) if j == 21 else (k//4*.5, k%2, k%4//2)
        values[round(x+(i-1)*2.3, 5), y, z] = fixture["steps"]["Load"][frame][1]*i*j
    for row in rows:
        assert row["kind"] == kind
        value = values.pop(tuple(round(float(row[k]), 5) for k in "xyz"))
        assert math.isclose(float(row["temp"]), 290+value, abs_tol=1e-5), row
        assert math.isclose(float(row["u3"]), value/80, abs_tol=1e-6), row
        count += 1
    assert not values, (stage, values)
print(f"E06AK PASS {len(states)} states, {count} point readings, "
      f"{len(expected)} element-nodal values, 3 XML groups")

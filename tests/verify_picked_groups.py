"""Recompute the display groups from the geometry and loads of the two-instance fixture."""
from collections import defaultdict
import csv
import json
import math
from pathlib import Path
from xml.etree import ElementTree

folder = Path(__file__).resolve().parents[1] / "docs/p0-e06al"
fixture = json.loads((folder.parent / "p0-e06ai/nodes.odb.mock.json").read_text())
rules = ElementTree.parse(folder / "groups.xml").getroot()
assert len(rules) == 4
assert {g.attrib["name"]: sorted(m.text for m in g) for g in rules} == {
    "Subset": ["E:51:West-1"],
    "Trio": ["E:31:East-1", "E:51:West-1", "E:61:West-1"],
    "Tips": ["N:107:East-1", "N:107:West-1"],
    "Mid": [f"N:{i}:West-1" for i in (125, 128, 131, 134, 901)]}


def cells(west=(), east=()):
    # Build the set of supporting vertices without relying on VTK ordering.
    result = set()
    for side, labels in enumerate((west, east), 1):
        for label in labels:
            first = fixture["bricks"].index(label)*4+1
            result.update((side, i) for i in range(first, first+8))
    return result


west = cells(fixture["bricks"])
mesh = cells(fixture["bricks"], fixture["bricks"])
tips = {(1, 3), (2, 3)}
mid = {(1, j) for j in (9, 10, 11, 12, 21)}
trio = cells([51, 61], [31])
states = {
    "mesh": mesh, "east": cells(east=[41]), "all": mesh, "west": west,
    "cancel": west, "gap": cells([31, 51, 61]), "subset": cells([51]),
    "saved": mesh, "trio": trio, "later": trio, "interrupted": trio,
    "back": {(2, 1)}, "tips": tips,
    "tip": {(1, 3)}, "both": tips, "nodes": mesh | {(1, 21), (2, 21)}, "mid": mid,
    "xmlSingle": cells([51]), "xmlTrio": trio, "xmlTips": tips, "xmlMid": mid}
samples = defaultdict(list)
with (folder / "values.csv").open() as f:
    for row in csv.DictReader(f):
        samples[row["stage"]].append(row)
assert list(samples) == list(states)
count = 0
for stage, rows in samples.items():
    frame = 2 if stage in ("later", "interrupted") else 1
    assert all(int(r["frame"]) == frame for r in rows)
    kind = "node" if stage in ("back", "tips", "tip", "both", "nodes", "mid", "xmlTips", "xmlMid") else "mesh"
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
print(f"E06AL PASS {len(states)} states, {count} point readings, 4 XML groups")

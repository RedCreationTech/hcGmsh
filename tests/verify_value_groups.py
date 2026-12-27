"""Recompute the display groups from the geometry and loads of the two-instance fixture."""
from collections import defaultdict
import csv
import json
import math
from pathlib import Path
import struct
from xml.etree import ElementTree

folder = Path(__file__).resolve().parents[1] / "docs/p0-e06aj"
fixture = json.loads((folder.parent / "p0-e06ai/nodes.odb.mock.json").read_text())
rules = ElementTree.parse(folder / "groups.xml").getroot()
assert len(rules) == 2 and all(len(g) == 1 and g[0].text.startswith("R:") for g in rules)
assert {g.attrib["name"]: json.loads(g[0].text[2:]) for g in rules} == {
    "Band": dict(field="P:TEMP", component=0, nodes=True, mode=0, min=310, max=312),
    "Shared": dict(field="C:PRESS", component=0, nodes=False, mode=0, min=10.49, max=10.51)}

# Check every extrapolated contribution, independent of the odbAccess return order.
expected = [amp*(base + cell + dx)
            for step in ("Load", "Release") for _, amp in fixture["steps"][step]
            for base in (10, 20) for cell in range(4)
            for dx in (-.25, .25, .25, -.25)*2]
raw = (folder / "contributions.bin").read_bytes()
assert struct.unpack(f">{len(expected)}d", raw) == tuple(expected)
points = [(i, j) for i in (1, 2) for j in range(1, 22)]
mesh = [(i, j) for i, j in points if j <= 20]
band = [(i, j) for i, j in points if 20 <= i*j <= 22]
shared = mesh[:12]
states = {
    "mesh": mesh, "west": mesh[:20], "inside": band, "invalid": band,
    "later": [(i, j) for i, j in points if 20 <= 2*i*j <= 22], "back": band,
    "outside": sorted(set(points)-set(band)),
    "above": [(i, j) for i, j in points if i*j > 40],
    "below": [(i, j) for i, j in points if i*j < 3],
    "component": band, "magnitude": [(2, 21)], "empty": [],
    "incident": mesh[:8], "boundary": [], "average": shared, "raw": [], "low": [],
    "high": shared, "none": [], "again": shared, "face": mesh[4:8], "saved": shared, "band": band,
    "shared": shared}
samples = defaultdict(list)
with (folder / "values.csv").open() as f:
    for row in csv.DictReader(f):
        samples[row["stage"]].append(row)
assert list(samples) == list(states)
count = 0
for stage, rows in samples.items():
    frame = 2 if stage in ("later", "none") else 1
    assert all(int(r["frame"]) == frame for r in rows)
    if not states[stage]:
        assert len(rows) == 1 and rows[0]["kind"] == "empty"
        continue
    kind = "mesh" if stage in ("mesh", "west", "incident", "average", "high", "again", "saved", "shared") else "node"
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
print(f"E06AJ PASS {len(states)} states, {count} point readings, "
      f"{len(expected)} element-nodal values, 2 XML rules")

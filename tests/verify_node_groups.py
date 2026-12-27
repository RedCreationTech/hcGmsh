"""Reconstruct the selected points independently of VTK block and point order."""
from collections import defaultdict
import csv
import json
import math
from pathlib import Path
from xml.etree import ElementTree

folder = Path(__file__).resolve().parents[1] / "docs/p0-e06ai"
source = json.loads((folder / "nodes.odb.mock.json").read_text())
west, east = source["instances"]
orphan = source["orphan"]
linked = list(range(101, 159, 3))
ids = linked + [orphan]
sparse = [101, 107, 113, 119, orphan]
marked = [125, 128, 131, 134, orphan]
defs = ElementTree.parse(folder / "groups.xml").getroot()
assert len(defs) == 3 and {g.attrib["name"]: sorted(m.text for m in g) for g in defs} == {
    "West": [f"N:{label}:{west}" for label in sparse],
    "East": [f"N:{label}:{east}" for label in sparse],
    "Mixed": [f"E:41:{west}"] + [f"N:{label}:{west}" for label in marked]}
mesh = [(part, label) for part in (west, east) for label in linked]
all_nodes = [(part, label) for part in (west, east) for label in ids]
tips = [(part, label) for part in (west, east) for label in (101, 158)]
left = [(west, label) for label in sparse]
right = [(east, label) for label in sparse]
marks = [(west, label) for label in marked]
brick = [(west, label) for label in linked[4:12]]
# frame, explicitly displayed vertices, and points supporting element faces
states = {
    "mesh": (1, [], mesh), "linked": (1, mesh, []), "all": (1, all_nodes, []),
    "west": (1, left, []), "invalid": (1, left, []), "missing": (1, left, []),
    "selection": (1, left, []), "union": (1, left + right, []),
    "frame": (2, left + right, []), "east": (2, right, []),
    "mid": (2, marks[:-1], []), "tips": (2, tips, []),
    "invert": (2, set(all_nodes) - set(tips), []), "free": (2, marks[-1:], []),
    "brick": (2, [], brick), "corners": (2, brick, []),
    "mixed": (2, marks, brick), "remaining": (2, marks, []),
    "preview": (2, all_nodes, []), "cancel": (2, left, []),
    "inherit": (2, left, []), "right": (2, right, []), "left": (2, left, []),
    "xml": (2, marks, brick), "reorder": (1, left, []), "restore": (1, right, [])}
samples = defaultdict(list)
with (folder / "nodes.csv").open() as f:
    for row in csv.DictReader(f):
        samples[row["stage"]].append(row)
assert list(samples) == list(states)
count = 0
for stage, rows in samples.items():
    frame, points, support = states[stage]
    amp = source["steps"]["Load"][frame][1]
    reverse = stage in ("reorder", "restore")
    expected = {}
    for kind, labels in (("node", points), ("mesh", support)):
        for part, label in labels:
            i = source["instances"].index(part)
            if reverse:
                i = 1-i
            j = ids.index(label)
            x, y, z = (1, .5, 1.6) if label == orphan else (j//4*.5, j%2, j%4//2)
            position = (round(x+i*2.3, 5), y, z)
            expected[kind, position] = amp*(i+1)*(len(ids)-j if reverse else j+1)
    for row in rows:
        assert int(row["frame"]) == frame
        location = tuple(round(float(row[k]), 5) for k in "xyz")
        value = expected.pop((row["kind"], location))
        assert math.isclose(float(row["temp"]), 290+value, abs_tol=1e-5), row
        assert math.isclose(float(row["u3"]), value/80, abs_tol=1e-6), row
        count += row["kind"] == "node"
    assert not expected, (stage, expected)
print(f"E06AI PASS {len(states)} states, {count} explicit vertices, "
      f"{sum(map(len, samples.values()))-count} mesh points, TEMP/U3, XML and reordered labels")

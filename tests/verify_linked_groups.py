"""Check both display pipelines against the two source meshes, without Qt/VTK."""
from collections import defaultdict
import csv
import json
import math
from pathlib import Path
from xml.etree import ElementTree

root = Path(__file__).resolve().parents[1] / "docs"
folder = root / "p0-e06am"
samples = defaultdict(list)
with (folder / "values.csv").open() as stream:
    for row in csv.DictReader(stream):
        samples[row["stage"]].append(row)


def expected(source, first):
    fixture = json.loads(source.read_text())
    parts, labels = fixture["instances"], fixture["bricks"]
    west = {(1, label) for label in labels}
    other = {(2, label) for label in labels}
    full = west | other
    centre = {(side, n) for side, n in full if n in (41, 51)}
    ends = {(1, labels[0]), (1, labels[-1])}
    reduced = {(s, n) for s, n in full if fixture["types"][labels.index(n)] == "C3D8R"}
    assert parts == ["West-1", "East-1" if first else "North-1"]
    assert len(centre) == (4 if first else 2)
    mid = {(1, j) for j in range(9, 13)}
    states = dict(start=full, preview=full, centre=centre, append=centre | ends,
                  subtract=ends, either=ends | centre, intersection=centre, west=west, missing=other if first else west,
                  invert=west if first else other, all=full,
                  pick={(1, 41)}, xorAll=full - {(1, 41)}, point={(1, 4)}, back={(1, 2)},
                  partial={(1, 41), (1, 51)} if first else full, label={(1, 41)},
                  type=reduced, mid=mid, undo=full if first else mid, redo=mid,
                  off=full if first else mid, excluded=west if first else mid,
                  beforePlot=full, plot=mid, draft=full if first else mid, cancel=mid)
    if not first:
        states["switched"] = mid
    for name, selected in states.items():
        points = set()
        is_node = name in ("point", "back") or selected == mid
        if is_node:
            points = selected
        else:
            for side, label in selected:
                offset = labels.index(label) * 4
                points.update((side, j) for j in range(offset + 1, offset + 9))
        values = {}
        for side, j in points:
            k = j - 1
            xyz = (round(k // 4 * .5 + 2.3 * (side - 1), 5), k % 2, k % 4 // 2)
            values[xyz] = fixture["steps"]["Load"][1][1] * side * j
        key = name + ("A" if first else "B")
        assert key in samples, key
        for row in samples.pop(key):
            assert row["frame"] == "1" and row["kind"] == ("node" if is_node else "mesh"), row
            xyz = tuple(round(float(row[c]), 5) for c in "xyz")
            assert xyz in values, (key, row, values)
            val = values.pop(xyz)
            assert math.isclose(float(row["temp"]), 290 + val, abs_tol=1e-5), row
            assert math.isclose(float(row["u3"]), val / 80, abs_tol=1e-6), row
        assert not values, (key, values)


count, readings = len(samples), sum(map(len, samples.values()))
expected(root / "p0-e06ai/nodes.odb.mock.json", True)
expected(folder / "linked.odb.mock.json", False)
assert not samples
groups = ElementTree.parse(folder / "groups.xml").getroot()
assert len(groups) == 1 and groups[0].attrib["name"] == "Mid"
assert sorted(m.text for m in groups[0]) == [f"N:{n}:West-1" for n in (125, 128, 131, 134)]
print(f"E06AM PASS {count} states, {readings} point readings, two databases and Mid XML")

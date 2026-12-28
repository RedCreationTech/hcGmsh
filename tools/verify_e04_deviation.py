"""Recompute the E04F bore deviation from ASCII MSH 2.2 without Gmsh or VTK."""
import json
import math
from collections import Counter
from itertools import combinations
from pathlib import Path


def verify(folder):
    lines = (folder / "deviation.msh").read_text(encoding="utf-8").splitlines()
    report = json.loads((folder / "deviation.json").read_text(encoding="utf-8"))
    assert lines[lines.index("$MeshFormat") + 1].split()[:2] == ["2.2", "0"]
    nodes = {}
    for line in lines[lines.index("$Nodes") + 2:lines.index("$EndNodes")]:
        tag, *coords = line.split()
        nodes[int(tag)] = tuple(map(float, coords))
    faces = Counter()
    cells = {}
    for line in lines[lines.index("$Elements") + 2:lines.index("$EndElements")]:
        tag, kind, n, *rest = map(int, line.split())
        if kind != 4:
            assert kind in (1, 2, 15)
            continue
        cell = sorted(rest[n:])
        assert tag not in cells and len(set(cell)) == len(cell) == 4
        cells[tag] = cell
        faces.update(combinations(cell, 3))
    assert len(cells) == report["elements"] and max(faces.values()) == 2
    boundary = {edge for f, count in faces.items() if count == 1 for edge in combinations(f, 2)}

    def on_bore(x, y, z):
        return abs(math.hypot(x - 22, y - 12) - 5) < 1e-7

    # For a cylinder the gap is the sagitta of the projection onto the
    # transverse plane. Divide by the full 3-D edge length, also for sloped edges.
    def ratio(a, b):
        if not (on_bore(*a) and on_bore(*b)):
            return 0.
        h = math.dist(a[:2], b[:2]) / 2
        return (5 - math.sqrt(25 - h*h)) / math.dist(a, b)

    ratios = {e: ratio(nodes[e[0]], nodes[e[1]]) for e in boundary}
    values = {}
    for tag, cell in cells.items():
        own = [ratios[e] for e in combinations(cell, 2) if e in ratios]
        if own:
            values[tag] = max(own)
    assert 0 < len(values) == report["measured"] < len(cells)
    assert report["threshold"] == 0.02
    tags = sorted(tag for tag, v in values.items() if v > report["threshold"])
    assert tags and tags == sorted(map(int, report["tags"]))
    mean, worst = math.fsum(values.values()) / len(values), max(values.values())
    assert worst < .2
    for name, exact in (("mean", mean), ("worst", worst)):
        assert abs(exact - report[name]) < 1.e-9, (name, exact, report[name])
    print(f'E04F PASS {len(cells)} TET4, {len(values)} boundary elements, '
          f'{len(tags)} labels > 0.02, mean={mean:.12g}, worst={worst:.12g}')


if __name__ == "__main__":
    verify(Path(__file__).resolve().parents[1] / "docs/p0-e04f")

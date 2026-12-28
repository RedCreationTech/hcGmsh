"""Recompute both mixed-order E04J cases from their original MSH 2.2 files."""
import json
import math
from collections import Counter
from itertools import combinations
from pathlib import Path

from verify_e04_quadratic import bore_ratio

TET = ((0, 1), (1, 2), (2, 0), (0, 3), (2, 3), (1, 3))
PRISM = ((0, 1), (0, 2), (0, 3), (1, 2), (1, 4), (2, 5), (3, 4), (3, 5), (4, 5))
SIDES = ((0, 1, 2), (3, 4, 5), (0, 1, 4, 3), (1, 2, 5, 4), (2, 0, 3, 5))


def verify(folder, sweep):
    name = "mixed_sweep" if sweep else "mixed_tet"
    lines = (folder / (name + ".msh")).read_text(encoding="utf-8").splitlines()
    report = json.loads((folder / (name + ".json")).read_text(encoding="utf-8"))
    assert lines[lines.index("$MeshFormat") + 1].split()[:2] == ["2.2", "0"]
    points = {}
    for row in lines[lines.index("$Nodes") + 2:lines.index("$EndNodes")]:
        tag, *coords = row.split()
        points[int(tag)] = tuple(map(float, coords))
    groups = {}
    for row in lines[lines.index("$PhysicalNames") + 2:lines.index("$EndPhysicalNames")]:
        dim, tag, label = row.split()
        if dim == "3":
            groups[int(tag)] = json.loads(label)
    assert sorted(groups.values()) == ["Left", "Right"]
    faces, edges, cells, zones = Counter(), {}, {}, {}
    for row in lines[lines.index("$Elements") + 2:lines.index("$EndElements")]:
        tag, kind, n, *data = map(int, row.split())
        if kind in (1, 2, 3, 8, 9, 10, 15):
            continue
        nodes = data[n:]
        right = groups[data[0]] == "Right"
        quadratic = right != sweep
        assert kind == ((6, 13) if sweep else (4, 11))[quadratic]
        assert len(nodes) == len(set(nodes)) == ((6, 18) if sweep else (4, 10))[quadratic]
        assert all(0 <= points[k][0] - right*54 <= 44 for k in nodes)
        assert tag not in cells
        zones[tag] = "quadratic" if quadratic else "linear"
        cells[tag] = set()
        for face in SIDES if sweep else combinations(range(4), 3):
            faces[frozenset(nodes[j] for j in face)] += 1
        for slot, (i, j) in enumerate(PRISM if sweep else TET, 6 if sweep else 4):
            edge = tuple(sorted((nodes[i], nodes[j])))
            mid = nodes[slot] if quadratic else None
            assert edges.setdefault(edge, mid) == mid
            cells[tag].add(edge)
    assert set(faces.values()) == {1, 2}
    exposed = {e for f, count in faces.items() if count == 1 for e in combinations(sorted(f), 2)}
    ratios = {}
    for e in exposed.intersection(edges):
        mid = edges[e]
        shift = 54 if points[e[0]][0] > 50 else 0
        xyz = [(points[k][0]-shift, *points[k][1:]) for k in (*e, mid) if k is not None]
        if all(abs(math.hypot(x-22, y-12) - 5) < 1.e-7 for x, y, _ in xyz):
            if mid:
                ratios[e] = bore_ratio(*xyz)
            else:
                a, b = xyz
                radius = math.hypot((a[0]+b[0])/2 - 22, (a[1]+b[1])/2 - 12)
                ratios[e] = abs(5-radius) / math.dist(a, b)
        else:
            assert any(all(abs(q[i]-v) < 1.e-7 for q in xyz)
                       for i, high in enumerate((44, 24, 10)) for v in (0, high))
            ratios[e] = 0.
    values = {t: max(ratios[e] for e in es & exposed)
              for t, es in cells.items() if es & exposed}
    limits = dict(default=.2, linearOnly=.02, both=.00002, linear=.00002, quadratic=.00002)
    assert report.keys() == limits.keys()
    for key, limit in limits.items():
        entry = report[key]
        selected = {t for t in cells if key not in ("linear", "quadratic") or zones[t] == key}
        samples = {t: values[t] for t in selected.intersection(values)}
        hits = sorted(t for t, v in samples.items() if v > limit)
        mean, worst = math.fsum(samples.values()) / len(samples), max(samples.values())
        assert len(selected) == entry["elements"] and limit == entry["threshold"]
        assert len(samples) == entry["measured"]
        assert hits == sorted(map(int, entry["tags"])), key
        assert abs(mean-entry["mean"]) < 1.e-9 and abs(worst-entry["worst"]) < 1.e-9
        print(f"{name} {key}: {len(samples)}/{len(selected)}, {len(hits)} hits, "
              f"mean={mean:.12g}, worst={worst:.12g}")
    assert set(report["both"]["tags"]) == set(report["linear"]["tags"] + report["quadratic"]["tags"])
    print(f"E04J PASS {name} region orders, physical groups, statistics and all labels")


if __name__ == "__main__":
    for case in (False, True):
        verify(Path(__file__).resolve().parents[1] / "docs/p0-e04j", case)

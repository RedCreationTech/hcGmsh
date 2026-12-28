"""Check the two E04I bore meshes and the recorded VTK connectivity offline."""
import json
import math
from collections import Counter, defaultdict
from pathlib import Path

from verify_e04_quadratic import bore_ratio

# VTK slots -> MSH 2.2 slots, from reference-element parametric coordinates.
# Independent of the viewer's edge and face traversal.
ORDER = {
    12: (0, 1, 2, 3, 4, 5, 6, 7, 8, 11, 13, 9, 16, 18, 19, 17, 10, 12, 14, 15,
         22, 23, 21, 24, 20, 25, 26),
    13: (0, 1, 2, 3, 4, 5, 6, 9, 7, 12, 14, 13, 8, 10, 11, 15, 17, 16),
}


def verify(folder, name):
    lines = (folder / (name + ".msh")).read_text(encoding="utf-8").splitlines()
    report = json.loads((folder / (name + ".json")).read_text(encoding="utf-8"))
    assert lines[lines.index("$MeshFormat") + 1].split()[:2] == ["2.2", "0"]
    points = {}
    for row in lines[lines.index("$Nodes") + 2:lines.index("$EndNodes")]:
        tag, *coords = row.split()
        points[int(tag)] = tuple(map(float, coords))

    faces, cells, middle, kinds = defaultdict(list), {}, {}, Counter()
    for row in lines[lines.index("$Elements") + 2:lines.index("$EndElements")]:
        tag, kind, n, *data = map(int, row.split())
        if kind not in ORDER:
            assert kind in (8, 9, 10, 15)
            continue
        nodes = data[n:]
        assert len(set(nodes)) == len(nodes) == len(ORDER[kind])
        ids = [nodes[i] for i in ORDER[kind]]
        assert ids == report["viewport"][str(tag)], tag
        assert tag not in cells and all(i in points for i in ids)
        kinds[kind] += 1
        # Bottom ring, top ring, vertical edges, then the quadrilateral faces.
        k = 4 if kind == 12 else 3
        ring = [(i, (i+1) % k) for i in range(k)]
        pairs = ring + [(i+k, j+k) for i, j in ring] + [(i, i+k) for i in range(k)]
        edges = {}
        for (i, j), mid in zip(pairs, ids[2*k:]):
            edge = tuple(sorted((ids[i], ids[j])))
            assert middle.setdefault(edge, mid) == mid
            edges[edge] = mid
        cells[tag] = set(edges)
        centers = (22, 21, 23, 20, 24, 25) if k == 4 else (15, 16, 17, None, None)
        sides = [(i, j, j+k, i+k) for i, j in ring]
        for face, center in zip(sides + [range(k), range(k, 2*k)], centers):
            corners = frozenset(ids[i] for i in face)
            boundary = {e for e in edges if corners.issuperset(e)}
            full = corners.union(edges[e] for e in boundary)
            if center is not None:
                full = full.union([ids[center]])
            assert len(full) == (9 if len(face) == 4 else 6)
            faces[corners].append((kind, full, boundary))

    mixed = name == "hex27"
    assert set(kinds) == ({12, 13} if mixed else {13})
    assert len(cells) == len(report["viewport"]) == report["elements"]
    interfaces, exposed = 0, set()
    for owners in faces.values():
        if len(owners) == 1:
            exposed.update(owners[0][2])
        else:
            assert len(owners) == 2 and owners[0][1:] == owners[1][1:]
            if owners[0][0] != owners[1][0]:
                assert len(owners[0][1]) == 9
                interfaces += 1
    assert (interfaces > 0) == mixed
    ratios = {}
    for e in exposed:
        nodes = [points[i] for i in (*e, middle[e])]
        if all(abs(math.hypot(x-22, y-12) - 5) < 1.e-7 for x, y, _ in nodes):
            ratios[e] = bore_ratio(*nodes)
        else:
            assert any(all(abs(q[i] - value) < 1.e-7 for q in nodes)
                       for i, high in enumerate((44, 24, 10)) for value in (0, high))
            ratios[e] = 0.
    values = {tag: max(ratios[e] for e in edges & exposed)
              for tag, edges in cells.items() if edges & exposed}
    assert 0 < len(values) == report["measured"] < len(cells)
    assert report["threshold"] == .00002
    labels = sorted(tag for tag, value in values.items() if value > report["threshold"])
    mean, worst = math.fsum(values.values()) / len(values), max(values.values())
    assert labels and labels == sorted(map(int, report["tags"]))
    for key, value in (("mean", mean), ("worst", worst)):
        assert abs(report[key] - value) < 1.e-9, (key, report[key], value)
    print(f"E04I PASS {name}: {kinds[12]} HEX27 + {kinds[13]} WEDGE18, "
          f"{interfaces} mixed faces, all viewport slots and shared nodes, "
          f"{len(values)} measured, {len(labels)} labels, mean={mean:.12g}, worst={worst:.12g}")


if __name__ == "__main__":
    for mesh in ("hex27", "wedge18"):
        verify(Path(__file__).resolve().parents[1] / "docs/p0-e04i", mesh)

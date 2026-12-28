"""Independent TET10 check for the radius-5 bore, using only Python stdlib."""
import json
import math
from collections import Counter
from itertools import combinations
from pathlib import Path


def bore_ratio(a, b, mid):
    # The radial distance squared is a quartic. Find all its extrema by
    # splitting its cubic derivative into monotone intervals and bisecting.
    p = (a[0] - 22, a[1] - 12)
    u = tuple(4*m - 3*x - y for x, y, m in zip(a, b, mid))
    v = tuple(y - x - t for x, y, t in zip(a, b, u))

    def dot(x, y):
        return x[0]*y[0] + x[1]*y[1]

    c0, c1 = dot(p, u), dot(u, u) + 2*dot(p, v)
    c2, c3 = 3*dot(u, v), 2*dot(v, v)

    def slope(t):
        return c0 + t*(c1 + t*(c2 + t*c3))

    cuts = [0., 1.]
    disc = c2*c2 - 3*c3*c1
    if disc > 0 and c3:
        for sign in (-1, 1):
            x = (-c2 + sign*math.sqrt(disc)) / (3*c3)
            if 0 < x < 1:
                cuts.append(x)
    cuts.sort()
    candidates = cuts.copy()
    for lo, hi in zip(cuts, cuts[1:]):
        if slope(lo)*slope(hi) >= 0:
            continue
        for _ in range(56):
            x = (lo + hi) / 2
            if slope(lo)*slope(x) <= 0:
                hi = x
            else:
                lo = x
        candidates.append((lo + hi) / 2)

    def radial_gap(t):
        return abs(math.hypot(*(p[i] + t*(u[i] + t*v[i]) for i in (0, 1))) - 5)

    def speed(t):
        return math.hypot(*(x + 2*t*y for x, y in zip(u, v)))

    # Composite Simpson integration is independent of the application's
    # Gauss-Legendre quadrature.
    n = 256
    length = (speed(0) + speed(1) + math.fsum(
        (4 if i % 2 else 2)*speed(i/n) for i in range(1, n))) / (3*n)
    return max(map(radial_gap, candidates)) / length


def verify(folder):
    lines = (folder / "deviation.msh").read_text(encoding="utf-8").splitlines()
    report = json.loads((folder / "deviation.json").read_text(encoding="utf-8"))
    assert lines[lines.index("$MeshFormat") + 1].split()[:2] == ["2.2", "0"]
    points = {}
    for row in lines[lines.index("$Nodes") + 2:lines.index("$EndNodes")]:
        label, *coords = row.split()
        points[int(label)] = tuple(map(float, coords))
    faces, cells, middle = Counter(), {}, {}
    # Gmsh MSH 2.2 connectivity, including the final two edges in Gmsh order.
    pairs = ((0, 1), (1, 2), (2, 0), (0, 3), (2, 3), (1, 3))
    for row in lines[lines.index("$Elements") + 2:lines.index("$EndElements")]:
        tag, kind, n, *data = map(int, row.split())
        if kind != 11:
            assert kind in (8, 9, 15)
            continue
        nodes = data[n:]
        assert tag not in cells and len(set(nodes)) == len(nodes) == 10
        cells[tag] = sorted(nodes[:4])
        faces.update(combinations(cells[tag], 3))
        for (i, j), k in zip(pairs, nodes[4:]):
            edge = tuple(sorted((nodes[i], nodes[j])))
            assert middle.setdefault(edge, k) == k
    assert len(cells) == report["elements"] and max(faces.values()) == 2
    exposed = {e for f, count in faces.items() if count == 1 for e in combinations(f, 2)}
    ratios = {}
    for edge in exposed:
        a, b = map(points.get, edge)
        m = points[middle[edge]]
        if all(abs(math.hypot(x - 22, y - 12) - 5) < 1.e-7 for x, y, _ in (a, b, m)):
            ratios[edge] = bore_ratio(a, b, m)
        else:
            assert any(all(abs(q[i] - value) < 1.e-7 for q in (a, b, m))
                       for i, high in enumerate((44, 24, 10)) for value in (0, high))
            ratios[edge] = 0.
    values = {}
    for tag, corners in cells.items():
        hits = [ratios[e] for e in combinations(corners, 2) if e in ratios]
        if hits:
            values[tag] = max(hits)
    assert 0 < len(values) == report["measured"] < len(cells)
    assert report["threshold"] == .00002
    labels = sorted(tag for tag, value in values.items() if value > report["threshold"])
    mean = math.fsum(values.values()) / len(values)
    worst = max(values.values())
    print(f"E04H reference {len(cells)} TET10, {len(values)} boundary elements, "
          f"{len(labels)} labels > 0.000020, mean={mean:.12g}, worst={worst:.12g}")
    assert labels and labels == sorted(map(int, report["tags"]))
    for key, value in (("mean", mean), ("worst", worst)):
        assert abs(report[key] - value) < 1.e-9, (key, report[key], value)
    print("E04H PASS midside connectivity, all highlighted labels and statistics")


if __name__ == "__main__":
    verify(Path(__file__).resolve().parents[1] / "docs/p0-e04h")

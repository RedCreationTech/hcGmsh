"""Independently check biased WEDGE18 layers and their shared interface (E04O)."""
from collections import Counter, defaultdict
from pathlib import Path
import math
import sys


def progression(origin, length, count):
    ratio = 4 ** (-1 / (count - 1))
    return [origin + length * (1 - ratio**i) / (1 - ratio**count) for i in range(count + 1)]


def verify(path):
    lines = path.read_text(encoding="utf-8").splitlines()

    def rows(key):
        start = lines.index("$" + key) + 1
        data = lines[start+1:lines.index("$End" + key)]
        assert int(lines[start]) == len(data)
        return data

    assert rows("PhysicalNames") == ['3 1 "Left"', '3 2 "Right"']
    nodes = {}
    for row in rows("Nodes"):
        node, *xyz = row.split()
        nodes[int(node)] = tuple(map(float, xyz))

    levels = progression(0, 10, 4)
    profile = progression(30, 30, 8)
    xs = defaultdict(set)
    counts, volumes = Counter(), Counter()
    faces = defaultdict(dict)
    tol = 1e-6

    def layer(z):
        k = min(range(5), key=lambda i: abs(levels[i]-z))
        assert abs(levels[k]-z) < tol, z
        return k

    for row in rows("Elements"):
        tag, kind, n, *data = map(int, row.split())
        if kind in (8, 9, 10, 15):
            continue
        group, ids = data[0], data[n:]
        assert group in (1, 2) and kind == 13 and len(set(ids)) == len(ids) == 18
        xyz = [nodes[i] for i in ids]
        assert all(30*(group-1)-tol <= x <= 30*group+tol and -tol <= y <= 20+tol
                   and -tol <= z <= 10+tol for x, y, z in xyz)
        a, b, c, d, e, f = xyz[:6]
        lo, hi = layer(a[2]), layer(d[2])
        assert hi-lo == (1 if group == 1 else -1), tag
        counts[group] += 1
        for p, q in ((a, d), (b, e), (c, f)):
            assert math.dist(p[:2], q[:2]) < tol and layer(p[2]) == lo and layer(q[2]) == hi
            if group == 2 and abs(p[1]) < tol:
                xs[lo].add(p[0])
                xs[hi].add(q[0])
        area = ((b[0]-a[0])*(c[1]-a[1]) - (c[0]-a[0])*(b[1]-a[1])) / 2
        volume = area * (d[2]-a[2])
        assert volume > 0, tag
        volumes[group] += volume

        shared = frozenset(i for i in ids if abs(nodes[i][0]-30) < tol)
        corners = shared.intersection(ids[:6])
        if len(corners) <= 2:
            continue
        assert len(corners) == 4 and len(shared) == 9 and group not in faces[corners]
        y0, y1 = sorted({nodes[i][1] for i in corners})
        z0, z1 = sorted({nodes[i][2] for i in corners})
        for y in (y0, (y0+y1)/2, y1):
            for z in (z0, (z0+z1)/2, z1):
                assert min(math.dist(nodes[i], (30, y, z)) for i in shared) < tol
        faces[corners][group] = (shared, (y1-y0)*(z1-z0))

    for k in range(5):
        assert len(xs[k]) == 9 and max(abs(x-u) for x, u in zip(sorted(xs[k]), profile)) < tol, xs[k]
    shared, total = set(), 0.
    for owners in faces.values():
        assert set(owners) == {1, 2} and owners[1] == owners[2]
        ids, size = owners[1]
        shared.update(ids)
        total += size
    assert len(faces) == 16 and len(shared) == 81 and abs(total-200) < tol
    for group in (1, 2):
        assert abs(volumes[group]-6000) < tol
        print("Left +Z" if group == 1 else "Right -Z", counts[group], "WEDGE18, volume", volumes[group])
    print("E04O PASS", path.name, "8 x 4 divisions, ratio 4, 16 matching faces, 81 shared nodes, area", total)


if __name__ == "__main__":
    default = Path(__file__).resolve().parents[1]/"docs/p0-e04o/bias_sweep.msh"
    verify(Path(sys.argv[1]) if len(sys.argv) > 1 else default)

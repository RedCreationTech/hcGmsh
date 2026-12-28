"""Recompute the E04L volumes and common quadratic faces from ASCII MSH."""
from collections import Counter, defaultdict
from pathlib import Path
import math
import sys


def verify(path):
    lines = path.read_text(encoding="utf-8").splitlines()

    def section(name):
        first = lines.index("$" + name) + 1
        rows = lines[first + 1:lines.index("$End" + name)]
        assert len(rows) == int(lines[first])
        return rows

    assert lines[lines.index("$MeshFormat") + 1].split()[:2] == ["2.2", "0"]
    names = {}
    for line in section("PhysicalNames"):
        dim, tag, name = line.split()
        if dim == "3":
            names[int(tag)] = name.strip('"')
    assert names == {1: "Left", 2: "Right"}
    points = {}
    for line in section("Nodes"):
        tag, *xyz = line.split()
        points[int(tag)] = tuple(map(float, xyz))

    # Signed area of each translated source polygon.
    def area(vertices, axes):
        a, b = axes
        return sum(p[a]*q[b] - p[b]*q[a]
                   for p, q in zip(vertices, vertices[1:]+vertices[:1])) / 2

    volumes, counts, faces = Counter(), Counter(), defaultdict(dict)
    tol = 1.e-6
    for line in section("Elements"):
        tag, kind, n, *data = map(int, line.split())
        if kind in (8, 9, 10, 15):
            continue
        group, ids = data[0], data[n:]
        assert group in names and kind in (12, 13)
        assert len(set(ids)) == len(ids) == (27 if kind == 12 else 18)
        xyz = [points[node] for node in ids]
        assert all(30*(group-1)-tol <= x <= 30*group+tol and
                   -tol <= y <= 20+tol and -tol <= z <= 10+tol for x, y, z in xyz)
        counts[group, kind] += 1
        k = 4 if kind == 12 else 3
        bottom, top = xyz[:k], xyz[k:2*k]
        dz = top[0][2]-bottom[0][2]
        for low, high in zip(bottom, top):
            assert math.dist(low[:2], high[:2]) < tol
            assert abs(low[2]-bottom[0][2]) < tol and abs(high[2]-top[0][2]) < tol
        volume = area(bottom, (0, 1))*dz
        assert volume > 0
        volumes[group] += volume
        # Detect the interface from coordinates, independently of the renderer.
        shared = frozenset(i for i in ids if abs(points[i][0]-30) < tol)
        corners = [i for i in ids[:2*k] if i in shared]
        if len(corners) <= 2:
            continue
        assert len(corners) == 4 and len(shared) == 9
        key = frozenset(corners)
        assert group not in faces[key]
        y, z = (sorted({round(points[i][j], 7) for i in corners}) for j in (1, 2))
        assert len(y) == len(z) == 2
        grid = {(a, b) for a in (*y, sum(y)/2) for b in (*z, sum(z)/2)}
        assert all(min(math.dist(points[i][1:], q) for i in shared) < tol for q in grid)
        faces[key][group] = (shared, (y[1]-y[0])*(z[1]-z[0]), kind)

    assert counts[1, 12] > counts[1, 13] and counts[2, 13] and not counts[2, 12]
    for group, name in names.items():
        assert abs(volumes[group]-6000) < tol
        print(name, counts[group, 12], "HEX27", counts[group, 13], "WEDGE18",
              "volume", round(volumes[group], 6))
    shared, surface, mixed = set(), 0., 0
    for owners in faces.values():
        assert set(owners) == {1, 2} and owners[1][:2] == owners[2][:2]
        nodes, size, kind = owners[1]
        shared.update(nodes)
        surface += size
        mixed += kind != owners[2][2]
    assert abs(surface-200) < tol and mixed
    print("E04L PASS", len(faces), "nine-node faces,", mixed, "hex/wedge pairs,",
          len(shared), "shared nodes, area", round(surface, 6))


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    verify(Path(sys.argv[1]) if len(sys.argv) > 1 else root/"docs/p0-e04l/shape_sweep.msh")

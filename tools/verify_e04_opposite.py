"""Check E04N stacking direction and conforming interfaces from ASCII MSH."""
from collections import Counter, defaultdict
from pathlib import Path
import math
import sys


def verify(path, quadratic):
    lines = path.read_text(encoding="utf-8").splitlines()

    def rows(key):
        start = lines.index("$" + key) + 1
        data = lines[start+1:lines.index("$End" + key)]
        assert int(lines[start]) == len(data)
        return data

    assert lines[lines.index("$MeshFormat")+1].split()[:2] == ["2.2", "0"]
    names = {int(group): name for dim, group, name in
             (row.split() for row in rows("PhysicalNames")) if dim == "3"}
    assert names == {1: '"Left"', 2: '"Right"'}
    points = {}
    for row in rows("Nodes"):
        tag, *xyz = row.split()
        points[int(tag)] = tuple(map(float, xyz))

    counts, volumes = Counter(), Counter()
    interface = defaultdict(dict)
    tol = 1.e-6
    for row in rows("Elements"):
        tag, kind, n, *data = map(int, row.split())
        if kind in (1, 2, 3, 8, 9, 10, 15):
            continue
        group, ids = data[0], data[n:]
        assert group in names and kind in ((12, 13) if quadratic else (5, 6))
        assert len(set(ids)) == len(ids) == {5: 8, 6: 6, 12: 27, 13: 18}[kind]
        brick = kind in (5, 12)
        counts[group, brick] += 1
        xyz = [points[i] for i in ids]
        assert all(30*(group-1)-tol <= x <= 30*group+tol and -tol <= y <= 20+tol
                   and -tol <= z <= 10+tol for x, y, z in xyz)
        k = 4 if brick else 3
        start, end = xyz[:k], xyz[k:2*k]
        dz = 5 if group == 1 else -5
        for p, q in zip(start, end):
            assert math.dist(p[:2], q[:2]) < tol and abs(q[2]-p[2]-dz) < tol, tag
            assert abs(p[2]-start[0][2]) < tol
        # Reversing the layer order must also reverse the end polygon winding.
        area = sum(p[0]*q[1]-p[1]*q[0] for p, q in zip(start, start[1:]+start[:1]))/2
        assert area*dz > 0, tag
        volumes[group] += area*dz
        shared = frozenset(i for i in ids if abs(points[i][0]-30) < tol)
        corners = frozenset(ids[:2*k]) & shared
        if len(corners) <= 2:
            continue
        assert len(corners) == 4 and group not in interface[corners]
        y, z = (sorted({round(points[i][axis], 7) for i in corners}) for axis in (1, 2))
        assert len(y) == len(z) == 2
        size = (y[1]-y[0])*(z[1]-z[0])
        if quadratic:
            y.append(sum(y)/2)
            z.append(sum(z)/2)
        assert len(shared) == len(y)*len(z)
        for a in y:
            for b in z:
                assert min(math.dist((a, b), points[i][1:]) for i in shared) < tol
        interface[corners][group] = (shared, size)

    assert counts[2, True] > counts[2, False] > 0
    if quadratic:
        assert not counts[1, True] and counts[1, False]
    else:
        assert counts[1, True] > counts[1, False]
    shared, total = set(), 0.
    for owners in interface.values():
        assert set(owners) == {1, 2} and owners[1] == owners[2]
        ids, size = owners[1]
        shared.update(ids)
        total += size
    assert abs(total-200) < tol
    for group, label in names.items():
        assert abs(volumes[group]-6000) < tol
        print(label, "+Z" if group == 1 else "-Z", counts[group, True], "hex",
              counts[group, False], "wedge, volume", round(volumes[group], 6))
    print("E04N PASS", path.name, len(interface), "matching faces,",
          len(shared), "shared nodes, area", round(total, 6))


if __name__ == "__main__":
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1]/"docs/p0-e04n"
    verify(folder/"opposite_linear.msh", False)
    verify(folder/"opposite_sweep.msh", True)

"""Recompute E04L/E04M sweep paths, volumes and common quadratic faces from ASCII MSH."""
from collections import Counter, defaultdict
from pathlib import Path
import math
import argparse


def verify(path, paths=False):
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
    expected = {1: "Left", 2: "Right"}
    if paths:
        expected[3] = "Separate"
    assert names == expected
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
    layers = defaultdict(Counter)
    sections = defaultdict(Counter)
    tol = 1.e-6
    for line in section("Elements"):
        tag, kind, n, *data = map(int, line.split())
        if kind in (1, 2, 3, 8, 9, 10, 15):
            continue
        group, ids = data[0], data[n:]
        assert group in names
        if group == 3:
            assert kind == 6 and len(set(ids)) == len(ids) == 6
            xyz = [points[i] for i in ids]
            assert all(72-tol <= x <= 102+tol and -tol <= y <= 20+tol and
                       -tol <= z <= 10+tol for x, y, z in xyz)
            dx = xyz[3][0] - xyz[0][0]
            assert abs(dx+6) < tol, (tag, dx)
            for low, high in zip(xyz[:3], xyz[3:]):
                assert math.dist(low[1:], high[1:]) < tol
                assert abs(low[0]-xyz[0][0]) < tol and abs(high[0]-xyz[3][0]) < tol
            volume = area(xyz[:3], (1, 2))*dx
            assert volume > 0
            volumes[group] += volume
            counts[group, kind] += 1
            layers[group][round(xyz[0][0], 6)] += 1
            for start in (0, 3):
                sections[round(xyz[start][0], 6)][frozenset(ids[start:start+3])] += 1
            continue
        assert kind in (12, 13)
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
        if paths:
            assert abs(abs(dz)-5) < tol
            layers[group][round(min(top[0][2], bottom[0][2]), 6)] += 1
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
    if paths:
        assert set(layers[1]) == set(layers[2]) == {0, 5}
        assert set(layers[3]) == {102, 96, 90, 84, 78}
        assert set(sections) == {102, 96, 90, 84, 78, 72}
        for group in names:
            assert len(set(layers[group].values())) == 1
        for x, nodes in sections.items():
            assert len(nodes) == layers[3][102]
            assert set(nodes.values()) == ({1} if x in (72, 102) else {2})
    for group, name in names.items():
        assert abs(volumes[group]-6000) < tol
        if group == 3:
            print(name, counts[group, 6], "WEDGE6 along -X, 5 layers, volume", round(volumes[group], 6))
            continue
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
    print("E04M PASS" if paths else "E04L PASS", len(faces), "nine-node faces,", mixed, "hex/wedge pairs,",
          len(shared), "shared nodes, area", round(surface, 6))


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--paths", action="store_true", help="Check the E04M three-region mesh")
    parser.add_argument("mesh", type=Path, nargs="?")
    args = parser.parse_args()
    default = "p0-e04m/path_sweep.msh" if args.paths else "p0-e04l/shape_sweep.msh"
    verify(args.mesh or root/"docs"/default, args.paths)

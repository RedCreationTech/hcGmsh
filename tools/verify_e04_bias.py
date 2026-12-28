"""Independently check biased WEDGE18 layers and their shared interface (E04O, E04P)."""
from collections import Counter, defaultdict
from pathlib import Path
import math
import argparse


def progression(origin, length, count):
    ratio = 4 ** (-1 / (count - 1))
    return [origin + length * (1 - ratio**i) / (1 - ratio**count) for i in range(count + 1)]


def check_double(values, count, centre_dense):
    lengths = [b-a for a, b in zip(values, values[1:])]
    assert len(lengths) == count and min(lengths) > 0, lengths
    assert max(abs(a-b) for a, b in zip(lengths, reversed(lengths))) < 1.e-6
    half = lengths[:(count+1)//2]
    assert all((b < a if centre_dense else b > a) for a, b in zip(half, half[1:]))
    assert abs(max(lengths)/min(lengths)-4) < 1.e-5, lengths
    if centre_dense:
        assert abs(min(lengths)-.86) < .005 and abs(max(lengths)-3.44) < .005
    print("centre" if centre_dense else "ends", "intervals", [round(x, 6) for x in lengths])


def verify(path, double=False):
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

    layers = 5 if double else 4
    elements = list(rows("Elements"))
    if double:
        # Use only the first six prism vertices. Quadratic midsides are
        # not extra intervals. No seed parameters are read from the GUI.
        zs = set()
        for row in elements:
            _, kind, n, *data = map(int, row.split())
            if kind == 13:
                zs.update(round(nodes[i][2], 8) for i in data[n:n+6])
        levels = sorted(zs)
        check_double(levels, layers, True)
    else:
        levels = progression(0, 10, layers)
    profile = progression(30, 30, 8)
    xs = defaultdict(set)
    counts, volumes = Counter(), Counter()
    faces = defaultdict(dict)
    tol = 1e-6

    def layer(z):
        k = min(range(layers+1), key=lambda i: abs(levels[i]-z))
        assert abs(levels[k]-z) < tol, z
        return k

    for row in elements:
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

    if double:
        profile = sorted(xs[0])
        check_double(profile, 8, False)
        assert abs(profile[0]-30) < tol and abs(profile[-1]-60) < tol
    for k in range(layers+1):
        assert len(xs[k]) == 9 and max(abs(x-u) for x, u in zip(sorted(xs[k]), profile)) < tol, xs[k]
    shared, total = set(), 0.
    for owners in faces.values():
        assert set(owners) == {1, 2} and owners[1] == owners[2]
        ids, size = owners[1]
        shared.update(ids)
        total += size
    assert len(faces) == 4*layers and len(shared) == 9*(2*layers+1) and abs(total-200) < tol
    for group in (1, 2):
        assert abs(volumes[group]-6000) < tol
        print("Left +Z" if group == 1 else "Right -Z", counts[group], "WEDGE18, volume", volumes[group])
    print("E04P PASS" if double else "E04O PASS", path.name, f"8 x {layers} divisions, ratio 4,",
          len(faces), "matching faces,", len(shared), "shared nodes, area", total)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--double", action="store_true", help="Validate E04P double bias")
    parser.add_argument("mesh", nargs="?", type=Path)
    args = parser.parse_args()
    relative = "p0-e04p/double_sweep.msh" if args.double else "p0-e04o/bias_sweep.msh"
    verify(args.mesh or Path(__file__).resolve().parents[1]/"docs"/relative, args.double)

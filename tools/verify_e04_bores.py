"""Check E04Q and E04U swept holes, arc spacing, stack orientation and common interface."""
from collections import Counter, defaultdict
from pathlib import Path
import math
import argparse


def arc(a, b, t0, t1):
    # Composite Simpson quadrature of parametric speed, independent of Gmsh.
    def speed(t):
        return math.hypot(a * math.sin(t), b * math.cos(t))
    h = (t1 - t0) / 128
    return h / 3 * (speed(t0) + speed(t1) + sum(
        (4 if i % 2 else 2) * speed(t0 + h * i) for i in range(1, 128)))


def verify(path, pins=False):
    # With five layers, 18% is the first node and 68% is the third.
    levels = [0, 1.8, 4.3, 6.8, 8.4, 10] if pins else [0, 2.5, 5, 7.5, 10]
    sections = sorted(levels + [(a+b)/2 for a,b in zip(levels, levels[1:])])

    def level(z, heights):
        k = min(range(len(heights)), key=lambda j: abs(z-heights[j]))
        assert abs(z-heights[k]) < 1.e-6, (z, heights)
        return k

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
    bores = {1: (15, 5, 5, 16, 2.5), 2: (45, 7, 4, 20, 2)}
    rims = defaultdict(dict)
    wall_nodes = defaultdict(set)
    sides = Counter()
    interface = defaultdict(dict)
    volumes, totals = Counter(), Counter()
    tol = 1.e-6
    for row in rows("Elements"):
        tag, kind, n, *data = map(int, row.split())
        if kind in (8, 9, 10, 15):
            continue
        group, ids = data[0], data[n:]
        cx, rx, ry, _, _ = bores[group]
        assert kind == 13 and len(set(ids)) == len(ids) == 18
        xyz = [nodes[i] for i in ids]
        a, b, c, d, e, f = xyz[:6]
        k0 = level(a[2], levels)
        k1 = k0 + (1 if group == 1 else -1)
        assert 0 <= k1 < len(levels)
        dz = levels[k1] - levels[k0]
        for p, q in ((a, d), (b, e), (c, f)):
            assert math.dist(p[:2], q[:2]) < tol and abs(q[2]-p[2]-dz) < tol
            assert abs(p[2]-a[2]) < tol
        area = ((b[0]-a[0])*(c[1]-a[1]) - (c[0]-a[0])*(b[1]-a[1]))/2
        assert area*dz > 0, tag
        volumes[group] += area*dz
        totals[group] += 1
        for i in ids:
            x, y, z = nodes[i]
            if abs(math.hypot((x-cx)/rx, (y-12)/ry)-1) < 1.e-5:
                wall_nodes[group, level(z, sections)].add(i)
        for i in ids[:6]:
            x, y, z = nodes[i]
            assert cx-15-tol <= x <= cx+15+tol and -tol <= y <= 24+tol
            k = level(z, levels)
            u, v = (x-cx)/rx, (y-12)/ry
            r = math.hypot(u, v)
            assert r >= 1-tol, (tag, i)
            if r <= 1+tol:
                t = math.atan2(v, u) % math.tau
                rims[group, k][i] = 0 if abs(t-math.tau) < tol else t
        for j in range(3):
            h = (j+1) % 3
            face = frozenset((ids[j], ids[h], ids[j+3], ids[h+3]))
            sides[face] += 1
            if all(abs(nodes[i][0]-30) < tol for i in face):
                same = frozenset(i for i in ids if abs(nodes[i][0]-30) < tol)
                assert len(same) == 9 and group not in interface[face]
                interface[face][group] = same
    assert all(n in (1, 2) for n in sides.values())
    for group, (cx, rx, ry, count, ratio) in bores.items():
        for k in range(len(sections)):
            assert len(wall_nodes[group,k]) == 2*count, (group,k,len(wall_nodes[group,k]))
        previous = None
        for k in range(len(levels)):
            angles = rims[group, k]
            assert len(angles) == count, (group, k, len(angles))
            ring = sorted(angles, key=angles.get)
            ts = [angles[i] for i in ring]
            if previous:
                for i in range(count):
                    h = (i+1) % count
                    wall = frozenset((ring[i], ring[h], previous[i], previous[h]))
                    assert sides[wall] == 1, (group, k, i, "missing wall or filled bore")
                assert max(math.dist(nodes[i][:2], nodes[j][:2])
                           for i, j in zip(ring, previous)) < tol
            previous = ring
        dt = ts + [ts[0]+math.tau]
        lengths = [arc(rx, ry, a, b) for a, b in zip(dt, dt[1:])]
        actual = max(lengths)/min(lengths)
        if pins:
            # Both rings have independently chosen counts. Measure from
            # the seam in CAD arc length, not the ellipse parameter angle.
            assert abs(ts[0]) < tol
            arc_fractions = [sum(lengths[:i])/sum(lengths) for i in range(count)]
            # GUI tour checks the direction on the original CAD edges.
            # Both start at +X. Circle 10 runs CCW, B-spline 21 clockwise.
            if group == 2:
                arc_fractions = [0.] + [1-v for v in reversed(arc_fractions[1:])]
            for target in (.17, .62):
                assert min(abs(v-target) for v in arc_fractions) < 1.e-6, arc_fractions
            assert all(max(a/b, b/a) <= 2+tol for a,b in zip(lengths, lengths[1:]))
            print("arc fractions", group, [round(v, 6) for v in arc_fractions])
        else:
            half = lengths[:count//2]
            assert all((a < b if group == 1 else a > b) for a, b in zip(half, half[1:]))
            assert max(abs(a-b) for a, b in zip(lengths, reversed(lengths))) < .001
            assert abs(actual-ratio) < .001, (actual, lengths)
        # Compare corner-based prism volumes to the same chordal boundary.
        cut = .5*rx*ry*sum(math.sin(b-a) for a, b in zip(dt, dt[1:]))
        assert abs(volumes[group]-10*(720-cut)) < .001
        print("Left +Z" if group == 1 else "Right -Z", totals[group], "WEDGE18,",
              count, "arcs, ratio", round(actual, 6), "wall faces", count*(len(levels)-1),
              "corner volume", round(volumes[group], 6))
    common, area = set(), 0.
    for face, owners in interface.items():
        assert owners[1] == owners[2]
        common.update(owners[1])
        y = [nodes[i][1] for i in face]
        z = [nodes[i][2] for i in face]
        area += (max(y)-min(y))*(max(z)-min(z))
    assert abs(area-240) < tol
    # The 24 mm shared edge has eight 3 mm intervals. Quadratic nodes
    # double the intervals along each axis of the common surface.
    assert len(interface) == 8 * (len(levels)-1)
    assert len(common) == 17 * len(sections)
    print("E04U PASS" if pins else "E04Q PASS", len(interface), "matching faces,", len(common), "shared nodes, area", area)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pins", action="store_true", help="Check E04U curved pins and nonuniform layer heights")
    parser.add_argument("mesh", nargs="?", type=Path)
    args = parser.parse_args()
    default = "p0-e04u/pinned_sweep.msh" if args.pins else "p0-e04q/bore_sweep.msh"
    verify(args.mesh or Path(__file__).resolve().parents[1]/"docs"/default, args.pins)

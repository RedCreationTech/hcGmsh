"""Check E04T's exported MSH 2 mesh without using desktop seed metadata."""
import argparse
from collections import Counter
from pathlib import Path


def verify(path):
    lines = path.read_text(encoding="utf-8").splitlines()

    def rows(section):
        start = lines.index("$" + section) + 1
        data = lines[start + 1:lines.index("$End" + section)]
        assert int(lines[start]) == len(data)
        return data

    assert rows("PhysicalNames") == ['2 1 "Pinned"']
    nodes = {}
    for row in rows("Nodes"):
        tag, x, y, z = row.split()
        assert abs(float(z)) < 1.e-7 and int(tag) not in nodes
        nodes[int(tag)] = (float(x), float(y))
    assert len(set(nodes.values())) == len(nodes) == 81

    edges = Counter()
    area = 0.
    quads = 0
    used = set()
    for row in rows("Elements"):
        _, kind, n, *data = map(int, row.split())
        assert kind == 3 and data[0] == 1 and n >= 1
        quad = data[n:]
        assert len(quad) == len(set(quad)) == 4
        quads += 1
        used.update(quad)
        for i, node in enumerate(quad):
            nxt = quad[(i + 1) % 4]
            edges[tuple(sorted([node, nxt]))] += 1
            x, y = nodes[node]
            u, v = nodes[nxt]
            a, b = nodes[quad[i - 1]]
            assert (u - x) * (b - y) - (v - y) * (a - x) > 0
            area += (x * v - u * y) / 2
    assert used == set(nodes) and quads == 64 and abs(area - 600) < 1.e-5
    assert Counter(edges.values()) == {1: 32, 2: 112}

    def intervals(axis, offset, positions, limit):
        boundary = sorted((p[1 - axis], node) for node, p in nodes.items()
                          if abs(p[axis] - offset) < 1.e-6)
        assert len(boundary) == 9
        for target in positions:
            assert any(abs(x - target) < 1.e-5 for x, _ in boundary), boundary
        widths = []
        for (x, a), (y, b) in zip(boundary, boundary[1:]):
            assert edges[tuple(sorted([a, b]))] == 1 and y > x
            widths.append(y - x)
        if limit:
            assert all(max(u / v, v / u) <= limit + 1.e-5
                       for u, v in zip(widths, widths[1:]))
        print("xy"[axis], offset, "intervals", [round(v, 6) for v in widths])
        return widths

    intervals(1, 0, [0, 11.1, 21, 30], 1.5)
    intervals(1, 20, [0, 17.4, 30], 1.3)
    intervals(0, 0, [0, 20], None)
    right = intervals(0, 30, [0, 20], None)
    assert all(abs(a - b) < 1.e-5 for a, b in zip(right, reversed(right)))
    assert abs(right[3] / right[0] - 2) < 1.e-5
    print("E04T PASS 64 QUAD4, 81 nodes, area 600, pins 37%+70% and 42%, double bias 2")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mesh", nargs="?", type=Path,
                        default=Path(__file__).resolve().parents[1] / "docs/p0-e04t/pinned_seeds.msh")
    verify(parser.parse_args().mesh)

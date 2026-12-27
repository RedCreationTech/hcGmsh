"""Independently walk the lower boundary of the E04E MSH 2.2 surface."""
import argparse
import csv
import math
from collections import Counter, defaultdict
from pathlib import Path


def lower_boundary(path):
    lines = path.read_text(encoding="utf-8").splitlines()
    if lines[lines.index("$MeshFormat") + 1].split()[:2] != ["2.2", "0"]:
        raise ValueError("Expected ASCII MSH 2.2")
    nodes = {}
    for line in lines[lines.index("$Nodes") + 2:lines.index("$EndNodes")]:
        label, *xyz = line.split()
        point = tuple(map(float, xyz))
        if len(point) != 3 or not all(map(math.isfinite, point)):
            raise ValueError(f"Invalid node {label}")
        nodes[int(label)] = point
    counts = Counter()
    for line in lines[lines.index("$Elements") + 2:lines.index("$EndElements")]:
        _, kind, tags, *data = map(int, line.split())
        cell = data[tags:]
        if kind not in (2, 3) or len(cell) != kind + 1:
            raise ValueError("Expected first-order surface elements only")
        for a, b in zip(cell, cell[1:] + cell[:1]):
            counts[min(a, b), max(a, b)] += 1
    adjacent = defaultdict(set)
    for (a, b), n in counts.items():
        if n > 2:
            raise ValueError(f"Non-manifold edge {a}-{b}")
        if n == 1:
            adjacent[a].add(b)
            adjacent[b].add(a)
    if any(len(neighbors) != 2 for neighbors in adjacent.values()):
        raise ValueError("Broken boundary")
    start, = [k for k in adjacent if math.dist(nodes[k], (0, 0, 0)) < 1e-8]
    end, = [k for k in adjacent if math.dist(nodes[k], (17, 0, 0)) < 1e-8]
    current, = [k for k in adjacent[start] if nodes[k][0] > 1e-6]
    previous = start
    visited = {start}
    while current != end:
        if current in visited:
            raise ValueError("Right endpoint is unreachable")
        visited.add(current)
        yield current, nodes[current]
        following, = adjacent[current] - {previous}
        previous, current = current, following


def verify(path):
    rows = []
    for i, (tag, point) in enumerate(lower_boundary(path), 1):
        d = i / 5
        if i <= 48:
            x, y = d, 0
        elif i <= 68:
            x, y = 9.6, 9.6 - d
        elif i <= 89:
            x, y = 9.8, d - 17.8
        else:
            x, y = d - 8, 0
        error = math.dist(point, (x, y, 0))
        if error >= 1e-9:
            raise ValueError(f"Position {i}, node {tag}, error {error:g} mm")
        rows.append((i, tag, x, y, *point, error))
    if len(rows) != 124:
        raise ValueError(f"Expected 124 interior nodes, found {len(rows)}")
    return rows


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mesh", type=Path, nargs="?",
                        default=Path(__file__).resolve().parents[1] / "docs/p0-e04e/fold.msh")
    parser.add_argument("--csv", type=Path, help="Write a new coordinate table")
    args = parser.parse_args()
    rows = verify(args.mesh)
    if args.csv:
        with args.csv.open("x", encoding="utf-8", newline="") as output:
            table = csv.writer(output, lineterminator="\n")
            table.writerow(["index", "node_id", "expected_x_mm", "expected_y_mm",
                            "x_mm", "y_mm", "z_mm", "distance_mm"])
            table.writerows(rows)
    print(f"E04E PASS connected boundary, {len(rows)} nodes, max error {max(r[-1] for r in rows):.6g} mm")

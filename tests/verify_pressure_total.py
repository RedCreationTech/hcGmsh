"""Recompute E05P areas and force balance independently from the exported input."""
from collections import Counter, defaultdict
from itertools import combinations
from math import fsum, hypot, isclose
from pathlib import Path
import re
import shlex

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "docs/p0-e05p"


def reference_areas():
    mesh = (ROOT / "tests/fixtures/cae/bar.msh").read_text(encoding="utf-8")

    def section(name):
        lines = mesh.split("$" + name + "\n")[1].split("$End" + name)[0].splitlines()
        if len(lines) != int(lines[0]) + 1:
            raise ValueError(f"Truncated {name}")
        return lines[1:]

    names = {int(i): label for dim, i, label in map(shlex.split, section("PhysicalNames"))
             if dim == "2" and label in ("right", "ysym")}
    points = {int(i): (float(x), float(y), float(z))
              for i, x, y, z in map(str.split, section("Nodes"))}
    surfaces = defaultdict(set)
    owners = Counter()
    for element in section("Elements"):
        _, kind, ntags, *row = map(int, element.split())
        nodes = tuple(sorted(row[ntags:]))
        if kind == 4:
            owners.update(combinations(nodes, 3))
        elif kind == 2 and row[0] in names:
            group = surfaces[names[row[0]]]
            if nodes in group:
                raise ValueError("Repeated triangle")
            group.add(nodes)

    def area(face):
        if owners[face] != 1:
            raise ValueError("Expected one adjacent tetrahedron")
        a, b, c = (points[i] for i in face)
        u = [x - y for x, y in zip(b, a)]
        v = [x - y for x, y in zip(c, a)]
        return hypot(*(u[i-1] * v[i] - v[i-1] * u[i] for i in range(3))) / 2

    return {label: fsum(map(area, faces)) for label, faces in surfaces.items()}


def main():
    areas = reference_areas()
    checks = (DOC / "checks.txt").read_text(encoding="utf-8")
    for name, magnitude, expected in [("right", 10, 4000), ("ysym", 10, 200), ("ysym", -15, -300)]:
        if not isclose(areas[name] * expected, magnitude, rel_tol=1e-12):
            raise ValueError(f"Unexpected force on {name}")
        if f"MCP and input {name} total {magnitude} factor {expected}\n" not in checks:
            raise ValueError(f"Missing recorded factor for {name}")
    block = (DOC / "pressure.i").read_text(encoding="utf-8")
    if not re.fullmatch(r"\[BCs\]\s+\[Pressure\]\s+\[Press\]\s+boundary = ysym\s+"
                        r"factor = -300\s+\[\]\s+\[\]\s+\[\]\s*", block):
        raise ValueError(f"Unexpected pressure action {block}")
    print("Pressure PASS right area 0.0025, ysym area 0.05, signed force -15, factor -300")


if __name__ == "__main__":
    main()

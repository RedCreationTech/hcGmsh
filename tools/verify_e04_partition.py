"""Verify E04K's three quadratic beam regions directly from ASCII MSH 2.2."""
from collections import Counter, defaultdict
from itertools import combinations
import json
import math
import re
from zipfile import ZipFile
from pathlib import Path


def check_project(path, groups):
    # This fixture has a fixed YAML layout. Read the two embedded JSON layers
    # directly so offline verification does not require a YAML dependency.
    with ZipFile(path) as z:
        assert z.testzip() is None and len(z.namelist()) == 8
        text = z.read("partitiontypes.gmp.yaml").decode()
        for file in re.findall(r"^\s+(?:brep|mesh|input_path): (\.work/.+)$", text, re.M):
            assert file in z.namelist()
        folder = ".work/case/partitiontypes/"
        deck = z.read(folder+"partitiontypes.i").decode()
        mesh = re.search(r"^  file = (.+)$", deck, re.M).group(1)
        assert folder + mesh in z.namelist()
    raw = re.search(r"^  mesh_controls_json: (.+)$", text, re.M).group(1)
    records = json.loads(json.loads(raw))["elementTypes"]
    part = re.search(r"^  Parts:\n    - id: (.+)$", text, re.M).group(1)
    chain = re.findall(r"^    - id: (.+)\n      name: (.+)\n      kind: Features$", text, re.M)
    assert len(chain) == 3
    base, first, second = [item[0] for item in chain]
    assert set(records) == {part} and set(records[part]) == {base, first}
    assert list(records[part][base].values()) == [[2, 2]]
    assert records[part][first] == {groups["upper"]: [2, 0]}
    assert second not in records[part]
    assert all(label in text for label in groups.values())
    print("E04K PASS portable project, base quadratic heat, only upper flange overridden")


def verify(path):
    lines = path.read_text(encoding="utf-8").splitlines()
    assert lines[lines.index("$MeshFormat") + 1].split()[:2] == ["2.2", "0"]
    labels = {}
    for row in lines[lines.index("$PhysicalNames") + 2:lines.index("$EndPhysicalNames")]:
        dim, group, label = row.split()
        if dim == "3":
            labels[int(group)] = label.strip('"')
    assert len(labels) == len(set(labels.values())) == 3
    points = {}
    for row in lines[lines.index("$Nodes") + 2:lines.index("$EndNodes")]:
        tag, *xyz = row.split()
        points[int(tag)] = tuple(map(float, xyz))

    def delta(a, b):
        return [u-v for u, v in zip(a, b)]

    def cross(a, b):
        return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]

    volumes, counts, middle = Counter(), Counter(), {}
    groups, surfaces = {}, defaultdict(list)
    pairs = ((0, 1), (1, 2), (0, 2), (0, 3), (2, 3), (1, 3))
    tol = 1.e-6
    for row in lines[lines.index("$Elements") + 2:lines.index("$EndElements")]:
        tag, kind, n, *data = map(int, row.split())
        if kind in (8, 9, 15):
            continue
        nodes = data[n:]
        assert kind == 11 and len(set(nodes)) == len(nodes) == 10, (tag, kind)
        group = data[0]
        assert group in labels
        a, b, c, d = [points[k] for k in nodes[:4]]
        det = sum(x*y for x, y in zip(cross(delta(b, a), delta(c, a)), delta(d, a)))
        assert det > 0
        y = (a[1]+b[1]+c[1]+d[1])/4
        region = "web" if abs(y) < 40 else "upper" if y > 0 else "lower"
        assert groups.setdefault(region, group) == group
        for k in nodes:
            x, y, z = points[k]
            assert -tol <= z <= 200+tol and abs(x) <= (5 if region == "web" else 30)+tol
            lo, hi = {"web": (-40, 40), "upper": (40, 50), "lower": (-50, -40)}[region]
            assert lo-tol <= y <= hi+tol
        volumes[region] += det/6
        counts[region] += 1
        for (i, j), mid in zip(pairs, nodes[4:]):
            edge = tuple(sorted((nodes[i], nodes[j])))
            assert middle.setdefault(edge, mid) == mid
            assert math.dist(points[mid], [(u+v)/2 for u, v in zip(points[edge[0]], points[edge[1]])]) < tol
        for face in combinations(sorted(nodes[:4]), 3):
            if all(abs(abs(points[k][1])-40) < tol and abs(points[k][0]) <= 5+tol for k in face):
                surfaces[face].append(region)
    assert len(set(groups.values())) == 3
    for region, target in (("web", 160000), ("upper", 120000), ("lower", 120000)):
        assert abs(volumes[region]-target) < .001
        print(region, labels[groups[region]], counts[region], "TET10", round(volumes[region], 3))
    area, shared = Counter(), defaultdict(set)
    for face, regions in surfaces.items():
        a, b, c = [points[k] for k in face]
        assert abs(a[1]-b[1]) < tol and abs(a[1]-c[1]) < tol
        side = "upper" if a[1] > 0 else "lower"
        assert sorted(regions) == sorted(("web", side))
        shared[side].update(face)
        shared[side].update(middle[e] for e in combinations(face, 2))
        area[side] += math.hypot(*cross(delta(b, a), delta(c, a)))/2
    for side in ("upper", "lower"):
        assert abs(area[side]-2000) < .001
        print(side, "interface", len(shared[side]), "shared nodes, area", round(area[side], 3))
    check_project(path.with_name("project.zip"), {r: labels[g] for r, g in groups.items()})
    print(f"E04K PASS {sum(counts.values())} TET10, three volumes and six-node interfaces")


if __name__ == "__main__":
    verify(Path(__file__).resolve().parents[1] / "docs/p0-e04k/beam.msh")

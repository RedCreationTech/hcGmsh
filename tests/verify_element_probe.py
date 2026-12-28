"""Recalculate exported probe values without using the converter or VTK."""
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / "docs/p0-e06ax"


def verify(root):
    model = json.loads((root.parent / "p0-e06av/envelope.odb.mock.json").read_text())
    sections = list(model["shells"].values())
    nodes = list(map(str, model["labels"][:4]))
    blocks = (root / "probe.rpt").read_text().strip().split("\n\n")
    # (location, active ply, number of instances, displayed components)
    cases = [("积分点", "Skin-A", 2, "S11"), ("形心", "Skin-B", 2, "direct"),
             ("形心", "Skin-B", 2, "principal"), ("单元节点", "Skin-B", 2, "S11"),
             ("形心", "Web", 1, "S11")]
    assert len(blocks) == len(cases)
    total = 0
    for block, (position, ply, count, mode) in zip(blocks, cases):
        title, columns, *rows = block.splitlines()
        assert "Load" in title and "帧 1" in title and "S11" in title and title.endswith(position), title
        assert columns.split("\t")[:6] == ["部件实例", "单元", "连接关系", "截面点", "铺层", position]
        if position == "积分点":
            sites = list(zip(["1", "2", "3", "4"], [-1., 1., -1., 1.]))
        elif position == "单元节点":
            s = math.sqrt(3)
            sites = list(zip(nodes, [-s, s, s, -s]))
        else:
            sites = [("形心", 0.)]
        assert len(rows) == count * len(sites)
        for i, line in enumerate(rows):
            instance, element, connectivity, layer, name, site, values = line.split("\t")
            part, j = divmod(i, len(sites))
            assert instance == model["instances"][part] and element == "31"
            assert connectivity.split(", ") == nodes and name == ply
            number, = [k for k, desc in sections[part].items() if desc.endswith("Ply = " + ply)]
            assert layer == number and site == sites[j][0]
            a, b = model["affine"][number]
            value = a + b * sites[j][1]
            # S = [[v,v/2,0],[v/2,-v,0],[0,0,0]].
            magnitude = abs(value) * math.sqrt(1.25)
            expect = {"S11": [value], "direct": [value, -value, 0.],
                      "principal": [magnitude, 0., -magnitude]}[mode]
            actual = [float(x) for x in values.split(", ")]
            assert len(actual) == len(expect)
            assert all(math.isclose(x, y, rel_tol=1e-10, abs_tol=1e-10)
                       for x, y in zip(actual, expect)), (line, expect)
            total += len(actual)
    assert total == 29
    print("PASS 5 probe reports, 21 rows, 29 field values, repeated labels, connectivity, 3 locations")


if __name__ == "__main__":
    verify(ROOT)

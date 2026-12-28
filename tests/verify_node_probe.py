"""Independently reconstruct the shared-node report from the brick fixture."""
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / "docs/p0-e06ay"


def verify(root):
    model = json.loads((root.parent / "p0-e06an/tensors.odb.mock.json").read_text())
    cases = model["tensor_cases"]
    assert cases["angles"][:3] == [0, 90, 0]
    amp = model["steps"]["Load"][1][1]
    blocks = (root / "nodes.rpt").read_text().strip().split("\n\n")
    fields = ["TEMP", "U", "PRESS", "PRESS", "PRESS", "S11", "S11", "PRESS"]
    assert len(blocks) == len(fields)
    total = values = 0
    for stage, (field, block) in enumerate(zip(fields, blocks)):
        title, header, *rows = block.splitlines()
        assert title.endswith(field + "\t节点") and "Load" in title and "帧 1" in title
        assert header.split("\t")[:6] == ["部件实例", "节点", "原始坐标", "变形后坐标", "共享单元", "贡献单元"]
        pending = iter(rows)
        for part, label in [(0, 119), (0, 131), (0, model["orphan"]), (1, 119)]:
            orphan = label == model["orphan"]
            index = 20 if orphan else (label - 101) // 3
            x = (1. if orphan else index // 4 * .5) + 2.3 * part
            y, z = (.5, 1.6) if orphan else (0., 1.)
            dz = amp * (part + 1) * (index + 1) / 80
            left = index // 4 - 1
            adjacent = [] if orphan else model["bricks"][left:left + 2]
            expected = [([], [])]
            if stage == 0:
                expected = [([], [290 + 80 * dz])]
            elif stage == 1:
                expected = [([], [0, 0, dz])]
            elif not orphan and field == "PRESS":
                a = (part + 1) * 10 + left
                pair = [([elem], [amp * (a + shift)]) for elem, shift in zip(adjacent, (.25, .75))]
                if stage == 7:
                    expected = [r for r in pair if not part and r[0] == [41]] or expected
                elif stage == 2 or (stage == 3 and left == 0):
                    expected = pair
                else:
                    expected = [(adjacent, [amp * (a + .5)])]
            elif not orphan:
                # Adjacent material axes differ by a quarter turn. The mean
                # tensor is diagonal in global axes. The mean local basis
                # rotates 45 degrees, giving equal in-plane normal components.
                scale = amp * cases["weights"][part] / 2
                h = scale * sum(cases["hydrostatic"][left:left + 2])
                a, b = [scale * n + h for n in cases["normal"][left:left + 2]]
                components = [(a + b) / 2] * 2 + [h] if stage == 5 else sorted([a, b, h], reverse=True)
                expected = [(adjacent, components)]
            for sources, wanted in expected:
                row = next(pending).split("\t")
                assert row[:2] == [model["instances"][part], str(label)], row
                assert row[4:6] == [", ".join(map(str, ids)) for ids in (adjacent, sources)], row
                for actual, target in [(row[2], [x, y, z]), (row[3], [x, y, z + dz]), (row[6], wanted)]:
                    numbers = [] if actual == "—" else [float(v) for v in actual.split(", ")]
                    assert len(numbers) == len(target) and all(
                        math.isclose(u, v, abs_tol=1e-10) for u, v in zip(numbers, target)), (row, target)
                total += 1
                values += len(wanted)
        assert next(pending, None) is None
    print(f"{len(blocks)} node reports PASS, {total} rows, {values} field values, {total*2} coordinate triples")


if __name__ == "__main__":
    verify(ROOT)

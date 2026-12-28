"""Check the folded-shell probe report without the reader, GUI or VTK."""
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / "docs/p0-e06az"


def basis(fold, turn):
    a, b = map(math.radians, (fold, turn))
    c, s, u, v = math.cos(a), math.sin(a), math.cos(b), math.sin(b)
    return [(c*u, v, s*u), (-c*v, u, -s*v), (-s, 0, c)]


def tensor(fold, turn, values):
    # Each shell carries (S11, S22, S12) = (x, -x, x/2). Form the
    # global tensor directly from the two material unit vectors.
    matrix = [[0.] * 3 for _ in range(3)]
    for x, (u, v, _) in zip(values, (basis(0, 0), basis(fold, turn))):
        for i in range(3):
            for j in range(3):
                matrix[i][j] += x * (u[i]*u[j] - v[i]*v[j] +
                                     (u[i]*v[j] + v[i]*u[j])/2) / 2
    return matrix


def close(actual, expected):
    assert len(actual) == len(expected)
    for x, y in zip(actual, expected):
        assert math.isclose(x, y, abs_tol=1e-8, rel_tol=1e-9), (x, y)


def verify(root):
    fixture = json.loads((root / "fold.odb.mock.json").read_text())
    blocks = (root / "shell-nodes.rpt").read_text().strip("\n").split("\n\n")
    assert len(blocks) == 10
    count = numbers = missing = 0
    for stage, block in enumerate(blocks):
        title, columns, *lines = block.splitlines()
        step = "Release" if stage == 8 else "Load"
        assert step in title and "帧 1" in title and "S11" in title and title.endswith("节点"), title
        assert columns.split("\t")[-1] == "截面点 / 铺层"
        remaining = iter(lines)
        for part, name in enumerate(fixture["instances"]):
            fold, turn, shift = fixture["fold"][part]
            layers = list(fixture["shells"].values())[part]
            ply = "Web" if stage in (7, 8) else "Skin-B" if 4 <= stage <= 6 else "Skin-A"
            point = next((n for n, v in layers.items() if v.endswith("Ply = " + ply)), None)
            split = stage == 1 or (stage == 0 and fold > 20)
            for source in (["31", "41"] if split else ["31, 41"]):
                owner, label, original, deformed, shared, used, raw, layer = next(remaining).split("\t")
                assert owner == name and label == "102" and shared == "31, 41"
                close(list(map(float, original.split(","))), [1 + 2.3 * part, 0, 0])
                amp = fixture["steps"][step][1][1]
                close(list(map(float, deformed.split(","))), [1 + 2.3 * part, 0, amp*(part+1)/40])
                count += 1
                if not point or stage == 8:
                    assert not used and layer == raw == "—"
                    missing += 1
                    continue
                assert used == source and layer == point + " / " + ply
                a, b = fixture["affine"][point]
                pair = [a + math.sqrt(3)*b, a + shift - math.sqrt(3)*b]
                actual = list(map(float, raw.split(",")))
                numbers += len(actual)
                if stage not in (5, 6):
                    close(actual, [{"31": pair[0], "41": pair[1], "31, 41": sum(pair)/2}[source]])
                    continue
                m = tensor(fold, turn, pair)
                if stage == 5:
                    # Each instance has only one rotation axis.
                    assert fold * turn == 0
                    close(actual, [sum(r[i]*m[i][j]*r[j] for i in range(3) for j in range(3))
                                   for r in basis(fold/2, turn/2)])
                else:
                    # Check the three independent coefficients of the
                    # characteristic polynomial instead of reusing the solver.
                    hi, mid, lo = actual
                    assert hi >= mid >= lo
                    (a, b, c), (_, d, e), (_, _, f) = m
                    close([hi + mid + lo, hi*mid + hi*lo + mid*lo, hi*mid*lo],
                          [a+d+f, a*d + a*f + d*f - b*b - c*c - e*e,
                           a*d*f + 2*b*c*e - a*e*e - d*c*c - f*b*b])
        assert next(remaining, None) is None
    print(f"{len(blocks)} shell reports PASS, {count} rows, {numbers} field values, {missing} missing rows")


if __name__ == "__main__":
    verify(ROOT)

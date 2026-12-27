"""Verify the IP origins, directions, color and density from the rendered glyphs."""
import csv
import itertools
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / "docs/p0-e06at"
STAGES = ("original apply cancel deformed twice next partial back both sparse "
          "west centre all restored combined").split()


def expected(data, stage):
    # VTK bricks use [0,1]^3. The in-plane IP order is 1,2 / 3,4.
    lo = (1 - 1 / math.sqrt(3)) / 2
    hi = 1 - lo
    full = [(lo, lo, lo), (hi, lo, lo), (lo, hi, lo), (hi, hi, lo),
            (lo, lo, hi), (hi, lo, hi), (lo, hi, hi), (hi, hi, hi)]
    frame = {"next": 2, "partial": 3}.get(stage, 1)
    amp = (data["steps"]["Load"] + data["steps"]["Release"])[frame][1]
    scale = 1 if stage == "deformed" else 2
    shapes = ((0,) if stage in STAGES[:3] else (1,) if stage in STAGES[3:8]
              else (0, 1))
    axes = (1, 2) if stage in STAGES[1:9] else (1, 2, 3)
    for b, row in itertools.product([1, 2], range(4)):
        if b == 2 and (stage == "west" or (frame == 3 and row == 3)):
            continue
        if stage == "centre" and row not in (1, 2):
            continue
        reduced = data["types"][row] == "C3D8R"
        for ip, (r, y, z) in enumerate([(.5, .5, .5)] if reduced else full, 1):
            if stage == "sparse" and (b*73856093 ^ row*19349663 ^ ip*83492791) % 100 >= 40:
                continue
            degrees = data["tensor_cases"]["ip_degrees"][row] + 5*ip + 15*amp
            angle = math.radians(degrees if b == 1 else -degrees)
            s, c = math.sin(angle), math.cos(angle)
            # The fixture numbers nodes in layers at constant x, then z and y.
            # This affine displacement is exactly reproduced at every Gauss point.
            uz = amp * b * (4*(row+r) + y + 2*z + 1) / 80
            for warp, axis in itertools.product(shapes, axes):
                key = frame, b, row, ip, warp, axis
                position = (2.3*(b-1) + .5*(row+r), y, z + warp*scale*uz)
                direction = [(c, s, 0), (-s, c, 0), (0, 0, 1)][axis-1]
                color = [(0, 1, 1) if stage == "original" else (1, 0, 1),
                         (1, 1, 0), (1, 0, 0)][axis-1]
                yield key, position + direction + color


def verify():
    data = json.loads((ROOT / "orient.odb.mock.json").read_text(encoding="utf-8"))
    with (ROOT / "triads.csv").open(encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    assert list(dict.fromkeys(r["stage"] for r in rows)) == STAGES
    for stage in STAGES:
        points = dict(expected(data, stage))
        for row in (r for r in rows if r["stage"] == stage):
            key = tuple(int(row[k]) for k in "frame block row ip warped axis".split())
            for k, target in zip("x y z dx dy dz r g b".split(), points.pop(key)):
                assert math.isclose(float(row[k]), target, abs_tol=2e-6), (row, k, target)
            length = float(row["size"])
            assert length > 0
            if stage != "sparse":
                span = {"west": 2, "centre": 3.3}.get(stage, 4.3)
                assert math.isclose(length, span * (.06 if stage == "original" else .08),
                                    abs_tol=2e-6), (stage, length)
        assert not points, (stage, len(points))
    print(f"E06AT PASS {len(STAGES)} nonempty states, {len(rows)} axes, IP interpolation, local directions, colors and density")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O to enable checks")
    verify()

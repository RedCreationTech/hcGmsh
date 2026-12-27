"""Reconstruct the two-instance centroid fields from the fixture, independently of VTK."""
import cmath
import csv
import itertools
import json
import math
from pathlib import Path

root = Path(__file__).resolve().parents[1]/"docs/p0-e06as"
fixture = json.loads((root/"vectors.odb.mock.json").read_text(encoding="utf-8"))
cases = fixture["tensor_cases"]
stages = ("resultant global plate magnitude angle ball moved twice zero ninety restored "
          "flux next original both west all").split()
flux = stages[11:]
overlay = stages[-3:]


def times(scale, v):
    return tuple(scale*x for x in v)


def plus(a, b):
    return tuple(x+y for x, y in zip(a, b))


def unit(v):
    return times(1/math.hypot(*v), v)


def cross(a, b):
    return tuple(a[k-2]*b[k-1]-a[k-1]*b[k-2] for k in range(3))


def fields(stage, instance, element):
    frame = 2 if stage == "next" else 1
    amp = fixture["steps"]["Load"][frame][1]
    origin = (.25 + .5*element + 2.3*instance, .5, .5)
    u = times((frame+1)*(instance+1), (.05, -.025, .04))
    ex, ey, ez = (1, 0, 0), (0, 1, 0), (0, 0, 1)
    # The datum axes are global Y, Z, X. Use the physical center for
    # orientation, independent of the glyph's display magnification.
    x, y, z = origin if stage == "ball" else plus(origin, u)
    radius = (x-1, y+.5, z-.25)
    tangent = unit(cross(ex, radius))
    if stage in flux:
        axes = cross(tangent, ex), tangent, ex
        raw = times((instance+1)*(element+1)*amp, cases["heat_flux"])
    else:
        if stage in ("resultant", "global"):
            axes = ex, ey, ez
        elif stage in ("plate", "magnitude", "angle"):
            axes = unit((1, 1, 0)), unit((-1, 1, 0)), ez
        else:
            axes = unit(radius), tangent, cross(unit(radius), tangent)
        raw = times(cases["weights"][instance]*amp,
                    ((-1)**element*cases["normal"][element], 1j*cases["imaginary"][element], 0))
    def value(axis):
        projection = sum(a*v for a, v in zip(axis, raw))
        if stage == "magnitude":
            return abs(projection)
        degrees = 90 if stage == "ninety" else 30 if stage in ("angle","ball","moved","twice","restored") else 0
        return (projection * cmath.rect(1, math.radians(degrees))).real
    local = tuple(map(value, axes))
    component = int(stage in flux)
    if stage == "resultant":
        direction, scalar = local, math.hypot(*local)
    else:
        scalar = local[component]
        direction = times(scalar, axes[component])
    return frame, origin, u, local, direction, scalar


def check_values(row, keys, values):
    for key, expected in zip(keys.split(), values):
        assert math.isclose(float(row[key]), expected, abs_tol=3e-6, rel_tol=2e-6), (key, expected, row)


def rows(name):
    with (root/name).open(encoding="utf-8") as f:
        return list(csv.DictReader(f))


def verify():
    symbols, faces = rows("symbols.csv"), rows("faces.csv")
    assert list(dict.fromkeys(r["stage"] for r in symbols)) == stages
    assert {r["stage"] for r in faces} == set(stages)-{"zero", "ninety"}
    for stage in stages:
        scale = 2 if stages.index(stage) >= stages.index("twice") else 1
        scales = (0, scale) if stage in overlay else (0,) if stage == "original" else (scale,)
        expected, projected = {}, {}
        for side, cell in itertools.product(range(1 if stage == "west" else 2), range(4)):
            frame, center, u, local, direction, scalar = fields(stage, side, cell)
            projected[round(center[0], 4)] = local
            for factor in scales:
                p = plus(center, times(factor, u))
                expected[tuple(round(v, 4) for v in p)] = (frame, direction, scalar)
        for row in (r for r in symbols if r["stage"] == stage):
            position = tuple(round(float(row[k]), 4) for k in "xyz")
            assert position in expected, (stage, position, list(expected))
            frame, direction, scalar = expected.pop(position)
            check_values(row, "frame dx dy dz value mask", (frame, *direction, scalar, int(scalar != 0)))
        assert not expected, (stage, expected)
        if stage in ("zero", "ninety"):
            continue
        # Each eight-node brick has four lateral facets parallel to X.
        counts = dict.fromkeys(projected, 0)
        for row in (r for r in faces if r["stage"] == stage):
            assert row["name"] == ("HFL" if stage in flux else "V")
            center = round(float(row["x"]), 4)
            counts[center] += 1
            check_values(row, "a b c", projected[center])
        assert set(counts.values()) == {4}, (stage, counts)
    print(f"E06AS PASS {len(stages)} states, {len(symbols)} vector arrows, {len(faces)} lateral facets")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O to enable checks")
    verify()

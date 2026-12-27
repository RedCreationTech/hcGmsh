"""Independently reconstruct E06AR's two rotating instances and four session axes."""
import cmath
import csv
import json
import math
from pathlib import Path
from xml.etree import ElementTree

docs = Path(__file__).resolve().parents[1]/"docs"
root = docs/"p0-e06ar"
fixture = json.loads((docs/"p0-e06w/motion.odb.mock.json").read_text(encoding="utf-8"))
assert fixture["instances"] == ["West-1", "East-1"] and fixture["labels"][4] == 81
angles = fixture["rotation_degrees"]
# Stage, solver frame, coordinate system, frame defining the saved band.
cases = [
    ("westAxis", 1, "three", 1), ("double", 1, "three", 1),
    ("empty", 2, "three", 1), ("return", 1, "three", 1),
    ("reverseEmpty", 3, "three", 1), ("reverse", 3, "three", 3),
    ("singular", 4, "three", 3), ("recover", 3, "three", 3),
    ("circle", 1, "circle", 1), ("single", 1, "single", 1),
    ("singleEmpty", 3, "single", 1), ("singleReverse", 3, "single", 3),
    ("angular", 1, "angular", 1), ("angularEmpty", 2, "angular", 1),
    ("angularBack", 1, "angular", 1), ("angularSingular", 4, "angular", 1),
    ("angularRecovered", 1, "angular", 1), ("saved", 1, "three", 1)
]


def rotation(i, east=False):
    return cmath.rect(1, math.radians(angles[i] or 0)*(-1 if east else 1))


def direction(kind, i):
    if angles[i] is None:
        return 1  # Global fallback for Cartesian output.
    r = rotation(i, kind == "single")
    return r * ((-2-1j)/math.sqrt(5) if kind == "circle" else 1)


def triad(kind, i, scale):
    if angles[i] is None:
        return (0,)*6
    axis = direction(kind, i)
    turn = 1 + scale*(rotation(i)-1)
    origin = (.03-.02j)*i*scale
    if kind == "single":
        origin += 2.3
    elif kind == "circle":
        origin += turn*(1+.5j)
    elif scale != 1:
        axis = turn/abs(turn)
    return origin.real, origin.imag, 1+.01*i*scale, axis.real, axis.imag, 0


def reading(kind, i, east, corner):
    if kind != "angular":
        force = -1+2j if east else 3+4j
        return (force*direction(kind, i).conjugate()).real
    if angles[i] is None:
        return None
    # Measure both azimuths about the same moving origin. The common
    # orientation cancels in the difference. At the pole use zero azimuth.
    x = 2.3 if east else 0
    start = x + corner - (.03-.02j)*i
    end = x + rotation(i, east)*corner
    def angle(point):
        return cmath.phase(point/rotation(i)) if point else 0.
    return math.remainder(angle(end)-angle(start), 2*math.pi)


def target(kind, i):
    return reading(kind, i, kind != "single", 0)


def verify():
    records = {}
    with (root/"anchors.csv").open(encoding="utf-8") as f:
        for row in csv.DictReader(f):
            records.setdefault(row["stage"], []).append(row)
    assert list(records) == [case[0] for case in cases]
    hits = empty = 0
    for stage, i, kind, band in cases:
        scale = 2 if stage == "double" else 1
        expected = {}
        for east in (False, True):
            for corner in (0j, 2+0j, 2+1j, 1j):
                value = reading(kind, i, east, corner)
                if value is None or abs(value-target(kind, band)) > 5.e-6:
                    continue
                for z in (0, 1):
                    expected[corner.real + 2.3*east, corner.imag, z] = value
        count = len(expected)
        empty += count == 0
        assert len(records[stage]) == max(1, count), stage
        for row in records[stage]:
            assert (int(row["frame"]), int(row["count"]), float(row["scale"])) == (i, count, scale)
            for key, x in zip(("origin_x", "origin_y", "origin_z", "axis_x", "axis_y", "axis_z"),
                              triad(kind, i, scale)):
                assert math.isclose(float(row[key]), x, abs_tol=1.e-6), (stage, key, x, row)
            if not count:
                assert all(not row[k] for k in ("x", "y", "z", "value"))
                continue
            point = tuple(round(float(row[k]), 5) for k in "xyz")
            assert math.isclose(float(row["value"]), expected.pop(point), abs_tol=1.e-6), stage
            hits += 1
        assert not expected
    rules = {g.attrib["name"]: json.loads(g[0].text[2:])
             for g in ElementTree.parse(root/"groups.xml").getroot()}
    assert set(rules) == {"East", "West"}
    for name, kind in (("East", "three"), ("West", "single")):
        r = rules[name]
        assert r["nodes"] and r["field"] == "P:RF" and r["component"] == r["mode"] == 0
        assert r["min"] < target(kind, 1) < r["max"]
    print(f"E06AR PASS {len(records)} states, {empty} empty states, {hits} point readings, 4 axes, 2 XML rules")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O to enable checks")
    verify()

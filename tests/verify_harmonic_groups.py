"""Independently recompute visibility and projected point data for E06AP."""
import csv
import json
import math
from pathlib import Path
from xml.etree import ElementTree

docs = Path(__file__).resolve().parents[1] / "docs"
root = docs / "p0-e06ap"
fixture = json.loads((docs / "p0-e06ao/complex.odb.mock.json").read_text(encoding="utf-8"))
cases = fixture["tensor_cases"]


def expected(view, angle, mode):
    def project(a, b):
        if angle is None:
            return b if mode == "imag" else math.hypot(a, b)
        t = math.radians(angle)
        return a*math.cos(t) - b*math.sin(t)

    result = {}
    for part, weight in enumerate(cases["weights"]):
        # Real and imaginary deviations are orthogonal normal stresses.
        # At each angle the hydrostatic contribution cancels from Mises.
        cells = set()
        for cell, (a, b) in enumerate(zip(cases["normal"], cases["imaginary"])):
            x, y = weight*a, weight*b
            if angle is None:
                value = abs(project(x, y))
            else:
                u, v = project(x, 0), project(0, y)
                value = math.sqrt(u*u + v*v - u*v)
            # First cell is separated by a section boundary. Neither of
            # the adjacent body cells can cross the band by averaging.
            if cell in (1, 2):
                assert value > 4.45
            if 3.95 <= value <= 4.45:
                cells.add(cell)
        for n in range(21):
            temp = 290 + (part+1)*(n+1)
            a = cases["engineering_shear"]*(part*30+n+1)
            b = cases["imaginary_shear"]
            shear = project(a, b)
            static = b if mode == "imag" else math.hypot(a, b)
            if view == "A":
                keep = n < 20 and (n//4 in cells or n//4-1 in cells)
            else:
                keep = (temp == 291) != (-6.001 <= shear <= -5.999)
            if keep:
                x, y, z = (1., .5, 1.6) if n == 20 else (n//4*.5, n%2, n%4//2)
                result[round(x + 2.3*part, 5), y, z] = temp, static, shear
    return result


def verify_rules():
    groups = ElementTree.parse(root/"groups.xml").getroot()
    assert len(groups) == 2 and all(len(g) == 1 for g in groups)
    rules = {g.attrib["name"]: g[0].text for g in groups}
    assert rules["Band"].startswith("R:") and rules["Shear"].startswith("D:")
    assert json.loads(rules["Band"][2:]) == dict(field="C:S", component=-2, nodes=False,
                                                invariant="MISES", min=3.95, max=4.45, mode=0)
    (first,), (second,), op = json.loads(rules["Shear"][2:])
    assert op == "either" and first.startswith("R:") and second.startswith("R:")
    for rule, field, low, high in ((first, "P:TEMP", 291, 291), (second, "P:E", -6.001, -5.999)):
        assert json.loads(rule[2:]) == dict(field=field, component=0, nodes=True,
                                            mode=0, min=low, max=high)
    assert (root/"contributions.bin").read_bytes() == (docs/"p0-e06ao/contributions.bin").read_bytes()
    print("E06AP PASS saved Band, Shear XOR and same six input frames as E06AO")


def verify():
    stages = dict(start=None, zero=0, thirty=30, sixty=60, ninety=90,
                  split=90, rejoin=90, apply=90, static=None, first=-180,
                  minus=-90, middle=0, plus=90, last=180, seek=90,
                  done=None, restore=None)
    records = {}
    with (root/"angles.csv").open(encoding="utf-8") as f:
        for row in csv.DictReader(f):
            records.setdefault((row["stage"], row["view"]), []).append(row)
    assert list(records) == [(stage, view) for stage in stages for view in "AB"]
    total = 0
    mode = "imag"
    for (stage, view), rows in records.items():
        if stage == "apply":
            mode = "abs"
        if stage == "restore":
            mode = "imag"
        angle = None if stage == "split" and view == "B" else stages[stage]
        points = expected(view, angle, mode)
        n = len(points)
        assert len(rows) == max(1, n)
        for row in rows:
            assert row["frame"] == "1" and row["form"] == mode
            assert row["angle"] == ("static" if angle is None else str(angle))
            assert int(row["points"]) == n and int(row["legend"]) == bool(n)
            assert int(row["faces"]) == (6 if view == "A" and n else 0)
            assert int(row["verts"]) == (n if view == "B" else 0)
            if not n:
                assert not row["temp"] and not row["displayE12"]
                continue
            xyz = tuple(round(float(row[k]), 5) for k in "xyz")
            values = points.pop(xyz)
            for key, value in zip(("temp", "staticE12", "displayE12"), values):
                assert math.isclose(float(row[key]), value, abs_tol=1.e-7), (stage, view, xyz, key)
            total += 1
        assert not points
    print(f"E06AP PASS {len(stages)} states, {len(records)} viewport samples, {total} displayed point readings")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O to enable verification")
    verify_rules()
    verify()

"""Check E06AQ orientation changes independently from the C++ filter."""
import csv
import json
import math
from pathlib import Path
from xml.etree import ElementTree

root = Path(__file__).resolve().parents[1]/"docs/p0-e06aq"
fixture = json.loads((root/"projection.odb.mock.json").read_text(encoding="utf-8"))
nodes = [(i, j) for i in range(2) for j in range(21)]


def position(i, j):
    x, y, z = (1., .5, 1.6) if j == 20 else (j//4*.5, j%2, j%4//2)
    return round(x + i*2.3, 5), y, z


def hit(values, target):
    return {key: v for key, v in values.items() if abs(v-target) <= 5.e-6}


def spatial():
    # Ring and Ball have a common origin, with local axes along Y, Z, X.
    fields = {k: {} for k in ("radial", "deformed", "sphere", "theta", "coord", "phi")}
    for key in nodes:
        i, j = key
        x, y, z = position(i, j)
        v = complex(y+.5, z-.25)
        z = x-1
        du = complex(-.05, .08)*(1+i)
        dz = .1*(1+i)
        def arg(a):
            return math.atan2(a.imag, a.real)
        for name, direction in (("radial", v), ("deformed", v+du)):
            fields[name][key] = (du*direction.conjugate()).real/abs(direction)
        fields["sphere"][key] = ((du*v.conjugate()).real + z*dz)/math.hypot(abs(v), z)
        fields["theta"][key] = arg((v+du)/v)
        fields["coord"][key] = arg(v+du)
        fields["phi"][key] = math.atan2(z+dz, abs(v+du))-math.atan2(z, abs(v))
    targets = dict(radial=-.080498, deformed=-.075046, sphere=-.126566,
                   theta=.102444, coord=-.361204, phi=-.018883)
    matches = {name: hit(values, targets[name]) for name, values in fields.items()}
    matches["radialEmpty"] = hit(fields["deformed"], targets["radial"])
    return matches


def projected():
    c = fixture["tensor_cases"]
    angle = math.radians(fixture["reference_angle"])
    cos, sin = math.cos(angle), math.sin(angle)
    # Local normal excess along the first axis, superposed on hydrostatic stress.
    def s11(theta):
        return [h+a*math.cos(theta-math.radians(t))**2
                for h, a, t in zip(c["hydrostatic"], c["normal"], c["angles"])]
    plate, world = s11(angle), s11(0)
    assert math.isclose(plate[0], 3.5) and world[:2] == [5, 4]
    assert math.isclose(sum(plate[:2])/2, 6.25) and sum(world[:2])/2 == 4.5
    assert math.isclose(c["normal"][0]*cos, 3/math.sqrt(2))
    tube = {(0, 0), (0, 1), (1, 2), (1, 3)}
    nt = {key: (4 if key in tube else -8) for key in nodes}
    tips = hit({(i,j): (i+1)*(8 if (i,j) in tube else 6) for i,j in nodes}, 8)
    rf = {(i,j): (i+1)*complex(6*cos+8*sin, 4*cos-2*sin) for i,j in nodes}
    real = {k: x.real for k,x in rf.items()}
    mag = {k: abs(x) for k,x in rf.items()}
    e = {(i,j): complex(c["engineering_shear"]*(i*30+j+1), c["imaginary_shear"])*cos*sin
         for i,j in nodes}
    e11 = {k: x.real for k,x in e.items()}
    joint = dict.fromkeys(nodes[4:8])
    first = dict.fromkeys(nodes[:8])
    return dict(globalEmpty={}, nodal=hit(nt, 4), tips=tips, cancel=tips, clear={},
                plate=hit(real, 7*math.sqrt(2)), absEmpty=hit(mag, 7*math.sqrt(2)),
                abs=hit(mag, 10), shear=hit({k: abs(x) for k,x in e.items()}, 5),
                realEmpty=hit(e11, 5), real=hit(e11, 4), sPlate=first, sEmpty={},
                joint=joint, jointEmpty={}, plateJoint=joint, before=joint, vector=first,
                **spatial(), saved=tips)


def verify():
    rules = {group.attrib["name"]: json.loads(group[0].text[2:])
             for group in ElementTree.parse(root/"groups.xml").getroot()}
    assert set(rules) == {"Joint", "Tips"}
    for name, field, comp, target in (("Joint", "C:S", 2, 4.5), ("Tips", "P:RF", 0, 8)):
        rule = rules[name]
        assert (rule["field"], rule["component"], rule["nodes"]) == (field, comp, True)
        assert rule["min"] < target < rule["max"]
    states = projected()
    data = {}
    with (root/"projected.csv").open(encoding="utf-8") as f:
        for row in csv.DictReader(f):
            data.setdefault(row["stage"], []).append(row)
    assert set(data) == set(states)
    points = readings = 0
    for stage, matches in states.items():
        expected = {position(i,j): (290 + (i+1)*(j+1), val) for (i,j),val in matches.items()}
        rows = data[stage]
        assert len(rows) == max(1, len(expected)), stage
        for row in rows:
            assert row["frame"] == "1"
            if not matches:
                assert not row["x"] and not row["reading"]
                continue
            xyz = tuple(round(float(row[key]), 5) for key in "xyz")
            temp, val = expected.pop(xyz)
            assert float(row["temp"]) == temp
            points += 1
            if val is not None:
                assert math.isclose(float(row["reading"]), val, abs_tol=1.e-6), (stage, row, val)
                readings += 1
            else:
                assert not row["reading"]
        assert not expected
    print(f"E06AQ PASS {len(states)} states, {points} displayed points, {readings} component readings, two XML rules")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O to enable verification")
    verify()

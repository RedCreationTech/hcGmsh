"""Reconstruct E06AN rotated stresses and displayed members without the CAE reader."""
import csv
import json
import math
from pathlib import Path
import re
import struct
import subprocess
from xml.etree import ElementTree

root = Path(__file__).resolve().parents[1] / "docs" / "p0-e06an"
fixture = json.loads((root / "tensors.odb.mock.json").read_text(encoding="utf-8"))
cases = fixture["tensor_cases"]
amplitudes = [a for step in ("Load", "Release") for _, a in fixture["steps"][step]]


def check_data():
    raw = (root / "contributions.bin").read_bytes()
    # Pressure, shuffled six stress components and two basis rows, then V.
    assert len(raw) == 8 * 64 * 16 * len(amplitudes)
    for frame, amp in enumerate(amplitudes):
        block = struct.unpack_from(">1024d", raw, frame*8192)
        for n in range(64):
            cell = n//8 % 4
            instance = n//32
            factor = cases["weights"][instance] * amp
            h = cases["hydrostatic"][cell] * factor
            a = cases["normal"][cell] * factor
            angle = math.radians(cases["angles"][cell])
            c, s = math.cos(angle), math.sin(angle)
            pressure = amp*(10*(instance+1)+cell+(.25 if n%8 in (1, 2, 5, 6) else -.25))
            expected = [pressure, 0, h, h+a, 0, h, 0, c, s, 0, -s, c, 0,
                        a*(-1)**cell, 0, 0]
            assert all(math.isclose(x, y, abs_tol=1e-14)
                       for x, y in zip(block[n::64], expected)), (frame, n)
    cdl = subprocess.check_output(["ncdump", "-p", "9,17", str(root / "odb.e")], text=True)
    arrays = dict(re.findall(r"(\w+)\s*=\s*([^;]*);", cdl.split("data:", 1)[1]))
    labels = re.findall(r'"([^"]+)"', arrays["name_nod_var"])
    shear = list(map(float, arrays["vals_nod_var%d" % (labels.index("E12")+1)].split(",")))
    assert shear == [cases["engineering_shear"] * amp * (i*30+j)
                     for amp in amplitudes for i in range(2) for j in range(1,22)]
    print(f"E06AN PASS {len(raw)//8} contribution entries, {len(shear)} engineering shears")


def check_rules():
    # West interface. One extra normal stress is along global X, the other
    # along global Y. The global mean is diagonal, so read eigenvalues directly.
    assert cases["angles"][:2] == [0, 90]
    a, b = cases["normal"][:2]
    h = sum(cases["hydrostatic"][:2])/2
    principal = sorted([h+a/2, h+b/2, h])
    assert principal == [3, 6, 8]
    assert cases["hydrostatic"][0] + a == principal[-1]  # outer face also matches
    avg = sum(principal)/3
    mises = math.sqrt(sum((p-q)**2 for p in principal for q in principal)/4)
    third = 4.5 * sum((p-avg)**3 for p in principal)
    assert math.isclose(third, -28) and math.isclose(mises, math.sqrt(19))
    assert (a+b)/2 == 8 and (principal[1]+principal[2])/2 == 7
    rules = ElementTree.parse(root/"groups.xml").getroot()
    assert len(rules) == 2
    assert {g.attrib["name"] for g in rules} == {"First", "Joint"}
    for group in rules:
        name = group.attrib["name"]
        assert name in ("First", "Joint") and len(group)==1 and group[0].text.startswith("R:")
        rule = json.loads(group[0].text[2:])
        assert rule["field"] == "C:S" and rule["invariant"] == "MISES"
        assert rule["component"] == -2 and rule["mode"] == 0 and rule["nodes"] == (name=="Joint")
        assert rule["min"] < (mises if name=="Joint" else (a+b)/2) < rule["max"]
        assert math.isclose(rule["max"]-rule["min"], .0002)
    print("E06AN PASS rotated axes, shared principal values, 2 saved Mises rules")


def check_plot():
    mesh = [(i,j) for i in (1,2) for j in range(1,21)]
    pair, face, single = mesh[:12], mesh[4:8], mesh[:1]
    states = {
        "mesh": mesh, "boundary": [], "before": pair, "low": [], "high": pair,
        "cancel": pair, "zero": [], "post": [], "joint": face, "regions": [],
        "restore": face, "later": [], "again": face, "tresca": face,
        "pressure": face, "third": face, "max": mesh[:8], "mid": face, "min": face,
        "local": face, "vector": face, "shear": single, "raw": single,
        "saved": face, "xml": face, "jointBefore": [], "final": pair,
    }
    # The rotated uniaxial cases reduce to diagonal world tensors even at
    # the shared faces. Independently enumerate every eligible node: a scalar
    # can also match a different outer face, notably for Max. Principal.
    targets = dict(joint=math.sqrt(19), tresca=5, pressure=-17/3,
                   third=-28**(1/3), max=8, mid=6, min=3, local=7, vector=2)
    computed = {key: [] for key in targets}
    for instance, weight in enumerate(cases["weights"], 1):
        for face_id in range(5):
            cells = [c for c in (face_id-1, face_id) if 0 <= c < 4]
            xyz, angle, vec = [0., 0., 0.], 0., 0.
            for cell in cells:
                degrees = cases["angles"][cell]
                assert degrees in (0, 90)
                angle += math.radians(degrees)/len(cells)
                a = cases["normal"][cell]*weight/len(cells)
                xyz[degrees//90] += a
                vec += (-1)**cell * a
                for j in range(3):
                    xyz[j] += cases["hydrostatic"][cell]*weight/len(cells)
            lo, mid, hi = sorted(xyz)
            mean = sum(xyz)/3
            third = 4.5 * sum((x-mean)**3 for x in xyz)
            scalars = dict(joint=math.sqrt(sum((x-y)**2 for x in xyz for y in xyz)/4),
                           tresca=hi-lo, pressure=-mean,
                           third=math.copysign(abs(third)**(1/3), third),
                           max=hi, mid=mid, min=lo,
                           local=xyz[0]*math.cos(angle)**2 + xyz[1]*math.sin(angle)**2,
                           vector=abs(vec))
            for key, value in scalars.items():
                if abs(value-targets[key]) < .0001:
                    computed[key].extend((instance, face_id*4+j) for j in range(1,5))
    for key, hits in computed.items():
        assert hits == states[key], (key, hits)
    readings = {}
    with (root/"values.csv").open(encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            readings.setdefault(row["stage"], []).append(row)
    assert list(readings) == list(states)
    count = 0
    for stage, nodes in states.items():
        samples = readings[stage]
        assert all(int(r["frame"]) == (2 if stage == "later" else 1) for r in samples)
        if not nodes:
            assert len(samples) == 1 and samples[0]["kind"] == "empty"
            continue
        kind = "mesh" if len(nodes) >= 12 else "node"
        expected = {}
        for i,j in nodes:
            k = j-1
            expected[round(k//4*.5+(i-1)*2.3,5), k%2, k%4//2] = i*j
        for r in samples:
            assert r["kind"] == kind
            magnitude = expected.pop(tuple(round(float(r[axis]),5) for axis in "xyz"))
            assert math.isclose(float(r["temp"]),290+magnitude,abs_tol=1e-6)
            assert math.isclose(float(r["u3"]),magnitude/80,abs_tol=1e-6)
            count += 1
        assert not expected
    print(f"E06AN PASS {len(states)} states, {count} displayed point readings")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O to enable verification")
    check_data()
    check_rules()
    check_plot()

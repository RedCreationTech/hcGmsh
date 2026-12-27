"""Reconstruct E06AO paired fields and displayed members without the CAE reader."""
import csv
import json
import math
from pathlib import Path
import re
import struct
import subprocess
from xml.etree import ElementTree

root = Path(__file__).resolve().parents[1] / "docs" / "p0-e06ao"
fixture = json.loads((root / "complex.odb.mock.json").read_text(encoding="utf-8"))
cases = fixture["tensor_cases"]
amplitudes = [a for step in ("Load", "Release") for _, a in fixture["steps"][step]]


def check_data():
    raw = (root / "contributions.bin").read_bytes()
    # Pressure, shuffled six stress components and imaginary stress, two basis rows, padded 2D vector.
    assert len(raw) == 8 * 64 * 25 * len(amplitudes)
    for frame, amp in enumerate(amplitudes):
        block = struct.unpack_from(">1600d", raw, frame*12800)
        for n in range(64):
            cell = n//8 % 4
            instance = n//32
            factor = cases["weights"][instance] * amp
            h = cases["hydrostatic"][cell] * factor
            a = cases["normal"][cell] * factor
            angle = math.radians(cases["angles"][cell])
            c, s = math.cos(angle), math.sin(angle)
            pressure = amp*(10*(instance+1)+cell+(.25 if n%8 in (1, 2, 5, 6) else -.25))
            b = cases["imaginary"][cell] * factor
            expected = [pressure, 0, h, h+a, 0, h, 0, 0, 0, 0, 0, b, 0,
                        c, s, 0, -s, c, 0, a*(-1)**cell, 0, 0, 0, b, 0]
            assert len(expected) == 25
            assert all(math.isclose(x, y, abs_tol=1e-14)
                       for x, y in zip(block[n::64], expected)), (frame, n)
    cdl = subprocess.check_output(["ncdump", "-p", "9,17", str(root / "odb.e")], text=True)
    arrays = dict(re.findall(r"(\w+)\s*=\s*([^;]*);", cdl.split("data:", 1)[1]))
    labels = re.findall(r'"([^"]+)"', arrays["name_nod_var"])
    shear = list(map(float, arrays["vals_nod_var%d" % (labels.index("E12.real")+1)].split(",")))
    assert shear == [cases["engineering_shear"] * amp * (i*30+j)
                     for amp in amplitudes for i in range(2) for j in range(1,22)]
    imag = list(map(float, arrays["vals_nod_var%d" % (labels.index("E12.imag")+1)].split(",")))
    assert imag == [cases["imaginary_shear"] * amp for amp in amplitudes for _ in range(42)]
    print(f"E06AO PASS {len(raw)//8} contribution entries, {len(shear)} paired engineering shears")


def check_rules():
    (group,) = ElementTree.parse(root/"groups.xml").getroot()
    assert group.attrib["name"] == "Wave" and len(group) == 1 and group[0].text.startswith("R:")
    rule = json.loads(group[0].text[2:])
    assert rule == dict(field="C:S", component=-2, invariant="MISES", nodes=False, mode=0,
                        min=4.9999, max=5.0001)
    # Independent closed form from the quadratic form of Mises squared.
    # The first two normal components are orthogonal in each material basis.
    a, b = cases["normal"][0], cases["imaginary"][0]
    trace = a*a + b*b
    disc = math.sqrt(trace**2 - 3*a*a*b*b)
    low, high = [math.sqrt((trace + sign*disc)/2) for sign in (-1, 1)]
    assert math.sqrt(trace) == 5 and math.sqrt((trace+a*b)/2) == math.sqrt(18.5)
    assert math.isclose(low, 2.3566455, abs_tol=1e-7)
    assert math.isclose(high, 4.4097871, abs_tol=1e-7)
    assert cases["angles"][:2] == [0,90]
    def square(x, y):
        return x*x + y*y - x*y
    joint = math.sqrt(square(a/2,cases["normal"][1]/2) + square(cases["imaginary"][1]/2,b/2))
    assert math.isclose(joint, math.sqrt(47.75))
    assert math.isclose(math.degrees(math.atan2(cases["imaginary_shear"],cases["engineering_shear"])),
                        36.869898,abs_tol=1e-6)
    print(f"E06AO PASS XML Wave, angle and extrema {low:.7f} {high:.7f}, rotated mean {joint:.7f}")


def shared_faces():
    # Enumerate both instances, including the free end faces. Uniform
    # hydrostatic terms drop out of each Mises value. At 90 degrees the
    # local 11 and 22 directions exchange places in the global basis.
    after, before = [], []
    for instance, weight in enumerate(cases["weights"], 1):
        for face in range(5):
            cells = [i for i in (face - 1, face) if 0 <= i < 4]
            sums = [0., 0., 0., 0.]
            magnitudes = []
            for cell in cells:
                axis = cases["angles"][cell] // 90
                a = weight * cases["normal"][cell]
                b = weight * cases["imaginary"][cell]
                sums[axis] += a
                sums[3-axis] += b
                magnitudes.append(math.hypot(a, b))
            x, y, u, v = sums
            principal = math.sqrt(x*x + y*y - x*y + u*u + v*v - u*v)
            for hits, total in ((after, principal), (before, sum(magnitudes))):
                if abs(total/len(cells) - 6.910137) <= .0001:
                    hits.extend((instance, face*4 + j) for j in range(1, 5))
    assert after == [(1, j) for j in range(5, 9)] and not before
    return after, before


def check_plot():
    mesh = [(i,j) for i in (1,2) for j in range(1,21)]
    first, single = mesh[:8], mesh[:1]
    face, before = shared_faces()
    states = {
        "mesh": mesh, "real": [], "magnitude": first, "reject": first,
        "changed": [], "imag": first, "minus90": first, "other": [],
        "angled": first, "later": [], "again": first, "low": first,
        "high": first, "absolute": first, "vpeak": first, "vchange": [],
        "vabs": first, "shear": single, "raw": single, "phaseChange": [],
        "phase": single, "joint": face, "order": before, "saved": first, "xml": first,
        "xmlReal": [], "final": first,
    }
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
        kind = "mesh" if stage in ("mesh","magnitude","reject","saved","xml","final") else "node"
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
    print(f"E06AO PASS {len(states)} states, {count} displayed point readings")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O to enable verification")
    check_data()
    check_rules()
    check_plot()

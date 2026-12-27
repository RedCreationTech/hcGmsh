"""E06T rotating complex stress, independently verified against known eigenpairs."""
import csv
import math
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
folder = ROOT / "docs/p0-e06t"


def grid(n):
    return [(x, y, z) for z in range(n) for y in range(n) for x in range(n)]


def fixture():
    sys.path.insert(0, str(ROOT / 'tools'))
    from cae_odb_reader import Exodus

    # Identical field identifiers at two locations. The final set lacks S23.
    names = ["S11", "S22", "S33", "S12", "S13", "S23"]
    names = [c + "." + part for part in ("real","imag") for c in names]
    point = ["disp." + part + axis for part in ("real","imag") for axis in "XYZ"] + names
    cell = names + ["partial" + s[1:] for s in names[:-1]]
    db = Exodus(dict(num_nodes=64, num_elem=27, num_el_blk=1, num_el_in_blk1=27,
                     num_nod_per_el1=8, num_nod_var=len(point), num_elem_var=len(cell)), 2)
    db.var("eb_status", "num_el_blk", [1], "i")
    db.var("eb_prop1", "num_el_blk", [1], "i", name="ID")
    db.var("eb_names", "num_el_blk len_name", ["Cube"], "s")
    db.var("coor_names", "num_dim len_name", list("xyz"), "s")
    for j, axis in enumerate("xyz"):
        db.var("coord"+axis, "num_nodes", [p[j] for p in grid(4)])
    db.var("connect1", "num_el_in_blk1 num_nod_per_el1",
           [1+x+y*4+z*16+d for x, y, z in grid(3) for d in (0, 1, 5, 4, 16, 17, 21, 20)], "i", elem_type="HEX8")
    db.var("time_whole", "time_step")
    db.var("name_nod_var", "num_nod_var len_name", point, "s")
    db.var("name_elem_var", "num_elem_var len_name", cell, "s")
    db.var("elem_var_tab", "num_el_blk num_elem_var", [1]*len(cell), "i")
    for i in range(len(point)):
        db.var(f"vals_nod_var{i+1}", "time_step num_nodes")
    for i in range(len(cell)):
        db.var(f"vals_elem_var{i+1}eb1", "time_step num_el_in_blk1")
    records = []
    for f in (1, 2):
        record = [[f-1]]
        for m in (.05, -.025):
            record.extend([[0.]*64, [m*f*x for x, _, _ in grid(4)], [0.]*64])
        for n in (4, 3):
            tensors = []
            for x, y, z in grid(n):
                a = f * (1+x*.1) * (1 if n == 3 else .5)
                coeff = (4, -2, .5, 0, 0, 0, 2, 2, -.4, 3, 0, 0)
                if n == 4:
                    coeff = coeff[:6] + tuple(-c for c in coeff[6:])
                tensors.append([a*c for c in coeff])
            record.extend(zip(*tensors))
        records.append(record+[[42.]*27]*11)
    with (folder / "phasors.e").open("wb") as f:
        db.write(f, records)


if sys.argv[1:] == ["--generate"]:
    fixture()
    sys.exit()

# Analytical eigenvalues of the rotating XY block are c-2s +/- 3.
# The Z direction stays between these branches at all angles.
from collections import defaultdict

groups = defaultdict(list)
with (folder / "phasors.csv").open() as f:
    for r in csv.DictReader(f):
        groups[r["stage"]].append(r)
states = {"real": 0, "imag": -90, "minus90": -90, "angle45": 45,
          "magnitude": None, "dominant": None, "fallback": 0, "phase": 0, "directMin": None,
          "minimum": None, "maximum": None, "absmax": None, "nodes": 30,
          "cancel": -90, "restore": -90, "first": -90}
states.update({f"step{i}": i for i in range(0, 181, 30)})
assert groups.keys() == states.keys(), groups.keys() ^ states.keys()


def close(a, b):
    assert math.isclose(float(a), b, rel_tol=2e-6, abs_tol=2e-6), (stage, a, b)


def axes(theta):
    c, s = math.cos(theta/2), math.sin(theta/2)
    return [(c, -s, 0), (0, 0, 1), (s, c, 0)]


def expected(stage, angle):
    if stage == "phase":
        return .05, [math.degrees(math.atan2(2, 4))], [(1, 0, 0)]
    if angle is not None:
        t = math.radians(-angle if stage == "nodes" else angle)
        c, s = math.cos(t), math.sin(t)
        return (.05*c + .025*math.sin(math.radians(angle)),
                [c-2*s+3, .5*c+.4*s, c-2*s-3], axes(t))
    amplitude = math.hypot(.05, .025)
    if stage == "dominant":
        return amplitude, [math.hypot(4, 5)], [(1, 0, 0)]
    if stage == "magnitude":
        return amplitude, [math.hypot(4, 5), math.hypot(.5, .4), math.hypot(2, 1)], axes(0)
    if stage == "directMin":
        return -amplitude, [-math.hypot(4, 2)], [(1, 0, 0)]
    t = math.atan2(-2, 1)
    low, high = axes(t + math.pi), axes(t)
    if stage == "absmax":
        return amplitude, [3+math.sqrt(5), math.hypot(.5, .4), 3+math.sqrt(5)], [high[0], high[1], low[2]]
    sign = -1 if stage == "minimum" else 1
    return (sign*amplitude, [3+sign*math.sqrt(5), sign*math.hypot(.5, .4),
                             -3+sign*math.sqrt(5)], low if sign < 0 else high)


def triple(r, prefix):
    return tuple(float(r[prefix+k]) for k in "xyz")


for stage, angle in states.items():
    rows = groups[stage]
    frame = 1 if stage == "first" else 2
    nodes = stage in ("nodes", "dominant")
    n, shift = (4, 0.) if nodes else (3, .5)
    displacement, values, directions = expected(stage, angle)
    assert len(rows) == n**3 * len(values) * 2
    seen = set()
    peak = 0.
    seq = iter(rows)
    for _ in grid(n):
        for index, (value, axis) in enumerate(zip(values, directions)):
            r, opposite = next(seq), next(seq)
            x, y, z = triple(r, "")
            y -= frame * displacement*x
            ix, iy, iz = (round(c-shift) for c in (x, y, z))
            for actual, j in zip((x, y, z), (ix, iy, iz)):
                close(actual, j+shift)
                assert 0 <= j < n
            identity = (ix, iy, iz, index)
            assert identity not in seen
            seen.add(identity)
            a = frame*(1+ix*.1)*(.5 if nodes else 1.)
            actual = value if stage == "phase" else value*a
            peak = max(peak, abs(actual))
            for item in (r, opposite):
                assert int(item["frame"]) == frame-1 and int(item["view"]) == 0
                close(item["value"], actual)
                close(item["length"], abs(actual))
                close(item["inward"], int(actual < 0))
                direction = triple(item, "n")
                sign = math.copysign(1., sum(a*b for a, b in zip(direction, axis)))
                for v, ref in zip(direction, axis):
                    close(v, sign*ref)
            for v, w in zip(triple(r, "n"), triple(opposite, "n")):
                close(v, -w)
            assert triple(r, "") == triple(opposite, "")
    if stage.startswith("step"):
        peak = 2.4 * math.sqrt(16+4+.25+4+4+.16+18)
    for r in rows:
        close(r["scale"], 3.*.06/peak)
print(f"E06T PASS {len(groups)} states, {sum(map(len, groups.values()))//2} arrow pairs, closed-form rotating axes, stress, deformation, harmonic bound and static restore")

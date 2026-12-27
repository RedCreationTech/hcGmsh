"""E06S synthetic 3-D stress, independently verified against known eigenpairs."""
import csv
import math
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
folder = ROOT / "docs/p0-e06s"


def grid(n):
    return [(x, y, z) for z in range(n) for y in range(n) for x in range(n)]


def fixture():
    sys.path.insert(0, str(ROOT / 'tools'))
    from cae_odb_reader import Exodus

    # Identical field identifiers at two locations. The final set lacks S23.
    names = ["S11", "S22", "S33", "S12", "S13", "S23"]
    point = ["dispX", "dispY", "dispZ"] + names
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
        record = [[f-1], [0.]*64, [.05*f*x for x, _, _ in grid(4)], [0.]*64]
        for n in (4, 3):
            tensors = []
            for x, y, z in grid(n):
                a = f * (1+x*.1) * (1 if n == 3 else .5)
                coeff = [(2, -4, 1, 4, 0, 0), (1, 2, -4, 0, 0, 4),
                         (-4, 1, 2, 0, 4, 0)][z % 3]
                tensors.append([a*c for c in coeff])
            record.extend(zip(*tensors))
        records.append(record+[[42.]*27]*5)
    with (folder / "tensors.e").open("wb") as f:
        db.write(f, records)


if sys.argv[1:] == ["--generate"]:
    fixture()
    sys.exit()

# S = [[2,4,0],[4,-4,0],[0,0,1]] times a. The second and third
# layers cyclically permute the axes. Check analytical directions up to sign.
from collections import defaultdict

groups = defaultdict(list)
with (folder / "tensors.csv").open() as f:
    for r in csv.DictReader(f):
        groups[r["stage"], int(r["view"])].append(r)
modes = {"all": "abc", "max": "a", "mid": "b", "min": "c", "abs": "c",
         "direct": "xyz", "s22": "y", "nodes": "abc", "first": "abc",
         "both": "abc", "original": "abc", "separate": "abc", "linked": "z"}
expected = {(s, 0): m for s, m in modes.items()}
expected.update({("separate", 1): "x", ("linked", 1): "z"})
assert groups.keys() == expected.keys(), groups.keys() ^ expected.keys()


def close(a, b):
    assert math.isclose(float(a), b, rel_tol=2e-6, abs_tol=2e-6), (a, b)


def triple(r, prefix):
    return tuple(float(r[prefix+k]) for k in "xyz")


def dot(a, b):
    return sum(x*y for x, y in zip(a, b))


for key, components in expected.items():
    stage, panel = key
    rows = groups[key]
    f = 1 if stage == "first" else 2
    nodes = stage == "nodes"
    placements = (True, False) if stage == "both" else (stage not in {"original", "linked", "separate"},)
    scale = .12 if stage in {"original", "linked", "separate"} else .06
    n = 4 if nodes else 3
    assert len(rows) == n**3 * len(placements)*len(components)*2
    found = set()
    peak = 0.
    seq = iter(rows)
    for _ in grid(n):
        for warp in placements:
            for component in components:
                r, opposite = next(seq), next(seq)
                x, y, z = triple(r, "")
                y -= .05*f*x if warp else 0.
                shift = 0 if nodes else .5
                ix, iy, iz = (round(c-shift) for c in (x, y, z))
                for actual, index in zip((x, y, z), (ix, iy, iz)):
                    close(actual, index+shift)
                    assert 0 <= index < n
                identity = (ix, iy, iz, warp, component)
                assert identity not in found, identity
                found.add(identity)
                a = f*(1+ix*.1)*(.5 if nodes else 1.)
                k = iz % 3
                if component in "abc":
                    value = dict(a=4, b=1, c=-6)[component]*a
                    v = dict(a=(2, 1, 0), b=(0, 0, 1), c=(-1, 2, 0))[component]
                    axis = v[-k:] + v[:-k]
                else:
                    j = "xyz".index(component)
                    value = (2, -4, 1)[(j-k) % 3]*a
                    axis = [int(t==j) for t in range(3)]
                peak = max(peak, abs(value))
                for item in (r, opposite):
                    assert int(item["frame"]) == f-1
                    close(item["value"], value)
                    close(item["length"], abs(value))
                    close(item["inward"], int(value < 0))
                    direction = triple(item, "n")
                    close(dot(direction, direction), 1.)
                    close(abs(dot(axis, direction)), math.sqrt(dot(axis, axis)))
                close(dot(triple(r, "n"), triple(opposite, "n")), -1.)
                assert triple(r, "") == triple(opposite, "")
    for r in rows:
        close(r["scale"], 3.*scale/peak)
print(f"E06S PASS {len(groups)} states and {sum(map(len,groups.values()))//2} arrow pairs, exact positions, principal axes, signed values, direct components, frame and viewport scope")

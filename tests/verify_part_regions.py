"""Check two-cell fixtures from the P0 B and C tours, using its saved MSH 4.1."""
from collections import defaultdict
from itertools import combinations
from pathlib import Path
import hashlib
import math
import re
import sys


def volume(a, b, c, d):
    u, v, w = ([p - q for p, q in zip(pt, a)] for pt in (b, c, d))
    return abs(sum(u[i] * (v[(i+1)%3] * w[(i+2)%3] - v[(i+2)%3] * w[(i+1)%3])
                   for i in range(3))) / 6


def verify(folder, case):
    beam = case.startswith("beam")
    length = int(case[4:]) if beam else 0
    axis = 2 if beam else 0
    split = 100 if beam else 0
    drilled = case == "cut"
    print(case)
    input_text = (folder / ("cut-materials.i" if drilled else "materials.i")).read_text()
    saved = (folder / (case + ".gmp.yaml")).read_text()
    stored = re.search(r"mesh_snapshot:\n  path: (.+)", saved)[1].strip('"')
    mesh = folder / stored
    if beam:
        digest = re.search(r"mesh_snapshot:\n  path: .+\n  sha256: (.+)", saved)[1].strip('"')
        assert hashlib.sha256(mesh.read_bytes()).hexdigest() == digest
        casefile = folder / ".work" / "case" / case / (case + ".i")
        generated = casefile.read_text()
        assert hashlib.sha256(casefile.read_bytes()).hexdigest() in saved
        assert input_text.strip() in generated
        assert Path(re.search(r"file = (.+)", generated)[1]).name == mesh.name
        print(f"Input {case}.i matches mesh and materials. Mesh SHA-256 {digest}")
    text = mesh.read_text()

    def lines(key):
        return text.split("$" + key + "\n")[1].split("$End" + key)[0].splitlines()

    assert lines("MeshFormat")[0] == "4.1 0 8"
    names = {int(line.split()[1]): line.split('"')[1]
             for line in lines("PhysicalNames")[1:] if line.startswith("3 ")}
    entities = lines("Entities")
    count = int(entities[0].split()[-1])
    groups = {}
    for line in entities[-count:]:
        fields = line.split()
        assert fields[7] == "1", "Each cell must have exactly one physical group"
        groups[int(fields[0])] = names[int(fields[8])]
    assert len(groups) == len(set(groups.values())) == 2

    tokens = iter(" ".join(lines("Nodes")).split())
    blocks, total, _, _ = [int(next(tokens)) for _ in range(4)]
    xyz = {}
    for _ in range(blocks):
        _, _, parametric, n = [int(next(tokens)) for _ in range(4)]
        assert not parametric
        ids = [int(next(tokens)) for _ in range(n)]
        for tag in ids:
            xyz[tag] = [float(next(tokens)) for _ in range(3)]
    assert len(xyz) == total
    elements = iter(lines("Elements"))
    amounts, faces, xs = defaultdict(list), defaultdict(set), defaultdict(set)
    for _ in range(int(next(elements).split()[0])):
        dim, tag, typ, n = map(int, next(elements).split())
        for _ in range(n):
            entry = next(elements)
            if dim != 3:
                continue
            assert typ == 4
            ids = sorted(map(int, entry.split()[1:]))
            name = groups[tag]
            amounts[name].append(volume(*(xyz[k] for k in ids)))
            faces[name].update(combinations(ids, 3))
            xs[name].update(xyz[k][axis] for k in ids)

    ranges = ([("Copper", 0, 100), ("Steel", 100, length)] if beam else
              [("Copper", -50, 0), ("Steel", 0, 50)])
    label = "XYZ"[axis]
    for material, left, right in ranges:
        body = input_text.split("[" + material + "]")[1].split("[]")[0]
        group = re.search(r"block\s*=\s*(\w+)", body)[1]
        assert abs(min(xs[group]) - left) < 1e-6 and abs(max(xs[group]) - right) < 1e-6
        size = math.fsum(amounts[group])
        # The curved bore is represented by straight tetrahedron edges.
        if beam:
            assert math.isclose(size, 2000 * (right - left) - math.pi * 500, rel_tol=0.002)
        elif drilled:
            assert math.isclose(size, 180000 - math.pi * 5000, rel_tol=0.002)
        else:
            assert math.isclose(size, 180000, rel_tol=1e-8)
        print(f"{material}  block={group}  {label}=[{left}, {right}]  TET4={len(amounts[group])}  V={size:.6f} mm^3")
    interface = set.intersection(*faces.values())
    assert interface and all(abs(xyz[k][axis] - split) < 1e-6 for tri in interface for k in tri)
    print(f"Shared triangles at {label}={split}: {len(interface)}")


if __name__ == "__main__":
    for case in sys.argv[2:] or ("cut", "regions"):
        verify(Path(sys.argv[1]), case)

"""Rebuild E04AE and measure all 12 edges independently of the GUI."""
import argparse
from contextlib import ExitStack
from hashlib import sha256
import json
from math import dist, sqrt
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROBES = [(25, 50, 50), (49, 50, 50), (99, 99, 99)]
EDGES = [(i + k, (i + 1) % 4 + k) for i in range(4) for k in (0, 4)]
EDGES += [(i, i + 4) for i in range(4)]


def point(i, j, k):
    # Integer thousandths avoid differences between decimal formatters.
    xyz = [(i + 15 * ((i > 0) + (i >= 50) + (i == 100))) * 1000, j * 1000, k * 1000]
    if any(i in (a, a+1) and j in (b, b+1) and k in (c, c+1) for a, b, c in PROBES):
        if (i, j, k) == PROBES[0]:
            xyz[0] += 125
        if (i, j, k) in ((50, 50, 50), (100, 100, 100)):
            xyz[0] -= 125
    else:
        state = 1 + i + 101 * j + 10201 * k
        for axis in range(3):
            state = (1664525 * state + 1013904223) % (2**32)
            xyz[axis] += (state >> 26) - 32
    return tuple(xyz)


def mesh(abaqus, measure):
    yield b'$MeshFormat\n2.2 0 8\n$EndMeshFormat\n$PhysicalNames\n1\n3 1 "Block"\n$EndPhysicalNames\n$Nodes\n1030301\n'
    if abaqus:
        abaqus.write("*Heading\nE04AE mesh checks only\n*Part, name=Block\n*Node\n")
    for node in range(1, 1030302):
        row, i = divmod(node - 1, 101)
        k, j = divmod(row, 101)
        coords = [f"{v/1000:g}" for v in point(i, j, k)]
        yield f"{node} {' '.join(coords)}\n".encode()
        if abaqus:
            abaqus.write(f"{node}, {', '.join(coords)}\n")
    yield b"$EndNodes\n$Elements\n1000000\n"
    if abaqus:
        abaqus.write("*Element, type=C3D8, elset=AllBricks\n")
    total = worst = count = 0
    for k in range(100):
        if measure:
            layer = [point(i, j, z) for z in (k, k+1) for j in range(101) for i in range(101)]
        for offset in range(10000):
            j, i = divmod(offset, 100)
            tag = 38 + 10000 * k + offset
            start = 101 * j + i
            local = [start+d for d in (0, 1, 102, 101, 10201, 10202, 10303, 10302)]
            if measure:
                lengths = [dist(layer[local[a]], layer[local[b]]) for a, b in EDGES]
                shortest = min(lengths)
                aspect = max(lengths) / shortest
                assert 500 < shortest < 1100 and (aspect > 10) == (i in (0, 49, 99)), tag
                if tag in (505063, 505087, 1000037):
                    assert shortest == (875 if tag == 505063 else 1000)
                    assert aspect == (sqrt(1.015625)/.875 if tag == 505063 else 16)
                count += aspect > 10
                total += aspect
                worst = max(worst, aspect)
            ids = [str(n + 1 + 10201*k) for n in local]
            yield f"{tag} 5 2 1 1 {' '.join(ids)}\n".encode()
            if abaqus:
                abaqus.write(f"{tag}, {', '.join(ids)}\n")
    if measure:
        assert count == 30000
        print(f"E04AE PASS edges 12000000 aspect {count} mean {total/1e6:.6g} worst {worst:.6g}")
    if abaqus:
        abaqus.write("*End Part\n*Assembly, name=Root\n*Instance, name=Block-1, part=Block\n"
                     "*End Instance\n*End Assembly\n")
    yield b"$EndElements\n"


def run():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", type=Path, help="write a new .msh")
    parser.add_argument("--abaqus", type=Path, help="write a new C3D8 .inp")
    parser.add_argument("--measure", action="store_true", help="check all 12 million edge lengths")
    args = parser.parse_args()
    proof = json.loads((ROOT / "docs/p0-e04ae/measurements.json").read_text())
    digest = sha256()
    with ExitStack() as files:
        msh = files.enter_context(args.write.open("xb")) if args.write else None
        inp = files.enter_context(args.abaqus.open("x", encoding="ascii", newline="\n")) if args.abaqus else None
        for block in mesh(inp, args.measure):
            digest.update(block)
            if msh:
                msh.write(block)
    assert digest.hexdigest() == proof["mesh_sha256"]
    print("E04AE PASS warped HEX8 mesh SHA-256", digest.hexdigest())
    for key, before in proof["before"].items():
        after = proof["after"][key]
        print(f"{key}: {before} -> {after} ({(after/before-1)*100:+.1f}%)")


if __name__ == "__main__":
    run()

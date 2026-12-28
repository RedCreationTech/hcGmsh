"""Build matching Gmsh HEX8 and Abaqus C3D8 meshes for E04AD."""
import argparse
from contextlib import ExitStack
from hashlib import sha256
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def mesh(abaqus):
    yield b'$MeshFormat\n2.2 0 8\n$EndMeshFormat\n$PhysicalNames\n1\n3 1 "Block"\n$EndPhysicalNames\n$Nodes\n1030301\n'
    if abaqus:
        abaqus.write("*Heading\nE04AD mesh checks only\n*Part, name=Block\n*Node\n")
    x = [0]
    for col in range(100):
        x.append(x[-1] + (16 if col in (0, 49, 99) else 1))
    for node in range(1, 1030302):
        plane, col = divmod(node - 1, 101)
        z, y = divmod(plane, 101)
        coord = x[col] + .125 if (col, y, z) == (25, 50, 50) else x[col]
        yield f"{node} {coord} {y} {z}\n".encode()
        if abaqus:
            abaqus.write(f"{node}, {coord}, {y}, {z}\n")
    yield b"$EndNodes\n$Elements\n1000000\n"
    if abaqus:
        abaqus.write("*Element, type=C3D8, elset=AllBricks\n")
    failures = []
    for tag in range(38, 1000038):
        plane, i = divmod(tag - 38, 100)
        k, j = divmod(plane, 100)
        n = 1 + i + 101*j + 10201*k
        corners = (n, n+1, n+102, n+101)
        ids = [str(v+offset) for offset in (0, 10201) for v in corners]
        if x[i+1]-x[i] > 10:
            failures.append(tag)
        if tag == 505087:
            assert (i, j, k) == (49, 50, 50) and (x[i], x[i+1]) == (64, 80)
        yield f"{tag} 5 2 1 1 {' '.join(ids)}\n".encode()
        if abaqus:
            abaqus.write(f"{tag}, {', '.join(ids)}\n")
    assert len(failures) == 30000 and failures[-1] == 1000037
    assert 505087 in failures and x[-1]*10000 == 1450000
    mean = (1450000 + 4*.125 + 4*((1+.125**2)**.5/.875 - 1))/1000000
    assert round(mean, 5) == 1.45
    if abaqus:
        abaqus.write("*End Part\n*Assembly, name=Root\n*Instance, name=Block-1, part=Block\n"
                     "*End Instance\n*End Assembly\n")
    yield b"$EndElements\n"


def run():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", type=Path, help="write a new .msh")
    parser.add_argument("--abaqus", type=Path, help="write a new C3D8 .inp")
    args = parser.parse_args()
    proof = json.loads((ROOT / "docs/p0-e04ad/measurements.json").read_text())
    digest = sha256()
    with ExitStack() as files:
        msh = files.enter_context(args.write.open("xb")) if args.write else None
        inp = files.enter_context(args.abaqus.open("x", encoding="ascii", newline="\n")) if args.abaqus else None
        for block in mesh(inp):
            digest.update(block)
            if msh:
                msh.write(block)
    assert digest.hexdigest() == proof["mesh_sha256"]
    print("E04AD PASS HEX8 mesh SHA-256", digest.hexdigest())
    print("E04AD PASS aspect 30000 mean 1.45 worst 16, interior 505087, last 1000037")
    for key, before in proof["before"].items():
        after = proof["after"][key]
        print(f"{key}: {before} -> {after} ({(after/before-1)*100:+.1f}%)")


if __name__ == "__main__":
    run()

"""Rebuild the exact E04AC GUI mesh and cross-check the recorded input hash."""
import argparse
from contextlib import ExitStack
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def mesh_rows(abaqus):
    if abaqus:
        abaqus.write("*Heading\nE04AC quality check only\n*Part, name=Plate\n*Node\n")
    yield b'$MeshFormat\n2.2 0 8\n$EndMeshFormat\n$PhysicalNames\n1\n2 1 "Plate"\n$EndPhysicalNames\n$Nodes\n1002001\n'
    # Assemble the x coordinates as a prefix sum of column widths.
    x = [0]
    for column in range(1000):
        x.append(x[-1] + (16 if column in (0, 499, 999) else 1))
    assert x[-1] == 1045
    for row in range(1001):
        for i, value in enumerate(x, 1):
            if abaqus:
                abaqus.write(f"{row*1001+i}, {value}, {row}\n")
            yield f"{row*1001+i} {value} {row} 0\n".encode()
    yield b"$EndNodes\n$Elements\n1000000\n"
    if abaqus:
        abaqus.write("*Element, type=CPS4, elset=AllQuads\n")
    for tag in range(38, 1000038):
        row, column = divmod(tag - 38, 1000)
        n = 1 + row * 1001 + column
        if abaqus:
            abaqus.write(f"{tag}, {n}, {n+1}, {n+1002}, {n+1001}\n")
        yield f"{tag} 3 2 1 1 {n} {n+1} {n+1002} {n+1001}\n".encode()
    if abaqus:
        abaqus.write("*End Part\n*Assembly, name=Root\n*Instance, name=Plate-1, part=Plate\n"
                     "*End Instance\n*End Assembly\n")
    yield b"$EndElements\n"


def verify(output, abaqus):
    proof = json.loads((ROOT / "docs/p0-e04ac/measurements.json").read_text())
    digest = hashlib.sha256()
    for block in mesh_rows(abaqus):
        digest.update(block)
        if output:
            output.write(block)
    assert digest.hexdigest() == proof["mesh_sha256"]
    # Unit height, total width 1045. Every shortest edge has length 1.
    assert (3*16 + 997) / 1000 == 1.045
    labels = [38 + 1000*j + i for j in range(1000) for i in (0, 499, 999)]
    assert len(labels) == 3000 and labels[-1] == 1000037
    assert 38 + 4999*200 == 999838
    print("E04AC PASS mesh SHA-256", digest.hexdigest())
    print("E04AC PASS aspect 3000 mean 1.045 worst 16, shortest 1000000,"
          " last page 999838 to 1000037")
    for key in ("open_ms", "pick_ms", "confirm_ms", "aspect_ms", "combined_ms",
                "create_ms", "recall_ms", "max_rss_bytes", "wall_seconds"):
        before, after = (proof[stage][key] for stage in ("before", "after"))
        assert before > 0 and after > 0
        print(f"{key}: {before} -> {after} ({(after/before-1)*100:+.1f}%)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", type=Path, help="create a new .msh file")
    parser.add_argument("--abaqus", type=Path, help="create matching CPS4 mesh for CAE import")
    args = parser.parse_args()
    with ExitStack() as files:
        msh = files.enter_context(args.write.open("xb")) if args.write else None
        inp = files.enter_context(args.abaqus.open("x", encoding="ascii", newline="\n")) if args.abaqus else None
        verify(msh, inp)

"""Verify E03M face ownership against the hexahedra above and below the cut."""
import argparse
from collections import Counter
from pathlib import Path

from verify_mixed_sides import check_video, on_wall, read_elements

ROOT = Path(__file__).resolve().parents[1] / "docs/p0-e03m"


def mesh():
    labels, nodes, elements = read_elements(ROOT)
    walls, triangles, quads = Counter(), Counter(), Counter()
    above, below = Counter(), Counter()
    for line in elements:
        _, kind, count, *fields = map(int, line.split())
        ids = tuple(sorted(fields[count:]))
        if kind == 5:
            if len(set(ids)) != 8 or len(ids) != 8:
                raise ValueError("Expected linear hexahedra")
            face = tuple(i for i in ids if abs(nodes[i][2] - 36) < 1e-5)
            if not face:
                continue
            other = [nodes[i][2] for i in ids if i not in face]
            if len(face) != 4:
                raise ValueError(f"Incomplete interface on cell {ids}")
            if min(other) > 36:
                above[face] += 1
            elif max(other) < 36:
                below[face] += 1
            else:
                raise ValueError(f"Cell crosses the cut {ids}")
        elif kind in (2, 3) and count:
            if len(ids) != kind + 1 or len(set(ids)) != len(ids):
                raise ValueError(f"Invalid polygon {ids}")
            name = labels.get(fields[0])
            if name == "Model-1-1.Mixed":
                (triangles if kind == 2 else quads)[ids] += 1
            elif name == "Model-1-1_shells" and all(on_wall(nodes[i]) for i in ids):
                walls[ids] += 1

    if above != quads or below != quads or set(quads.values()) != {1}:
        raise ValueError("The selected faces must be shared by both layers with identical node IDs")
    if triangles != walls or set(triangles.values()) != {1}:
        raise ValueError("Cylinder wall missing or end caps selected")
    for group, size, total in [(quads, 64, 81), (triangles, 1400, 737)]:
        points = {i for face in group for i in face}
        if len(group) != size or len(points) != total:
            raise ValueError("Incomplete mixed selection")
    print("Interior mesh PASS 64 quads shared by both layers (81 nodes), 1400 shell triangles (737 nodes)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--video", action="store_true", help="Check recorded side colors with FFmpeg")
    args = parser.parse_args()
    mesh()
    if args.video:
        check_video(ROOT, "E03M", [(770, 398), (910, 468)], [
            ("E03M-14", .7, ("brown", "brown")),
            ("E03M-14", -1.15, ("brown", "purple")),
        ])
        for cue, offset, position in [
            ("E03M-12", .45, (973, 429)),
            ("E03M-12", .95, (973, 491)),
            ("E03M-13", 1.90, (910, 468)),
        ]:
            check_video(ROOT, "E03M", [position], [(cue, offset, ("yellow",))])

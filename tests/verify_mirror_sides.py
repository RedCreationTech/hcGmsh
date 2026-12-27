"""Verify the E03K mesh and optionally sample the corresponding recorded viewport."""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[1] / "docs/p0-e03k"


def mesh():
    content = (ROOT / "curves.msh").read_text(encoding="utf-8")

    def section(name):
        lines = content.split("$" + name + "\n", 1)[1].split("$End" + name, 1)[0].splitlines()
        if int(lines[0]) != len(lines) - 1:
            raise ValueError(f"Truncated {name}")
        return lines[1:]

    names = ("Middle-1.Model-1-1.Pair", "LocalPair")
    labels = {int(tag): label for dim, tag, label in map(shlex.split, section("PhysicalNames"))
              if dim == "2" and label in names}
    if len(labels) != 2 or set(labels.values()) != set(names):
        raise ValueError("Missing local or inherited surface")
    points = {int(k): (float(x), float(y), float(z))
              for k, x, y, z in map(str.split, section("Nodes"))}
    groups = {name: Counter() for name in names}
    for row in section("Elements"):
        _, kind, ntags, *rest = map(int, row.split())
        if ntags == 0 or rest[0] not in labels:
            continue
        ids = rest[ntags:]
        if kind != 2 or len(set(ids)) != 3 or len(ids) != 3:
            raise ValueError("Expected three distinct vertices per triangle")
        groups[labels[rest[0]]][tuple(sorted(ids))] += 1
    local = groups["LocalPair"]
    if local != groups[names[0]] or set(local.values()) != {1}:
        raise ValueError("Different or duplicate triangles after reversing the selection")

    # Wall and disk meet at the top rim. A complete triangle must belong
    # to exactly one of the three geometric surfaces.
    faces = Counter()
    nodes = set()
    for triangle in local:
        common = {"original", "mirror", "top"}
        for i in triangle:
            nodes.add(i)
            x, y, z = points[i]
            if not 24 - 1e-5 <= z <= 72 + 1e-5:
                raise ValueError(f"Node {i} outside axial range")
            r = math.hypot(x, y)
            on = set()
            if abs(r - 20) < 1e-5:
                on.add("original")
            if abs(math.hypot(x, y - 70) - 20) < 1e-5:
                on.add("mirror")
            if r < 20 + 1e-5 and abs(z - 72) < 1e-5:
                on.add("top")
            common.intersection_update(on)
        if len(common) != 1:
            raise ValueError(f"Unexpected or ambiguous triangle {triangle}")
        faces[common.pop()] += 1
    if len(faces) != 3:
        raise ValueError("Expected two cylindrical walls and one top disk")
    print(f"Mirror mesh PASS {len(nodes)} identical nodes, {len(local)} identical triangles, {dict(faces)}")


def capture():
    timeline = json.loads((ROOT / "timeline.json").read_text(encoding="utf-8"))
    movie = ROOT / "E03K.mp4"
    if hashlib.sha256(movie.read_bytes()).hexdigest() != timeline["sha256"]:
        raise ValueError("MP4 does not match its cue sheet")
    rows = {row["id"]: row for row in timeline["rows"]}
    # Original wall, mirror wall, original top. The 90 degree rotation
    # shifts the projected centers on the 1368 x 804 recording.
    source = [(730, 392), (945, 450), (726, 286)]
    nested = [(730, 473), (945, 364), (726, 374)]
    for cue, offset, pixels, colors in [
        ("E03K-05", .35, source, "BBB"),
        ("E03K-06", .92, source, "BPB"),
        ("E03K-10", .35, nested, "BBB"),
        ("E03K-11", .92, nested, "BPB"),
        ("E03K-13", 1.00, nested, "PBP"),
    ]:
        time = rows[cue]["end"] - offset
        frame = subprocess.check_output([
            "ffmpeg", "-v", "error", "-ss", str(time), "-i", str(movie),
            "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
        ])
        if len(frame) != 1368 * 804 * 3:
            raise ValueError("Unexpected frame dimensions")
        for (x, y), color in zip(pixels, colors):
            matches = 0
            for v in range(y - 6, y + 7):
                for u in range(x - 6, x + 7):
                    i = 3 * (1368 * v + u)
                    r, g, b = frame[i:i + 3]
                    if color == "P":
                        matches += b > r + 20 and r > g + 45
                    else:
                        matches += r > g + 45 and g > b + 25
            if matches < 140:
                raise ValueError(f"Expected {color} at ({x}, {y}) at {time:.2f}s, matched {matches}/169")
        print(f"Mirror capture PASS {cue} at {time:.2f}s", *("brown" if c == "B" else "purple" for c in colors))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--video", action="store_true", help="Also check E03K.mp4 with FFmpeg")
    args = parser.parse_args()
    mesh()
    if args.video:
        capture()

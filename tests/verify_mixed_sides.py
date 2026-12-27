"""Check E03L's mixed shell and solid face membership and optional video evidence."""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[1] / "docs/p0-e03l"


def read_elements(folder):
    data = (folder / "mixed.msh").read_text(encoding="utf-8")

    def section(name):
        lines = data.split("$" + name + "\n", 1)[1].split("$End" + name, 1)[0].splitlines()
        if int(lines[0]) != len(lines) - 1:
            raise ValueError(f"Truncated {name}")
        return lines[1:]

    labels = {int(tag): label for dim, tag, label in map(shlex.split, section("PhysicalNames"))
              if dim == "2"}
    nodes = {int(k): (float(x), float(y), float(z))
             for k, x, y, z in map(str.split, section("Nodes"))}

    return labels, nodes, section("Elements")


def on_wall(point):
    x, y, z = point
    return abs(math.hypot(x / 15, y / 30) - 1) < 1e-5 and 12 - 1e-5 <= z <= 72 + 1e-5


def mesh():
    labels, nodes, elements = read_elements(ROOT)

    def wall(i):
        return on_wall(nodes[i])

    def top(i):
        x, y, z = nodes[i]
        return abs(z - 60) < 1e-5 and abs(x) <= 15 + 1e-5 and abs(y - 70) <= 15 + 1e-5

    expected, mixed = Counter(), Counter()
    for line in elements:
        _, kind, count, *fields = map(int, line.split())
        if kind not in (2, 3) or not count:
            continue
        name = labels.get(fields[0])
        ids = tuple(sorted(fields[count:]))
        if len(ids) != kind + 1 or len(set(ids)) != len(ids):
            raise ValueError(f"Invalid polygon {ids}")
        if name == "Model-1-1.Mixed":
            mixed[ids] += 1
        elif name == "Model-1-1_shells" and kind == 2 and all(map(wall, ids)):
            expected[ids] += 1
        elif name == "Model-1-1_surface" and kind == 3 and all(map(top, ids)):
            expected[ids] += 1
    if mixed != expected or set(mixed.values()) != {1}:
        raise ValueError("Mixed must contain the exact union of the shell wall and solid top")
    for size, expected_faces, expected_nodes in [(3, 1400, 737), (4, 64, 81)]:
        faces = [face for face in mixed if len(face) == size]
        points = {i for face in faces for i in face}
        if (len(faces), len(points)) != (expected_faces, expected_nodes):
            raise ValueError(f"Incomplete {size}-node face group")
        print(f"Mixed mesh PASS {len(faces)} polygons of size {size}, {len(points)} nodes")


def check_video(folder, batch, samples, cases):
    timeline = json.loads((folder / "timeline.json").read_text(encoding="utf-8"))
    movie = folder / f"{batch}.mp4"
    if hashlib.sha256(movie.read_bytes()).hexdigest() != timeline["sha256"]:
        raise ValueError("MP4 does not match its cue sheet")
    rows = {row["id"]: row for row in timeline["rows"]}
    checks = {
        "brown": lambda r, g, b: r > g + 45 and g > b + 25 and g < 115,
        "purple": lambda r, g, b: b > r + 20 and r > g + 45,
        "yellow": lambda r, g, b: r > 175 and g > 150 and g > b + 75,
        "orange": lambda r, g, b: r > g + 35 and g > b + 45 and g > 125,
    }
    for cue, offset, colors in cases:
        time = rows[cue]["start" if offset > 0 else "end"] + offset
        frame = subprocess.check_output([
            "ffmpeg", "-v", "error", "-ss", str(time), "-i", str(movie),
            "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
        ])
        if len(frame) != 1368 * 804 * 3:
            raise ValueError("Unexpected frame dimensions")
        for (x, y), color in zip(samples, colors):
            hits = 0
            for v in range(y - 6, y + 7):
                for u in range(x - 6, x + 7):
                    i = 3 * (1368 * v + u)
                    hits += checks[color](*frame[i:i + 3])
            if hits < 140:
                raise ValueError(f"Expected {color} at ({x}, {y}) at {time:.2f}s, matched {hits}/169")
        label = "Mixed" if batch == "E03L" else batch
        print(f"{label} capture PASS {cue} at {time:.2f}s", *colors)


def capture():
    # The same three viewport locations before and after saving the opposite side.
    # The unselected end cap is translucent, revealing the reverse of the wall.
    samples = [(770, 398), (770, 285), (932, 400)]
    check_video(ROOT, "E03L", samples, [
        ("E03L-08", .75, ("brown", "purple", "orange")),
        ("E03L-10", -1.65, ("purple", "brown", "orange")),
    ])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--video", action="store_true", help="Also check E03L.mp4 with FFmpeg")
    args = parser.parse_args()
    mesh()
    if args.video:
        capture()

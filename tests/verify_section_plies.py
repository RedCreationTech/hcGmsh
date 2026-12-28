"""Check both S4R section streams and the recorded viewport values independently."""
import csv
import json
import math
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / "docs/p0-e06aw"


def verify(root):
    points = {}
    count = 0
    for db, path, prefix in [("A", "plies", "odb"), ("B", "linked", "linked")]:
        data = json.loads((root / (path + ".odb.mock.json")).read_text())
        frames = [amp for step in data["steps"].values() for _, amp in step]
        stream = list(struct.iter_unpack(">III4d", (root / (prefix + ".sections")).read_bytes()))
        start = 0
        for frame, amp in enumerate(frames):
            expected = []
            layer = 0
            for block, category in enumerate(data["shells"].values(), 1):
                for number, description in sorted(category.items(), key=lambda item: int(item[0])):
                    layer += 1
                    if amp == 3 and description.startswith("SPOS"):
                        continue
                    name = description.split("Ply = ")[1]
                    value = 100 * amp + 10 * (block - 1) + int(number)
                    points.setdefault((db, frame, block, name), []).append(value)
                    expected.append((block, 0, layer, value, -value, 0., value / 2))
            end = start + len(expected)
            assert sorted(stream[start:end]) == sorted(expected), (db, frame)
            start = end
        assert start == len(stream)
        count += start

    groups = {
        "category": "initial peerInitial category",
        "Bottom": "lowest lower lowerPeer isolated swap",
        "Middle/Single": "middle sparse restore duplicate common commonPeer unique skip skipCategory",
        "Top": "highest cancel local return",
        "Top / Bottom": "front back",
    }
    stages = {stage: loc for loc, group in groups.items() for stage in group.split()}
    peer = {"peerInitial", "commonPeer", "skip", "skipCategory", "lowerPeer", "isolated", "swap"}
    rows = list(csv.DictReader((root / "plies.csv").read_text().splitlines()))
    for row in rows:
        stage = row["stage"]
        loc = stages.pop(stage)
        db = "B" if stage in peer else "A"
        frame = 3 if stage == "sparse" else 1
        assert row["db"] == db and int(row["frame"]) == frame
        name = "Core-A" if stage == "unique" else "Skin-X"
        if loc != "category":
            assert row["legend"] == f"S11|{name}|{loc}", stage
        else:
            assert row["legend"].count("SNEG") == 2
        for block, col in enumerate(("west", "east"), 1):
            values = points.get((db, frame, block, name), [])
            actual = float(row[col])
            if not values:
                assert stage == "unique" and block == 2 and math.isnan(actual)
                continue
            i = len(values) // 2 if loc == "Middle/Single" else -1 if loc == "Top" or stage == "front" else 0
            assert actual == values[i], (stage, col, actual, values[i])
    assert not stages and len(rows) == 23 and count == 53
    print(f"PASS {count} section samples, {len(rows)} mapper states, two databases, 46 cell readings")


if __name__ == "__main__":
    verify(ROOT)

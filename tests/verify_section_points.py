"""E06AU offline comparison of both section surfaces and the VTK mapper."""
import csv
import json
import math
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1] / "docs/p0-e06au"


def verify(root):
    case = json.loads((root / "shell.odb.mock.json").read_text())
    pts = [(block, int(number), title)
           for block, group in enumerate(case["shells"].values(), 1)
           for number, title in group.items()]
    samples = [(frame, ident, block, number)
               for step in case["steps"].values() for _, frame in step
               for ident, (block, number, title) in enumerate(pts, 1)
               if frame != 3 or title != "SPOS"]
    assert len(samples) == 23
    data = list(struct.iter_unpack(">III4d", (root / "odb.sections").read_bytes()))
    axes = list(struct.iter_unpack(">IIII12f", (root / "odb.orient").read_bytes()))
    assert len(data) == len(axes) == len(samples)
    for i, (frame, ident, block, number) in enumerate(samples):
        # Field values are deliberately returned in reverse order by odbAccess.
        entries = [v for v in samples if v[0] == frame]
        start = i - entries.index(samples[i])
        stop = start + len(entries)
        value = 100 * frame + (block - 1) * 10 + number
        assert (block, 0, ident, value, -value, 0., value / 2) in data[start:stop]
        axis, = [v for v in axes[start:stop] if v[0] == ident]
        assert axis[:7] == (ident, block, 0, 1, .5, .5, 0.)
        angle = math.radians(10 * number + frame)
        c, s = math.cos(angle), math.sin(angle)
        assert all(abs(x-y) < 1e-6 for x, y in zip(axis[7:], (c,s,0.,-s,c,0.,0.,0.,1.)))
    with (root / "sections.csv").open() as stream:
        states = list(csv.DictReader(stream))
    expected = {
        "default": (1, 1, 2), "core": (1, 3, 2), "cancel": (1, 3, 2),
        "upper": (1, 5, 8), "front": (1, 5, 8), "back": (1, 3, 2),
        "nextBack": (2, 3, 2), "nextFront": (2, 5, 8),
        "absent": (3, None, None), "retained": (3, 3, 2),
        "empty": (3, None, None), "restored": (1, 5, 8), "common": (1, 1, 2)
    }
    assert [r["stage"] for r in states] == list(expected)
    for r in states:
        name = r["stage"]
        frame, west, east = expected[name]
        assert int(r["frame"]) == frame
        assert r["legend"].startswith("S11|")
        base = frame * 100
        for block, (col, number) in enumerate(zip(("west", "east"), (west, east))):
            x = float(r[col])
            assert math.isnan(x) if number is None else x == base + block * 10 + number, r
        if name in ("front", "back", "nextFront", "nextBack", "absent", "retained"):
            assert r["side"] == ("back" if name in ("back", "nextBack", "retained") else "front")
            assert all(s in r["legend"] for s in ("Ply-Core", "SPOS", "SNEG"))
            low, high = base + 3, base + (12 if frame == 3 else 18)
        elif name == "empty":
            assert "No data" in r["legend"]
            low, high = 0, 1
        else:
            low, high = base + west, base + 10 + east
        assert (float(r["min"]), float(r["max"])) == (low, high), r
    print("E06AU PASS 13 mapper states, 23 section samples, 23 IP bases, 2 categories, 5 frames")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O to enable checks")
    verify(ROOT)

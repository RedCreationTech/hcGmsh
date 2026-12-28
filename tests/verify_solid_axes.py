"""Independent check of the solid material triads from part_ui_e07_solid_axes."""
import json
import math
import sys
from pathlib import Path


def close(actual, expected):
    assert len(actual) == len(expected)
    assert all(abs(a - b) < 1e-9 for a, b in zip(actual, expected)), (actual, expected)


def verify(folder):
    # The Grain X axis follows (3,4,0), the plane point is directly above
    # the origin. Positive rotations mix the next two axes cyclically.
    grain = [(0.6, 0.8, 0), (0, 0, 1), (0.8, -0.6, 0)]
    world = [(1, 0, 0), (0, 1, 0), (0, 0, 1)]
    sections, datums = set(), set()
    for case, angle in enumerate([90, 30, -30, 30]):
        basis = grain if case else world
        axis = case or 3
        record = json.loads((folder / f"axis{case}.json").read_text(encoding="utf-8"))
        assert "material_error" not in record
        assert record["rotation_axis"] == axis and record["angle"] == angle
        assert record["effective_section_id"]
        sections.add(record["effective_section_id"])
        if case:
            assert record["datum_id"]
            datums.add(record["datum_id"])
        else:
            assert record["datum_id"] == ""
        expected = list(basis)
        c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
        j, k = axis % 3, (axis + 1) % 3
        expected[j] = [c*x + s*y for x, y in zip(basis[j], basis[k])]
        expected[k] = [c*y - s*x for x, y in zip(basis[j], basis[k])]
        for i, vector in enumerate(expected, 1):
            close(record[f"direction_{i}"], vector)
        lines = (folder / f"axis{case}.inp").read_text(encoding="utf-8").splitlines()
        n = lines.index("*ORIENTATION, NAME=SolidOri_1")
        close(list(map(float, lines[n+1].split(","))), basis[0] + basis[1])
        close(list(map(float, lines[n+2].split(","))), [axis, angle])
        assert lines[n+3].startswith("*SOLID SECTION, ELSET=")
        assert lines[n+3].endswith(", MATERIAL=Steel, ORIENTATION=SolidOri_1")
    assert len(sections) == len(datums) == 1
    stale = json.loads((folder / "stale.json").read_text(encoding="utf-8"))
    assert "失效" in stale["material_error"]
    assert not any(key.startswith("direction_") for key in stale)
    print("E07BG PASS 4 MCP triads, 4 unrotated INP bases and rotations, stale reference")


if __name__ == "__main__":
    verify(Path(sys.argv[1]))

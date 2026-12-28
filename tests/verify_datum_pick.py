"""Check the reference bases returned by MCP after the datum picking tour."""
import json
import math
import sys
from pathlib import Path


def close(actual, expected):
    assert len(actual) == 3
    assert math.dist(actual, expected) < 1e-9, (actual, expected)


def verify(folder):
    rows = json.loads((folder / "systems.json").read_text(encoding="utf-8"))
    # Origin, first and second reference axes fixed by the tour coordinates.
    expected = {
        "Corner": ("RECTANGULAR", [50, 30, 60], [0, -1, 0], [0, 0, -1]),
        "Bore": ("CYLINDRICAL", [0, 0, 30], [.6, .8, 0], [-.8, .6, 0]),
        "Pole": ("SPHERICAL", [0, -30, 60], [0, 0, 1], [0, 1, 0]),
        "Offset": ("RECTANGULAR", [-32, 10, 20], [1, 0, 0], [0, 1, 0]),
    }
    assert set(rows) == set(expected)
    owners, ids = set(), set()
    for name, (kind, origin, u, v) in expected.items():
        row = rows[name]
        assert row["type"] == "Csys" and row["coordinate_system"] == kind
        assert row["owner_id"] and row["object_id"]
        owners.add(row["owner_id"])
        ids.add(row["object_id"])
        close(row["point"], origin)
        close(row["x_axis"], u)
        z = [u[1]*v[2] - u[2]*v[1], u[2]*v[0] - u[0]*v[2], u[0]*v[1] - u[1]*v[0]]
        close(row["direction"], z)
    assert len(ids) == 4 and len(owners) == 1 and ids.isdisjoint(owners)
    print("E07BH PASS four reference bases, three datum types, one owner, four IDs")


if __name__ == "__main__":
    verify(Path(sys.argv[1]))

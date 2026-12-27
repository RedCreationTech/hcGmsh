"""Validate the E06F field-history and two viewport traces against Exodus."""
import csv
import math
from pathlib import Path
import sys

from verify_linked_fields import DOCS, read_field


def verify(path):
    times, values = read_field(DOCS / "p0-e05b" / "field.e")
    assert times == list(range(7))
    sparse = [(0, 0), (2, 2), (4, 6), (6, 8)]
    expected = {"all": list(enumerate(times)), "filtered": sparse,
                "pane0": sparse, "pane1": sparse}
    seen = {name: [] for name in expected}
    with path.open(encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            raw = int(row["frame"])
            assert 0 <= raw < len(times) and times[raw] == float(row["solver_time"]), row
            assert math.isclose(float(row["ux_max"]), max(values["disp_x"][raw]),
                                rel_tol=1e-6, abs_tol=1e-15), row
            seen[row["state"]].append((raw, float(row["display_time"])))
    assert seen == expected, seen
    print("E06F PASS 11 XY and 8 viewport samples match Exodus frames, solver times, display times and peak Ux")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so that all checks are enabled.")
    verify(Path(sys.argv[1]) if len(sys.argv) > 1 else DOCS / "p0-e06f" / "active.csv")

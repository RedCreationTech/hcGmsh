"""Verify the E06E player checkpoints against the archived Exodus nodal fields."""
import csv
import math
from pathlib import Path
import sys

from verify_linked_fields import DOCS, SOURCES, read_field

# Player position followed by the expected database frame in each viewport.
CHECKPOINTS = {
    "first": (0, 0, 0, 0),
    "next": (1, 1, 1, 1),
    "last": (6, 6, 6, 4),
    "previous": (5, 5, 5, 4),
    "typed": (3, 3, 3, 3),
    "slider": (2, 2, 2, 2),
    "exclude": (0, 0, 2, 0),
    "once": (6, 6, 2, 4),
    "invalid": (6, 6, 6, 4),
    "time-start": (0, 0, 0, 1),
    "time-select": (2, 1, 1, 3),
    "time-end": (3, 1, 1, 4),
    "solo": (0, 0, 1, 4),
}


def verify(trace):
    archives = {i: read_field(DOCS / item[3] / "field.e") for i, item in SOURCES.items()}
    with trace.open(encoding="utf-8") as stream:
        rows = list(csv.DictReader(stream))
    expected = [(state, v) for state in CHECKPOINTS for v in SOURCES]
    assert [(r["state"], r["viewport"]) for r in rows] == expected
    for row in rows:
        i = row["viewport"]
        reference = CHECKPOINTS[row["state"]]
        assert row["job_id"] == SOURCES[i][2], row
        frame = reference[int(i)]
        assert int(row["cursor"]) == reference[0] and int(row["frame"]) == frame, row
        times, arrays = archives[i]
        assert times[frame] == float(row["time"]), row
        value = max(arrays["disp_z" if i == "3" else "disp_x"][frame])
        assert math.isclose(value, float(row["ux_or_uz_max"]), rel_tol=1e-6, abs_tol=1e-15), row
    print(f"E06E PASS {len(rows)} player readings match job IDs, frames, times and Exodus displacement maxima")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so that all checks are enabled.")
    verify(Path(sys.argv[1]) if len(sys.argv) > 1 else DOCS / "p0-e06e" / "movie.csv")

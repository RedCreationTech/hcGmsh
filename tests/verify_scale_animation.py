"""Verify both scale-factor display pipelines against the archived Exodus frame."""
import csv
import math
from pathlib import Path
import re
import subprocess
import sys

from verify_linked_fields import DOCS, read_field


def verify(path):
    source = DOCS / "p0-e05b" / "field.e"
    times, fields = read_field(source)
    text = subprocess.check_output(["ncdump", "-p", "9,17", "-v", "coordx",
                                    str(source)], text=True)
    x = list(map(float, re.search(r"coordx\s*=\s*([^;]+);", text)[1].split(",")))
    u = fields["disp_x"][2]
    t = fields["T"][2]
    assert times[2] == 2 and len(x) == len(u) == len(t)
    assert max(t) - min(t) < 1e-9
    states = {
        "zero": 0, **{f"half{i}": i / 6 for i in range(1, 7)},
        "negative": -1, "negativeHalf": -.5, "middle": 0,
        "positiveHalf": .5, "positive": 1, "solo": -1,
        "temperature": -1, "temperatureHalf": -.5, "rejoin": -1,
        "once": 1, "restore": 1,
    }
    seen = []
    with path.open(encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            name, view = row["state"], int(row["viewport"])
            seen.append((name, view))
            solo = name in ("solo", "temperature", "temperatureHalf")
            f = 1 if solo and view == 1 else states[name]
            assert row["frame"] == "2" and float(row["base"]) == 500
            checks = {"factor": f, "ux_right": f * max(u), "raw_ux": max(u),
                      "x_max": max(a + f * 500 * b for a, b in zip(x, u)),
                      "temperature": t[0] * (f if name.startswith("temp") else 1)}
            for key, expected in checks.items():
                assert math.isclose(float(row[key]), expected, rel_tol=2e-7,
                                    abs_tol=1e-12), (name, view, key, row[key], expected)
    assert seen == [(s, i) for s in states for i in (1, 2)], seen
    print(f"E06G PASS {len(seen)} viewport records match original F2, scaled Ux, "
          "temperature and deformed X extrema")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so that all checks are enabled.")
    verify(Path(sys.argv[1]) if len(sys.argv) > 1 else DOCS / "p0-e06g" / "scale.csv")

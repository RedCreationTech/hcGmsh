"""Check the E06Y lifecycle trace against the archived input and field copy."""
import csv
from datetime import datetime
import json
from pathlib import Path
import re
import subprocess

base = Path(__file__).resolve().parents[1] / "docs/p0-e06y"
fixture = json.loads((base / "close.odb.mock.json").read_text(encoding="utf-8"))
count = sum(map(len, fixture["steps"].values()))
header = subprocess.check_output(["ncdump", "-h", str(base / "odb.e")], text=True)
assert int(re.search(r"time_step\s*=.*\((\d+) currently\)", header)[1]) == count == 6

# Last two columns track the first conversion of each file, even after reopening.
expected = {
    "three": (3, count, 1, 0),
    "cancel": (3, count, 1, 1),
    "kept": (3, count, 1, 1),
    "confirm": (3, count, 1, 1),
    "peers_closed": (1, count, 0, 1),
    "empty_active": (1, 0, 0, 1),
    "active": (1, count, 0, 1),
    "all_closed": (0, 0, 0, 0),
    "unreferenced": (1, count, 0, 0),
    "detached_closed": (1, count, 0, 0),
}
with (base / "lifecycle.csv").open(encoding="utf-8") as handle:
    rows = list(csv.DictReader(handle))
assert [r["stage"] for r in rows] == list(expected)
timestamps = {}
for row in rows:
    stage = row["stage"]
    assert tuple(int(row[k]) for k in ("readers", "frames", "cacheA", "cacheB")) == expected[stage], row
    assert int(row["frame_details"]) == bool(int(row["frames"])), row
    if stage in ("cancel", "confirm", "active", "unreferenced"):
        name = "MCP.odb" if stage == "active" else "模拟双实例.odb"
        references = {"active": "视口 3", "unreferenced": ""}.get(stage, "视口 1、视口 2")
        assert row["db"] == name and row["viewports"] == references, row
        stamp = datetime.strptime(row["updated"], "%Y-%m-%d %H:%M:%S")
        assert timestamps.setdefault(name, stamp) == stamp
    else:
        assert not (row["db"] or row["viewports"] or row["updated"])
print("E06Y PASS 10 lifecycle states, 4 dialog selections, 6 source frames")

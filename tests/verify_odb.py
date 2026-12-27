"""Cross-check the recorded mock odbAccess session using ncdump and the original test inputs."""
import csv
import json
import math
from pathlib import Path
import re
import subprocess

folder = Path(__file__).resolve().parents[1] / "docs/p0-e06o"
fixture = json.loads((folder / "demo.odb.mock.json").read_text())
fields = subprocess.check_output(["ncdump", "-p", "9,17", folder / "odb.e"], text=True).split("data:")[-1]


def values(name):
    m = re.search(r"\b" + name + r"\s*=\s*([^;]+);", fields)
    assert m, name
    return [float(s) for s in m[1].split(",")]


def check(got, expected):
    assert len(got) == len(expected)
    for a, b in zip(got, expected):
        assert math.isclose(a, b, abs_tol=1e-6), (a, b)


frames = [(step + t, amp) for step, group in enumerate(fixture["steps"].values()) for t, amp in group]
assert len(frames) == 6 and frames[2][0] == frames[3][0] and frames[2][1] != frames[3][1]
assert len(fixture["instances"]) == 2 and len(set(fixture["labels"])) == 8
check(values("time_whole"), list(range(6)))
check(values("connect1"), list(range(1, 9)))
check(values("connect2"), list(range(9, 17)))
assert re.findall(r'"([^"]+)"', re.search(r"name_nod_var\s*=([^;]+);", fields)[1]) == ["UX", "UY", "UZ", "TEMP"]
weights = [amp * i * n for _, amp in frames for i in (1, 2) for n in range(1, 9)]
check(values("vals_nod_var3"), [v / 80 for v in weights])
check(values("vals_nod_var4"), [v + 290 for v in weights])
for i in (1, 2):
    check(values(f"vals_elem_var1eb{i}"), [10 * amp * i for _, amp in frames])
with (folder / "odb.csv").open() as f:
    rows = list(csv.DictReader(f))
assert len(rows) == len(frames)
for k, (time, amp) in enumerate(frames):
    check([float(rows[k][s]) for s in ("raw", "time", "temperature", "uz", "pmin", "pmax")],
          [k, time, 290 + 16 * amp, amp / 5, 10 * amp, 20 * amp])
print("E06O PASS simulated odbAccess, 96 node temperatures and displacements, 12 cell pressures, six VTK frames")

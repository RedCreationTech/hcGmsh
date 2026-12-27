"""Compare E06N's plotted samples with Exodus values and archived coordinates."""
import csv
import json
import math
from pathlib import Path
import re
import subprocess
import sys

base = Path(__file__).resolve().parents[1] / "docs" / "p0-e06n"
trace = Path(sys.argv[1]) if len(sys.argv) > 1 else base / "domains.csv"
project = (base / "domains.gmp.yaml").read_text(encoding="utf-8")
modes, sweep, arc = json.loads(project.split("step_times: '")[1].split("'")[0])
data = subprocess.check_output(
    ["ncdump", "-v", "time_whole,name_nod_var,vals_nod_var1", str(base / "domains.e")],
    text=True,
).split("data:", 1)[1]
assert re.search(r'name_nod_var\s*=\s*"S.real"', data)


def numbers(name):
    match = re.search(rf"\b{name}\s*=\s*([^;]+);", data)
    return [float(x) for x in match.group(1).split(",")]


keys = numbers("time_whole")
values = numbers("vals_nod_var1")
assert keys == list(range(10)) and len(values) == 36 * len(keys)
maxima = [max(values[36 * i:36 * (i + 1)]) for i in range(len(keys))]
freq = modes["frequencies"] + sweep["frequencies"]
assert freq[0] is None and modes["base_state"]
assert arc["load_factors"] == [0, .7, .45]
same = [i for i, f in enumerate(freq) if f == 20]
assert same == [2, 3, 5]
expected = []


def add(name, ids, axis="Frame", coords=None):
    if coords is None:
        coords = ids
    for i, x in zip(ids, coords, strict=True):
        expected.append((name, i, axis, x, maxima[i]))


add("mixed", range(10))
add("without_base", range(1, 10))
add("spectral", [i for i, f in enumerate(freq) if f in (10, 20, 30)])
add("same_hz", same)
add("modal", [1, 2, 3], "Mode", modes["modes"][1:])
add("sweep", [4, 5, 6], "Frequency (Hz)", sweep["frequencies"])
add("arc", [7, 8, 9], "Arc length", arc["arc_lengths"])
add("scaled", [7, 8, 9], "Arc length", [x * 1.6 / arc["arc_lengths"][-1] for x in arc["arc_lengths"]])
with trace.open(encoding="utf-8") as f:
    for row, (state, raw, axis, x, peak) in zip(csv.DictReader(f), expected, strict=True):
        assert (row["state"], int(row["raw"]), row["axis"]) == (state, raw, axis), row
        assert math.isclose(float(row["x"]), x, abs_tol=1e-12), row
        assert math.isclose(float(row["S_max"]), peak, abs_tol=1e-10), row
print(f"E06N PASS {len(expected)} samples in 8 sequences, 10 Exodus fields, modes, Hz, arc lengths and frame IDs")

"""Compare the E06D viewport trace against the original Exodus nodal arrays."""
import csv
import math
from pathlib import Path
import re
import subprocess
import sys

DOCS = Path(__file__).resolve().parents[1] / "docs"
SOURCES = {
    "1": ("Thermal", "Run", "job_20261227_091143_ng3w2k", "p0-e05b"),
    "2": ("Mechanical", "Run", "job_20261227_091642_wn6urh", "p0-e05c"),
    "3": ("Mechanical", "Push", "job_20261227_102200_nplhgo", "p0-e07d"),
}
FRAMES = {
    **dict.fromkeys(("initial", "push", "force", "heat", "temperature", "last"), (6, 6, 4)),
    "prev": (5, 5, 3),
    "first": (0, 0, 0),
    "hold": (3, 3, 4),
    "select": (1, 1, 1),
    "individual": (3, 1, 1),
    **dict.fromkeys(("next", "independent", "reopen", "reactivate"), (4, 2, 2)),
}


def read_field(path):
    text = subprocess.check_output(
        ["ncdump", "-p", "9,17", "-v",
         "time_whole,name_nod_var,vals_nod_var1,vals_nod_var2,vals_nod_var3",
         str(path)], text=True)
    count = int(re.search(r"num_nodes = (\d+)", text)[1])
    data = dict(re.findall(r"(\w+)\s*=\s*([^;]*);", text.split("data:", 1)[1]))
    names = re.findall(r'"([^"]+)"', data["name_nod_var"])
    times = list(map(float, data["time_whole"].split(",")))
    values = {}
    for i, name in enumerate(names[:3], 1):
        numbers = list(map(float, data[f"vals_nod_var{i}"].split(",")))
        assert len(numbers) == count * len(times) and all(map(math.isfinite, numbers))
        values[name] = [numbers[k:k + count] for k in range(0, len(numbers), count)]
    return times, values


def verify(trace):
    fields = {i: read_field(DOCS / item[3] / "field.e") for i, item in SOURCES.items()}
    entries = set()
    with trace.open(encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            i = row["viewport"]
            key = row["state"], i
            assert key not in entries, key
            entries.add(key)
            assert (row["model"], row["job"], row["job_id"]) == SOURCES[i][:3], key
            times, data = fields[i]
            frame = int(row["frame"])
            assert frame == FRAMES[row["state"]][int(i) - 1], key
            assert 0 <= frame < len(times) and times[frame] == float(row["time"]), key
            var = row["field"]
            temperature = (row["state"] == "temperature" and i != "3") or (
                row["state"] in {"independent", "reopen", "reactivate"} and i == "2")
            assert (var == "T") == temperature, key
            if var.lower().startswith("disp"):
                var = "disp_z" if i == "3" else "disp_x"
            assert var in {"T", "disp_x", "disp_z"}, key
            samples = data[var][frame]
            for name, value in (("min", min(samples)), ("max", max(samples))):
                assert math.isclose(value, float(row[name]), rel_tol=1e-6, abs_tol=1e-15), (key, name, value, row)
    assert entries == {(state, i) for state in FRAMES for i in SOURCES}
    print(f"E06D PASS {len(entries)} viewport readings match three Exodus archives, times and nodal extrema")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so that all checks are enabled.")
    verify(Path(sys.argv[1]) if len(sys.argv) > 1 else DOCS / "p0-e06d" / "linked.csv")

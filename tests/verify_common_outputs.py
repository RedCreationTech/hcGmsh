"""Rebuild the linked lists, per-job extrema and XY samples from archived outputs."""
import csv
import math
import re
import subprocess

from verify_linked_fields import DOCS, SOURCES, read_field

if not __debug__:
    raise SystemExit("Run without -O to enable assertions.")

base = DOCS / "p0-e07aa"
sources = {i: DOCS / job[3] for i, job in SOURCES.items()}


def rows(path):
    with path.open(encoding="utf-8") as stream:
        return list(csv.DictReader(stream))


def nodal(path):
    text = subprocess.check_output(["ncdump", "-v", "name_nod_var", str(path)], text=True)
    raw = set(re.findall(r'"([^"]+)"', text.split("data:", 1)[1]))
    vectors = {name[:-1] for name in raw if name.endswith("_x")
               and {name[:-1] + axis for axis in "xyz"} <= raw}
    scalars = raw - {v + axis for v in vectors for axis in "xyz"}
    return {"P:" + key for key in scalars | vectors}, vectors


primary, vectors = zip(*(nodal(folder / "field.e") for folder in sources.values()))
histories = [rows(folder / "history.csv") for folder in sources.values()]
a, b, c = (set(records[0]) - {"time"} for records in histories)
intersection = a & b
assert not intersection & c
assert intersection == {"ux_right", "T_mean", "sxx_mean"}
common = set.intersection(*primary)
assert common == {"P:disp_"}
shared = set.intersection(*vectors)
expected = {
    "local": ("fieldPrimary", primary[1]), "three": ("fieldPrimary", common),
    "deformation": ("fieldDeformed", shared), "symbol": ("symbolNames", shared),
    "centroid": ("symbolNames", set()), "cancelLinks": ("fieldPrimary", common),
    "pair": ("fieldPrimary", primary[0] & primary[1]), "again": ("fieldPrimary", common),
}
for stage, items in {
    "localHistory": b, "none": intersection & c, "pairHistory": intersection,
    "means": {name for name in intersection if name.endswith("_mean")},
    "miss": {name for name in intersection if name.startswith("left")},
    "cleared": intersection, "independent": intersection, "noneAgain": intersection & c,
    "unavailable": set(), "complexMismatch": intersection - {"ux_right"},
    "online": intersection, "restored": b, "tools": intersection,
}.items():
    expected[stage] = "historyVariables", items
lists = rows(base / "common.csv")
for row in lists:
    widget, items = expected.pop(row["stage"])
    assert (row["list"], row["items"]) == (widget, "|".join(sorted(items))), row
assert not expected, expected

fields = {i: read_field(folder / "field.e") for i, folder in sources.items()}
masks = dict(initial="ddd", filter="ddd", temperature="ttd", cancel="ttd",
             displacement="ddd", single="dtd", reapply="ttd")
pending = {(name, i) for name in masks for i in sources}
readings = rows(base / "linked.csv")
for row in readings:
    stage, i = row["state"], row["viewport"]
    pending.remove((stage, i))
    assert (row["model"], row["job"], row["job_id"]) == SOURCES[i][:3], row
    times, data = fields[i]
    assert int(row["frame"]) == len(times)-1 and float(row["time"]) == times[-1], row
    temperature = masks[stage][int(i)-1] == "t"
    assert row["field"] == ("T" if temperature else "disp_"), row
    key = "T" if temperature else ("disp_z" if i == "3" else "disp_x")
    values = data[key][-1]
    for name, fn in (("min", min), ("max", max)):
        assert math.isclose(float(row[name]), fn(values), rel_tol=1e-6, abs_tol=1e-15), row
assert not pending

samples = rows(base / "history.csv")
curves = list(dict.fromkeys(row["curve"] for row in samples))
assert len(curves) == 3 and curves[0] == "Right", curves
assert len(samples) == 3 * len(histories[1])
for curve, name in zip(curves, ("ux_right", "ux_right", "T_mean")):
    actual = [row for row in samples if row["curve"] == curve]
    assert len(actual) == len(histories[1])
    for value, source in zip(actual, histories[1]):
        assert value["variable"] == name and float(value["time"]) == float(source["time"]), value
        assert float(value["value"]) == float(source[name]), value
print(f"E07AA PASS {len(lists)} lists, {len(readings)} viewport readings, {len(samples)} XY samples")

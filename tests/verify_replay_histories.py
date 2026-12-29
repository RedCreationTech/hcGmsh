"""Check both interrupted MPI writes and every sampled value in the E06BF receipt."""
import csv
import hashlib
import json
from pathlib import Path
import sys


def check(folder):
    runs = json.loads((folder / "runs.json").read_text())
    assert len({r["exe"] for r in runs.values()}) == 1
    for filename in ("model.i", "bar.msh"):
        digest = hashlib.sha256((folder / filename).read_bytes()).hexdigest()
        assert all(r["before"][filename] == r["after"][filename] == digest for r in runs.values())
    assert runs["normal"]["rc"] == runs["resumed"]["rc"] == 0
    args = runs["normal"]["args"] + ["--gmp-stop-mesh-twice"]
    assert runs["half"]["args"] == args
    for step, stopped, resumed in [(5, "half", "middle"), (6, "middle", "resumed")]:
        first, next_run = runs[stopped], runs[resumed]
        assert first["rc"] == 75 and first["after"] == next_run["before"]
        assert f"E06BF SIGKILL rank 0 writing {step:04d} mesh, 4096 bytes" in first["log"]
        base = f"model_out_cp/{step - 1:04d}"
        assert next_run["args"] == args + ["--recover", base]
        assert sum(key.startswith(base + "-") for key in first["after"]) == 9
        assert any(f"Using {base} for recovery" in row for row in next_run["log"])

    raw = (folder / "raw.csv").read_bytes()
    for name, count in [("half", 7), ("middle", 9)]:
        partial = (folder / (name + ".csv")).read_bytes()
        assert raw.startswith(partial) and len(partial.splitlines()) == count
    for tag, duplicate_indices, times in [
        ("", [7, 9], [i / 4 for i in range(9)]),
        ("-ux_only", [7, 9], [i / 4 for i in range(9)]),
        ("-temperature", [5], [i / 2 for i in range(5)]),
    ]:
        suffix = tag + ".csv"
        lines = (folder / ("raw" + suffix)).read_bytes().splitlines(keepends=True)
        for index in reversed(duplicate_indices):
            assert lines[index] == lines[index - 1]
            del lines[index]
        result = folder / ("resumed" + suffix)
        assert b"".join(lines) == result.read_bytes() == (folder / ("normal" + suffix)).read_bytes()
        with result.open(newline="") as stream:
            rows = list(csv.DictReader(stream))
        assert [float(row["time"]) for row in rows] == times
        for t, row in zip(times, rows):
            if tag != "-temperature":
                assert abs(float(row["ux_right"]) - t * 1e-4) < 1e-11
            if tag != "-ux_only":
                assert abs(float(row["T_mean"]) - (293.15 + t * 10 if t else 0)) < 1e-8
        print(f"E06BF PASS {result.name}, {len(times)} samples, {len(duplicate_indices)} repeated rows")


if __name__ == "__main__":
    check(Path(sys.argv[1]))

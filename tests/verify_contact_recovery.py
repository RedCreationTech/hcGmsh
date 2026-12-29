"""Compare serial, distributed and resumed MOOSE contact outputs, including partial histories."""
import json
import sys
from pathlib import Path

import numpy as np
from netCDF4 import Dataset, chartostring

TIMES = np.array([0, 1, 2, 3, 4, 5, 6, 6.5, 7.5, 8, 9, 10, 11, 12])


def close(actual, expected, tolerance=2e-6):
    np.testing.assert_allclose(actual, expected, atol=tolerance, rtol=0, equal_nan=False)


def read(folder, stem):
    csv = "history" if stem == "field" else stem
    history = np.genfromtxt(folder / (csv + ".csv"), delimiter=",", names=True)
    np.testing.assert_array_equal(history["time"], TIMES)
    with Dataset(folder / (stem + ".e")) as ds:
        ds.set_auto_mask(False)
        np.testing.assert_array_equal(ds["time_whole"][:], TIMES)
        coords = np.column_stack([ds["coord" + a][:] for a in "xyz"])
        assert len(coords) == len(np.unique(coords, axis=0)) == 32
        order = np.lexsort(coords.T)
        fields = {key: ds[f"vals_nod_var{i}"][:, order]
                  for i, key in enumerate(chartostring(ds["name_nod_var"][:]), 1)}
        assert len(fields) == 10
        groups = {name: set(zip(ds[f"elem_ss{i}"][:], ds[f"side_ss{i}"][:]))
                  for i, name in enumerate(chartostring(ds["ss_names"][:]), 1)}
        left, right = groups["SecondaryA"], groups["SecondaryB"]
        assert left and right and left.isdisjoint(right)
        assert groups["gmp_mortar_1_union"] == left | right
    return coords[order], fields, history


def check_replayed_rows(folder):
    # Verify the exact row retained by CAE, not just its numeric tolerance.
    for stem, clean, expected in [
        ("history_csv", "history", [6.5, 10]), ("early", "early", [6.5]), ("late", "late", [10]),
    ]:
        source = (folder / f"raw-{stem}.csv").read_bytes()
        lines = source.splitlines(keepends=True)
        times = [float(row.split(b",")[0]) for row in lines[1:]]
        repeated = [i for i in range(len(times) - 1) if times[i] == times[i+1]]
        assert [times[i] for i in repeated] == expected
        for i in reversed(repeated):
            del lines[i+1]
        assert b"".join(lines) == (folder / f"{clean}.csv").read_bytes()
        if stem == "history_csv":
            for name in ("half", "second"):
                assert source.startswith((folder / f"{name}.csv").read_bytes())
        print(f"E06BH PASS {stem} retained recomputed rows at {expected}")


def check_repeated(folder, runs, history, torn):
    flag = "--gmp-stop-headers7-11" if torn else "--gmp-stop-steps7-11"
    for previous, current, step, checkpoint, end in [
        ("half", "middle", 7, "0006", 7),
        ("middle", "resumed", 11, "0010", 11),
    ]:
        if runs:
            stopped, following = runs[previous], runs[current]
            assert stopped["rc"] == 75 and flag in stopped["args"]
            assert following["args"][-2:] == ["--recover", "model_out_cp/" + checkpoint]
            assert stopped["after"] == following["before"]
            prefix = "model_out_cp/" + checkpoint + "-"
            assert sum(k.startswith(prefix) for k in stopped["after"]) == 9
            log = (folder / "solver.txt").read_text().split(f"[{previous}]\n")[1].split(f"[{current}]\n")[0]
            if torn:
                assert f"E06BH SIGKILL rank 0 writing {step:04d} header, 4096 bytes" in log
                assert f"model_out_cp/{step:04d}-restart-0.rd/header" in stopped["after"]
            else:
                assert f"E05BE SIGKILL rank 0 at step {step}" in log
        name = "half.csv" if previous == "half" else "second.csv"
        partial = np.genfromtxt(folder / name, delimiter=",", names=True)
        if torn:
            end += 1
            if previous == "middle":
                assert partial["time"][7] == partial["time"][8] == 6.5
                partial = np.delete(partial, 7)
        np.testing.assert_array_equal(partial["time"], TIMES[:end])
        for key in history.dtype.names:
            close(history[key][:end], partial[key])
    if runs:
        assert runs["resumed"]["rc"] == 0
        print("PASS 0006 and 0010 checkpoint hashes")
    print("PASS CSV prefixes: 6.5,10" if torn else "PASS CSV prefixes: 6,9")


def check_ranges(folder, runs, history, normal, batch):
    for name, column, bound, mask in [
        ("early", "FixedA_reaction_x", "end_time=7.5", TIMES <= 7.5),
        ("late", "FixedB_reaction_x", "start_time=9", TIMES >= 9),
    ]:
        for stage in ("normal", "half", "middle", "resumed") if runs else ():
            for option in ("type=CSV", "show=" + column, bound):
                assert f"Outputs/{name}/{option}" in runs[stage]["args"]
        for prefix, reference in [("", history), ("normal-", normal)]:
            data = np.genfromtxt(folder / (prefix + name + ".csv"), delimiter=",", names=True)
            assert data.dtype.names == ("time", column)
            np.testing.assert_array_equal(data["time"], TIMES[mask])
            np.testing.assert_array_equal(data[column], reference[column][mask])
            close(data[column], normal[column][mask])
        print(f"{batch} PASS {name} {column}, {mask.sum()} samples, normal and resumed")


def check(folder):
    receipt = folder / "runs.json"
    runs = json.loads(receipt.read_text()) if receipt.exists() else {}
    repeated = "middle" in runs or folder.name == "p0-e05be" or (folder / "second.csv").exists()
    torn = folder.name == "p0-e06bh" or (folder / "raw-history_csv.csv").exists()
    if torn:
        check_replayed_rows(folder)
    ranges = torn or folder.name == "p0-e06bg" or (folder / "early.csv").exists()
    if folder.name in ("p0-e05be", "p0-e06bg", "p0-e06bh"):
        assert "middle" in runs, "Missing intermediate recovery receipt"
    batch = "E06BH" if torn else "E06BG" if ranges else "E05BE" if repeated else "E05BD"
    deck = (folder / "model.i").read_text()
    for line in ("type = GmpContactUnion", "pressure_snapshots = '4 8'",
                 "sync_times = '4 8 11'", "(now-4)/4", "(now-8)/3"):
        assert deck.count(line) == 1, line
    coords, fields, history = read(folder, "field")
    if repeated:
        check_repeated(folder, runs, history, torn)
    for stem in ("serial", "normal"):
        points, baseline, ref = read(folder, stem)
        if ranges and stem == "normal":
            check_ranges(folder, runs, history, ref, batch)
        np.testing.assert_array_equal(points, coords)
        assert baseline.keys() == fields.keys() and ref.dtype.names == history.dtype.names
        for key, array in fields.items():
            close(array, baseline[key])
        for key in history.dtype.names:
            close(history[key], ref[key])
        error = max(abs(v - baseline[k]).max() for k, v in fields.items())
        print(f"{batch} PASS {stem} vs resumed, 14 times, 32 nodes, 10 fields, max delta {error:.3g}")
    if not repeated:
        half = np.genfromtxt(folder / "half.csv", delimiter=",", names=True)
        np.testing.assert_array_equal(half["time"], TIMES[:7])
        for key in history.dtype.names:
            close(history[key][:7], half[key])
    x, _, z = coords.T
    fixed, roof = np.isclose(z, 0), z > 2
    assert fixed.sum() == roof.sum() == 8
    residual = np.stack([fields["resid_" + a] for a in "xyz"], axis=-1)
    balance = residual[:, fixed | roof].sum(axis=1)
    close(balance, 0)
    print(f"{batch} PASS t=6 checkpoint, max force imbalance {abs(balance).max():.3g}")
    for side, gap, slip, stick in [("A", .001, 5, 6), ("B", .003, 6, 5)]:
        reaction = np.column_stack([history[f"Fixed{side}_reaction_{a}"] for a in "xyz"])
        close(reaction, residual[:, fixed & (x < 2 if side == "A" else x > 2)].sum(axis=1))
        close(reaction[[0, -1]], 0)
        nodes = np.isclose(z, 1 + gap)
        assert nodes.sum() == 4
        n, t1, t2 = [fields["gmp_mortar_1_" + k][:, nodes] for k in ("n", "t1", "t2")]
        for values in (n, t1, t2):
            close(values[[0, -1]], 0)
        assert np.all(n[1:-1] > 0)
        steel = np.interp(n, [0, 1000, 2000], [.1, .18, .3])
        glide = np.interp(n, [0, 1000, 2000], [.04, .08, .12])
        ratio = np.hypot(t1, t2) / np.where(n > 1e-6, n, 1)
        limit = steel.copy()
        for start, end, old, new in [(4, 8, steel, glide), (8, 11, glide, steel)]:
            selected = (TIMES > start) & (TIMES <= end)
            alpha = (TIMES[selected, None] - start) / (end - start)
            saved = old[TIMES == start]
            limit[selected] = saved + (new[selected] - saved) * alpha
            # The moving-pressure approximation must be distinguishable on sliding nodes.
            moving = old[selected] + (new[selected] - old[selected]) * alpha
            sliding = TIMES[selected] != stick
            assert abs(ratio[selected][sliding] - moving[sliding]).max() > 1e-4
        assert np.all(ratio <= limit + 2e-7)
        close(ratio[[4, slip]], limit[[4, slip]], 2e-7)
        close(ratio[7:-1], limit[7:-1], 2e-7)
        assert np.all(ratio[stick] < limit[stick] - .01)
        assert np.all(t2[4] * t2[7:-1] < 0)
        print(f"{batch} PASS {side} saved pressure at 4 and 8, two ramps, reversal and release")


if __name__ == "__main__":
    check(Path(sys.argv[1]))

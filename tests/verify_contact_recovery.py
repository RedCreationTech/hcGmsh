"""E05BD. Compare serial, distributed and resumed MOOSE contact outputs."""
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


def check(folder):
    deck = (folder / "model.i").read_text()
    for line in ("type = GmpContactUnion", "pressure_snapshots = '4 8'",
                 "sync_times = '4 8 11'", "(now-4)/4", "(now-8)/3"):
        assert deck.count(line) == 1, line
    coords, fields, history = read(folder, "field")
    for stem in ("serial", "normal"):
        points, baseline, ref = read(folder, stem)
        np.testing.assert_array_equal(points, coords)
        assert baseline.keys() == fields.keys() and ref.dtype.names == history.dtype.names
        for key, array in fields.items():
            close(array, baseline[key])
        for key in history.dtype.names:
            close(history[key], ref[key])
        error = max(abs(v - baseline[k]).max() for k, v in fields.items())
        print(f"E05BD PASS {stem} vs resumed, 14 times, 32 nodes, 10 fields, max delta {error:.3g}")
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
    print(f"E05BD PASS t=6 checkpoint, max force imbalance {abs(balance).max():.3g}")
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
        print(f"E05BD PASS {side} saved pressure at 4 and 8, two ramps, reversal and release")


if __name__ == "__main__":
    check(Path(sys.argv[1]))

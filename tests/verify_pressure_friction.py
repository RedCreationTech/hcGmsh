"""E05AP. Compare the two local shear multipliers with mu(pressure) at each node."""
from pathlib import Path

import numpy as np
from netCDF4 import Dataset, chartostring


def check(folder, label="E05AP"):
    history = np.genfromtxt(folder / "history.csv", names=True, delimiter=",")
    times = np.arange(10)
    np.testing.assert_array_equal(history["time"], times)
    with Dataset(folder / "field.e") as ds:
        ds.set_auto_mask(False)
        np.testing.assert_array_equal(ds["time_whole"][:], times)
        names = list(chartostring(ds["name_nod_var"][:]))

        def field(name):
            return ds[f"vals_nod_var{names.index(name) + 1}"][:]

        def close(actual, expected, atol=2e-6):
            np.testing.assert_allclose(actual, expected, atol=atol, rtol=0)

        coords = np.stack([ds["coord" + a][:] for a in "xyz"], axis=-1)
        u = np.stack([field("disp_" + a) for a in "xyz"], axis=-1)
        residual = np.stack([field("resid_" + a) for a in "xyz"], axis=-1)
        travel = np.array([0] + [-.004] * 5 + [-.0036] * 3 + [0])
        slide = np.array([0, 0, .00015, .00045, .004, .0038, .003, -.0008, -.003, -.001])
        for i, key, base, gap, reverse in [(1, "A", 0, .001, 8), (2, "B", 3, .003, 6)]:
            def layer(height):
                nodes = np.flatnonzero((np.abs(coords[:, 0] - base) <= 1.01) &
                                       np.isclose(coords[:, 2], height))
                assert len(nodes) == 4
                return nodes

            fixed, main, secondary, roof = map(layer, (0, 1, 1 + gap, 2 + gap))
            close(u[:, fixed], 0, 1e-9)
            for node in roof:
                close(u[:, node, 0], slide, 1e-9)
                close(u[:, node, 2], travel, 1e-9)
            support = np.stack([history[f"Fixed{key}_reaction_{a}"] for a in "xyz"], axis=-1)
            for nodes, sign in [(fixed, 1), (main, -1), (secondary, 1), (roof, -1)]:
                close(residual[:, nodes].sum(axis=1), sign * support)
            close(support[[0, 9]], 0)
            # Two equal-height unit cubes in series, E=1e6, nu=0, at pure preload.
            close(support[1, 2], (.004 - gap) * 5e5)
            n, t1, t2 = [field(f"gmp_mortar_{i}_{suffix}")[:, secondary]
                         for suffix in ("n", "t1", "t2")]
            for component in (n, t1, t2):
                close(component[[0, 9]], 0)
            close(n[1], support[1, 2])
            assert np.all(n[1:9] > 0)
            assert np.all(n[6] < n[4] - 190)
            limit = np.interp(n, [0, 1000, 2000], [.1, .18, .3])
            ratio = np.hypot(t1, t2) / np.where(n > 1e-6, n, 1)
            assert np.all(ratio <= limit + 2e-7)
            offset = u[:, secondary, 0].mean(axis=1) - u[:, main, 0].mean(axis=1)
            close(offset[1:4], 0, 1e-7)
            assert offset[4] > .001
            close(offset[4:reverse], offset[4], 1e-7)
            assert np.all(np.diff(offset[reverse - 1:9]) < -1e-4)
            sliding = [4, *range(reverse, 9)]
            close(ratio[sliding], limit[sliding], 2e-7)
            assert np.all(t2[4] * t2[reverse:9] < 0)
            assert np.all(ratio[8] < ratio[4] - .01)
            for frame in set(range(1, 9)) - set(sliding):
                assert np.all(ratio[frame] < limit[frame] - .01)
            print(f"{label} PASS Pair{key}, 4 nodes x 10 frames, reverse t={reverse}, "
                  f"p(4,8)={n[4].mean():.6f},{n[8].mean():.6f}, "
                  f"mu(4,8)={ratio[4].mean():.8f},{ratio[8].mean():.8f}, "
                  f"max sliding error={abs(ratio[sliding]-limit[sliding]).max():.3g}")


if __name__ == "__main__":
    check(Path(__file__).resolve().parents[1] / "docs/p0-e05ap")

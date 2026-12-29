"""E05AM. Independent series-compliance solution for two uniaxial contacts."""
from pathlib import Path

import numpy as np
from netCDF4 import Dataset, chartostring


def check(folder):
    # Each column has two unit cubes (nu=0) and four contact nodes.
    travel = np.array([0, .002, .004, .002, 0])
    history = np.genfromtxt(folder / "history.csv", names=True, delimiter=",")
    np.testing.assert_array_equal(history["time"], np.arange(5))
    with Dataset(folder / "field.e") as ds:
        ds.set_auto_mask(False)
        np.testing.assert_array_equal(ds["time_whole"][:], np.arange(5))
        names = list(chartostring(ds["name_nod_var"][:]))
        x, z = ds["coordx"][:], ds["coordz"][:]
        assert len(x) == 32

        def field(key):
            return ds[f"vals_nod_var{names.index(key) + 1}"][:]

        u, r = field("disp_z"), field("resid_z")
        pressure, penetration = field("contact_pressure"), field("penetration")
        for key, mask, gap, stiffness in [
            ("A", x < 2, .001, 1e8),  # four nodes with area 1/4
            ("B", x > 2, .003, 4e8),  # four independent nodal springs
        ]:
            force = np.maximum(travel - gap, 0) / (2 / 1e6 + 1 / stiffness)
            reaction = history[f"Fixed{key}_reaction_z"]
            np.testing.assert_allclose(reaction, force, atol=1e-6, rtol=0)
            shortening = force / 1e6
            for height, displacement, sign in [
                (0, travel * 0, 1), (1, -shortening, -1),
                (1 + gap, shortening - travel, 1), (2 + gap, -travel, -1),
            ]:
                nodes = mask & np.isclose(z, height)
                assert nodes.sum() == 4
                for values, expected, tol in [
                    (u, displacement, 1e-10), (r, sign * force / 4, 1e-6),
                ]:
                    np.testing.assert_allclose(values[:, nodes],
                                               np.repeat(expected[:, None], 4, axis=1),
                                               atol=tol, rtol=0)
            secondary = mask & np.isclose(z, 1 + gap)
            for values, expected, tol in [
                (pressure, force, 1e-6),
                (penetration, travel - gap - 2 * shortening, 1e-10),
            ]:
                np.testing.assert_allclose(values[:, secondary],
                                           np.repeat(expected[:, None], 4, axis=1),
                                           atol=tol, rtol=0)
            print(f"E05AM PASS Pair{key} five frames, peak {force.max():.8f}, "
                  f"max support error {max(abs(reaction-force)):.3g}")


if __name__ == "__main__":
    check(Path(__file__).resolve().parents[1] / "docs/p0-e05am")

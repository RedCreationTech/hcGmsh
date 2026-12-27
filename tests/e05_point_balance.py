"""Check reaction history, nodal forces and moments of the E05C cantilever."""
import argparse
import csv
from pathlib import Path

from netCDF4 import Dataset, chartostring
import numpy as np


def verify(history, field):
    with history.open(encoding="utf-8-sig") as stream:
        rows = list(csv.DictReader(stream))
    times = np.array([float(row["time"]) for row in rows])
    np.testing.assert_array_equal(times, np.arange(7))
    reactions = np.array([[float(row["left_reaction_" + k]) for k in "xyz"] for row in rows])
    with Dataset(field) as ds:
        ds.set_auto_mask(False)
        np.testing.assert_array_equal(ds["time_whole"][:], times)
        names = list(chartostring(ds["name_nod_var"][:]))
        coords = np.stack([ds["coord" + k][:] for k in "xyz"], axis=1)

        def vector(prefix):
            indices = [names.index(prefix + k) + 1 for k in "xyz"]
            return np.stack([ds[f"vals_nod_var{i}"][:] for i in indices], axis=-1)

        forces, displacements = vector("resid_"), vector("disp_")
    fixed = coords[:, 0] == 0.
    assert fixed.any() and np.isfinite(displacements).all()
    np.testing.assert_allclose(displacements[:, fixed], 0, atol=1e-12)
    np.testing.assert_allclose(displacements[5:], 0, atol=1e-10)
    # Read coordinates rather than assuming Exodus retains the Gmsh node order.
    def node(y):
        index, = np.flatnonzero(np.isclose(coords, [1., y, .05], rtol=0, atol=1e-12).all(axis=1))
        return index

    external = np.zeros_like(forces)
    external[1:3, node(.05)] = (120, -20, 30)
    external[3:5, node(.05), 0] = -10
    external[3:5, node(0), 0] = 10
    np.testing.assert_allclose(forces[:, ~fixed], external[:, ~fixed], rtol=0, atol=1e-5)
    support = forces[:, fixed].sum(axis=1)
    moments = np.cross(coords[fixed], forces[:, fixed]).sum(axis=1)
    np.testing.assert_allclose(reactions, support, rtol=0, atol=1e-7)
    residual = support + external.sum(axis=1)
    torque = moments + np.cross(coords, external).sum(axis=1)
    np.testing.assert_allclose(residual, 0, atol=1e-6)
    np.testing.assert_allclose(torque, 0, atol=1e-6)
    for t in range(1, len(times)):
        print(f"t={t} reaction (N) {support[t].round(6)} moment (N m) {moments[t].round(6)}")
    print(f"E05C PASS max imbalance: {abs(residual).max():.4g} N, {abs(torque).max():.4g} N m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("history", type=Path)
    parser.add_argument("field", type=Path)
    args = parser.parse_args()
    verify(args.history, args.field)

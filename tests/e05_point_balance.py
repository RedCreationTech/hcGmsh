"""Check reaction history, nodal forces and moments of the E05C or E05Q cantilever."""
import argparse
import csv
from pathlib import Path

from netCDF4 import Dataset, chartostring
import numpy as np


def pressure_forces(coords, displacements, tetrahedra, external):
    # Each tet with three right-end nodes contributes one exterior triangle.
    right = coords[:, 0] == 1.
    mask = right[tetrahedra]
    faces = tetrahedra[mask.sum(axis=1) == 3]
    tri = faces[right[faces]].reshape(-1, 3)

    def areas(x):
        a, b, c = x[tri].transpose(1, 0, 2)
        vectors = np.cross(b - a, c - a) * .5
        vectors[vectors[:, 0] < 0] *= -1
        return vectors

    np.testing.assert_allclose(areas(coords).sum(axis=0), [.0025, 0, 0], atol=1e-12)
    for t in (1, 2):
        # Pressure follows the displaced surface, but total force is converted
        # using the initial area. Linear shape functions each integrate to A/3.
        nodal = -40000 * (t / 2) * areas(coords + displacements[t]) / 3
        for ids in tri.T:
            np.add.at(external[t], ids, nodal)


def verify(history, field, pressure=False):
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
        if pressure:
            tetrahedra = ds["connect1"][:] - 1
            assert tetrahedra.shape[1] == 4
    fixed = coords[:, 0] == 0.
    assert fixed.any() and np.isfinite(displacements).all()
    np.testing.assert_allclose(displacements[:, fixed], 0, atol=1e-12)
    np.testing.assert_allclose(displacements[5:], 0, atol=1e-10)
    # Read coordinates rather than assuming Exodus retains the Gmsh node order.
    def node(y):
        index, = np.flatnonzero(np.isclose(coords, [1., y, .05], rtol=0, atol=1e-12).all(axis=1))
        return index

    external = np.zeros_like(forces)
    if pressure:
        pressure_forces(coords, displacements, tetrahedra, external)
        np.testing.assert_allclose([float(r["sxx_mean"]) for r in rows[1:3]],
                                   [-20000, -40000], rtol=1e-6)
        ramp = np.array([.5, 1.])
        external[3:5, node(.05)] = ramp[:, None] * [120, -20, 30]
    else:
        external[1:3, node(.05)] = (120, -20, 30)
        ramp = 1.
    external[3:5, node(.05), 0] -= 10 * ramp
    external[3:5, node(0), 0] += 10 * ramp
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
    case = "E05Q" if pressure else "E05C"
    print(f"{case} PASS max imbalance: {abs(residual).max():.4g} N, {abs(torque).max():.4g} N m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("history", type=Path)
    parser.add_argument("field", type=Path)
    parser.add_argument("--pressure", action="store_true", help="E05Q pressure then ramped point loads")
    args = parser.parse_args()
    verify(args.history, args.field, args.pressure)

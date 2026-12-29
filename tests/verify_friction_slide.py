"""E05AN. Resolve interface forces in the deformed contact plane of each column."""
from pathlib import Path

import numpy as np
from netCDF4 import Dataset, chartostring


def check(folder, shared=False):
    history = np.genfromtxt(folder / "history.csv", names=True, delimiter=",")
    t = np.arange(10)
    np.testing.assert_array_equal(history["time"], t)
    with Dataset(folder / "field.e") as ds:
        ds.set_auto_mask(False)
        np.testing.assert_array_equal(ds["time_whole"][:], t)
        names = list(chartostring(ds["name_nod_var"][:]))

        def field(name):
            return ds[f"vals_nod_var{names.index(name) + 1}"][:]

        def vector(name):
            return np.stack([field(name + dim) for dim in "xyz"], axis=-1)

        xyz = np.stack([ds["coord" + dim][:] for dim in "xyz"], axis=-1)
        u, r = vector("disp_"), vector("resid_")
        pressure, area = field("contact_pressure"), field("nodal_area")
        penetration = field("penetration")

    def close(actual, expected, atol=2e-6):
        np.testing.assert_allclose(actual, expected, atol=atol, rtol=0)

    slide = np.array([0, 0, .00015, .001, .003, .0028, .002, .001, .0003, .0003])
    if shared:
        slide[[3, 7, 8, 9]] = [.0006, -.0008, -.0023, -.0023]
    travel = np.array([0] + [-.004] * 8 + [0])
    for key, mask, gap, mu, stiffness in [
        ("A", xyz[:, 0] < 2, .001, .2, 1e8),
        ("B", xyz[:, 0] > 2, .003, .2 if shared else .35, 4e8),
    ]:
        def layer(height):
            nodes = np.flatnonzero(mask & np.isclose(xyz[:, 2], height))
            assert len(nodes) == 4
            return nodes[np.lexsort((xyz[nodes, 0], xyz[nodes, 1]))]

        fixed, main, secondary, roof = map(layer, (0, 1, 1 + gap, 2 + gap))
        close(u[:, fixed], 0, 1e-10)
        for i in roof:
            close(u[:, i, 0], slide, 1e-10)
            close(u[:, i, 2], travel, 1e-10)
        support = np.stack([history[f"Fixed{key}_reaction_{d}"] for d in "xyz"], axis=-1)
        for nodes, sign in [(fixed, 1), (main, -1), (secondary, 1), (roof, -1)]:
            close(r[:, nodes].sum(axis=1), sign * support)

        # The face tilts under shear. Global |Rx/Rz| is not the Coulomb ratio.
        face = xyz[main] + u[:, main]
        dx = face[:, 1] - face[:, 0]
        dy = face[:, 2] - face[:, 0]
        normal = np.cross(dx, dy)
        normal /= np.linalg.norm(normal, axis=1, keepdims=True)
        close(((face[:, 3] - face[:, 0]) * normal).sum(axis=1), 0, 1e-9)
        tangent = dx / np.linalg.norm(dx, axis=1, keepdims=True)
        forces = r[:, secondary]
        n = np.einsum("tni,ti->tn", forces, normal)
        shear = np.einsum("tni,ti->tn", forces, tangent)
        close(n, pressure[:, secondary] * area[:, secondary])
        close(n[1].sum(), (.004 - gap) / (2 / 1e6 + 1 / stiffness))
        close(support[[0, 9]], 0)
        close(pressure[[0, 9]], 0)
        assert np.all(penetration[[0, 9]][:, secondary] < 0)
        assert np.all(n[1:9] > 0)
        ratio = shear[1:9] / n[1:9]
        close(ratio[3], -mu, 1e-7)
        if shared:
            first_reverse = 8 if key == "A" else 7
            close(ratio[first_reverse - 1:], mu, 1e-7)
            sticking = np.delete(ratio[:first_reverse - 1], 3, axis=0)
            assert np.all(np.abs(sticking) < mu)
        else:
            assert np.all(np.abs(np.delete(ratio, 3, axis=0)) < mu)
        # Subtract the reversible displacement in the penalty spring.
        elastic = -shear.sum(axis=1) / stiffness
        offset = (u[:, secondary, 0] - u[:, main, 0]).mean(axis=1) - elastic
        close(offset[1:4], 0, 5e-8)
        assert offset[4] > 5e-4
        if shared:
            close(offset[5:first_reverse], offset[4], 1e-7)
            assert np.all(np.diff(offset[first_reverse - 1:9]) < -5e-4)
            reversal = 7 if key == "A" else 6
        else:
            close(offset[5:9], offset[4], 1e-7)
            reversal = 8 if key == "A" else 7
        assert np.all(support[2:reversal, 0] < 0)
        assert np.all(support[reversal:9, 0] > 0)
        label = f"E05AO reverse slip at t={first_reverse}" if shared else "E05AN"
        print(f"{label} PASS Pair{key} 10 frames, peak |T|/N={abs(ratio[3].mean()):.8f}, "
              f"Rx(4)={support[4, 0]:.8f}, Rx reversal t={reversal}, zero at release")


if __name__ == "__main__":
    check(Path(__file__).resolve().parents[1] / "docs/p0-e05an")

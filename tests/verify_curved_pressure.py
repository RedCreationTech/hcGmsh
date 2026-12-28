"""Independent E05R area, pressure and HEX20 reaction checks."""
import csv
from math import asinh, hypot, isclose
from pathlib import Path
import re

import numpy as np
from netCDF4 import Dataset, chartostring

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "docs/p0-e05r"


def check_pressure(region, area, force):
    block = (DOC / f"{region}.i").read_text(encoding="utf-8")
    match = re.search(r"boundary\s*=\s*(\w+)\s+factor\s*=\s*(\S+)", block)
    if not match or match[1] != region or not isclose(float(match[2]) * area, force, rel_tol=1e-10):
        raise ValueError(f"Unexpected pressure for {region}")
    print(f"{region} area {area:.12g}, pressure {match[2]}")
    return float(match[2])


def quad8_forces(face, pressure):
    # Integrate the deformed bottom face in Exodus order. Positive pressure
    # points along du x dv (towards the interior of this HEX20).
    sites, weights = np.polynomial.legendre.leggauss(5)

    def shape(u, v):
        corners = [(1 + i*u)*(1 + j*v)*(i*u + j*v - 1)/4
                   for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        edges = [(1-u*u)*(1-v)/2, (1+u)*(1-v*v)/2,
                 (1-u*u)*(1+v)/2, (1-u)*(1-v*v)/2]
        return np.array(corners + edges)

    forces = np.zeros_like(face)
    for u, a in zip(sites, weights):
        for v, b in zip(sites, weights):
            # Complex-step derivatives of the polynomial shape functions.
            du = shape(u + 1e-20j, v).imag @ face / 1e-20
            dv = shape(u, v + 1e-20j).imag @ face / 1e-20
            forces += pressure*a*b*shape(u, v)[:, None]*np.cross(du, dv)
    return forces


def main():
    # The quadratic roof is z = 1 + 1.4*x*(1-x). By symmetry, the
    # triangular domain 0 <= y <= 1-x contributes half a curved square.
    area = (hypot(1, 1.4) + asinh(1.4)/1.4) / 2
    check_pressure("MixedRoof", 1 + 2.5*area, 100)
    pressure = check_pressure("CurvedBase", area, -100)
    deck = (DOC / "model.i").read_text(encoding="utf-8")
    if (deck.count("order = SECOND") != 3 or
            not isclose(float(re.search(r"factor\s*=\s*(\S+)", deck)[1]), pressure, rel_tol=1e-12)):
        raise ValueError("Unexpected displacement reaction order or pressure")
    with (DOC / "history.csv").open(encoding="utf-8") as stream:
        rows = list(csv.DictReader(stream))
    np.testing.assert_array_equal([float(r["time"]) for r in rows], [0, 1])
    reaction = [float(rows[1]["MixedRoof_reaction_" + k]) for k in "xyz"]
    with Dataset(DOC / "field.e") as ds:
        ds.set_auto_mask(False)
        np.testing.assert_array_equal(ds["time_whole"][:], [0, 1])
        if ds["connect1"].elem_type != "HEX20" or ds["connect1"].shape != (1, 20):
            raise ValueError("Expected one HEX20")
        ids = ds["connect1"][0] - 1
        xyz = np.column_stack([ds["coord"+k][:] for k in "xyz"])[ids]
        names = list(chartostring(ds["name_nod_var"][:]))

        def vector(prefix):
            keys = [names.index(prefix + k)+1 for k in "xyz"]
            return np.column_stack([ds[f"vals_nod_var{i}"][1] for i in keys])[ids]

        disp, residual = vector("disp_"), vector("resid_")
    bottom = [0, 1, 2, 3, 8, 9, 10, 11]
    fixed = [4, 5, 6, 7, 16, 17, 18, 19]
    np.testing.assert_allclose(disp[fixed], 0, atol=1e-12)
    external = quad8_forces((xyz + disp)[bottom], pressure)
    np.testing.assert_allclose(residual[bottom], external, atol=1e-6, rtol=0)
    np.testing.assert_allclose(residual[12:16], 0, atol=1e-6)
    np.testing.assert_allclose(residual[fixed].sum(axis=0), reaction, atol=1e-8, rtol=0)
    balance = external.sum(axis=0) + reaction
    moment = (np.cross(xyz[bottom], external).sum(axis=0) +
              np.cross(xyz[fixed], residual[fixed]).sum(axis=0))
    np.testing.assert_allclose(balance, 0, atol=1e-6)
    np.testing.assert_allclose(moment, 0, atol=1e-6)
    print(f"E05R PASS HEX20 Rz {reaction[2]:.12g} N, max imbalance "
          f"{abs(balance).max():.4g} N, {abs(moment).max():.4g} N m")


if __name__ == "__main__":
    main()

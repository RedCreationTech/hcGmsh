"""Independent E05S geometric, field and reaction checks (numpy, netCDF4)."""
import csv
from math import asinh, hypot
from pathlib import Path
import re

import numpy as np
from netCDF4 import Dataset, chartostring
from verify_curved_pressure import quad8_forces

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "docs/p0-e05s"


def main():
    if (DOC / "bar.msh").read_bytes() != (ROOT / "tests/fixtures/cae/mixed-pressure.msh").read_bytes():
        raise ValueError("Source mesh changed")
    deck = (DOC / "model.i").read_text(encoding="utf-8")
    pressure = 100 / (1 + (hypot(1, 1.4) + asinh(1.4)/1.4)/2)
    factors = [float(f) for f in re.findall(r"^\s*factor\s*=\s*(\S+)", deck, re.M)]
    np.testing.assert_allclose(factors, [pressure]*2, atol=1e-9, rtol=0)
    with (DOC / "history.csv").open(encoding="utf-8") as stream:
        rows = list(csv.DictReader(stream))
    np.testing.assert_array_equal([float(r["time"]) for r in rows], [0, 1, 2])
    with Dataset(DOC / "field.e") as ds:
        ds.set_auto_mask(False)
        np.testing.assert_array_equal(ds["time_whole"][:], [0, 1, 2])
        names = list(chartostring(ds["name_nod_var"][:]))
        xyz = np.column_stack([ds["coord"+k][:] for k in "xyz"])
        for block, suffix in [(1, ""), (2, "_f")]:
            ids = ds[f"connect{block}"][0]-1
            curved = block == 1
            top = [4, 5, 6, 7] + ([16, 17, 18, 19] if curved else [])
            base = [0, 1, 2, 3] + ([8, 9, 10, 11] if curved else [])
            coords = xyz[ids]
            np.testing.assert_allclose(coords[top, 2].max(), 1.35 if curved else 1)
            for frame, row in enumerate(rows):
                def vector(prefix):
                    keys = [names.index(prefix+k+suffix)+1 for k in "xyz"]
                    return np.column_stack([ds[f"vals_nod_var{i}"][frame] for i in keys])[ids]

                p = pressure*frame/2
                disp, residual = vector("disp_"), vector("resid_")
                np.testing.assert_allclose(disp[base], 0, atol=1e-12)
                if frame and not disp[top, 2].mean() < 0:
                    raise ValueError("No compression")
                # Interpolated Exodus values at new mids are not Q1 nodal loads.
                applied = (quad8_forces(coords[top], -p) if curved
                           else np.tile([0, 0, -p/4], (4, 1)))
                np.testing.assert_allclose(residual[top], applied, atol=1e-6, rtol=0)
                reaction = [float(row["support_"+k+suffix]) for k in "xyz"]
                np.testing.assert_allclose(residual[base].sum(axis=0), reaction, atol=1e-7, rtol=0)
                np.testing.assert_allclose(reaction, [0, 0, p], atol=1e-6, rtol=0)
                total = [float(row["Fixed_reaction_"+k]) for k in "xyz"]
                np.testing.assert_allclose(total, [0, 0, 2*p], atol=1e-6, rtol=0)
                moment = (np.cross(coords[top], applied).sum(axis=0) +
                          np.cross(coords[base], residual[base]).sum(axis=0))
                np.testing.assert_allclose(moment, 0, atol=1e-6)
    print(f"E05S PASS 3 frames, Q2 and Q1 forces and moments, pressure {pressure:.12g}, "
          f"total reaction {total[2]:.12g} N")


if __name__ == "__main__":
    main()

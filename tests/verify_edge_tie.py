"""Check the two E05Z solution paths independently of the GUI."""
import numpy as np
from netCDF4 import Dataset
from verify_nodal_tie import ROOT, check


if __name__ == "__main__":
    folder = ROOT / "docs/p0-e05z"
    check(folder, edge=True)
    check(folder / "keep", edge=True, keep=True)
    with Dataset(folder / "field.e") as new, Dataset(folder / "keep/field.e") as old:
        np.testing.assert_array_equal(new["node_num_map"][:], old["node_num_map"][:])
        ends = new["connect1"][1, [8, 10]] - 1
        for k in "xyz":
            delta = new["coord" + k][:] - old["coord" + k][:]
            expected = np.zeros_like(delta)
            if k == "x":
                expected[ends] = -.03125
            np.testing.assert_allclose(delta, expected, rtol=0, atol=1e-12)
    print("E05Z PASS exactly two x positions changed by -0.03125 m")

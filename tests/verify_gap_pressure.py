"""E05U check both initial configurations using archived Exodus coordinates."""
import numpy as np
from netCDF4 import Dataset, chartostring
from verify_tied_pressure import ROOT, verify


def check(folder, adjust):
    fixture = ROOT / "tests/fixtures/cae/gap-pressure.msh"
    verify(folder, fixture, 0. if adjust else .04, "E05U")
    deck = (folder / "model.i").read_text(encoding="utf-8")
    if deck.count("type = ParsedNodeTransformGenerator") != int(adjust):
        raise ValueError("Unexpected node transformation")
    if adjust and "enable_jit = false" not in deck:
        raise ValueError("Missing interpreted coordinate transform")
    nodes = fixture.read_text().split("$Nodes")[1].split("$EndNodes")[0].splitlines()[2:]
    expected = np.array([line.split()[1:] for line in nodes], dtype=float)
    moved = expected[:, 2] == .04
    if len(expected) != 40 or moved.sum() != 13:
        raise ValueError("Unexpected fixture")
    if adjust:
        expected[moved, 2] = 0.
    with Dataset(folder / "field.e") as ds:
        ds.set_auto_mask(False)
        xyz = np.column_stack([ds["coord"+k][:] for k in "xyz"])
        # The 12 extra midpoints belong to the linear lower element.
        upper = np.unique(ds["connect1"][:])-1
        lower = ds["connect2"][0, :8]-1
        def ordered(points):
            return np.array(sorted(map(tuple, points.round(12))))
        np.testing.assert_allclose(ordered(xyz[upper]), ordered(expected[:32]), atol=1e-12)
        np.testing.assert_allclose(ordered(xyz[lower]), ordered(expected[32:]), atol=1e-12)
        names = list(chartostring(ds["name_nod_var"][:]))
        peak = -ds["vals_nod_var"+str(names.index("disp_z")+1)][-1, upper].min()
    print(f"E05U PASS adjust={adjust} all 40 source coordinates, peak compression {peak*1e9:.6f} nm")
    return peak


if __name__ == "__main__":
    root = ROOT / "docs/p0-e05u"
    shifted = check(root, True)
    kept = check(root / "keep", False)
    if abs(shifted-kept) < 1.e-13:
        raise ValueError("Expected distinct deformation for different reference geometries")

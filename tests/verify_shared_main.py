"""E05AQ. Compare the shared main with the two independent E05AP mains."""
from pathlib import Path

import numpy as np
from netCDF4 import Dataset, chartostring

from verify_pressure_friction import check


def compare(folder, baseline):
    deck = (folder / "model.i").read_text()
    assert deck.count("sidesets = Base") == 1
    assert deck.count("primary_subdomain = gmp_mortar_1_main") == 22
    assert "gmp_mortar_2_main" not in deck
    for i, name in enumerate(("SecondaryA", "SecondaryB"), 1):
        assert deck.count(f"secondary_boundary = {name}") == 11
        assert deck.count(f"secondary_subdomain = gmp_mortar_{i}_secondary") == 11

    def read(path):
        with Dataset(path / "field.e") as ds:
            ds.set_auto_mask(False)
            coords = np.stack([ds["coord" + a][:] for a in "xyz"])
            order = np.lexsort(coords)
            names = list(chartostring(ds["name_nod_var"][:]))
            fields = {name: ds[f"vals_nod_var{i}"][:, order]
                      for i, name in enumerate(names, 1)}
            return coords[:, order], fields

    points, fields = read(folder)
    original, reference = read(baseline)
    np.testing.assert_array_equal(points, original)
    assert points.shape == (3, 32)
    history, base = [np.loadtxt(f / "history.csv", delimiter=",", skiprows=1)
                     for f in (folder, baseline)]
    assert history.shape == (10, 7)
    np.testing.assert_allclose(history, base, atol=2e-6, rtol=0)
    print(f"E05AQ PASS 60 reactions, max difference {abs(history-base).max():.3g}")
    for group, keys, atol in [
        ("displacement", ["disp_" + x for x in "xyz"], 1e-9),
        ("multiplier", [f"gmp_mortar_{i}_{v}" for i in (1, 2)
                        for v in ("n", "t1", "t2")], 2e-6),
    ]:
        error = max(np.max(np.abs(fields[k] - reference[k])) for k in keys)
        assert np.isfinite(error) and error < atol, (group, error)
        print(f"E05AQ PASS {group}, 32 nodes x 10 frames, max difference {error:.3g}")


if __name__ == "__main__":
    docs = Path(__file__).resolve().parents[1] / "docs"
    check(docs / "p0-e05aq", label="E05AQ")
    compare(docs / "p0-e05aq", docs / "p0-e05ap")

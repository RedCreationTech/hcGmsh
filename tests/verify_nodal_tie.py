"""Check the actual solver indices, interpolation and virtual work of E05Y."""
import re

import numpy as np
from netCDF4 import Dataset, chartostring

from verify_tied_pressure import ROOT, verify


def check(folder):
    source = (ROOT / "tests/fixtures/cae/partial-pressure.msh").read_text()
    expected = re.sub(r"^(34|35|38|39) 0\.5 ", r"\1 0.625 ", source, flags=re.M)
    if (folder / "bar.msh").read_text() != expected:
        raise ValueError("Unexpected mesh for the partial-facet test")
    deck = (folder / "model.i").read_text()
    with Dataset(folder / "field.e") as ds:
        ds.set_auto_mask(False)
        xyz = np.column_stack([ds["coord" + k][:] for k in "xyz"])
        ids = ds["node_num_map"][:] - 1
        sets = {name: ds[f"node_ns{i}"][:] - 1
                for i, name in enumerate(chartostring(ds["ns_names"][:]), 1)}
        top = sets["Upper"]
        if len(top) != 13:
            raise ValueError("Missing secondary nodes")
        bound = top[xyz[top, 0] <= .625]
        free = top[xyz[top, 0] > .625]
        np.testing.assert_array_equal(sorted(sets["gmp_tied"]), sorted(bound))
        np.testing.assert_array_equal(sorted(sets["gmp_untied"]), sorted(free))
        main = ds["connect2"][0, 4:8] - 1
        for i in np.concatenate([main, bound]):
            idx = int(ids[i])
            if (f"expression = 'gmp_id_{idx}!={idx}'" not in deck or
                    f"[UserObjects/gmp_tie_find_{idx}]" not in deck):
                raise ValueError(f"Unguarded node {idx}")
        for i in bound:
            x, y, _ = xyz[i]
            x /= .625
            for k in "xyz":
                idx = int(ids[i])
                key = f"[Constraints/gmp_tie_{k}_{idx}]"
                if deck.count(key) != 1:
                    raise ValueError(key)
                block = deck.split(key)[1].split("[]")[0]
                fields = dict(re.findall(r"^  (\w+) = (.+)$", block, re.M))
                if (int(fields["secondary_node_ids"]) != idx or
                        fields["variable_secondary"] != "disp_" + k or
                        fields["variable"] != "disp_" + k + "_f"):
                    raise ValueError("Wrong displacement DOFs")
                primary = np.fromstring(fields["primary"].strip("'"), sep=" ", dtype=int)
                weights = np.fromstring(fields["weights"].strip("'"), sep=" ")
                np.testing.assert_array_equal(primary, ids[main])
                np.testing.assert_allclose(weights, [(1-x)*(1-y), x*(1-y), x*y, (1-x)*y],
                                           rtol=0, atol=1e-12)
    print("E05Y PASS 12 checked IDs, 24 equations, internal sets and bilinear weights")
    verify(folder, folder / "bar.msh", label="E05Y", partial=True, nodal_width=.625)


if __name__ == "__main__":
    check(ROOT / "docs/p0-e05y")

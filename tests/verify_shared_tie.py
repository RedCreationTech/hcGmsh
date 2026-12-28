"""E05AA verify common-node continuity, interface work and displayed node sets."""
import csv
import re

import numpy as np
from netCDF4 import Dataset, chartostring

from verify_tied_pressure import ROOT, verify


def check(folder):
    verify(folder, ROOT / "tests/fixtures/cae/shared-pressure.msh",
           label="E05AA", shared=True)
    deck = (folder / "model.i").read_text()
    with Dataset(folder / "field.e") as db:
        db.set_auto_mask(False)
        xyz = np.column_stack([db["coord"+k][:] for k in "xyz"])
        ids = db["node_num_map"][:] - 1
        top = db["connect1"][:] - 1
        bottom = db["connect2"][0] - 1
        main = bottom[4:8]
        secondary = set(top[:, [0, 1, 2, 3, 8, 9, 10, 11]].flatten())
        common = set(main) & secondary
        projected = secondary - common
        reused = set(bottom[8:]) & secondary
        if len(common) != 4 or len(projected) != 9 or len(reused) != 2:
            raise ValueError("Unexpected original and promoted shared nodes")
        sets = {name: set(db[f"node_ns{i}"][:] - 1)
                for i, name in enumerate(chartostring(db["ns_names"][:]), 1)}
        if (sets["Upper"] != secondary or sets["gmp_shared"] != common or
                sets["gmp_tied"] != projected or sets.get("gmp_untied")):
            raise ValueError("Internal sets duplicate or omit nodes")
        for i in secondary:
            idx = int(ids[i])
            if deck.count(f"expression = 'gmp_id_{idx}!={idx}'") != 1:
                raise ValueError("Missing or duplicate solver ID guard")
            family = "continuity" if i in common else "tie"
            for k in "xyz":
                key = f"[Constraints/gmp_{family}_{k}_{idx}]"
                if deck.count(key) != 1:
                    raise ValueError(key)
                fields = dict(re.findall(r"^  (\w+) = (.+)$", deck.split(key)[1].split("[]")[0], re.M))
                if (int(fields["secondary_node_ids"]) != idx or
                        fields["variable_secondary"] != "disp_" + k or
                        fields["variable"] != "disp_" + k + "_f"):
                    raise ValueError("Wrong displacement variables")
                primary = np.fromstring(fields["primary"].strip("'"), sep=" ", dtype=int)
                weights = np.fromstring(fields["weights"].strip("'"), sep=" ")
                x, y, _ = xyz[i]
                if i in common:
                    np.testing.assert_array_equal(primary, [idx])
                    np.testing.assert_array_equal(weights, [1])
                else:
                    # The deck enumerates MSH tags in ascending order. Exodus
                    # stores the HEX8 corners in their winding order.
                    shape = np.array([(1-x)*(1-y), x*(1-y), x*y, (1-x)*y])
                    np.testing.assert_array_equal(sorted(primary), sorted(ids[main]))
                    expected = dict(zip(ids[main], shape))
                    np.testing.assert_allclose(weights, [expected[j] for j in primary],
                                               atol=1.e-12, rtol=0)
        print("E05AA PASS 13 solver guards, 12 common DOF equations, 27 projection equations")
        variables = list(chartostring(db["name_nod_var"][:]))

        def field(name):
            return db["vals_nod_var" + str(variables.index(name) + 1)][:]

        owner = field("gmp_q_owner")
        for frame in range(3):
            np.testing.assert_array_equal(np.flatnonzero(owner[frame] > 0), np.unique(top))
        print("E05AA PASS field ownership at 4 corners and 2 reused midpoints in all frames")
        q = np.stack([field("disp_"+k) for k in "xyz"], axis=2)
        expected = {"bound": (2, projected), "shared": (2, common),
                    "both": (2, secondary), "saved": (1, common)}
        with (folder / "sets.csv").open() as stream:
            samples = list(csv.DictReader(stream))
        if set(r["selection"] for r in samples) != set(expected):
            raise ValueError("Unexpected selection history")
        for stage, (frame, nodes) in expected.items():
            remaining = set(nodes)
            for r in (row for row in samples if row["selection"] == stage):
                if int(r["frame"]) != frame:
                    raise ValueError("Display group lost the active frame")
                pos = [float(r[k]) for k in "xyz"]
                index, = [i for i in remaining if np.max(abs(xyz[i] - pos)) < 1.e-10]
                remaining.remove(index)
                np.testing.assert_allclose([float(r["u"+k]) for k in "xyz"], q[frame, index],
                                           rtol=1.e-6, atol=1.e-15)
            if remaining:
                raise ValueError("Missing vertices")
            print(f"E05AA PASS {stage} frame {frame}, {len(nodes)} unique vertices and XYZ displacement")


if __name__ == "__main__":
    check(ROOT / "docs/p0-e05aa")

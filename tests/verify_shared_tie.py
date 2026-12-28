"""E05AA/E05AB verify common-node continuity, interface work and displayed node sets."""
import csv
import re

import numpy as np
from netCDF4 import Dataset, chartostring

from verify_tied_pressure import ROOT, verify


def check(folder, split=False):
    label = "E05AB" if split else "E05AA"
    fixture = "midside-pressure.msh" if split else "shared-pressure.msh"
    verify(folder, ROOT / "tests/fixtures/cae" / fixture,
           label=label, shared=True, split=split)
    deck = (folder / "model.i").read_text()
    with Dataset(folder / "field.e") as db:
        db.set_auto_mask(False)
        xyz = np.column_stack([db["coord"+k][:] for k in "xyz"])
        ids = db["node_num_map"][:] - 1
        top = db["connect1"][:] - 1
        bottom = db["connect2"][:] - 1
        faces = bottom[:, 4:8]
        main = np.unique(faces)
        secondary = set(top[:, [0, 1, 2, 3, 8, 9, 10, 11]].flatten())
        common = set(main) & secondary
        projected = secondary - common
        reused = set(bottom[:, 8:].flatten()) & secondary
        if split:
            mid = common & set(top[:, 8:12].flatten())
            np.testing.assert_array_equal(sorted(xyz[list(mid)].tolist()), [[0,.5,0], [1,.5,0]])
        if (len(common), len(projected), len(reused)) != ((6, 7, 0) if split else (4, 9, 2)):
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
                    face, = [f for f in faces if sorted(ids[f]) == sorted(primary)]
                    y0, y1 = min(xyz[face, 1]), max(xyz[face, 1])
                    if not y0 <= y <= y1:
                        raise ValueError("Projection onto wrong half")
                    y = (y - y0) / (y1 - y0)
                    shape = np.array([(1-x)*(1-y), x*(1-y), x*y, (1-x)*y])
                    expected = dict(zip(ids[face], shape))
                    np.testing.assert_allclose(weights, [expected[j] for j in primary],
                                               atol=1.e-12, rtol=0)
        print(f"{label} PASS 13 solver guards, {3*len(common)} common DOF equations, {3*len(projected)} projection equations")
        variables = list(chartostring(db["name_nod_var"][:]))

        def field(name):
            return db["vals_nod_var" + str(variables.index(name) + 1)][:]

        owner = field("gmp_q_owner")
        for frame in range(3):
            np.testing.assert_array_equal(np.flatnonzero(owner[frame] > 0), np.unique(top))
        print(f"{label} PASS field ownership at {len(common)} shared nodes and {len(reused)} promoted midpoints in all frames")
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
            print(f"{label} PASS {stage} frame {frame}, {len(nodes)} unique vertices and XYZ displacement")


if __name__ == "__main__":
    check(ROOT / "docs/p0-e05aa")

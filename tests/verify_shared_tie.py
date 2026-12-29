"""Shared interfaces: verify common-node continuity, interface work and displayed node sets."""
import csv
import re

import numpy as np
from netCDF4 import Dataset, chartostring

from verify_tied_pressure import ROOT, verify


def check(folder, split=False, full=False, notched=False, folded=False, saddle=False, trimmed=False, keep=False, bevel=False, diagonal=False):
    folded = folded or diagonal
    notched = notched or trimmed or bevel
    label = "E05AH" if bevel else "E05AG" if trimmed else "E05AF" if saddle else "E05AE" if folded else "E05AD" if notched else "E05AC" if full else "E05AB" if split else "E05AA"
    fixture = ("bevel-pressure.msh" if bevel else "trimmed-pressure.msh" if trimmed else
               "saddle-pressure.msh" if saddle else
               "folded-pressure.msh" if folded else "notched-pressure.msh" if notched else "full-shared-pressure.msh" if full else
               "midside-pressure.msh" if split else "shared-pressure.msh")
    if diagonal:
        label, fixture = "E05AL", "diagonal-pressure.msh"
    if (trimmed or bevel) and keep:
        label += " offset"
    verify(folder, ROOT / "tests/fixtures/cae" / fixture,
           label=label, shared=True, split=split, full=full, notched=notched, folded=folded, saddle=saddle,
           trimmed=trimmed, keep=keep, bevel=bevel, diagonal=diagonal)
    deck = (folder / "model.i").read_text()
    with Dataset(folder / "field.e") as db:
        db.set_auto_mask(False)
        xyz = np.column_stack([db["coord"+k][:] for k in "xyz"])
        ids = db["node_num_map"][:] - 1
        top = db["connect1"][:] - 1
        bottom = db["connect2"][:] - 1
        faces = bottom[:, :4] if full else bottom[:, 4:8]
        main = np.unique(faces)
        secondary = set(top[:, [0, 1, 2, 3, 8, 9, 10, 11]].flatten())
        common = set(main) & secondary
        free = {i for i in secondary if notched and xyz[i, 0] > .625 and xyz[i, 1] > .5}
        if bevel:
            free = {i for i in secondary if xyz[i, 0] > 1-.375*xyz[i, 1]}
        if (trimmed or bevel) and keep:
            free = {i for i in free if xyz[i, 0] == 1.}
        projected = secondary - common - free
        reused = set(bottom[:, (4 if full else 8):].flatten()) & secondary
        if full:
            if len(common & set(top[:, 8:12].flatten())) != 7:
                raise ValueError("Missing shared midside nodes")
            if any(token in deck for token in ("gmp_tied", "gmp_untied", "gmp_adjust")):
                raise ValueError("Unexpected tie or adjustment on a shared interface")
        if split:
            mid = common & set(top[:, 8:12].flatten())
            np.testing.assert_array_equal(sorted(xyz[list(mid)].tolist()), [[0,.5,0], [1,.5,0]])
        counts = ((4, 9, 0) if saddle else (6, 7, 4) if folded else (5, 6, 0) if notched else
                  (13, 0, 0) if full else (6, 7, 0) if split else (4, 9, 2))
        if bevel:
            counts = (5, 5 + int(keep), 3)
            np.testing.assert_array_equal(sorted(xyz[list(reused), :2].tolist()),
                                          [[.25, 0], [.25, 1], [.75, 0]])
        elif trimmed and keep:
            counts = (5, 7, 0)
        if saddle and ("gmp_adjust" in deck or "gmp_untied" in deck):
            raise ValueError("Unexpected adjustment")
        if folded:
            np.testing.assert_array_equal(sorted(xyz[list(reused), :2].tolist()),
                                          ([[.1875, 0], [.3125, 1], [.6875, 0], [.8125, 1]] if diagonal else
                                           [[x, y] for x in (.25, .75) for y in (0, 1)]))
            if reused - projected or "gmp_adjust" in deck:
                raise ValueError("Promotion changed the original shared set or the fold")
        if (len(common), len(projected), len(reused)) != counts:
            raise ValueError("Unexpected original and promoted shared nodes")
        sets = {name: set(db[f"node_ns{i}"][:] - 1)
                for i, name in enumerate(chartostring(db["ns_names"][:]), 1)}
        if (sets["Upper"] != secondary or sets["gmp_shared"] != common or
                sets.get("gmp_tied", set()) != projected or sets.get("gmp_untied", set()) != free or
                (full and ("gmp_tied" in sets or "gmp_untied" in sets))):
            raise ValueError("Internal sets duplicate or omit nodes")
        guards = set(main) | (secondary - free)
        if bevel:
            last, = [j for j in main if np.allclose(xyz[j], [.625, 1, .15])]
            if ids[last] != 69:
                raise ValueError("Wrong promoted edge endpoint")
            if not keep:
                guards.remove(last)  # Unused fourth panel until node 28 binds.
            if deck.count("type = Terminator") != len(guards):
                raise ValueError("Unexpected guard count")
        elif notched:
            last, = [j for j in main if np.array_equal(xyz[j], [.625,1,.03125 if trimmed else 0])]
            if ids[last] != 62 or 42 in ids[list(guards)]:
                raise ValueError("Wrong node after geometry promotion")
        if trimmed or bevel:
            for idx in ids[sorted(free)]:
                if re.search(rf"^  secondary_node_ids = {idx}$", deck, re.M):
                    raise ValueError("Unexpected equation at free node")
            if "gmp_adjust" in deck:
                raise ValueError("Unexpected trim adjustment at default tolerance")
        for idx in ids[sorted(guards)]:
            if deck.count(f"expression = 'gmp_id_{idx}!={idx}'") != 1:
                raise ValueError("Missing or duplicate solver ID guard")
        for i in secondary - free:
            idx = int(ids[i])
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
                    x0, x1 = min(xyz[face, 0]), max(xyz[face, 0])
                    if trimmed and keep and x == .75 and y == 1:
                        x = .625
                    if bevel and x1 > .5:
                        if keep and x == .75 and y == 1:
                            y = (1+.375*.25+.15*.1)/(1+.375**2+.15**2)
                            x = 1-.375*y
                        x1 = 1-.375*y
                    if diagonal:
                        # Evaluate the inclined boundary at this node's y.
                        cut = .375 + .25*y
                        if x0 == 0:
                            x1 = cut
                        else:
                            x0 = cut
                    if not x0 <= x <= x1:
                        raise ValueError("Projection outside the selected main face")
                    x = (x-x0)/(x1-x0)
                    y0, y1 = min(xyz[face, 1]), max(xyz[face, 1])
                    if not y0 <= y <= y1:
                        raise ValueError("Projection onto wrong half")
                    y = (y - y0) / (y1 - y0)
                    shape = np.array([(1-x)*(1-y), x*(1-y), x*y, (1-x)*y])
                    expected = dict(zip(ids[face], shape))
                    np.testing.assert_allclose(weights, [expected[j] for j in primary],
                                               atol=1.e-12, rtol=0)
        print(f"{label} PASS {len(guards)} solver guards, {3*len(common)} common DOF equations, {3*len(projected)} projection equations")
        variables = list(chartostring(db["name_nod_var"][:]))

        def field(name):
            return db["vals_nod_var" + str(variables.index(name) + 1)][:]

        owner = field("gmp_q_owner")
        for frame in range(3):
            np.testing.assert_array_equal(np.flatnonzero(owner[frame] > 0), np.unique(top))
        print(f"{label} PASS field ownership at {len(common)} shared nodes and {len(reused)} promoted midpoints in all frames")
        q = np.stack([field("disp_"+k) for k in "xyz"], axis=2)
        if (trimmed or bevel) and keep:
            # The alternative deck is solved separately, without a GUI capture.
            return
        expected = {"bound": (2, projected), "shared": (2, common),
                    "both": (2, secondary), "saved": (1, common)}
        if full:
            expected = {"shared": (2, common), "saved": (1, common)}
        if notched:
            expected.update(free=(2, free), active=(2, common | projected))
        with (folder / "sets.csv").open() as stream:
            samples = list(csv.DictReader(stream))
        if set(r["selection"] for r in samples) != set(expected):
            raise ValueError("Unexpected selection history")
        # vtkPoints in these display groups stores single-precision geometry.
        # Compare the transmitted coordinates at that precision, leaving the
        # Exodus interpolation and all displacement checks at full precision.
        display_xyz = xyz.astype(np.float32).astype(np.float64) if folded or bevel else xyz
        for stage, (frame, nodes) in expected.items():
            remaining = set(nodes)
            for r in (row for row in samples if row["selection"] == stage):
                if int(r["frame"]) != frame:
                    raise ValueError("Display group lost the active frame")
                pos = [float(r[k]) for k in "xyz"]
                index, = [i for i in remaining if np.max(abs(display_xyz[i] - pos)) < 1.e-10]
                remaining.remove(index)
                np.testing.assert_allclose([float(r["u"+k]) for k in "xyz"], q[frame, index],
                                           rtol=1.e-6, atol=1.e-15)
            if remaining:
                raise ValueError("Missing vertices")
            print(f"{label} PASS {stage} frame {frame}, {len(nodes)} unique vertices and XYZ displacement")


if __name__ == "__main__":
    check(ROOT / "docs/p0-e05aa")

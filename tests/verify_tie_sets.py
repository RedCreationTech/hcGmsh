"""E05W compare native result sets with displayed vertices and an ODB API fixture."""
import csv
import sys
from types import SimpleNamespace as Obj

import numpy as np
from netCDF4 import Dataset, chartostring
from verify_tied_pressure import ROOT, verify

sys.path.insert(0, str(ROOT / "tools"))
from cae_odb_reader import display_nodes


def check_odb_catalog():
    # Include a user-defined name resembling an internal set. Classification
    # must follow OdbSet.isInternal, not a prefix or a name heuristic.
    west = [Obj(label=1), Obj(label=8)]
    east = [Obj(label=1)]
    assembly = Obj(instances={
        "West": Obj(nodes=west, nodeSets={
            "gmp_tied": Obj(nodes=west, isInternal=False),
            "A": Obj(nodes=west[:1], isInternal=True)}),
        "East": Obj(nodes=east, nodeSets={"Free": Obj(nodes=east)})},
        nodeSets={"West.A": Obj(instanceNames=["East", "West"],
                                 nodes=[east, west[1:]], isInternal=True)})
    data = display_nodes(assembly, {("West", 1), ("West", 8), ("East", 1)})
    assert data["node_sets"] == {"West.gmp_tied": {"West": [1, 8]}, "East.Free": {"East": [1]}}
    assert data["internal_node_sets"] == {
        "West.A": {"West": [1]}, "ASSEMBLY.West.A": {"East": [1], "West": [8]}}
    print("E05W PASS ODB API fixture: internal flag, owner, duplicate names and labels")


def check_display(folder):
    with (folder / "sets.csv").open(encoding="utf-8") as stream:
        samples = list(csv.DictReader(stream))
    with Dataset(folder / "field.e") as db:
        db.set_auto_mask(False)
        names = list(chartostring(db["ns_names"][:]))

        def members(name):
            assert names.count(name) == 1
            return set(db["node_ns" + str(names.index(name) + 1)][:] - 1)

        bound, free = members("gmp_tied"), members("gmp_untied")
        assert bound == members("gmp_covered") and len(bound) == 8
        assert not bound & free and len(free) == 5 and (bound | free) == members("Upper")
        xyz = np.column_stack([db["coord"+k][:] for k in "xyz"])
        assert max(xyz[list(bound), 0]) == .5 and min(xyz[list(free), 0]) == .75
        variables = list(chartostring(db["name_nod_var"][:]))
        arrays = [db["vals_nod_var" + str(variables.index("disp_"+k)+1)][:] for k in "xyz"]
        expected = {"bound": (2, bound), "free": (2, free),
                    "both": (2, bound | free), "saved": (1, free)}
        assert set(r["selection"] for r in samples) == set(expected)
        for stage, (frame, ids) in expected.items():
            rows = [r for r in samples if r["selection"] == stage]
            assert len(rows) == len(ids)
            remaining = set(ids)
            for r in rows:
                assert int(r["frame"]) == frame
                pos = [float(r[k]) for k in "xyz"]
                index, = [i for i in remaining if np.max(abs(xyz[i] - pos)) < 1.e-10]
                remaining.remove(index)
                u = [float(r["u"+k]) for k in "xyz"]
                np.testing.assert_allclose(u, [a[frame, index] for a in arrays], rtol=1.e-6, atol=1.e-15)
            assert not remaining
            print(f"E05W PASS {stage} frame {frame}, {len(ids)} unique vertices, XYZ and displacement")


if __name__ == "__main__":
    check_odb_catalog()
    folder = ROOT / "docs/p0-e05w"
    verify(folder, ROOT / "tests/fixtures/cae/partial-pressure.msh", label="E05W", partial=True)
    check_display(folder)

"""E05AI. Reconstruct the two-slope projection from the undeformed fixture."""
import csv
import re
from math import asinh, hypot
from pathlib import Path

import numpy as np
from netCDF4 import Dataset, chartostring
from verify_curved_pressure import quad8_forces

ROOT = Path(__file__).resolve().parents[1]
GAP = 1/64
SLOPE = .4


def check(folder, keep, saddle=None, panels=None):
    mesh = "saddle-gap-pressure.msh" if saddle else "ridge-gap-pressure.msh"
    if panels:
        mesh = "skew-gap-pressure.msh"
    fixture = ROOT / "tests/fixtures/cae" / mesh
    if (folder / "bar.msh").read_bytes() != fixture.read_bytes():
        raise ValueError("Unexpected mesh")
    source = fixture.read_text()
    points = np.array([list(map(float, line.split()[1:])) for line in
                       source.split("$Nodes\n")[1].splitlines()[1:51]])
    cells = [list(map(int, line.split())) for line in
             source.split("$Elements\n")[1].splitlines()[1:19]]
    deck = (folder / "model.i").read_text()
    label = ("E05AK" if panels else "E05AJ" if saddle else "E05AI") + (" retained" if keep else " adjusted")
    with (folder / "history.csv").open() as f:
        rows = list(csv.DictReader(f))
    with Dataset(folder / "field.e") as ds:
        ds.set_auto_mask(False)
        np.testing.assert_array_equal(ds["time_whole"][:], [0, 1, 2])
        np.testing.assert_array_equal([float(r["time"]) for r in rows], [0, 1, 2])
        xyz = np.column_stack([ds["coord"+k][:] for k in "xyz"])
        ids = ds["node_num_map"][:] - 1
        upper, lower = ds["connect1"][:] - 1, ds["connect2"][:] - 1
        # Preserve the correspondence through conversion to Exodus ordering.
        gmsh = np.array([c[5:] for c in cells if c[1] == 17])[:, [
            0,1,2,3,4,5,6,7,8,11,13,9,10,12,14,15,16,18,19,17]]
        by_tag = dict(zip(gmsh.ravel(), upper.ravel()))
        if len(by_tag) != 32:
            raise ValueError("Unexpected upper mesh")
        main = np.unique(lower[:, 4:8])
        base = np.unique(lower[:, :4])
        raw = np.array([c[5:] for c in cells if c[1] == 5])
        np.testing.assert_allclose(xyz[lower[:, :8]], points[raw-1], atol=1e-12, rtol=0)
        tags = np.array([1,2,3,4,9,10,12,14,21,22,25,26,28])
        secondary = np.array([by_tag[tag] for tag in tags])
        if np.intersect1d(main, secondary).size or len(main) != 9 or len(base) != 9:
            raise ValueError("Unexpected shared nodes")
        initial = points[tags-1]
        if saddle or panels:
            if panels:
                foot, panel_weights = panels(initial, main, lower[:, 4:8], xyz)
            else:
                foot = saddle(initial)
            active = np.linalg.norm(foot-initial, axis=1) <= .0154
            np.testing.assert_array_equal(tags[~active], [1,12,22])
        else:
            # Orthogonal foot on either slope, clamped to the ridge at x=.5.
            x = initial[:, 0]
            dx = SLOPE*GAP/(1+SLOPE**2)
            foot = initial.copy()
            foot[:, 0] = np.where(x < .5, np.minimum(x+dx, .5), np.maximum(x-dx, .5))
            foot[:, 2] = SLOPE*np.minimum(foot[:, 0], 1-foot[:, 0]) - GAP
            distance = np.linalg.norm(foot-initial, axis=1)
            active = distance <= (GAP if keep else .015)
            np.testing.assert_array_equal(tags[~active], [] if keep else [2,3,12])
        expected = points.copy()
        if not keep:
            expected[tags[active]-1] = foot[active]
        np.testing.assert_allclose(xyz[upper], expected[gmsh-1], rtol=0, atol=1.e-12)
        tied, free = secondary[active], secondary[~active]
        sets = {name: set(ds[f"node_ns{i}"][:]-1)
                for i, name in enumerate(chartostring(ds["ns_names"][:]), 1)}
        if (sets["Upper"] != set(secondary) or sets["gmp_tied"] != set(tied) or
                sets.get("gmp_untied", set()) != set(free) or "gmp_shared" in sets):
            raise ValueError("Wrong internal sets")
        if (("gmp_adjust" in deck) == keep or
                deck.count("type = LinearNodalConstraint") != 3*len(tied) or
                deck.count("type = Terminator") != len(main)+len(tied)):
            raise ValueError("Unexpected adjustment, equation or guard count")
        if panels:
            weights = panel_weights[active]
        else:
            x, y, _ = foot[active].T
            xm, ym = xyz[main, :2].T
            hats = {0.: np.maximum(0, 1-y/.375), 1.: np.maximum(0, (y-.375)/.625)}
            hats[.375] = 1-hats[0.]-hats[1.]
            if saddle:
                xh = {0.: np.maximum(0, 1-x/.375), 1.: np.maximum(0, (x-.375)/.625)}
                xh[.375] = 1-xh[0.]-xh[1.]
                bx = np.column_stack([xh[v] for v in xm])
            else:
                bx = np.maximum(0, 1-2*abs(x[:, None]-xm))
            weights = np.column_stack([hats[v] for v in ym])*bx
        np.testing.assert_allclose(weights @ xyz[main], foot[active], atol=1.e-12, rtol=0)
        for i, node in enumerate(tied):
            for k in "xyz":
                key = f"[Constraints/gmp_tie_{k}_{ids[node]}]"
                block = deck.split(key)[1].split("[]")[0]
                fields = dict(re.findall(r"^  (\w+) = (.+)$", block, re.M))
                a = np.fromstring(fields["primary"].strip("'"), dtype=int, sep=" ")
                w = np.fromstring(fields["weights"].strip("'"), sep=" ")
                if (len(set(a)) != 4 or not set(a) <= set(ids[main]) or
                        int(fields["secondary_node_ids"]) != ids[node] or
                        fields["variable_secondary"] != "disp_"+k or fields["variable"] != "disp_"+k+"_f"):
                    raise ValueError("Wrong nodal equation")
                table = dict(zip(a, w))
                np.testing.assert_allclose([table.get(j, 0.) for j in ids[main]], weights[i],
                                           rtol=0, atol=1.e-12)
        names = list(chartostring(ds["name_nod_var"][:]))

        def vector(prefix, suffix=""):
            keys = [names.index(prefix+k+suffix)+1 for k in "xyz"]
            return np.stack([ds[f"vals_nod_var{i}"][:] for i in keys], axis=2)

        u, v = vector("disp_"), vector("disp_", "_f")
        r, s = vector("resid_"), vector("resid_", "_f")
        np.testing.assert_allclose(u[:, tied], weights @ v[:, main], atol=1e-15, rtol=0)
        np.testing.assert_allclose(s[:, main], -weights.T @ r[:, tied], atol=1e-6, rtol=0)
        np.testing.assert_allclose(v[:, base], 0., atol=1e-15)
        np.testing.assert_allclose(r[:, free], 0., atol=1e-6)
        if len(free) and np.min(abs(u[2, free, 2])) < 1e-10:
            raise ValueError("Missing motion on free ridge")
        roof = upper[:, [4,5,6,7,16,17,18,19]]
        for frame, row in enumerate(rows):
            pressure = frame*100/(hypot(1, 1.4) + asinh(1.4)/1.4)
            external = np.zeros_like(xyz)
            for face in roof:
                external[face] += quad8_forces(xyz[face], -pressure)
            loaded = np.unique(roof)
            np.testing.assert_allclose(r[frame, loaded], external[loaded], atol=1e-6, rtol=0)
            reaction = [float(row["Fixed_reaction_"+k]) for k in "xyz"]
            np.testing.assert_allclose(reaction, [0, 0, pressure], atol=1e-6, rtol=0)
            np.testing.assert_allclose(s[frame, base].sum(axis=0), reaction, atol=1e-6, rtol=0)
            work = np.sum(u[frame, tied]*r[frame, tied])
            np.testing.assert_allclose(work, -np.sum(v[frame, main]*s[frame, main]), atol=1e-16, rtol=1.e-8)
            moments = np.cross(xyz[tied]-foot[active], r[frame, tied])
            balance = np.cross(xyz, external).sum(axis=0)+np.cross(xyz[base], s[frame, base]).sum(axis=0)
            np.testing.assert_allclose(balance+moments.sum(axis=0), 0., atol=1e-6)
            if frame and (abs(work) < 1.e-12 or (keep and abs(moments).max() < 1.e-6)):
                raise ValueError("Missing interface work or local offset moment")
        center = by_tag[12]
        if keep and not (saddle or panels) and abs(r[2, center, 2]) < 1.e-6:
            raise ValueError("No load on retained ridge")
        print(f"{label} PASS {len(tied)} tied, {len(free)} free, all 50 source positions, "
              f"3 frames, weights, work and moments, Rz {reaction[2]:.10g} N, "
              f"node 12 Fz {r[2,center,2]:.10g} N, Uz {u[2,center,2]:.10g} m")
        if not keep:
            groups = {"bound": (2, tied), "free": (2, free), "both": (2, secondary), "saved": (1, free)}
            with (folder / "sets.csv").open() as f:
                samples = list(csv.DictReader(f))
            if len(samples) != sum(len(nodes) for _, nodes in groups.values()):
                raise ValueError("Unexpected display history")
            for name, (frame, nodes) in groups.items():
                remaining = set(nodes)
                for row in (r for r in samples if r["selection"] == name):
                    pos = [float(row[k]) for k in "xyz"]
                    node, = [i for i in remaining if np.max(abs(xyz[i].astype(np.float32)-pos)) < 1.e-10]
                    remaining.remove(node)
                    np.testing.assert_equal(int(row["frame"]), frame)
                    np.testing.assert_allclose([float(row["u"+k]) for k in "xyz"], u[frame, node],
                                               rtol=1.e-6, atol=1.e-15)
                if remaining:
                    raise ValueError("Missing display nodes")
            print(f"{label} PASS 10/3/13 vertices, 3 at half load, XYZ coordinates and displacement")
        return u[2, center, 2], r[2, by_tag[14], 2]


if __name__ == "__main__":
    folder = ROOT / "docs/p0-e05ai"
    check(folder, False)
    check(folder / "offset", True)

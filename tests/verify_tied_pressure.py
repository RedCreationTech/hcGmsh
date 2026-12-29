"""E05T nonlinear system and interface checks, independent of the GUI."""
import csv
from math import asinh, hypot
from pathlib import Path
import re

import numpy as np
from netCDF4 import Dataset, chartostring
from verify_curved_pressure import quad8_forces

ROOT = Path(__file__).resolve().parents[1]


def verify(doc, fixture, offset=0., label="E05T", partial=False, nodal_width=None,
           edge=False, keep=False, shared=False, split=False, full=False, notched=False, folded=False,
           saddle=False, trimmed=False, bevel=False, diagonal=False):
    if (doc / "bar.msh").read_bytes() != fixture.read_bytes():
        raise ValueError("Unexpected source mesh")
    deck = (doc / "model.i").read_text(encoding="utf-8")
    pressure = 200 / (hypot(1, 1.4) + asinh(1.4)/1.4)
    if shared:
        common_count = 5 if notched else 13 if full else 6 if split or folded else 4
        active_count = 10 + int(keep) if bevel else 12 if trimmed and keep else 11 if notched else 13
        if (deck.count("type = LinearNodalConstraint") != 3*active_count or
                deck.count("formulation = kinematic") != 3*active_count or
                deck.count("[Constraints/gmp_continuity_") != 3*common_count or
                deck.count("[Constraints/gmp_tie_") != 3*(active_count-common_count) or "lu mumps" not in deck):
            raise ValueError("Incorrect shared and projected equation counts")
    elif nodal_width is not None:
        count = 30 if edge else 24
        if (not partial or deck.count("type = LinearNodalConstraint") != count or
                deck.count("formulation = kinematic") != count or "lu mumps" not in deck or
                "EqualValueConstraint" in deck or "gmp_lm_" in deck):
            raise ValueError(f"Expected {count} kinematic nodal equations")
    elif deck.count("type = EqualValueConstraint") != 3 or "lu mumps" not in deck:
        raise ValueError("Missing interface equations or direct solver")
    factors = [float(f) for f in re.findall(r"^\s*factor\s*=\s*(\S+)", deck, re.M)]
    np.testing.assert_allclose(factors, [pressure], atol=1e-9, rtol=0)
    with (doc / "history.csv").open(encoding="utf-8") as stream:
        rows = list(csv.DictReader(stream))
    np.testing.assert_array_equal([float(r["time"]) for r in rows], [0, 1, 2])
    with Dataset(doc / "field.e") as ds:
        ds.set_auto_mask(False)
        np.testing.assert_array_equal(ds["time_whole"][:], [0, 1, 2])
        names = list(chartostring(ds["name_nod_var"][:]))
        xyz = np.column_stack([ds["coord"+k][:] for k in "xyz"])
        upper, lower = ds["connect1"][:]-1, ds["connect2"][0]-1
        roof = upper[:, [4, 5, 6, 7, 16, 17, 18, 19]]
        secondary = np.unique(upper[:, [0, 1, 2, 3, 8, 9, 10, 11]])
        primary = lower[4:8]
        base = lower[:4]
        if full:
            corners = ds["connect2"][:, :4] - 1
            lower_nodes = np.unique(corners)
            primary = lower_nodes[xyz[lower_nodes, 2] == 0]
            base = lower_nodes[xyz[lower_nodes, 2] == -1]
            np.testing.assert_array_equal(primary, secondary)
            if corners.shape != (36, 4) or len(lower_nodes) != 26 or len(base) != 13:
                raise ValueError("Expected a fully supported tetrahedral block")
            # Reconstruct the linear shape gradients on the original TET4
            # vertices. Higher order geometry points carry no additional DOF.
            affine = np.concatenate([np.ones((36, 4, 1)), xyz[corners]], axis=2)
            volumes = np.linalg.det(affine)/6
            if np.any(volumes <= 0):
                raise ValueError("Inverted tetrahedron")
            np.testing.assert_allclose(volumes.sum(), 1., rtol=0, atol=1.e-12)
            gradients = np.linalg.inv(affine)[:, 1:, :]
        elif folded or saddle or bevel:
            cells = ds["connect2"][:] - 1
            primary = np.unique(cells[:, 4:8])
            base = np.unique(cells[:, :4])
            if cells.shape != (4, 20) or len(primary) != 9 or len(base) != 9:
                raise ValueError("Expected four promoted cells under the interface")
            np.testing.assert_allclose(xyz[base, 2], -1, rtol=0, atol=1.e-12)
            for nodes in (primary, secondary):
                x, y, z = xyz[nodes].T
                height = .125*(2*x-1)*(2*y-1) if saddle else .4*np.minimum(x, 1-x)
                if diagonal:
                    cut = .375+.25*y
                    blend = np.minimum(x/cut, (1-x)/(1-cut))
                    height = blend*.0625 + (1-blend)*np.where(x < cut, .125, -.125)*(1-2*y)
                np.testing.assert_allclose(z, height, rtol=0, atol=1.e-12)
            expected = sorted([a, b] for b in (0, .375, 1)
                              for a in (0, .375 if saddle else .5, 1-.375*b if bevel else 1))
            if diagonal:
                expected = sorted([a, b] for b in (0, .375, 1) for a in (0, .375+.25*b, 1))
            np.testing.assert_array_equal(sorted(xyz[primary, :2].tolist()), expected)
            if bevel:
                # Project to the infinite oblique line, then check that the
                # foot lies inside the finite segment between nodes 44 and 45.
                outside = x > 1-.375*y
                origin, direction = np.array([1., 0., 0.]), np.array([-.375, 1, .15])
                delta = xyz[secondary[outside]] - origin
                t = (delta @ direction) / (direction @ direction)
                if not np.all((t > .375) & (t < 1)):
                    raise ValueError("Projection outside segment")
                distances = np.linalg.norm(delta - t[:, None]*direction, axis=1)
                np.testing.assert_allclose(sorted(distances), np.array([1, 1.5, 3]) *
                                           .125*np.sqrt(1.16/(1+1.16*.375**2)), rtol=0, atol=1.e-12)
                if keep:
                    outside[outside] = distances > .13
                    foot, = origin + t[distances <= .13, None]*direction
                free = secondary[outside]
                max_free_force = 0.
        elif notched:
            cells = ds["connect2"][:] - 1
            primary = np.unique(cells[:, 4:8])
            base = np.unique(cells[:, :4])
            if len(cells) != 3 or len(primary) != 8 or len(base) != 8:
                raise ValueError("Expected three HEX8 cells around the notch")
            x, y, _ = xyz[secondary].T
            outside = (x > .625) & (y > .5)
            free = secondary[outside]
            if trimmed:
                for nodes in (primary, secondary):
                    x, y, z = xyz[nodes].T
                    np.testing.assert_allclose(z, (2*x-1)*(2*y-1)/8, rtol=0, atol=1.e-12)
                # Both free nodes lie beyond the high end of the sloping trim
                # edge. Its nearest point is the corner at (5/8,1,1/32).
                distances = np.linalg.norm(xyz[free] - [.625,1,.03125], axis=1)
                np.testing.assert_allclose(sorted(distances), np.sqrt(17.)*np.array([1,3])/32,
                                           rtol=0, atol=1.e-12)
                np.testing.assert_array_equal(sorted(xyz[free].tolist()), [[.75,1,.0625],[1,1,.125]])
                if keep:
                    outside = (x == 1) & (y == 1)
                    free = secondary[outside]
            else:
                np.testing.assert_array_equal(sorted(xyz[free].tolist()), [[.75,1,0],[1,1,0]])
            max_free_force = 0.
        elif split:
            cells = ds["connect2"][:] - 1
            primary = np.unique(cells[:, 4:8])
            base = np.unique(cells[:, :4])
            if len(cells) != 2 or len(primary) != 6 or len(base) != 6:
                raise ValueError("Expected two adjacent lower elements")
        if len(secondary) != 13 or np.intersect1d(primary, secondary).size != (common_count if shared else 0):
            raise ValueError("Unexpected shared topology")
        if notched:
            secondary = secondary[~outside]
        if partial:
            width = .5 if nodal_width is None else nodal_width
            # Split the secondary nodes by geometry independently of
            # GMP's preflight lists, MOOSE's numbering and the generated filter.
            np.testing.assert_allclose(xyz[primary], [[0,0,0],[width,0,0],[width,1,0],[0,1,0]], atol=1e-12)
            limit = .75 if edge else width
            free = secondary[xyz[secondary, 0] > limit]
            secondary = secondary[xyz[secondary, 0] <= limit]
            if (len(secondary), len(free)) != ((10, 3) if edge else (8, 5)):
                raise ValueError("Unexpected tied/free node count")
            if edge:
                # Right HEX20 bottom edge midpoints, in Exodus order.
                ends = upper[1, [8, 10]]
                target_x = .75 if keep else width
                np.testing.assert_array_equal(xyz[ends], [[target_x,0,0], [target_x,1,0]])
                if ("type = ParsedNodeTransformGenerator" in deck) == keep:
                    raise ValueError("Wrong adjustment mode")
            max_free_force = 0.
        # Bilinear weights of the main face at every covered secondary corner and
        # midside node, including the internal edge between the two HEX20s.
        x, y, z = xyz[secondary].T
        if partial:
            x = np.minimum(x, width) / width
        weights = np.column_stack([(1-x)*(1-y), x*(1-y), x*y, (1-x)*y])
        if full:
            weights = np.eye(len(primary))
        elif saddle:
            # Exact chart of the fixture. Build the full interpolation
            # operator from 1D hat functions without reading solver weights.
            def basis(values, knots):
                left = np.maximum(0, 1-values/.375)
                right = np.maximum(0, (values-.375)/.625)
                hats = {0.: left, .375: 1-left-right, 1.: right}
                return np.column_stack([hats[t] for t in knots])

            xm, ym = xyz[primary, :2].T
            weights = basis(x, xm) * basis(y, ym)
            np.testing.assert_allclose(weights.sum(axis=1), 1, rtol=0, atol=1.e-12)
            center, = np.flatnonzero((x == .5) & (y == .5))
            stencil = weights[center]
            np.testing.assert_allclose(sorted(stencil[stencil > 0]), [.04,.16,.16,.64],
                                       rtol=0, atol=1.e-12)
        elif folded or bevel:
            # Use the separate charts on each slope and unequal
            # y intervals, independent of GMP's 3D inverse mapping.
            xm, ym = xyz[primary, :2].T
            if diagonal:
                # Normalize each horizontal chord on either side of
                # the common edge before evaluating the 1D basis.
                def chart(a, b):
                    cut = .375+.25*b
                    return .5*np.where(a <= cut, a/cut, 1+(a-cut)/(1-cut))

                x, xm = chart(x, y), chart(xm, ym)
            if bevel:
                if keep:
                    projected_end = (x == .75) & (y == 1)
                    x[projected_end], y[projected_end] = foot[:2]
                # Map the right trapezoid to the half-square [.5,1] x [0,1].
                x = np.where(x > .5, .5 + (x-.5)/(1-.75*y), x)
                xm = np.where(xm > .5, 1., xm)
            hats = {0.: np.maximum(0, 1-y/.375), 1.: np.maximum(0, (y-.375)/.625)}
            hats[.375] = 1-hats[0.]-hats[1.]
            weights = np.column_stack([hats[v] for v in ym]) * np.maximum(
                0, 1-2*abs(x[:, None]-xm))
            np.testing.assert_allclose(weights.sum(axis=1), 1, rtol=0, atol=1.e-12)
            ridge, = np.where((x == .5) & (y == .5))[0]
            np.testing.assert_allclose(weights[ridge], np.where(
                xm == .5, np.select([ym == .375, ym == 1], [.8, .2], 0.), 0.),
                atol=1.e-12, rtol=0)
        elif notched:
            # Tensor-product hat functions on the unequal intervals [0,5/8,1].
            # No element search or dependence on the order of main facets.
            xm, ym = xyz[primary, :2].T
            if trimmed and keep:
                projected_end = (x == .75) & (y == 1)
                x = np.where(projected_end, .625, x)
            hats = {0.: np.maximum(0,1-x/.625), 1.: np.maximum(0,(x-.625)/.375)}
            hats[.625] = 1-hats[0.]-hats[1.]
            weights = np.column_stack([hats[u] for u in xm]) * np.maximum(
                0,1-2*abs(y[:, None]-ym))
            np.testing.assert_allclose(weights.sum(axis=1), 1, rtol=0, atol=1.e-12)
            seam, = weights[(x == .5) & (y == .5)]
            np.testing.assert_allclose(sorted(seam[seam > 0]), [.2,.8], rtol=0, atol=1.e-12)
        elif split:
            # Tensor product of linear nodal bases on x=[0,1], y=[0,.5,1].
            # Use all six nodes so the check is independent of face ordering.
            xm, ym = xyz[primary, :2].T
            weights = ((1 - abs(x[:, None] - xm)) *
                       np.maximum(0, 1 - 2*abs(y[:, None] - ym)))
            np.testing.assert_allclose(weights.sum(axis=1), 1, rtol=0, atol=1e-12)
        arm = np.zeros_like(xyz[secondary])
        if bevel and keep:
            arm[projected_end] = xyz[secondary[projected_end]] - foot
        if trimmed and keep:
            arm[projected_end] = [.125, 0, .03125]
        if edge and keep:
            arm[np.isin(secondary, ends), 0] = .75 - width
        np.testing.assert_allclose(weights @ xyz[primary] + [0., 0., offset] + arm,
                                   xyz[secondary], atol=1e-12, rtol=0)
        max_gap = 0.
        for frame, row in enumerate(rows):
            def vector(prefix, suffix=""):
                keys = [names.index(prefix+k+suffix)+1 for k in "xyz"]
                return np.column_stack([ds[f"vals_nod_var{i}"][frame] for i in keys])

            upper_u, lower_u = vector("disp_"), vector("disp_", "_f")
            upper_r, lower_r = vector("resid_"), vector("resid_", "_f")
            if frame == 0:
                np.testing.assert_allclose([upper_u, lower_u], 0, atol=1e-15)
                np.testing.assert_allclose([upper_r, lower_r], 0, atol=1e-6)
            p = pressure*frame/2
            np.testing.assert_allclose(lower_u[base], 0, atol=1e-15)
            if full:
                grad = gradients @ lower_u[corners]
                strain = (grad + grad.transpose(0, 2, 1)) / 2
                young, nu = 3.e10, .2
                dilatation = np.trace(strain, axis1=1, axis2=2)
                stress = young/(1+nu) * (strain + np.eye(3) *
                          (nu/(1-2*nu)*dilatation[:, None, None]))
                nodal = (gradients.transpose(0, 2, 1) @ stress) * volumes[:, None, None]
                assembled = np.zeros_like(xyz)
                np.add.at(assembled, corners, nodal)
                np.testing.assert_allclose(assembled[lower_nodes], lower_r[lower_nodes],
                                           rtol=0, atol=1.e-6)
            if notched:
                np.testing.assert_allclose(upper_r[free], 0., atol=1.e-6)
                max_free_force = max(max_free_force, abs(upper_r[free]).max())
                if frame and np.any(abs(upper_u[free, 2]) < 1.e-10):
                    raise ValueError("Missing free-end motion")
            if partial:
                np.testing.assert_allclose(upper_r[free], 0., atol=1e-6)
                max_free_force = max(max_free_force, abs(upper_r[free]).max())
                xf, yf, _ = xyz[free].T
                xf = xf / width
                extended = np.column_stack([(1-xf)*(1-yf), xf*(1-yf), xf*yf, (1-xf)*yf])
                separation = abs(upper_u[free] - extended @ lower_u[primary]).max(axis=1)
                if frame and np.min(separation) < 1.e-10:
                    raise ValueError("Free nodes follow the extrapolated primary surface")
            gap = upper_u[secondary] - weights @ lower_u[primary]
            max_gap = max(max_gap, abs(gap).max())
            np.testing.assert_allclose(gap, 0, atol=1e-15)
            if frame and not upper_u[secondary, 2].mean() < -1e-10:
                raise ValueError("No transmission to the lower body")
            external = np.zeros_like(xyz)
            for face in roof:
                external[face] += quad8_forces(xyz[face], -p)
            loaded = np.unique(roof)
            np.testing.assert_allclose(upper_r[loaded], external[loaded], atol=1e-6, rtol=0)
            # Virtual work requires a transposed interpolation operator on forces.
            np.testing.assert_allclose(lower_r[primary] + weights.T @ upper_r[secondary], 0, atol=1e-6)
            if (folded or saddle or trimmed or bevel) and frame:
                # Compare work across the two faces; a balanced resultant
                # alone cannot detect a misplaced load at the center.
                work = np.sum(upper_r[secondary]*upper_u[secondary])
                if trimmed:
                    center, = np.flatnonzero((x == .5) & (y == .5))
                center_force = upper_r[secondary[center if saddle or trimmed else ridge], 2]
                if abs(work) < 1.e-12 or abs(center_force) < 1.e-6:
                    raise ValueError("No force transmitted at the interface center")
                np.testing.assert_allclose(work, -np.sum(lower_r[primary]*lower_u[primary]),
                                           rtol=1.e-8, atol=1.e-16)
            reaction = [float(row["Fixed_reaction_"+k]) for k in "xyz"]
            np.testing.assert_allclose(reaction, [0, 0, p], atol=1e-6, rtol=0)
            np.testing.assert_allclose(lower_r[base].sum(axis=0), reaction, atol=1e-6, rtol=0)
            np.testing.assert_allclose(external.sum(axis=0) + reaction, 0, atol=1e-6)
            moment = (np.cross(xyz, external).sum(axis=0) +
                      np.cross(xyz[base], lower_r[base]).sum(axis=0))
            # A nonzero tangential offset produces a known interface couple.
            couple = np.cross(arm, upper_r[secondary]).sum(axis=0)
            np.testing.assert_allclose(moment + couple, 0, atol=1e-6)
            if (edge or trimmed or bevel) and keep and frame and abs(couple[1]) < 1.e-5:
                raise ValueError("Missing moment from retained offset")
        if full:
            print(f"{label} PASS 36 positive tetrahedra, unit volume, 26 nodal forces in 3 frames")
        if trimmed:
            print(f"{label} PASS 3D distances {sorted(distances.tolist())}, balanced interface work, "
                  f"center Fz {center_force:.10g} N, free Uz {upper_u[free, 2]} m")
        if saddle:
            print(f"{label} PASS interior weights 0.64/0.16/0.16/0.04, balanced interface work, "
                  f"full-load center Fz {center_force:.10g} N")
        if folded or bevel:
            print(f"{label} PASS ridge weights 0.8/0.2, balanced interface work, "
                  f"full-load ridge Fz {upper_r[secondary[ridge],2]:.10g} N")
        if edge or ((trimmed or bevel) and keep):
            print(f"{label} PASS offset couple {couple[1]:.10g} N m")
    if notched:
        print(f"{label} PASS common edge weights 0.2/0.8, max free force {max_free_force:.5g} N")
    if partial:
        print(f"{label} PASS {len(free)} free nodes, max free force {max_free_force:.5g} N, "
              f"min full-load departure from extension {min(separation):.5g} m")
    print(f"{label} PASS 3 frames, {len(primary)} to {len(secondary)} nodes, max displacement jump {max_gap:.5g} m, "
          f"interface forces and moments, Rz {reaction[2]:.12g} N")


if __name__ == "__main__":
    verify(ROOT / "docs/p0-e05t", ROOT / "tests/fixtures/cae/tied-pressure.msh")

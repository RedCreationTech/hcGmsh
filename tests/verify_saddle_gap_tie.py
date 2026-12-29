"""E05AJ. Check adjusted and retained positions at the same tolerance."""
import numpy as np

from verify_ridge_gap_tie import ROOT, GAP, check


def saddle_foot(initial):
    # For z = .5*(x-.5)*(y-.5)-GAP the constrained optimum is the
    # projection of p.xy + (p.z-z)*grad(z) onto the unit square. Here
    # the infinity norm of the map's Jacobian is at most
    # 2*.25**2 + .5*(.25+GAP) < .26, so this iteration is a contraction.
    xy = initial[:, :2].copy()
    for _ in range(48):
        delta = xy-.5
        z = .5*delta[:, 0]*delta[:, 1]-GAP
        updated = np.clip(initial[:, :2]+.5*(initial[:, 2]-z)[:, None]*delta[:, ::-1], 0., 1.)
        if np.max(abs(updated-xy)) < 1.e-15:
            break
        xy = updated
    else:
        raise ValueError("Saddle projection did not converge")
    foot = np.column_stack([xy, z])
    interior = ((xy > 0) & (xy < 1)).all(axis=1)
    edges = ((xy == 0) | (xy == 1)).sum(axis=1)
    np.testing.assert_equal([interior.sum(), (edges == 1).sum(), (edges == 2).sum()], [5, 6, 2])
    distances = np.linalg.norm(foot-initial, axis=1)
    np.testing.assert_allclose(sorted(distances),
                               [0.014737044110245]*2 + [0.015051366492914]*2 +
                               [GAP/np.sqrt(1.0625)]*6 + [GAP]*3, atol=1e-13, rtol=0)
    return foot


if __name__ == "__main__":
    folder = ROOT / "docs/p0-e05aj"
    adjusted = check(folder, False, saddle_foot)
    retained = check(folder / "offset", True, saddle_foot)
    du, df = np.subtract(adjusted, retained)
    if abs(du) <= 1e-15 or abs(df) <= 1e-6:
        raise ValueError("No measurable change from the adjustment")
    print(f"E05AJ PASS fixed tolerance 0.0154. Adjusted minus retained "
          f"node 12 Uz {du:.10g} m, node 14 Fz {df:.10g} N")

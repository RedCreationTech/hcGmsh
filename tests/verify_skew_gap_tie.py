"""E05AK. Independent bounded coordinate descent on the four skew panels."""
import numpy as np

from verify_ridge_gap_tie import ROOT, check


def skew_feet(initial, main, faces, xyz):
    # Each coordinate line is a straight segment. Minimize along it exactly
    # with the other coordinate fixed. Compare every face from several starts.
    def solve(face, start):
        a, b, c, d = xyz[face]
        u, v, w = b-a, d-a, c-b-d+a
        p = initial-a
        r, s = np.full((2, len(p)), start)

        def project(offset, tangent):
            return np.clip((offset*tangent).sum(1)/(tangent*tangent).sum(1), 0., 1.)

        for _ in range(100):
            old_r, old_s = r, s
            r = project(p-s[:, None]*v, u+s[:, None]*w)
            s = project(p-r[:, None]*u, v+r[:, None]*w)
            if max(abs(r-old_r).max(), abs(s-old_s).max()) < 1.e-15:
                break
        else:
            raise ValueError("Skew panel projection did not converge")
        weights = np.zeros((len(p), len(main)))
        weights[:, np.searchsorted(main, face)] = np.column_stack(
            [(1-r)*(1-s), r*(1-s), r*s, (1-r)*s])
        return weights

    trials = []
    for face in faces:
        result = solve(face, .5)
        for start in (0., 1.):
            np.testing.assert_allclose(solve(face, start), result, atol=1.e-13, rtol=0)
        trials.append(result)
    weights = np.array(trials)
    distance = np.linalg.norm(weights @ xyz[main]-initial, axis=2)
    selected = weights[distance.argmin(axis=0), np.arange(len(initial))]
    np.testing.assert_array_equal(np.bincount((selected > 0).sum(1)), [0, 2, 4, 0, 7])
    np.testing.assert_allclose(distance.min(axis=0)[6], .018666925487711112, atol=1.e-13, rtol=0)
    return selected @ xyz[main], selected


if __name__ == "__main__":
    folder = ROOT / "docs/p0-e05ak"
    adjusted = check(folder, False, panels=skew_feet)
    retained = check(folder / "offset", True, panels=skew_feet)
    du, df = np.subtract(adjusted, retained)
    if abs(du) <= 1e-15 or abs(df) <= 1e-6:
        raise ValueError("No measurable change from the adjustment")
    print(f"E05AK PASS fixed tolerance 0.0154. Adjusted minus retained "
          f"node 12 Uz {du:.10g} m, node 14 Fz {df:.10g} N")

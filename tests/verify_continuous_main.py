"""E05AR. Compare both ends of a connected support against the split base."""
from pathlib import Path

import numpy as np
from netCDF4 import Dataset, chartostring


def read(folder, *, frames=10):
    history = np.genfromtxt(folder / "history.csv", names=True, delimiter=",")
    times = np.arange(frames)
    np.testing.assert_array_equal(history["time"], times)
    with Dataset(folder / "field.e") as ds:
        ds.set_auto_mask(False)
        np.testing.assert_array_equal(ds["time_whole"][:], times)
        names = list(chartostring(ds["name_nod_var"][:]))
        fields = {n: ds[f"vals_nod_var{i}"][:] for i, n in enumerate(names, 1)}
        x, z = ds["coordx"][:], ds["coordz"][:]
    return history, fields, x, z


def check(folder, baseline, label="E05AR", *, merged=False, segmented=False):
    deck = (folder / "model.i").read_text()
    assert "lu mumps" in deck and "full = true" in deck
    if segmented:
        assert deck.count("type = ParsedGenerateSideset") == 1
        assert deck.count("included_boundaries = 'BaseA BaseB Bridge'") == 1
        assert deck.count("sidesets = gmp_mortar_1_union") == 1
        assert deck.count("primary_boundary = gmp_mortar_1_union") == 22
        for name in ("SecondaryA", "SecondaryB"):
            assert deck.count("secondary_boundary = " + name) == 11
    else:
        assert deck.count("sidesets = Base") == 1
    assert deck.count("primary_subdomain = gmp_mortar_1_main") == (11 if merged else 22)
    if merged:
        assert deck.count("included_boundaries = 'SecondaryA SecondaryB'") == 1
        assert deck.count("secondary_boundary = gmp_mortar_1_union") == 11
        assert "gmp_mortar_2_" not in deck
    history, fields, x, z = read(folder)
    reference, old, _, oz = read(baseline)
    assert len(x) == 32
    residual = np.stack([fields["resid_" + a] for a in "xyz"], axis=-1)
    u = np.stack([fields["disp_" + a] for a in "xyz"], axis=-1)

    def close(actual, expected, atol=2e-6):
        np.testing.assert_allclose(actual, expected, atol=atol, rtol=0)

    fixed = np.isclose(z, 0)
    roof = z > 2
    assert fixed.sum() == roof.sum() == 8
    close(u[:, fixed], 0, 1e-9)
    for node in np.flatnonzero(roof):
        close(u[:, node, 0], [0, 0, .00015, .00045, .004, .0038, .003, -.0008, -.003, -.001], 1e-9)
        close(u[:, node, 2], [0] + [-.004]*5 + [-.0036]*3 + [0], 1e-9)

    # Individual supports exchange forces through the bridge. Only the total
    # support reaction must balance the prescribed motion of the two roofs.
    total = residual[:, fixed].sum(axis=1) + residual[:, roof].sum(axis=1)
    close(total, 0)
    print(f"{label} PASS 10 frames, support + roof max imbalance {abs(total).max():.3g}")
    for i, key, gap, reverse in [(1, "A", .001, 7), (2, "B", .003, 6)]:
        side = (x < 2) if i == 1 else (x > 2)
        support = np.stack([history[f"Fixed{key}_reaction_{a}"] for a in "xyz"], axis=-1)
        close(support, residual[:, fixed & side].sum(axis=1))
        close(support[[0, 9]], 0)
        # The added element transfers load even during pure normal preload.
        transfer = support + residual[:, roof & side].sum(axis=1)
        sign = 1 if i == 1 else -1
        assert sign * transfer[1, 2] < -50
        assert sign * transfer[4, 0] > 60 and sign * transfer[7, 0] < -140
        assert abs(support[1, 2] - reference[f"Fixed{key}_reaction_z"][1]) > 100
        nodes = np.isclose(z, 1 + gap)
        assert nodes.sum() == 4
        close(residual[:, nodes].sum(axis=1) + residual[:, roof & side].sum(axis=1), 0)
        n, t1, t2 = [fields[f"gmp_mortar_{1 if merged else i}_{k}"][:, nodes] for k in ("n", "t1", "t2")]
        for component in (n, t1, t2):
            close(component[[0, 9]], 0)
        assert np.all(n[1:9] > 0)
        ratio = np.hypot(t1, t2) / np.where(n > 1e-6, n, 1)
        limit = np.interp(n, [0, 1000, 2000], [.1, .18, .3])
        assert np.all(ratio <= limit + 2e-7)
        sliding = [4, *range(reverse, 9)]
        close(ratio[sliding], limit[sliding], 2e-7)
        assert np.all(t2[4] * t2[reverse:9] < 0)
        assert np.all(ratio[reverse - 1] < limit[reverse - 1] - .01)
        if key == "A":
            assert (n[4] > 2000).sum() == 2
            close(ratio[4, n[4] > 2000], .3, 2e-7)
            old_nodes = np.isclose(oz, 1 + gap)
            old_pressure = old["gmp_mortar_1_n"][7, old_nodes]
            old_shear = np.hypot(old["gmp_mortar_1_t1"][7, old_nodes],
                                 old["gmp_mortar_1_t2"][7, old_nodes])
            assert np.all(old_shear / old_pressure <
                          np.interp(old_pressure, [0, 1000, 2000], [.1, .18, .3]) - .01)
        print(f"{label} PASS Pair{key}, preload Fz={support[1, 2]:.6f}, "
              f"transfer Fz(1)={transfer[1, 2]:.6f}, Fx(4)={transfer[4, 0]:.6f}, reverse limit t={reverse}, "
              f"p(4)={n[4].min():.4f}..{n[4].max():.4f}")


def compare_conversion(folder, direct, label="E05AT", *, merged=False):
    """Compare the saved contact solve with the direct edit of E05AS."""
    actual, fields, _, _ = read(folder)
    expected, reference, _, baseline_z = read(direct)
    with Dataset(folder / "field.e") as a, Dataset(direct / "field.e") as b:
        for axis in "xyz":
            np.testing.assert_array_equal(a["coord" + axis][:], b["coord" + axis][:])
    if merged:
        # The new LM variables live on both patches. Assemble their baseline
        # by node location, retaining every component on both secondary faces.
        nodes = np.isclose(baseline_z, 1.003)
        assert nodes.sum() == 4 and np.isclose(baseline_z, 1.001).sum() == 4
        for component in ("n", "t1", "t2"):
            reference[f"gmp_mortar_1_{component}"][:, nodes] = reference.pop(
                f"gmp_mortar_2_{component}")[:, nodes]
        assert len(fields) == 10 and len(expected.dtype.names) == 7
    assert fields.keys() == reference.keys()
    assert actual.dtype.names == expected.dtype.names
    peak = displacement = reaction = 0.
    for name in list(fields) + list(actual.dtype.names):
        x, y = (fields[name], reference[name]) if name in fields else (actual[name], expected[name])
        assert np.isfinite(x).all() and np.isfinite(y).all(), name
        atol = 1e-9 if name.startswith("disp_") else 2e-6
        np.testing.assert_allclose(x, y, rtol=0, atol=atol, err_msg=name)
        error = float(np.max(np.abs(x - y)))
        peak = max(peak, error)
        if name.startswith("disp_"):
            displacement = max(displacement, error)
        if "_reaction_" in name:
            reaction = max(reaction, error)
    if merged:
        print(f"{label} PASS peak displacement delta {displacement:.3g}, reaction delta {reaction:.3g}")
    print(f"{label} PASS vs direct edit, {len(fields)} nodal fields and "
          f"{len(actual.dtype.names)-1} reactions, 10 frames, max difference {peak:.3g}")


def check_switch(folder, baseline):
    """E05AZ switches only the friction law after the converged Push period."""
    deck = (folder / 'model.i').read_text()
    assert deck.count('type = TimePostprocessor') == 1
    assert "sync_times = '4'" in deck and float(deck.split("if(clock>=4,")[1].split(",")[0]) == .08
    history, fields, x, z = read(folder)
    reference, old, ox, oz = read(baseline)
    np.testing.assert_array_equal(x, ox)
    np.testing.assert_array_equal(z, oz)
    assert fields.keys() == old.keys() and history.dtype.names == reference.dtype.names

    def close(actual, expected, tol=2e-6):
        np.testing.assert_allclose(actual, expected, atol=tol, rtol=0, equal_nan=False)

    for name, values in fields.items():
        close(values[:5], old[name][:5], 1e-9 if name.startswith('disp_') else 2e-6)
    for name in history.dtype.names:
        close(history[name][:5], reference[name][:5])
    print(f"E05AZ PASS t=0..4 unchanged vs E05AY, {len(fields)} fields, {len(history.dtype.names)-1} reactions")
    residual = np.stack([fields["resid_" + a] for a in "xyz"], axis=-1)
    fixed, roof = np.isclose(z, 0), z > 2
    assert fixed.sum() == roof.sum() == 8
    balance = residual[:, fixed | roof].sum(axis=1)
    close(balance, 0)
    print(f"E05AZ PASS 10 frames, maximum imbalance {abs(balance).max():.3g}")
    for key, gap, side, slip in [('A', .001, x < 2, 5), ('B', .003, x > 2, 6)]:
        reaction = np.stack([history[f"Fixed{key}_reaction_{a}"] for a in "xyz"], axis=-1)
        close(reaction, residual[:, fixed & side].sum(axis=1))
        close(reaction[[0, 9]], 0)
        nodes = np.isclose(z, 1 + gap)
        assert nodes.sum() == 4
        n, t1, t2 = (fields[f"gmp_mortar_1_{k}"][:, nodes] for k in ('n', 't1', 't2'))
        for component in (n, t1, t2):
            close(component[[0, 9]], 0)
        assert np.all(n[1:9] > 0)
        ratio = np.hypot(t1, t2) / np.where(n > 1e-6, n, 1)
        close(ratio[4], np.interp(n[4], [0, 1000, 2000], [.1, .18, .3]), 2e-7)
        assert np.all(ratio[5:9] <= .08 + 2e-7)
        close(ratio[[slip, 7, 8]], .08, 2e-7)
        assert np.all(t2[4] * t2[7:9] < 0)
        before = reference[f"Fixed{key}_reaction_x"][5]
        assert abs(before - reaction[5, 0]) > 100
        print(f"E05AZ PASS {key}, mu=0.08 at t={slip},7,8, Fx(5) {before:.6f} -> {reaction[5, 0]:.6f}")


def check_friction_ramp(folder, immediate):
    """Recover the linear transition from sliding points on either side."""
    deck = (folder / 'model.i').read_text()
    assert deck.count("type = TimePostprocessor") == 2
    assert "sync_times = '4 8'" in deck and "(now-4)/4" in deck
    assert "INITIAL TIMESTEP_BEGIN" in deck and "INITIAL TIMESTEP_END" in deck
    history, fields, x, z = read(folder)
    ref, _, ox, oz = read(immediate)
    np.testing.assert_array_equal(x, ox)
    np.testing.assert_array_equal(z, oz)

    def close(actual, expected, tol=2e-6):
        np.testing.assert_allclose(actual, expected, atol=tol, rtol=0, equal_nan=False)

    fixed, roof = np.isclose(z, 0), z > 2
    assert fixed.sum() == roof.sum() == 8
    residual = np.stack([fields["resid_" + a] for a in "xyz"], axis=-1)
    balance = residual[:, fixed | roof].sum(axis=1)
    close(balance, 0)
    limit = np.interp(history["time"], [4, 8], [.2, .08])
    print(f"E05BA PASS 10 frames, maximum imbalance {abs(balance).max():.3g}")
    for key, gap, side, slip in [('A', .001, x < 2, 5), ('B', .003, x > 2, 6)]:
        reaction = np.stack([history[f"Fixed{key}_reaction_{a}"] for a in "xyz"], axis=-1)
        close(reaction, residual[:, fixed & side].sum(axis=1))
        close(reaction[[0, 9]], 0)
        # Different earlier laws, same coefficient and fully reversed slip at t=8.
        close(reaction[8], [ref[f"Fixed{key}_reaction_{a}"][8] for a in "xyz"])
        nodes = np.isclose(z, 1 + gap)
        assert nodes.sum() == 4
        n, t1, t2 = (fields[f"gmp_mortar_1_{k}"][:, nodes] for k in ('n', 't1', 't2'))
        for component in (n, t1, t2):
            close(component[[0, 9]], 0)
        assert np.all(n[1:9] > 0)
        ratio = np.hypot(t1, t2) / np.where(n > 1e-6, n, 1)
        assert np.all(ratio <= limit[:, None] + 2e-7)
        for i in [4, slip, 7, 8]:
            close(ratio[i], limit[i], 2e-7)
        assert np.all(t2[4] * t2[7:9] < 0)
        sticking = 6 if key == "A" else 5
        assert np.all(ratio[sticking] < limit[sticking] - .01)
        print(f"E05BA PASS {key}, four points at t={slip} reach {limit[slip]:.2f}, "
              f"Fx={reaction[slip, 0]:.6f}, t=7,8 reversed at 0.11 and 0.08")


def check_pressure_ramp(folder, constant):
    """E05BB uses the current multiplier for the moving target, including Release."""
    history, fields, x, z = read(folder, frames=11)
    baseline, before, ox, oz = read(constant)
    np.testing.assert_array_equal(x, ox)
    np.testing.assert_array_equal(z, oz)
    assert fields.keys() == before.keys() and history.dtype.names == baseline.dtype.names

    def close(actual, expected, tol=2e-6):
        np.testing.assert_allclose(actual, expected, atol=tol, rtol=0, equal_nan=False)

    for name, values in fields.items():
        close(values[:5], before[name][:5], 1e-9 if name.startswith('disp_') else 2e-6)
    for name in history.dtype.names:
        close(history[name][:5], baseline[name][:5])
    fixed, roof = np.isclose(z, 0), z > 2
    assert fixed.sum() == roof.sum() == 8
    residual = np.stack([fields["resid_" + a] for a in "xyz"], axis=-1)
    balance = residual[:, fixed | roof].sum(axis=1)
    close(balance, 0)
    fraction = np.interp(history["time"], [4, 8], [0., 1.])[:, None]
    print(f"E05BB PASS 11 frames, t=0..4 match E05BA, maximum imbalance {abs(balance).max():.3g}")
    for key, gap, side in [('A', .001, x < 2), ('B', .003, x > 2)]:
        reaction = np.stack([history[f"Fixed{key}_reaction_{a}"] for a in "xyz"], axis=-1)
        close(reaction, residual[:, fixed & side].sum(axis=1))
        close(reaction[[0, 10]], 0)
        nodes = np.isclose(z, 1 + gap)
        assert nodes.sum() == 4
        n, t1, t2 = (fields[f"gmp_mortar_1_{k}"][:, nodes] for k in ('n', 't1', 't2'))
        for component in (n, t1, t2):
            close(component[[0, 10]], 0)
        assert np.all(n[1:10] > 0)
        ratio = np.hypot(t1, t2) / np.where(n > 1e-6, n, 1)
        target = np.interp(n, [0, 1000, 2000], [.04, .08, .12])
        limit = .2 + (target - .2) * fraction
        assert np.all(ratio <= limit + 2e-7)
        close(ratio[[4, 7, 8, 9]], limit[[4, 7, 8, 9]], 2e-7)
        assert np.all(t2[4] * t2[7:10] < 0)
        if key == 'A':
            sliding = n[5] < 2000
            assert sliding.sum() == 2
            close(ratio[5, sliding], limit[5, sliding], 2e-7)
            assert np.all(ratio[5, ~sliding] < limit[5, ~sliding] - .001)
            assert np.all(ratio[6] < limit[6] - .01)
        else:
            assert np.all(ratio[5] < limit[5] - .01)
            close(ratio[6], limit[6], 2e-7)
        assert np.all(ratio[9] < ratio[8] - .005)
        print(f"E05BB PASS {key}, t=8 mu {ratio[8].min():.6f}..{ratio[8].max():.6f}, "
              f"t=9 mu {ratio[9].min():.6f}..{ratio[9].max():.6f}, Fx(9)={reaction[9, 0]:.6f}")


if __name__ == "__main__":
    docs = Path(__file__).resolve().parents[1] / "docs"
    check(docs / "p0-e05ar", docs / "p0-e05aq")


def check_pressure_start(folder, immediate):
    """E05BC. Recover the t=4 coefficient from each node, including clamping."""
    deck = (folder / "model.i").read_text()
    for item in ("register_objects_from = GmpContactApp", "type = GmpStepFriction",
                 "type = GmpStepContact", "pressure_snapshots = '4'", "sync_times = '4 8'"):
        assert deck.count(item) == 1, item
    history, fields, x, z = read(folder)
    reference, ref_fields, ox, oz = read(immediate)
    np.testing.assert_array_equal(x, ox)
    np.testing.assert_array_equal(z, oz)

    def close(actual, expected, tol=2e-6):
        np.testing.assert_allclose(actual, expected, atol=tol, rtol=0, equal_nan=False)

    fixed, roof = np.isclose(z, 0), z > 2
    assert fixed.sum() == roof.sum() == 8
    residual = np.stack([fields["resid_" + a] for a in "xyz"], axis=-1)
    balance = residual[:, fixed | roof].sum(axis=1)
    close(balance, 0)
    alpha = np.clip((history["time"][:, None] - 4) / 4, 0, 1)
    for side, gap, slip, sticking in [("A", .001, 5, 6), ("B", .003, 6, 5)]:
        columns = [f"Fixed{side}_reaction_{a}" for a in "xyz"]
        reaction = np.column_stack([history[c] for c in columns])
        ref = np.column_stack([reference[c] for c in columns])
        close(reaction, residual[:, fixed & (x < 2 if side == "A" else x > 2)].sum(axis=1))
        close(reaction[[0, 1, 2, 3, 4, 8, 9]], ref[[0, 1, 2, 3, 4, 8, 9]])
        close(reaction[[0, 9]], 0)
        nodes = np.isclose(z, 1 + gap)
        assert nodes.sum() == 4
        keys = ["gmp_mortar_1_" + suffix for suffix in ("n", "t1", "t2")]
        for k in keys:
            close(fields[k][:5, nodes], ref_fields[k][:5, nodes])
            close(fields[k][[0, 9]][:, nodes], 0)
        n, t1, t2 = [fields[k][:, nodes] for k in keys]
        assert np.all(n[1:9] > 0)
        ratio = np.hypot(t1, t2) / np.where(n > 1e-6, n, 1)
        table = np.interp(n, [0, 1000, 2000], [.1, .18, .3])
        limit = (1 - alpha) * table[4] + .08 * alpha
        limit[:4] = table[:4]
        assert np.all(ratio <= limit + 2e-7)
        close(ratio[[4, slip, 7, 8]], limit[[4, slip, 7, 8]], 2e-7)
        assert np.all(ratio[sticking] < limit[sticking] - .01)
        assert np.all(t2[4] * t2[7:9] < 0)
        moving = (1 - alpha) * table + .08 * alpha
        difference = np.max(abs(ratio[slip] - moving[slip]))
        assert difference > .003
        print(f"E05BC PASS {side} t={slip}, frozen {ratio[slip].min():.6f} to "
              f"{ratio[slip].max():.6f}, moving law error {difference:.6f}")
    print(f"E05BC PASS 10 frames, 8 nodes, maximum imbalance {abs(balance).max():.3g}")

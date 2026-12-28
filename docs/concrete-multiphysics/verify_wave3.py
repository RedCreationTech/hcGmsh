#!/usr/bin/env python3
"""Quantitative verifier for Wave 3 concrete fracture & meso-scale benchmarks (E5, E6)."""
import csv
import json
import math
from pathlib import Path

BASE = Path(__file__).resolve().parent


def read_csv(path: Path):
    with open(path, encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise ValueError(f"Empty CSV: {path}")
    return [{k.strip(): float(v) for k, v in r.items() if v not in ("", None)} for r in rows]


def req(cond, msg):
    if not cond:
        raise AssertionError(msg)


def verify_e5():
    d = BASE / "E5_quasibrittle_fracture_pf_czm"
    cases = {}

    # 1) Mode-I & Mode-II single-interface bilinear CZM checks
    for name, target_sig, target_G in [
        ("e5_czm_mode1_unit", 3.2e6, 100.0),
        ("e5_czm_mode2_unit", 6.0e6, 400.0),
    ]:
        rows = read_csv(d / f"{name}_out.csv")
        req(abs(rows[-1]["time"] - 1.0) < 1e-6, f"{name} did not reach t=1.0")
        peak = max(rows, key=lambda r: abs(r["avg_traction"]))
        peak_sig = abs(peak["avg_traction"])
        final_sig = abs(rows[-1]["avg_traction"])
        energy = 0.0
        for a, b in zip(rows, rows[1:]):
            energy += 0.5 * (a["avg_traction"] + b["avg_traction"]) * (b["top_disp"] - a["top_disp"])
        req(0.90 * target_sig <= peak_sig <= 1.15 * target_sig, f"{name} peak {peak_sig} out of range for {target_sig}")
        req(final_sig < 0.05 * peak_sig, f"{name} did not soften: final={final_sig}, peak={peak_sig}")
        req(0.85 * target_G <= energy <= 1.25 * target_G, f"{name} energy {energy} out of range for {target_G}")
        cases[name] = {
            "peak_traction_MPa": peak_sig / 1e6,
            "target_traction_MPa": target_sig / 1e6,
            "final_traction_Pa": rows[-1]["avg_traction"],
            "integrated_fracture_energy_N_m": energy,
            "target_fracture_energy_N_m": target_G,
        }

    # 2) PF-CZM Mode-I (l=8mm & l=12mm) and Mode-II SEN plates
    pf_peaks = {}
    for name, min_d, max_ratio, ell_mm in [
        ("e5_pf_mode1_sen_main", 0.78, 0.55, 8.0),
        ("e5_pf_mode2_sen_main", 0.75, 0.85, 8.0),
        ("e5_pf_czm_l12_main", 0.78, 0.55, 12.0),
    ]:
        rows = read_csv(d / f"{name}_out.csv")
        req(abs(rows[-1]["time"] - 1.0) < 1e-6, f"{name} did not reach t=1.0")
        peak_f = max(abs(r["react_force"]) for r in rows)
        final_f = abs(rows[-1]["react_force"])
        max_d = rows[-1]["max_d"]
        ratio = final_f / peak_f
        req(max_d > min_d, f"{name} max_d={max_d} <= {min_d}")
        req(ratio < max_ratio, f"{name} insufficient softening: final/peak={ratio:.3f} >= {max_ratio}")
        pf_peaks[name] = peak_f
        cases[name] = {
            "peak_force_kN": peak_f / 1e3,
            "final_force_kN": final_f / 1e3,
            "softening_ratio": ratio,
            "max_d": max_d,
            "length_scale_mm": ell_mm,
            "h_max_mm": 2.5,
            "h_lt_half_l": 2.5 < ell_mm / 2.0,
        }

    diff_pct = abs(pf_peaks["e5_pf_czm_l12_main"] - pf_peaks["e5_pf_mode1_sen_main"]) / pf_peaks["e5_pf_mode1_sen_main"] * 100.0
    req(diff_pct < 5.0, f"PF-CZM length-scale peak load diff too large: {diff_pct:.2f}%")

    out = {
        "case": "E5_quasibrittle_fracture_pf_czm",
        "passed": True,
        "cases": cases,
        "comparison": {
            "pf_czm_l8_vs_l12_peak_diff_pct": diff_pct,
        },
    }
    (d / "verification.json").write_text(json.dumps(out, indent=2) + "\n", encoding="utf-8")
    print(f"E5_quasibrittle_fracture_pf_czm: PASS (5/5 decks, l=8 vs 12mm peak diff={diff_pct:.2f}%)")
    return out


def verify_e6():
    d = BASE / "E6_mesoscale_aggregate_itz"
    cases = {}
    sn_pts = []

    for d_mm in (50, 100, 200):
        name = f"e6_meso_tension_{d_mm}mm_main"
        rows = read_csv(d / f"{name}_out.csv")
        req(abs(rows[-1]["time"] - 1.0) < 1e-6, f"{name} did not reach t=1.0")
        peak_f = max(abs(r["react_force"]) for r in rows)
        final_f = abs(rows[-1]["react_force"])
        max_d = rows[-1]["max_d"]
        avg_d_itz = rows[-1]["avg_d_itz"]
        sigma_n_mpa = peak_f / (d_mm * 1e-3) / 1e6
        req(max_d > 0.75, f"{name} max_d={max_d} <= 0.75")
        req(avg_d_itz > 0.02, f"{name} avg_d_itz={avg_d_itz} <= 0.02")
        sn_pts.append((d_mm, sigma_n_mpa))
        cases[name] = {
            "size_D_mm": d_mm,
            "peak_force_kN": peak_f / 1e3,
            "final_force_kN": final_f / 1e3,
            "nominal_strength_MPa": sigma_n_mpa,
            "max_d": max_d,
            "avg_d_itz": avg_d_itz,
            "avg_d_mortar": rows[-1]["avg_d_mortar"],
            "max_d_agg": rows[-1]["max_d_agg"],
        }

    # Strict monotonic Bažant size effect check
    s50, s100, s200 = sn_pts[0][1], sn_pts[1][1], sn_pts[2][1]
    req(s50 > s100 > s200, f"Size effect not monotonic: {s50:.3f}, {s100:.3f}, {s200:.3f}")

    # Linear regression on 1/sigma_N^2 = a + b*D => sigma_N = B*ft / sqrt(1 + D/D0)
    xs = [p[0] for p in sn_pts]
    ys = [1.0 / (p[1] ** 2) for p in sn_pts]
    mx, my = sum(xs) / 3.0, sum(ys) / 3.0
    slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)
    intercept = my - slope * mx
    b_ft = 1.0 / math.sqrt(intercept) if intercept > 0 else float("nan")
    d0_mm = intercept / slope if slope > 0 else float("nan")
    y_pred = [intercept + slope * x for x in xs]
    ss_res = sum((y - yp) ** 2 for y, yp in zip(ys, y_pred))
    ss_tot = sum((y - my) ** 2 for y in ys)
    r2 = 1.0 - ss_res / ss_tot if ss_tot > 0 else 1.0

    # SENB 3-point bending meso-concrete beam
    senb_rows = read_csv(d / "e6_meso_senb_main_out.csv")
    req(abs(senb_rows[-1]["time"] - 1.0) < 1e-6, "e6_meso_senb_main did not reach t=1.0")
    senb_peak = max(abs(r["react_force"]) for r in senb_rows)
    senb_final = abs(senb_rows[-1]["react_force"])
    senb_max_d = senb_rows[-1]["max_d"]
    senb_itz = senb_rows[-1]["avg_d_itz"]
    req(senb_max_d > 0.75, f"e6_meso_senb_main max_d={senb_max_d} <= 0.75")
    req(senb_final < 0.50 * senb_peak, f"e6_meso_senb_main insufficient softening: {senb_final} vs {senb_peak}")
    req(senb_itz > 0.01, f"e6_meso_senb_main avg_d_itz={senb_itz} <= 0.01")
    cases["e6_meso_senb_main"] = {
        "peak_force_kN": senb_peak / 1e3,
        "final_force_kN": senb_final / 1e3,
        "softening_ratio": senb_final / senb_peak,
        "max_d": senb_max_d,
        "avg_d_itz": senb_itz,
    }

    out = {
        "case": "E6_mesoscale_aggregate_itz",
        "passed": True,
        "cases": cases,
        "comparison": {
            "bazant_size_effect": {
                "sizes_mm": [50, 100, 200],
                "nominal_strengths_MPa": [s50, s100, s200],
                "strength_drop_50_to_200_pct": (1.0 - s200 / s50) * 100.0,
                "B_ft_MPa": b_ft,
                "D0_mm": d0_mm,
                "R2": r2,
            }
        },
    }
    (d / "verification.json").write_text(json.dumps(out, indent=2) + "\n", encoding="utf-8")
    print(f"E6_mesoscale_aggregate_itz: PASS (4/4 decks, sigma_N=[{s50:.2f}, {s100:.2f}, {s200:.2f}] MPa, R2={r2:.4f})")
    return out


def main():
    verify_e5()
    verify_e6()


if __name__ == "__main__":
    main()

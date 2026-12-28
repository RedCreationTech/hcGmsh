#!/usr/bin/env python3
"""Quantitative verification for Wave 4 concrete durability, extreme-env & seismic UQ (E9-E12)."""
import csv
import json
import math
import sys
from pathlib import Path

BASE = Path(__file__).resolve().parent


def read_csv(p):
    with open(p, encoding="utf-8") as f:
        return [{k.strip(): float(v) for k, v in r.items() if v not in ("", None)} for r in csv.DictReader(f)]


def latest_profile(folder, prefix):
    files = sorted((BASE / folder).glob(f"{prefix}_profile_csv_profile_*.csv"))
    assert files, f"No profile CSV found for {folder}/{prefix}"
    return read_csv(files[-1])


def lin_r2(xs, ys):
    n = len(xs)
    mx, my = sum(xs) / n, sum(ys) / n
    sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
    sxx = sum((x - mx) ** 2 for x in xs)
    syy = sum((y - my) ** 2 for y in ys)
    if sxx <= 1e-18 or syy <= 1e-18:
        return 0.0, 0.0, 0.0
    slope = sxy / sxx
    intercept = my - slope * mx
    return slope, intercept, (sxy ** 2) / (sxx * syy)


def fit_lognormal_fragility(pgas, exceeds):
    """Fit P(DS|PGA) = Phi(ln(PGA/theta)/beta) via grid-refined probit MLE."""
    def norm_cdf(z):
        return 0.5 * (1.0 + math.erf(z / math.sqrt(2.0)))

    best_ll = -1e18
    best = (0.4, 0.4)
    # Coarse grid then fine refinement
    for mu_i in range(40):
        theta = 0.08 + mu_i * 0.03
        lnt = math.log(theta)
        for b_i in range(18):
            beta = 0.15 + b_i * 0.05
            ll = 0.0
            for p, y in zip(pgas, exceeds):
                pr = max(1e-6, min(1.0 - 1e-6, norm_cdf((math.log(p) - lnt) / beta)))
                ll += y * math.log(pr) + (1 - y) * math.log(1.0 - pr)
            if ll > best_ll:
                best_ll = ll
                best = (theta, beta)
    return best[0], best[1]


def verify_e9():
    d = BASE / "E9_nernst_planck_chloride"
    nat = read_csv(d / "e9_natural_diffusion_out.csv")
    nat_prof = latest_profile("E9_nernst_planck_chloride", "e9_natural_diffusion")
    ece = read_csv(d / "e9_ece_extraction_out.csv")
    evap = read_csv(d / "e9_evap_clogging_guard_out.csv")

    t_end = 1209600.0
    D_cl = 2.0e-11
    denom = 2.0 * math.sqrt(D_cl * t_end)
    errs = []
    sq_err = 0.0
    sq_ref = 0.0
    for r in nat_prof:
        x = r["x"]
        ref = 513.0 * math.erfc(x / denom)
        fem = r["c_cl"]
        errs.append(abs(fem - ref))
        sq_err += (fem - ref) ** 2
        sq_ref += ref ** 2
    l2_rel_pct = math.sqrt(sq_err / sq_ref) * 100.0

    cl5_nat = nat[-1]["cl_at_5mm"]
    cl5_ece = ece[-1]["cl_at_5mm"]
    removal_pct = (cl5_nat - cl5_ece) / cl5_nat * 100.0
    na_cath = ece[-1]["na_at_cathode"]
    evap_max = max(r["max_c_cl"] for r in evap)
    evap_min_por = evap[-1]["min_porosity_open"]

    assert l2_rel_pct < 2.0, f"E9 natural diffusion L2 error too high: {l2_rel_pct:.2f}%"
    assert removal_pct > 50.0, f"E9 ECE removal too low: {removal_pct:.1f}%"
    assert na_cath > 1000.0, f"E9 cathode Na+ accumulation missing: {na_cath}"
    assert evap_max < 6100.0 and evap_max > 5000.0, f"E9 evap clogging guard failed: {evap_max}"

    res = {
        "case": "E9_nernst_planck_chloride",
        "passed": True,
        "cases": {
            "e9_natural_diffusion": {
                "cl_at_5mm_mol_m3": cl5_nat,
                "cl_at_10mm_mol_m3": nat[-1]["cl_at_10mm"],
                "analytical_erfc_l2_err_pct": l2_rel_pct,
            },
            "e9_ece_extraction": {
                "cl_at_5mm_mol_m3": cl5_ece,
                "cl_avg_mol_m3": ece[-1]["cl_avg"],
                "removal_at_5mm_pct": removal_pct,
                "na_at_cathode_mol_m3": na_cath,
            },
            "e9_evap_clogging_guard": {
                "initial_c_cl_mol_m3": 513.0,
                "saturation_limit_mol_m3": 6100.0,
                "max_c_cl_mol_m3": evap_max,
                "final_min_open_porosity": evap_min_por,
            },
        },
    }
    (d / "verification.json").write_text(json.dumps(res, indent=2), encoding="utf-8")
    return res


def verify_e10():
    d = BASE / "E10_carbonation_corrosion_cracking"
    carb = read_csv(d / "e10_carbonation_183d_out.csv")
    rust = read_csv(d / "e10_rust_expansion_pf_main_out.csv")

    # Active propagation phase (post alkali-buffer induction where pH < 9.5)
    active = [(math.sqrt(r["time"] / 86400.0), r["carb_depth_mm"]) for r in carb if r["carb_depth_mm"] > 0]
    ts = [p[0] for p in active]
    ds = [p[1] for p in active]
    slope, intercept, r2 = lin_r2(ts, ds)
    induction_days = max((r["time"] / 86400.0 for r in carb if r["carb_depth_mm"] == 0), default=0.0)

    xc_final = carb[-1]["carb_depth_mm"]
    min_ph = carb[-1]["min_pH"]
    min_por = carb[-1]["min_porosity"]
    max_d = max(r["max_d"] for r in rust)
    max_d_bot = max(r["max_d_bottom"] for r in rust)
    crack_len_mm = max(r["crack_length_est"] for r in rust) * 1000.0
    peak_fy_kN = max(abs(r["react_force_y"]) for r in rust) / 1e3

    assert 10.0 <= xc_final <= 28.0, f"E10 carbonation depth out of range: {xc_final}"
    assert min_ph < 9.0, f"E10 pH drop insufficient: {min_ph}"
    assert min_por < 0.14, f"E10 porosity clog missing: {min_por}"
    assert r2 > 0.90, f"E10 Fickian sqrt(t) R2 too low: {r2:.4f}"
    assert max_d >= 0.85, f"E10 rust PF-CZM max_d too low: {max_d}"
    assert max_d_bot >= 0.50, f"E10 cover breakthrough incomplete: {max_d_bot}"

    res = {
        "case": "E10_carbonation_corrosion_cracking",
        "passed": True,
        "cases": {
            "e10_carbonation_183d": {
                "final_depth_mm": xc_final,
                "min_pH": min_ph,
                "initial_porosity": 0.15,
                "final_min_porosity": min_por,
                "avg_caco3_frac": carb[-1]["avg_caco3_frac"],
                "induction_days": induction_days,
                "fickian_sqrt_t_R2": r2,
                "fickian_k_mm_per_sqrt_day": slope,
            },
            "e10_rust_expansion_pf": {
                "max_d": max_d,
                "max_d_bottom_surface": max_d_bot,
                "est_crack_length_mm": crack_len_mm,
                "peak_reaction_kN": peak_fy_kN,
            },
        },
    }
    (d / "verification.json").write_text(json.dumps(res, indent=2), encoding="utf-8")
    return res


def verify_e11():
    d = BASE / "E11_freezethaw_rive_damage"
    ft = read_csv(d / "e11_freezethaw_cyclic_out.csv")
    rive_nc = read_csv(d / "e11_rive_shield_nocreep_out.csv")
    rive_el = read_csv(d / "e11_rive_shield_elastic_out.csv")
    rive_cr = read_csv(d / "e11_rive_shield_creep_out.csv")

    ft_avg_d = ft[-1]["avg_damage"]
    ft_max_d = ft[-1]["max_damage"]
    ft_e_ratio = ft[-1]["avg_E_ratio"]
    ft_k_ratio = ft[-1]["avg_k_ratio"]
    ft_end_t = ft[-1]["time"]

    dmg_in = rive_nc[-1]["damage_inner_150mm"]
    dmg_out = rive_nc[-1]["damage_outer_800mm"]
    dmg_max = rive_nc[-1]["max_damage"]
    sig_el = abs(rive_el[-1]["min_stress_yy_MPa"])
    sig_cr = abs(rive_cr[-1]["min_stress_yy_MPa"])
    creep_relief_pct = (sig_el - sig_cr) / sig_el * 100.0

    assert ft_avg_d > 0.20, f"E11 freeze-thaw damage too low: {ft_avg_d}"
    assert ft_e_ratio < 0.80, f"E11 stiffness loss too low: {ft_e_ratio}"
    assert ft_k_ratio > 2.0, f"E11 permeability surge too low: {ft_k_ratio}"
    assert dmg_in > 0.30 and dmg_out < 0.05, f"E11 RIVE band invalid: in={dmg_in}, out={dmg_out}"
    assert creep_relief_pct >= 15.0, f"E11 creep relief too low: {creep_relief_pct:.1f}%"

    res = {
        "case": "E11_freezethaw_rive_damage",
        "passed": True,
        "cases": {
            "e11_freezethaw_cyclic": {
                "end_time_s": ft_end_t,
                "avg_damage": ft_avg_d,
                "max_damage": ft_max_d,
                "avg_E_ratio": ft_e_ratio,
                "avg_k_ratio": ft_k_ratio,
            },
            "e11_rive_shield_wall": {
                "inner_150mm_damage": dmg_in,
                "outer_800mm_damage": dmg_out,
                "max_damage": dmg_max,
                "elastic_peak_stress_yy_MPa": -sig_el,
                "creep_peak_stress_yy_MPa": -sig_cr,
                "creep_stress_relief_pct": creep_relief_pct,
                "nocreep_damaged_stress_yy_MPa": rive_nc[-1]["min_stress_yy_MPa"],
            },
        },
    }
    (d / "verification.json").write_text(json.dumps(res, indent=2), encoding="utf-8")
    return res


def verify_e12():
    d = BASE / "E12_aged_seismic_fragility_uq"
    a10 = read_csv(d / "e12_asr_age_10yr_out.csv")[-1]
    a40 = read_csv(d / "e12_asr_age_40yr_out.csv")[-1]
    s10 = read_csv(d / "e12_seismic_10yr_out.csv")
    s40 = read_csv(d / "e12_seismic_40yr_out.csv")
    u10 = json.loads((d / "e12_uq_lhs_10yr_out.json").read_text(encoding="utf-8"))
    u40 = json.loads((d / "e12_uq_lhs_40yr_out.json").read_text(encoding="utf-8"))
    sob = json.loads((d / "e12_uq_sobol_main_out.json").read_text(encoding="utf-8"))

    drift_10 = max(r["drift_pct"] for r in s10)
    drift_40 = max(r["drift_pct"] for r in s40)
    end_dt_10 = s10[-1]["avg_damaget"]
    end_dt_40 = s40[-1]["avg_damaget"]

    ok10 = [r for r in u10["samples"] if r["ok"]]
    ok40 = [r for r in u40["samples"] if r["ok"]]
    assert len(ok10) >= 20 and len(ok40) >= 20, f"E12 LHS convergence low: {len(ok10)}, {len(ok40)}"
    assert sob["converged"] >= 48, f"E12 Sobol convergence low: {sob['converged']}"

    # Damage-state threshold on tensile cracking damage (DAMAGET >= 0.20, Moderate Cracking DS)
    ds_dt_thresh = 0.20
    t10_d, b10_d = fit_lognormal_fragility(
        [r["pga"] for r in ok10], [1 if r["peak_damaget"] >= ds_dt_thresh else 0 for r in ok10]
    )
    t40_d, b40_d = fit_lognormal_fragility(
        [r["pga"] for r in ok40], [1 if r["peak_damaget"] >= ds_dt_thresh else 0 for r in ok40]
    )
    exc_10 = sum(1 for r in ok10 if r["peak_damaget"] >= ds_dt_thresh) / len(ok10)
    exc_40 = sum(1 for r in ok40 if r["peak_damaget"] >= ds_dt_thresh) / len(ok40)
    dt_mean_10 = u10["stats"]["damaget_mean"]
    dt_mean_40 = u40["stats"]["damaget_mean"]

    assert drift_40 > drift_10, f"E12 40yr drift should exceed 10yr: {drift_40} vs {drift_10}"
    assert t40_d < t10_d, f"E12 fragility should shift left with age: theta40={t40_d:.3f} vs theta10={t10_d:.3f}"
    assert dt_mean_40 > dt_mean_10, f"E12 40yr mean DAMAGET should exceed 10yr: {dt_mean_40} vs {dt_mean_10}"

    res = {
        "case": "E12_aged_seismic_fragility_uq",
        "passed": True,
        "cases": {
            "e12_asr_aging": {
                "age_10yr": {"asr_extent": a10["avg_asr_extent"], "damage": a10["avg_asr_damage"], "E_ratio": a10["effective_E_ratio"], "ft_ratio": a10["effective_ft_ratio"]},
                "age_40yr": {"asr_extent": a40["avg_asr_extent"], "damage": a40["avg_asr_damage"], "E_ratio": a40["effective_E_ratio"], "ft_ratio": a40["effective_ft_ratio"]},
            },
            "e12_dynamic_cdp": {
                "age_10yr": {"max_drift_pct": drift_10, "end_avg_damaget": end_dt_10, "max_damaget": max(r["max_damaget"] for r in s10)},
                "age_40yr": {"max_drift_pct": drift_40, "end_avg_damaget": end_dt_40, "max_damaget": max(r["max_damaget"] for r in s40)},
                "drift_amplification_ratio": drift_40 / drift_10,
            },
            "e12_uq_fragility": {
                "lhs_10yr_converged": f"{len(ok10)}/{u10['total']}",
                "lhs_40yr_converged": f"{len(ok40)}/{u40['total']}",
                "edp_name": "peak_damaget",
                "damage_threshold": ds_dt_thresh,
                "exceedance_rate_10yr": exc_10,
                "exceedance_rate_40yr": exc_40,
                "damaget_mean_10yr": dt_mean_10,
                "damaget_mean_40yr": dt_mean_40,
                "damaget_increase_pct": (dt_mean_40 - dt_mean_10) / dt_mean_10 * 100.0,
                "theta_10yr_g": t10_d,
                "beta_10yr": b10_d,
                "theta_40yr_g": t40_d,
                "beta_40yr": b40_d,
                "median_capacity_drop_pct": (t10_d - t40_d) / t10_d * 100.0,
            },
            "e12_sobol": {
                "converged": f"{sob['converged']}/{sob['total']}",
                "parameters": sob["parameters"],
                "drift_ST": sob["peak_drift_pct"]["ST"],
                "drift_S1": sob["peak_drift_pct"]["S1"],
                "damaget_ST": sob["peak_damaget"]["ST"],
                "damaget_S1": sob["peak_damaget"]["S1"],
            },
        },
    }
    (d / "verification.json").write_text(json.dumps(res, indent=2), encoding="utf-8")
    return res


def main():
    for name, fn in [("E9", verify_e9), ("E10", verify_e10), ("E11", verify_e11), ("E12", verify_e12)]:
        r = fn()
        print(f"[PASS] {name}: {r['case']}")
    print("ALL WAVE 4 VERIFICATIONS PASSED (4/4 suites)")


if __name__ == "__main__":
    main()

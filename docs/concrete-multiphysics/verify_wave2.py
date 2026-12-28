#!/usr/bin/env python3
"""Quantitative verifier for Wave 2 concrete multiphysics benchmarks (E2, E3, E8)."""
import csv
import json
import math
import sys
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


def verify_e2():
    d = BASE / "E2_maqbeth_thermal_moisture"
    decks = [
        "e2_maqbeth_kodur_mensi",
        "e2_maqbeth_asce_mensi",
        "e2_maqbeth_eurocode_mensi",
        "e2_maqbeth_kodur_xi",
        "e2_maqbeth_kodur_bazant",
    ]
    cases = {}
    for name in decks:
        rows = read_csv(d / f"{name}_out.csv")
        last = rows[-1]
        req(abs(last["time"] - 900000.0) < 1.0, f"{name} did not reach 900000 s")
        req(last["T_inner"] > 195.0, f"{name} inner T too low: {last['T_inner']}")
        req(last["T_avg"] > 60.0 and last["T_avg"] < 190.0, f"{name} T_avg out of range")
        req(0.2 < last["rh_avg"] < 0.96, f"{name} rh_avg did not dry: {last['rh_avg']}")
        cases[name] = {
            "T_inner_C": last["T_inner"],
            "T_outer_C": last["T_outer"],
            "T_avg_C": last["T_avg"],
            "rh_avg": last["rh_avg"],
            "k_avg_W_mK": last["k_avg"],
        }
    # Thermal models must produce distinct thermal conductivities & temperatures
    k_spread = max(c["k_avg_W_mK"] for c in cases.values()) - min(c["k_avg_W_mK"] for c in cases.values())
    rh_spread = max(c["rh_avg"] for c in cases.values()) - min(c["rh_avg"] for c in cases.values())
    req(k_spread > 0.05, f"Expected thermal model k spread > 0.05, got {k_spread}")
    req(rh_spread > 0.01, f"Expected moisture model RH spread > 0.01, got {rh_spread}")
    out = {
        "case": "E2_maqbeth_thermal_moisture",
        "passed": True,
        "cases": cases,
        "comparison": {
            "k_avg_spread_W_mK": k_spread,
            "rh_avg_spread": rh_spread,
            "bazant_min_T_guardrail_C": 25.0,
        },
    }
    (d / "verification.json").write_text(json.dumps(out, indent=2) + "\n", encoding="utf-8")
    print("E2_maqbeth_thermal_moisture: PASS (5/5 decks)")
    return out


def verify_e3():
    d = BASE / "E3_restrained_ring_shrinkage_creep"
    # 1) Shrinkage unit check: h=1.0 -> 0.5 -> 0.8 with coeff=-6e-4 -> eps_min = -3e-4 at t=10
    s_rows = read_csv(d / "e3_shrinkage_unit_out.csv")
    min_eps = min(r["strain_xx"] for r in s_rows)
    req(abs(min_eps - (-3.0e-4)) < 1e-6, f"Shrinkage unit min strain mismatch: {min_eps}")

    # 2) Analytical drying logcreep check
    c_rows = read_csv(d / "e3_logcreep_unit_out.csv")
    max_rel_err = 0.0
    for r in c_rows:
        t = r["time"]
        if t <= 0:
            continue
        ana = 0.001 * (1.0 + 1.02 * (1.0 - math.exp(-t)) + 0.01 * (101.0 * math.log(1.0 + t)) + 0.025 * t)
        rel = abs(r["strain_xx"] - ana) / abs(ana)
        max_rel_err = max(max_rel_err, rel)
    req(max_rel_err < 0.05, f"Logcreep analytical error too large: {max_rel_err}")

    # 3) Restrained ring elastic vs creep relaxation
    el_rows = read_csv(d / "e3_ring_elastic_shrinkage_out.csv")
    cr_rows = read_csv(d / "e3_ring_creep_shrinkage_out.csv")
    el_max_hoop = max(r["conc_max_hoop_stress"] for r in el_rows)
    cr_max_hoop = max(r["conc_max_hoop_stress"] for r in cr_rows)
    el_final_hoop = el_rows[-1]["conc_max_hoop_stress"]
    cr_final_hoop = cr_rows[-1]["conc_max_hoop_stress"]
    relax_pct = (1.0 - cr_final_hoop / el_final_hoop) * 100.0
    req(el_final_hoop > 2.0e6, f"Elastic restrained ring hoop stress too low: {el_final_hoop}")
    req(cr_final_hoop < el_final_hoop * 0.85, f"Creep did not relax hoop stress enough: {cr_final_hoop} vs {el_final_hoop}")
    req(el_rows[-1]["steel_inner_hoop_strain"] < 0.0, "Inner steel ring must be in compression")

    out = {
        "case": "E3_restrained_ring_shrinkage_creep",
        "passed": True,
        "cases": {
            "e3_shrinkage_unit": {"min_strain_xx": min_eps, "reference_min_strain": -3.0e-4},
            "e3_logcreep_unit": {"final_strain_xx": c_rows[-1]["strain_xx"], "max_analytical_rel_err": max_rel_err},
            "e3_ring_elastic_shrinkage": {
                "peak_conc_hoop_stress_Pa": el_max_hoop,
                "final_conc_hoop_stress_Pa": el_final_hoop,
                "steel_inner_hoop_strain": el_rows[-1]["steel_inner_hoop_strain"],
            },
            "e3_ring_creep_shrinkage": {
                "peak_conc_hoop_stress_Pa": cr_max_hoop,
                "final_conc_hoop_stress_Pa": cr_final_hoop,
                "steel_inner_hoop_strain": cr_rows[-1]["steel_inner_hoop_strain"],
            },
        },
        "comparison": {
            "creep_stress_relaxation_pct": relax_pct,
            "hoop_stress_reduction_Pa": el_final_hoop - cr_final_hoop,
        },
    }
    (d / "verification.json").write_text(json.dumps(out, indent=2) + "\n", encoding="utf-8")
    print(f"E3_restrained_ring_shrinkage_creep: PASS (4/4 decks, relaxation={relax_pct:.1f}%)")
    return out


def verify_e8():
    d = BASE / "E8_rebar_bondslip_restraint"
    r0 = read_csv(d / "e8_rebar_pullout_0deg_out.csv")
    r45 = read_csv(d / "e8_rebar_pullout_45deg_out.csv")
    max_0_stress = max(abs(r["axial_stress"]) for r in r0)
    max_45_stress = max(abs(r["axial_stress"]) for r in r45)
    max_45_asym = max(abs(r["node_slipx"] - r["node_slipy"]) for r in r45)
    req(max_0_stress > 1e6 and abs(max_0_stress - max_45_stress) / max_0_stress < 1e-3,
        f"0deg vs 45deg rebar axial stress mismatch: {max_0_stress} vs {max_45_stress}")
    req(max_45_asym < 1e-10, f"45deg slip asymmetry too large: {max_45_asym}")

    plain = read_csv(d / "e8_plain_asr_beam_out.csv")
    reinf = read_csv(d / "e8_reinforced_asr_beam_out.csv")
    p_eps = plain[-1]["conc_strain_xx"]
    r_eps = reinf[-1]["conc_strain_xx"]
    rebar_sig = reinf[-1]["rebar_axial_stress"]
    conc_comp = reinf[-1]["conc_stress_xx"]
    suppression_pct = (1.0 - r_eps / p_eps) * 100.0
    req(p_eps > 5e-4, f"Plain ASR axial strain too low: {p_eps}")
    req(r_eps < p_eps * 0.95, f"Rebar did not restrain ASR strain enough: {r_eps} vs {p_eps}")
    req(rebar_sig > 20e6, f"Rebar axial tension too low: {rebar_sig}")
    req(conc_comp < -1e5, f"Reinforced concrete axial compression expected, got {conc_comp}")

    out = {
        "case": "E8_rebar_bondslip_restraint",
        "passed": True,
        "cases": {
            "e8_rebar_pullout_0deg": {"peak_rebar_stress_Pa": max_0_stress, "max_plastic_slip_m": max(abs(r["node_plastic_slipx"]) for r in r0)},
            "e8_rebar_pullout_45deg": {"peak_rebar_stress_Pa": max_45_stress, "max_xy_slip_asymmetry_m": max_45_asym},
            "e8_plain_asr_beam": {"final_conc_strain_xx": p_eps, "final_asr_extent": plain[-1]["asr_extent"]},
            "e8_reinforced_asr_beam": {
                "final_conc_strain_xx": r_eps,
                "final_conc_stress_xx_Pa": conc_comp,
                "final_rebar_stress_Pa": rebar_sig,
                "final_asr_extent": reinf[-1]["asr_extent"],
            },
        },
        "comparison": {
            "rebar_asr_strain_suppression_pct": suppression_pct,
            "rotational_invariance_rel_err": abs(max_0_stress - max_45_stress) / max_0_stress,
        },
    }
    (d / "verification.json").write_text(json.dumps(out, indent=2) + "\n", encoding="utf-8")
    print(f"E8_rebar_bondslip_restraint: PASS (4/4 decks, ASR suppression={suppression_pct:.1f}%)")
    return out


def main():
    verify_e2()
    verify_e3()
    verify_e8()


if __name__ == "__main__":
    main()

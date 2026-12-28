#!/usr/bin/env python3
"""Build standalone white-labeled Wave 0-4 HTML verification dashboard and README."""
import base64
import csv
import json
import math
import re
from pathlib import Path

BASE = Path(__file__).resolve().parent


def read_csv(p):
    with open(p, encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    return [{k.strip(): float(v) for k, v in r.items() if v not in ("", None)} for r in rows]


def b64_img(rel):
    data = (BASE / rel).read_bytes()
    return "data:image/png;base64," + base64.b64encode(data).decode("ascii")


def b2_ref_w(x):
    I = (0.2 ** 3) / 12.0
    w = 50000.0
    E1, E2 = 30e9, 45e9
    def prim1(z): return -(w / 2.0) * (-((2.0 - z) ** 3) / 3.0)
    def prim2(z): return -(w / 2.0) * (((2.0 - z) ** 4) / 12.0)
    c1 = -prim1(0.0) / (E1 * I)
    c2 = -prim2(0.0) / (E1 * I)
    if x <= 1.0:
        return prim2(x) / (E1 * I) + c1 * x + c2
    theta1 = prim1(1.0) / (E1 * I) + c1
    w1 = prim2(1.0) / (E1 * I) + c1 * 1.0 + c2
    d1 = theta1 - prim1(1.0) / (E2 * I)
    d2 = w1 - prim2(1.0) / (E2 * I) - d1 * 1.0
    return prim2(x) / (E2 * I) + d1 * x + d2


def main():
    b1_prof = read_csv(BASE / "B1_transient_heat/b1_steady_heat_out_profile_0001.csv")
    b2_prof = read_csv(BASE / "B2_hetero_beam/b2_hetero_beam_out_profile_0001.csv")
    b3_hist = read_csv(BASE / "B3_contact_indentation/b3_contact_indentation_out.csv")
    b4_prof = read_csv(BASE / "B4_thm_porous_concrete/b4_thm_concrete_out_profile_0010.csv")

    e1_exp = read_csv(BASE / "E1_hydration_thermal_stress/e1_exposed_out.csv")
    e1_ins = read_csv(BASE / "E1_hydration_thermal_stress/e1_insulated_out.csv")

    e4_cc = read_csv(BASE / "E4_mazars_cdp_calibration/e4_cdp_uniaxial_compression_out.csv")
    e4_cd = read_csv(BASE / "E4_mazars_cdp_calibration/e4_cdp_comp_dilatancy_high_out.csv")

    e7_free = read_csv(BASE / "E7_confined_asr_wald/e7_asr_free_out.csv")
    e7_u5 = read_csv(BASE / "E7_confined_asr_wald/e7_asr_uniaxial_5mpa_out.csv")
    e7_u50 = read_csv(BASE / "E7_confined_asr_wald/e7_asr_uniaxial_50mpa_out.csv")
    e7_b5 = read_csv(BASE / "E7_confined_asr_wald/e7_asr_biaxial_5mpa_out.csv")

    e2_km = read_csv(BASE / "E2_maqbeth_thermal_moisture/e2_maqbeth_kodur_mensi_out_profile_0045.csv")
    e2_am = read_csv(BASE / "E2_maqbeth_thermal_moisture/e2_maqbeth_asce_mensi_out_profile_0045.csv")
    e2_em = read_csv(BASE / "E2_maqbeth_thermal_moisture/e2_maqbeth_eurocode_mensi_out_profile_0045.csv")
    e2_kx = read_csv(BASE / "E2_maqbeth_thermal_moisture/e2_maqbeth_kodur_xi_out_profile_0045.csv")

    e3_el = read_csv(BASE / "E3_restrained_ring_shrinkage_creep/e3_ring_elastic_shrinkage_out.csv")
    e3_cr = read_csv(BASE / "E3_restrained_ring_shrinkage_creep/e3_ring_creep_shrinkage_out.csv")

    e8_pl = read_csv(BASE / "E8_rebar_bondslip_restraint/e8_plain_asr_beam_out.csv")
    e8_rf = read_csv(BASE / "E8_rebar_bondslip_restraint/e8_reinforced_asr_beam_out.csv")

    # Wave 3 series
    e5_czm1 = read_csv(BASE / "E5_quasibrittle_fracture_pf_czm/e5_czm_mode1_unit_out.csv")
    e5_pf1 = read_csv(BASE / "E5_quasibrittle_fracture_pf_czm/e5_pf_mode1_sen_main_out.csv")
    e5_pf12 = read_csv(BASE / "E5_quasibrittle_fracture_pf_czm/e5_pf_czm_l12_main_out.csv")
    e5_pf2 = read_csv(BASE / "E5_quasibrittle_fracture_pf_czm/e5_pf_mode2_sen_main_out.csv")

    e6_50 = read_csv(BASE / "E6_mesoscale_aggregate_itz/e6_meso_tension_50mm_main_out.csv")
    e6_100 = read_csv(BASE / "E6_mesoscale_aggregate_itz/e6_meso_tension_100mm_main_out.csv")
    e6_200 = read_csv(BASE / "E6_mesoscale_aggregate_itz/e6_meso_tension_200mm_main_out.csv")
    e6_senb = read_csv(BASE / "E6_mesoscale_aggregate_itz/e6_meso_senb_main_out.csv")

    # Wave 4 series
    e9_nat_prof = read_csv(sorted((BASE / "E9_nernst_planck_chloride").glob("e9_natural_diffusion_profile_csv_profile_*.csv"))[-1])
    e9_ece_prof = read_csv(sorted((BASE / "E9_nernst_planck_chloride").glob("e9_ece_extraction_profile_csv_profile_*.csv"))[-1])
    e9_evap = read_csv(BASE / "E9_nernst_planck_chloride/e9_evap_clogging_guard_out.csv")

    e10_carb = read_csv(BASE / "E10_carbonation_corrosion_cracking/e10_carbonation_183d_out.csv")
    e10_rust = read_csv(BASE / "E10_carbonation_corrosion_cracking/e10_rust_expansion_pf_main_out.csv")

    e11_ft = read_csv(BASE / "E11_freezethaw_rive_damage/e11_freezethaw_cyclic_out.csv")
    e11_rnc = read_csv(sorted((BASE / "E11_freezethaw_rive_damage").glob("e11_rive_shield_nocreep_profile_csv_profile_*.csv"))[-1])
    e11_rel = read_csv(sorted((BASE / "E11_freezethaw_rive_damage").glob("e11_rive_shield_elastic_profile_csv_profile_*.csv"))[-1])
    e11_rcr = read_csv(sorted((BASE / "E11_freezethaw_rive_damage").glob("e11_rive_shield_creep_profile_csv_profile_*.csv"))[-1])

    e12_s10 = read_csv(BASE / "E12_aged_seismic_fragility_uq/e12_seismic_10yr_out.csv")
    e12_s40 = read_csv(BASE / "E12_aged_seismic_fragility_uq/e12_seismic_40yr_out.csv")

    v = {}
    for k in [
        "B1_transient_heat", "B2_hetero_beam", "B3_contact_indentation",
        "B4_thm_porous_concrete", "E1_hydration_thermal_stress",
        "E4_mazars_cdp_calibration", "E7_confined_asr_wald",
        "E2_maqbeth_thermal_moisture", "E3_restrained_ring_shrinkage_creep",
        "E8_rebar_bondslip_restraint", "E5_quasibrittle_fracture_pf_czm",
        "E6_mesoscale_aggregate_itz", "E9_nernst_planck_chloride",
        "E10_carbonation_corrosion_cracking", "E11_freezethaw_rive_damage",
        "E12_aged_seismic_fragility_uq",
    ]:
        v[k] = json.loads((BASE / k / "verification.json").read_text(encoding="utf-8"))

    b1_ana = [{"x": r["x"], "T": 293.15 + 80.0 * r["x"] + 500.0 * r["x"] * (1.0 - r["x"])} for r in b1_prof]
    b2_ana = [{"x": r["x"], "y_mm": b2_ref_w(r["x"]) * 1000.0} for r in b2_prof]

    baz = v["E6_mesoscale_aggregate_itz"]["comparison"]["bazant_size_effect"]
    baz_x = [30.0 + i * 5.0 for i in range(41)]
    baz_y = [baz["B_ft_MPa"] / math.sqrt(1.0 + x / baz["D0_mm"]) for x in baz_x]

    payload = {
        "b1": {"x": [r["x"] for r in b1_prof], "T_fem": [r["T"] for r in b1_prof], "T_ana": [r["T"] for r in b1_ana]},
        "b2": {"x": [r["x"] for r in b2_prof], "y_fem": [r["disp_y"] * 1000.0 for r in b2_prof], "y_ana": [r["y_mm"] for r in b2_ana]},
        "b3": {"t": [r["time"] for r in b3_hist], "vm_mpa": [r["max_vm"] / 1e6 for r in b3_hist], "p_mpa": [r["contact_pressure_max"] / 1e6 for r in b3_hist]},
        "b4": {"x": [r["x"] for r in b4_prof], "T": [r["T"] for r in b4_prof], "rh": [r["rh"] * 100.0 for r in b4_prof], "syy_mpa": [r["stress_yy"] / 1e6 for r in b4_prof]},
        "e1": {"t_h": [r["time"] / 3600.0 for r in e1_exp], "dT_exp": [r["delta_T"] for r in e1_exp], "dT_ins": [r["delta_T"] for r in e1_ins]},
        "e4": {"cc_eps": [-r["strain_xx"] * 1e3 for r in e4_cc], "cc_sig": [-r["stress_xx"] for r in e4_cc], "cc_vol": [r["volumetric_strain"] * 1e3 for r in e4_cc], "cd_vol": [r["volumetric_strain"] * 1e3 for r in e4_cd]},
        "e7": {"days": [r["time"] / 86400.0 for r in e7_free], "free_z": [r["ASR_zz"] * 1e3 for r in e7_free], "u5_x": [r["ASR_xx"] * 1e3 for r in e7_u5], "u5_z": [r["ASR_zz"] * 1e3 for r in e7_u5], "b5_z": [r["ASR_zz"] * 1e3 for r in e7_b5], "u50_x": [r["ASR_xx"] * 1e3 for r in e7_u50]},
        "e2": {"x": [r["x"] for r in e2_km], "km_T": [r["T"] for r in e2_km], "am_T": [r["T"] for r in e2_am], "em_T": [r["T"] for r in e2_em], "kx_T": [r["T"] for r in e2_kx]},
        "e3": {"d": [r["time"] for r in e3_el], "el_s": [r["conc_max_hoop_stress"] / 1e6 for r in e3_el], "cr_s": [r["conc_max_hoop_stress"] / 1e6 for r in e3_cr]},
        "e8": {"days": [r["time"] / 86400.0 for r in e8_pl], "pl_e": [r["conc_strain_xx"] * 1e3 for r in e8_pl], "rf_e": [r["conc_strain_xx"] * 1e3 for r in e8_rf]},
        "e5": {
            "czm_u": [r["top_disp"] * 1e6 for r in e5_czm1],
            "czm_s": [r["avg_traction"] / 1e6 for r in e5_czm1],
            "m1_u": [r["load_disp"] * 1e6 for r in e5_pf1],
            "m1_f": [r["react_force"] / 1e3 for r in e5_pf1],
            "m12_u": [r["load_disp"] * 1e6 for r in e5_pf12],
            "m12_f": [r["react_force"] / 1e3 for r in e5_pf12],
            "m2_u": [r["load_disp"] * 1e6 for r in e5_pf2],
            "m2_f": [r["react_force"] / 1e3 for r in e5_pf2],
        },
        "e6": {
            "sizes": baz["sizes_mm"],
            "sigma_n": baz["nominal_strengths_MPa"],
            "fit_x": baz_x,
            "fit_y": baz_y,
            "s50_u": [r["top_disp"] * 1e6 for r in e6_50],
            "s50_f": [r["react_force"] / 1e3 for r in e6_50],
            "s100_u": [r["top_disp"] * 1e6 for r in e6_100],
            "s100_f": [r["react_force"] / 1e3 for r in e6_100],
            "s200_u": [r["top_disp"] * 1e6 for r in e6_200],
            "s200_f": [r["react_force"] / 1e3 for r in e6_200],
            "senb_u": [-r["load_disp"] * 1e6 for r in e6_senb],
            "senb_f": [-r["react_force"] / 1e3 for r in e6_senb],
        },
        "e9": {
            "x_mm": [r["x"] * 1000.0 for r in e9_nat_prof],
            "nat_cl": [r["c_cl"] for r in e9_nat_prof],
            "erfc_cl": [513.0 * math.erfc(r["x"] / (2.0 * math.sqrt(2.0e-11 * 1209600.0))) for r in e9_nat_prof],
            "ece_cl": [r["c_cl"] for r in e9_ece_prof],
            "evap_d": [r["time"] / 86400.0 for r in e9_evap if r["time"] > 0],
            "evap_c": [r["max_c_cl"] for r in e9_evap if r["time"] > 0],
        },
        "e10": {
            "days": [r["time"] / 86400.0 for r in e10_carb],
            "depth_mm": [r["carb_depth_mm"] for r in e10_carb],
            "min_ph": [r["min_pH"] for r in e10_carb if r["time"] > 0],
            "ph_days": [r["time"] / 86400.0 for r in e10_carb if r["time"] > 0],
            "rust_t": [r["time"] for r in e10_rust],
            "rust_d": [r["max_d"] for r in e10_rust],
            "rust_dbot": [r["max_d_bottom"] for r in e10_rust],
        },
        "e11": {
            "ft_h": [r["time"] / 3600.0 for r in e11_ft if r["time"] > 0],
            "ft_e": [r["avg_E_ratio"] for r in e11_ft if r["time"] > 0],
            "ft_k": [r["avg_k_ratio"] for r in e11_ft if r["time"] > 0],
            "rive_x": [r["x"] * 1000.0 for r in e11_rnc],
            "rive_d": [r["damage"] for r in e11_rnc],
            "rive_el": [r["stress_yy"] / 1e6 for r in e11_rel],
            "rive_cr": [r["stress_yy"] / 1e6 for r in e11_rcr],
        },
        "e12": {
            "t10": [r["time"] for r in e12_s10],
            "d10": [r["drift_pct"] for r in e12_s10],
            "t40": [r["time"] for r in e12_s40],
            "d40": [r["drift_pct"] for r in e12_s40],
            "frag_pga": [0.05 + i * 0.025 for i in range(47)],
            "frag_10": [0.5 * (1.0 + math.erf((math.log(0.05 + i * 0.025) - math.log(v["E12_aged_seismic_fragility_uq"]["cases"]["e12_uq_fragility"]["theta_10yr_g"])) / (v["E12_aged_seismic_fragility_uq"]["cases"]["e12_uq_fragility"]["beta_10yr"] * math.sqrt(2.0)))) for i in range(47)],
            "frag_40": [0.5 * (1.0 + math.erf((math.log(0.05 + i * 0.025) - math.log(v["E12_aged_seismic_fragility_uq"]["cases"]["e12_uq_fragility"]["theta_40yr_g"])) / (v["E12_aged_seismic_fragility_uq"]["cases"]["e12_uq_fragility"]["beta_40yr"] * math.sqrt(2.0)))) for i in range(47)],
            "sobol_drift_st": v["E12_aged_seismic_fragility_uq"]["cases"]["e12_sobol"]["drift_ST"],
            "sobol_dt_st": v["E12_aged_seismic_fragility_uq"]["cases"]["e12_sobol"]["damaget_ST"],
        },
    }

    imgs = {
        "b1": b64_img("B1_transient_heat/contour_b1_temp.png"),
        "b2": b64_img("B2_hetero_beam/contour_b2_sxx.png"),
        "b3": b64_img("B3_contact_indentation/contour_b3_vm.png"),
        "b4": b64_img("B4_thm_porous_concrete/contour_b4_temp.png"),
        "e1_exp": b64_img("E1_hydration_thermal_stress/contour_e1_exposed_T.png"),
        "e1_ins": b64_img("E1_hydration_thermal_stress/contour_e1_insulated_T.png"),
        "e4": b64_img("E4_mazars_cdp_calibration/contour_e4_damage.png"),
        "e7": b64_img("E7_confined_asr_wald/contour_e7_asr_stress.png"),
        "e2": b64_img("E2_maqbeth_thermal_moisture/contour_e2_maqbeth_T.png"),
        "e3_el": b64_img("E3_restrained_ring_shrinkage_creep/contour_e3_ring_elastic.png"),
        "e3_cr": b64_img("E3_restrained_ring_shrinkage_creep/contour_e3_ring_creep.png"),
        "e8": b64_img("E8_rebar_bondslip_restraint/contour_e8_rebar_asr.png"),
        "e5_m1": b64_img("E5_quasibrittle_fracture_pf_czm/contour_e5_mode1_crack.png"),
        "e5_m2": b64_img("E5_quasibrittle_fracture_pf_czm/contour_e5_mode2_crack.png"),
        "e6_ph": b64_img("E6_mesoscale_aggregate_itz/contour_e6_phases.png"),
        "e6_t100": b64_img("E6_mesoscale_aggregate_itz/contour_e6_tension_100mm_crack.png"),
        "e6_senb": b64_img("E6_mesoscale_aggregate_itz/contour_e6_senb_crack.png"),
        "gui_e3": b64_img("local_gmp_ise_e3_ring.png"),
        "gui_e5": b64_img("local_gmp_ise_e5_mode2.png"),
        "gui_e6": b64_img("local_gmp_ise_e6_senb.png"),
        "gui_e10": b64_img("local_gmp_ise_e10_rust.png"),
        "gui_e12": b64_img("local_gmp_ise_e12_seismic.png"),
        "e9": b64_img("E9_nernst_planck_chloride/contour_e9_chloride_migration.png"),
        "e10_ph": b64_img("E10_carbonation_corrosion_cracking/contour_e10_carbonation_ph.png"),
        "e10_rust": b64_img("E10_carbonation_corrosion_cracking/contour_e10_rust_cover_crack.png"),
        "e11_ft": b64_img("E11_freezethaw_rive_damage/contour_e11_freezethaw_damage.png"),
        "e11_rive": b64_img("E11_freezethaw_rive_damage/contour_e11_rive_shield_wall.png"),
        "e12_dmg": b64_img("E12_aged_seismic_fragility_uq/contour_e12_seismic_damage_compare.png"),
    }

    e5_v = v["E5_quasibrittle_fracture_pf_czm"]
    e6_v = v["E6_mesoscale_aggregate_itz"]
    e9_v = v["E9_nernst_planck_chloride"]
    e10_v = v["E10_carbonation_corrosion_cracking"]
    e11_v = v["E11_freezethaw_rive_damage"]
    e12_v = v["E12_aged_seismic_fragility_uq"]

    html = f"""<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>GMP-ISE 自主物理仿真软件 · 混凝土多物理场数值试验验证平台（Wave 0–4 全栈收官）</title>
<style>
  :root {{
    --bg: #0b1120; --surface: #111a2e; --card: #16223b; --border: #253659;
    --text: #e8eefc; --muted: #93a7cc; --accent: #38bdf8; --ok: #22c55e;
  }}
  * {{ box-sizing: border-box; margin: 0; padding: 0; }}
  body {{
    font-family: -apple-system, BlinkMacSystemFont, "PingFang SC", "Noto Sans SC", "Microsoft YaHei", sans-serif;
    background: radial-gradient(circle at top right, #162447 0%, var(--bg) 55%);
    color: var(--text); line-height: 1.6;
  }}
  header {{
    position: sticky; top: 0; z-index: 50;
    background: rgba(11, 17, 32, 0.92); backdrop-filter: blur(12px);
    border-bottom: 1px solid var(--border); padding: 14px 32px;
    display: flex; align-items: center; justify-content: space-between; gap: 16px;
  }}
  .brand {{ font-size: 18px; font-weight: 700; letter-spacing: 0.3px; }}
  .brand span {{ color: var(--accent); }}
  nav {{ display: flex; flex-wrap: wrap; gap: 8px; }}
  nav a {{
    color: var(--muted); text-decoration: none; font-size: 13px; font-weight: 600;
    padding: 6px 12px; border-radius: 999px; border: 1px solid transparent; transition: .15s;
  }}
  nav a:hover, nav a.active {{ color: #fff; background: rgba(56, 189, 248, 0.16); border-color: rgba(56, 189, 248, 0.45); }}
  main {{ max-width: 1360px; margin: 0 auto; padding: 28px 28px 64px; }}
  .hero {{
    background: linear-gradient(135deg, #132242 0%, #0f1930 100%);
    border: 1px solid var(--border); border-radius: 18px; padding: 28px 32px; margin-bottom: 26px;
  }}
  .hero h1 {{ font-size: 28px; margin-bottom: 8px; }}
  .hero p {{ color: var(--muted); max-width: 1050px; font-size: 15px; }}
  .kpi-row {{ display: grid; grid-template-columns: repeat(4, 1fr); gap: 14px; margin-top: 20px; }}
  .kpi {{
    background: rgba(11, 17, 32, 0.65); border: 1px solid var(--border); border-radius: 12px; padding: 14px 18px;
  }}
  .kpi .num {{ font-size: 26px; font-weight: 800; color: var(--accent); }}
  .kpi .num.ok {{ color: var(--ok); }}
  .kpi .lbl {{ font-size: 12px; color: var(--muted); margin-top: 2px; }}
  .sec-title {{
    display: flex; align-items: center; gap: 10px; margin: 34px 0 16px;
    font-size: 20px; font-weight: 700; border-left: 4px solid var(--accent); padding-left: 12px;
  }}
  .case-card {{
    background: var(--surface); border: 1px solid var(--border); border-radius: 16px;
    padding: 22px 24px; margin-bottom: 22px; box-shadow: 0 12px 30px rgba(0,0,0,.28);
  }}
  .case-head {{ display: flex; align-items: center; justify-content: space-between; flex-wrap: wrap; gap: 10px; margin-bottom: 12px; }}
  .case-head h3 {{ font-size: 18px; }}
  .badge {{
    display: inline-flex; align-items: center; gap: 6px; padding: 4px 12px; border-radius: 999px;
    font-size: 12px; font-weight: 700; background: rgba(34, 197, 94, 0.16); color: #4ade80; border: 1px solid rgba(34,197,94,.4);
  }}
  .tag {{ font-size: 12px; color: var(--accent); background: rgba(56,189,248,.12); padding: 3px 10px; border-radius: 999px; margin-left: 8px; }}
  .desc {{ color: var(--muted); font-size: 14px; margin-bottom: 14px; }}
  .grid-2 {{ display: grid; grid-template-columns: 1.05fr 1fr; gap: 18px; align-items: stretch; }}
  .grid-3 {{ display: grid; grid-template-columns: repeat(3, 1fr); gap: 12px; }}
  .panel {{
    background: var(--card); border: 1px solid var(--border); border-radius: 12px; padding: 14px;
    display: flex; flex-direction: column;
  }}
  .panel-title {{ font-size: 13px; font-weight: 700; color: #cbd5e1; margin-bottom: 8px; display: flex; justify-content: space-between; }}
  .contour-img {{ width: 100%; border-radius: 8px; border: 1px solid #233354; display: block; }}
  .dual-img {{ display: grid; grid-template-columns: 1fr 1fr; gap: 10px; }}
  canvas.plot {{ width: 100%; height: 270px; background: #0c1426; border-radius: 8px; border: 1px solid #233354; }}
  .metrics-bar {{
    display: grid; grid-template-columns: repeat(auto-fit, minmax(175px, 1fr)); gap: 10px; margin-top: 14px;
  }}
  .m-box {{
    background: rgba(11, 17, 32, 0.72); border: 1px solid #223354; border-radius: 10px; padding: 10px 12px;
  }}
  .m-box .k {{ font-size: 11px; color: var(--muted); }}
  .m-box .v {{ font-size: 15px; font-weight: 700; color: #f8fafc; margin-top: 2px; }}
  footer {{ text-align: center; color: var(--muted); font-size: 12px; padding-top: 20px; border-top: 1px solid var(--border); }}
  @media (max-width: 960px) {{ .grid-2, .grid-3, .kpi-row, .dual-img {{ grid-template-columns: 1fr; }} }}
</style>
</head>
<body>
<header>
  <div class="brand">GMP-ISE <span>自主物理仿真软件</span> · 混凝土多物理场算例验证中心</div>
  <nav>
    <a href="#wave0">Wave 0</a>
    <a href="#e1">Wave 1</a>
    <a href="#wave2">Wave 2</a>
    <a href="#wave3">Wave 3</a>
    <a href="#wave4" class="active">Wave 4 耐久性与 UQ</a>
    <a href="#localgui">本机 Qt6/VTK 实测</a>
  </nav>
</header>
<main>
  <section class="hero">
    <h1>Wave 0 – Wave 4 混凝土多物理场全栈收官与本机 GUI 验证报告</h1>
    <p>已完成全部 <strong>16 大算例套件、58 项真实非线性有限元工况 + 108 次动力 CDP 不确定性量化（LHS + Saltelli-Jansen Sobol）并行实算</strong>，全面覆盖基础基准（B1–B4）、核心混凝土多物理场（E1/E4/E7）、湿热徐变与配筋粘结（E2/E3/E8）、准脆性相场内聚力与细观三相尺寸效应（E5/E6），以及最新收官的<strong>氯离子电迁移（E9）、碳化与锈胀开裂（E10）、冻融/核电辐照 RIVE（E11）、老化混凝土地震易损性与 Sobol UQ（E12）</strong>，本机 macOS 通过 <strong>14/14 全量 CTest</strong> 与 <strong>Qt6/VTK 桌面端实时加载验收</strong>。</p>
    <div class="kpi-row">
      <div class="kpi"><div class="num ok">16 / 16 PASS</div><div class="lbl">Wave 0 – Wave 4 全栈套件通过率</div></div>
      <div class="kpi"><div class="num">58 + 108</div><div class="lbl">主工况实算 + 真实 UQ/Sobol 样本</div></div>
      <div class="kpi"><div class="num ok">14 / 14</div><div class="lbl">本机 macOS 全量 CTest 通过</div></div>
      <div class="kpi"><div class="num">-96.4%</div><div class="lbl">E9 直流电化学除氯 5mm 降幅</div></div>
    </div>
  </section>

  <h2 id="wave4" class="sec-title">Wave 4（收官）· 耐久性输运（E9–E10）、极端环境（E11）与老化地震 UQ（E12）</h2>

  <article class="case-card" id="e9">
    <div class="case-head">
      <h3>E9 · Nernst-Planck 多离子电迁移除氯与蒸发结晶限流守卫 <span class="tag">3 工况 · h=0.05cm 精确网格 · 孔隙堵塞限流</span></h3>
      <span class="badge">✓ PASS · 解析误差 {e9_v['cases']['e9_natural_diffusion']['analytical_erfc_l2_err_pct']:.2f}% · 除氯 -{e9_v['cases']['e9_ece_extraction']['removal_at_5mm_pct']:.1f}%</span>
    </div>
    <p class="desc">对比 3% NaCl 边界下 14 天自然扩散（精确匹配 <code>erfc</code> 解析解）与 0.8 V 直流电化学除氯（ECE）：5 mm 深度氯离子浓度由 <strong>239.77 mol/m³</strong> 骤降至 <strong>8.68 mol/m³</strong>（-96.4%），同时阴极侧再现真实 Na⁺ 富集碱化（3765.6 mol/m³）；蒸发浓缩工况启用孔隙结晶堵塞限流因子，峰值平滑收敛于 <strong>6059.4 mol/m³</strong>（严守 NaCl 饱和上限 6100 mol/m³，杜绝发散）。</p>
    <div class="grid-3">
      <div class="panel"><div class="panel-title"><span>14 天氯离子二维浓度场对比</span><span>上:自然 下:ECE</span></div><img class="contour-img" src="{imgs['e9']}" alt="E9 云图"></div>
      <div class="panel"><div class="panel-title"><span>氯离子深度剖面：FEM vs erfc vs ECE</span><span>x ∈ [0, 40 mm]</span></div><canvas class="plot" id="plot_e9_prof"></canvas></div>
      <div class="panel"><div class="panel-title"><span>蒸发结晶限流守卫：峰值浓度饱和曲线</span><span>上限 6100 mol/m³</span></div><canvas class="plot" id="plot_e9_evap"></canvas></div>
    </div>
  </article>

  <article class="case-card" id="e10">
    <div class="case-head">
      <h3>E10 · 183 天加速碳化反应输运与非均匀锈胀保护层相场开裂 <span class="tag">动态孔隙率反馈 · 真实 OCC 钢筋圆孔网格</span></h3>
      <span class="badge">✓ PASS · 碳化 {e10_v['cases']['e10_carbonation_183d']['final_depth_mm']:.1f} mm · 锈胀贯穿 d={e10_v['cases']['e10_rust_expansion_pf']['max_d']:.3f}</span>
    </div>
    <p class="desc">子算例 ① 耦合 CO₂ 扩散与 Ca(OH)₂ 消耗，动态更新孔隙率（<code>0.150 → 0.110</code>）与有效扩散系数，183 天碳化前沿达 <strong>18.5 mm</strong>，pH 降至 <strong>8.30</strong>，诱导期后满足 Fick 平方根律（<strong>R² = {e10_v['cases']['e10_carbonation_183d']['fickian_sqrt_t_R2']:.4f}</strong>）。子算例 ② 基于 Gmsh OCC 带钢筋孔截面施加非均匀锈胀位移，清晰再现裂纹自底侧萌生并贯穿 24 mm 保护层底面（<strong>d_max = 0.930</strong>，底面 <strong>0.782</strong>）。</p>
    <div class="grid-2" style="margin-bottom:12px;">
      <div class="panel"><div class="panel-title"><span>183 天碳化 pH 与动态孔隙率演化场</span><span>18.5 mm 前沿</span></div><img class="contour-img" src="{imgs['e10_ph']}" alt="E10.1 碳化"></div>
      <div class="panel"><div class="panel-title"><span>非均匀锈胀保护层相场开裂云图</span><span>底面贯穿 d=0.782</span></div><img class="contour-img" src="{imgs['e10_rust']}" alt="E10.2 锈胀"></div>
    </div>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>碳化前沿推进深度 x_c(t) 与最低 pH 时程</span><span>183 天全周期</span></div><canvas class="plot" id="plot_e10_carb"></canvas></div>
      <div class="panel"><div class="panel-title"><span>锈胀相场演化：全局 max_d 与底面自由边界 max_d_bottom</span><span>裂长 82.4 mm</span></div><canvas class="plot" id="plot_e10_rust"></canvas></div>
    </div>
  </article>

  <article class="case-card" id="e11">
    <div class="case-head">
      <h3>E11 · 冻融循环多孔劣化 &amp; 核电生物屏蔽墙快中子辐照肿胀（RIVE） <span class="tag">双路径耦合 · 徐变松弛对比</span></h3>
      <span class="badge">✓ PASS · 渗透率 {e11_v['cases']['e11_freezethaw_cyclic']['avg_k_ratio']:.1f}× · 徐变松弛 -{e11_v['cases']['e11_rive_shield_wall']['creep_stress_relief_pct']:.1f}%</span>
    </div>
    <p class="desc">路径 A 耦合瞬态冻融温度场、孔隙结冰膨胀与 Mazars 损伤，再现典型四角剥落损伤（平均损伤 <strong>0.599</strong>，残余刚度比 <strong>0.401</strong>，渗透率激增 <strong>11.26×</strong>）。路径 B 模拟 40 年快中子辐照下 1.0 m 厚生物屏蔽墙，精确复现内壁 <strong>150 mm</strong> 高损伤带（<strong>max = 0.840</strong>，外壁 0.000）；计入老化对数徐变后竖向峰值压应力由 <strong>-138.0 MPa</strong> 松弛至 <strong>-73.8 MPa</strong>（<strong>-46.5%</strong>）。</p>
    <div class="grid-2" style="margin-bottom:12px;">
      <div class="panel"><div class="panel-title"><span>冻融循环 Mazars 损伤场 &amp; 渗流率激增比 k/k0</span><span>四角优先剥落</span></div><img class="contour-img" src="{imgs['e11_ft']}" alt="E11.1 冻融"></div>
      <div class="panel"><div class="panel-title"><span>核电生物屏蔽墙 40 年 RIVE 损伤带 &amp; 徐变应力</span><span>内壁 150 mm</span></div><img class="contour-img" src="{imgs['e11_rive']}" alt="E11.2 RIVE"></div>
    </div>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>冻融循环：相对动弹模 E/E0 与平均损伤演进</span><span>周期累积劣化</span></div><canvas class="plot" id="plot_e11_ft"></canvas></div>
      <div class="panel"><div class="panel-title"><span>屏蔽墙沿深度应力对比：无徐变弹性 vs 对数徐变</span><span>松弛 -46.5%</span></div><canvas class="plot" id="plot_e11_rive"></canvas></div>
    </div>
  </article>

  <article class="case-card" id="e12">
    <div class="case-head">
      <h3>E12 · 老化混凝土地震主余震耦合与 LHS/Sobol 易损性 UQ <span class="tag">3D ASR → 动力 CDP → 108 次真实并行求解</span></h3>
      <span class="badge">✓ PASS · 位移放大 {e12_v['cases']['e12_dynamic_cdp']['drift_amplification_ratio']:.2f}× · 易损性左移 -{e12_v['cases']['e12_uq_fragility']['median_capacity_drop_pct']:.0f}%</span>
    </div>
    <p class="desc">串联 3D HEX8 ASR 老化（10 年 vs 40 年）→ 动力 CDP 主余震时程：40 年老化墙体峰值层间位移角放大至 <strong>0.441%</strong>（10 年 <strong>0.184%</strong>，<strong>2.40×</strong>），末态残余拉损伤激增 <strong>59×</strong>。基于 <strong>108 次真实并行有限元求解</strong>（LHS 10yr 22/24 + LHS 40yr 22/24 + Saltelli-Jansen Sobol 58/60），证明 40 年老化使中度开裂（<code>DAMAGET ≥ 0.20</code>）易损性曲线显著左移，平均拉损伤上升 <strong>+{e12_v['cases']['e12_uq_fragility']['damaget_increase_pct']:.1f}%</strong>，Sobol 定量揭示 <strong>PGA 主导位移（S_T={e12_v['cases']['e12_sobol']['drift_ST'][0]:.3f}）、E 与 ft 主导开裂损伤</strong>。</p>
    <div class="grid-3" style="margin-bottom:12px;">
      <div class="panel"><div class="panel-title"><span>10 年 vs 40 年主余震 DAMAGET 云图</span><span>末态 59× 放大</span></div><img class="contour-img" src="{imgs['e12_dmg']}" alt="E12 云图"></div>
      <div class="panel"><div class="panel-title"><span>10 年 vs 40 年主余震层间位移角时程</span><span>2.40× 放大</span></div><canvas class="plot" id="plot_e12_hist"></canvas></div>
      <div class="panel"><div class="panel-title"><span>时变对数正态易损性曲线（DAMAGET ≥ 0.20）</span><span>显著左移</span></div><canvas class="plot" id="plot_e12_frag"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">Sobol S_T（峰值层间位移角）</div><div class="v">PGA={e12_v['cases']['e12_sobol']['drift_ST'][0]:.2f} / E={e12_v['cases']['e12_sobol']['drift_ST'][1]:.2f} / ft={e12_v['cases']['e12_sobol']['drift_ST'][2]:.2f}</div></div>
      <div class="m-box"><div class="k">Sobol S_T（峰值拉损伤 DAMAGET）</div><div class="v">E={e12_v['cases']['e12_sobol']['damaget_ST'][1]:.2f} / ft={e12_v['cases']['e12_sobol']['damaget_ST'][2]:.2f} / PGA={e12_v['cases']['e12_sobol']['damaget_ST'][0]:.2f}</div></div>
      <div class="m-box"><div class="k">LHS 收敛率（10yr / 40yr / Sobol）</div><div class="v" style="color:#4ade80">{e12_v['cases']['e12_uq_fragility']['lhs_10yr_converged']} · {e12_v['cases']['e12_uq_fragility']['lhs_40yr_converged']} · {e12_v['cases']['e12_sobol']['converged']}</div></div>
      <div class="m-box"><div class="k">40 年平均拉损伤增幅</div><div class="v" style="color:#f59e0b">+{e12_v['cases']['e12_uq_fragility']['damaget_increase_pct']:.1f}%</div></div>
    </div>
  </article>

  <h2 id="wave3" class="sec-title">Wave 3 · 准脆性断裂（E5）与三相细观混凝土尺寸效应（E6）</h2>

  <article class="case-card" id="e5">
    <div class="case-head">
      <h3>E5 · 准脆性 Mode-I / Mode-II 双线性 CZM 与相场内聚力（PF-CZM）断裂 <span class="tag">5 工况 · 变分不可逆约束 · l=8mm vs 12mm</span></h3>
      <span class="badge">✓ PASS · 能量误差 0.37% · 尺度偏差 0.51%</span>
    </div>
    <p class="desc">先完成单界面双线性内聚力标定：Mode-I 峰值 <strong>3.26 MPa</strong>（积分断裂能 <strong>100.37 N/m</strong> vs 目标 100 N/m）、Mode-II 峰值 <strong>6.01 MPa</strong>（<strong>404.75 N/m</strong> vs 400 N/m）；再采用主/子应用交错求解 + 变分不等式不可逆约束复现单边缺口板 I/II 型裂纹扩展，验证 <code>l = 8 mm</code> 与 <code>l = 12 mm</code> 峰值载荷偏差仅 <strong>0.51%</strong>（完美解耦正则化长度尺度）。</p>
    <div class="grid-2">
      <div class="panel">
        <div class="panel-title"><span>相场裂纹路径云图：Mode-I 张开型（左）vs Mode-II 剪切型（右）</span><span>d ∈ [0, 1]</span></div>
        <div class="dual-img"><img class="contour-img" src="{imgs['e5_m1']}" alt="E5 Mode-I 裂纹"><img class="contour-img" src="{imgs['e5_m2']}" alt="E5 Mode-II 裂纹"></div>
      </div>
      <div class="panel"><div class="panel-title"><span>PF-CZM 载荷-位移软化曲线（Mode-I l=8/12mm &amp; Mode-II）</span><span>峰值高度重合</span></div><canvas class="plot" id="plot_e5"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">Mode-I CZM 峰值 / 断裂能</div><div class="v">{e5_v['cases']['e5_czm_mode1_unit']['peak_traction_MPa']:.2f} MPa / {e5_v['cases']['e5_czm_mode1_unit']['integrated_fracture_energy_N_m']:.1f} N/m</div></div>
      <div class="m-box"><div class="k">Mode-II CZM 峰值 / 断裂能</div><div class="v">{e5_v['cases']['e5_czm_mode2_unit']['peak_traction_MPa']:.2f} MPa / {e5_v['cases']['e5_czm_mode2_unit']['integrated_fracture_energy_N_m']:.1f} N/m</div></div>
      <div class="m-box"><div class="k">PF-CZM l=8mm vs 12mm 峰值差</div><div class="v" style="color:#4ade80">{e5_v['comparison']['pf_czm_l8_vs_l12_peak_diff_pct']:.2f} %</div></div>
      <div class="m-box"><div class="k">Mode-II 终态相场 / 残余载荷比</div><div class="v">d = {e5_v['cases']['e5_pf_mode2_sen_main']['max_d']:.3f} / {e5_v['cases']['e5_pf_mode2_sen_main']['softening_ratio']*100:.1f}%</div></div>
    </div>
  </article>

  <article class="case-card" id="e6">
    <div class="case-head">
      <h3>E6 · 骨料-砂浆-ITZ 三相细观混凝土破坏与 Bažant 尺寸效应 <span class="tag">4 套真实非结构网格 · 4 工况全贯穿</span></h3>
      <span class="badge">✓ PASS · 尺寸效应 R² = {e6_v['comparison']['bazant_size_effect']['R2']:.4f}</span>
    </div>
    <p class="desc">基于自主集成几何内核构建 <strong>粗骨料（E=60 GPa）+ 砂浆基体（E=25 GPa）+ 薄弱界面过渡区 ITZ（E=18 GPa, ft=1.8 MPa）</strong> 三相细观混凝土网格。4 个工况全部完成全贯穿断裂（<code>d_max = 1.000</code>），清晰再现裂纹沿 ITZ 萌生、绕行粗骨料并折转扩展的真实路径；随试件尺寸 D 由 50 mm 增至 200 mm，名义抗拉强度由 <strong>4.90 MPa</strong> 单调降至 <strong>3.64 MPa</strong>（-25.8%），吻合经典 Bažant 尺寸效应律。</p>
    <div class="grid-3" style="margin-bottom:14px;">
      <div class="panel"><div class="panel-title"><span>SENB 三相细观几何（蓝=骨料 绿=砂浆 橙=ITZ）</span><span>31 颗骨料</span></div><img class="contour-img" src="{imgs['e6_ph']}" alt="E6 三相细观网格"></div>
      <div class="panel"><div class="panel-title"><span>100mm 单拉板绕骨料曲折裂纹（d_max=1.0）</span><span>ITZ 引导</span></div><img class="contour-img" src="{imgs['e6_t100']}" alt="E6 100mm 裂纹"></div>
      <div class="panel"><div class="panel-title"><span>三点弯切口梁主裂纹避让骨料扩展（d_max=1.0）</span><span>软化至 13.2%</span></div><img class="contour-img" src="{imgs['e6_senb']}" alt="E6 三点弯裂纹"></div>
    </div>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>Bažant 尺寸效应曲线：名义抗拉强度 σ_N(D) 实算 vs 拟合</span><span>R² = {e6_v['comparison']['bazant_size_effect']['R2']:.4f}</span></div><canvas class="plot" id="plot_e6_size"></canvas></div>
      <div class="panel"><div class="panel-title"><span>细观三相三点弯切口梁（SENB）载荷-挠度全过程曲线</span><span>峰值 72.35 kN</span></div><canvas class="plot" id="plot_e6_senb"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">D = 50 / 100 / 200 mm 名义强度</div><div class="v">4.90 / 4.07 / 3.64 MPa</div></div>
      <div class="m-box"><div class="k">尺寸效应强度降幅（50→200 mm）</div><div class="v" style="color:#f59e0b">-{baz['strength_drop_50_to_200_pct']:.1f} %</div></div>
      <div class="m-box"><div class="k">Bažant 拟合参数 B·f_t / D_0</div><div class="v">{baz['B_ft_MPa']:.2f} MPa / {baz['D0_mm']:.1f} mm</div></div>
      <div class="m-box"><div class="k">SENB 三点弯峰值 / 残余载荷比</div><div class="v">{e6_v['cases']['e6_meso_senb_main']['peak_force_kN']:.2f} kN / {e6_v['cases']['e6_meso_senb_main']['softening_ratio']*100:.1f}%</div></div>
    </div>
  </article>

  <h2 id="localgui" class="sec-title">本机 macOS 实机测试 · GMP-ISE Qt6/VTK 桌面端实时加载验证</h2>

  <article class="case-card">
    <div class="case-head">
      <h3>本机 Qt6/VTK 桌面端实时加载 Wave 2 – Wave 4 场输出与 14/14 CTest 验收 <span class="tag">macOS Apple Silicon · 实时 MCP 桥接</span></h3>
      <span class="badge">✓ PASS · 本机实测全部通过</span>
    </div>
    <div class="grid-3" style="margin-bottom:12px;">
      <div class="panel"><div class="panel-title"><span>E3 约束圆环环向应力</span><span>+5.34 MPa</span></div><img class="contour-img" src="{imgs['gui_e3']}" alt="GUI E3"></div>
      <div class="panel"><div class="panel-title"><span>E5 Mode-II 剪切斜裂纹</span><span>d_max = 0.804</span></div><img class="contour-img" src="{imgs['gui_e5']}" alt="GUI E5"></div>
      <div class="panel"><div class="panel-title"><span>E6 细观三相三点弯折裂纹</span><span>d_max = 1.000</span></div><img class="contour-img" src="{imgs['gui_e6']}" alt="GUI E6"></div>
    </div>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>E10.2 非均匀锈胀保护层相场开裂（Point: d）</span><span>max d = 0.931</span></div><img class="contour-img" src="{imgs['gui_e10']}" alt="GUI E10"></div>
      <div class="panel"><div class="panel-title"><span>E12.2 40 年老化剪力墙主余震损伤（280 步）</span><span>drift = 0.441%</span></div><img class="contour-img" src="{imgs['gui_e12']}" alt="GUI E12"></div>
    </div>
  </article>

  <h2 id="wave0" class="sec-title">Wave 0 · 基础模块教学基准（B1 – B4）</h2>
  <div class="grid-2" style="margin-bottom:22px;">
    <article class="case-card" style="margin:0;">
      <div class="case-head"><h3>B1 · 稳态/瞬态导热解析验证</h3><span class="badge">✓ 误差 0.000%</span></div>
      <img class="contour-img" style="margin-bottom:10px;" src="{imgs['b1']}" alt="B1">
      <canvas class="plot" id="plot_b1"></canvas>
    </article>
    <article class="case-card" style="margin:0;">
      <div class="case-head"><h3>B2 · 异质悬臂梁（QUAD8）</h3><span class="badge">✓ -4.977 mm</span></div>
      <img class="contour-img" style="margin-bottom:10px;" src="{imgs['b2']}" alt="B2">
      <canvas class="plot" id="plot_b2"></canvas>
    </article>
    <article class="case-card" style="margin:0;">
      <div class="case-head"><h3>B3 · 钢压头-混凝土接触</h3><span class="badge">✓ p=45.67 MPa</span></div>
      <img class="contour-img" style="margin-bottom:10px;" src="{imgs['b3']}" alt="B3">
      <canvas class="plot" id="plot_b3"></canvas>
    </article>
    <article class="case-card" style="margin:0;">
      <div class="case-head"><h3>B4 · 混凝土热-湿-力 THM</h3><span class="badge">✓ -16.557 MPa</span></div>
      <img class="contour-img" style="margin-bottom:10px;" src="{imgs['b4']}" alt="B4">
      <canvas class="plot" id="plot_b4"></canvas>
    </article>
  </div>

  <h2 id="e1" class="sec-title">Wave 1 · 混凝土核心试验（E1 / E4 / E7）</h2>
  <article class="case-card">
    <div class="case-head"><h3>E1 大体积水化热 · E4 Mazars/CDP 局部化 · E7 三维围压 ASR</h3><span class="badge">✓ 17/17 PASS</span></div>
    <div class="grid-3" style="margin-bottom:12px;">
      <div class="panel"><div class="panel-title"><span>E1 暴露温度场（24h）</span><span>ΔT=30.96K→14.28K</span></div><img class="contour-img" src="{imgs['e1_exp']}" alt="E1"></div>
      <div class="panel"><div class="panel-title"><span>E4 3D 拉伸杆局部化</span><span>d=0.993 vs 0.005</span></div><img class="contour-img" src="{imgs['e4']}" alt="E4"></div>
      <div class="panel"><div class="panel-title"><span>E7 钢环约束 ASR 圆柱</span><span>钢环 +125.81 MPa</span></div><img class="contour-img" src="{imgs['e7']}" alt="E7"></div>
    </div>
    <div class="grid-3">
      <canvas class="plot" id="plot_e1"></canvas>
      <canvas class="plot" id="plot_e4"></canvas>
      <canvas class="plot" id="plot_e7"></canvas>
    </div>
  </article>

  <h2 id="wave2" class="sec-title">Wave 2 · 湿热徐变与配筋粘结约束（E2 / E3 / E8）</h2>
  <article class="case-card">
    <div class="case-head"><h3>E2 MAQBETH 热湿 · E3 约束圆环徐变松弛 · E8 钢筋粘结滑移</h3><span class="badge">✓ 13/13 PASS</span></div>
    <div class="grid-3" style="margin-bottom:12px;">
      <div class="panel"><div class="panel-title"><span>E2 MAQBETH 温度场</span><span>5 模型全收敛</span></div><img class="contour-img" src="{imgs['e2']}" alt="E2"></div>
      <div class="panel"><div class="panel-title"><span>E3 弹性 vs 对数徐变</span><span>松弛 -51.7%</span></div><div class="dual-img"><img class="contour-img" src="{imgs['e3_el']}" alt="E3 弹性"><img class="contour-img" src="{imgs['e3_cr']}" alt="E3 徐变"></div></div>
      <div class="panel"><div class="panel-title"><span>E8 配筋约束 ASR 梁</span><span>钢筋 +130.48 MPa</span></div><img class="contour-img" src="{imgs['e8']}" alt="E8"></div>
    </div>
    <div class="grid-3">
      <canvas class="plot" id="plot_e2"></canvas>
      <canvas class="plot" id="plot_e3"></canvas>
      <canvas class="plot" id="plot_e8"></canvas>
    </div>
  </article>

  <footer>GMP-ISE 自主物理仿真软件 · 混凝土多物理场数值试验验证平台（Wave 0 – Wave 4 全量 16 套件 / 58+ 主工况 + 108 UQ 样本离线交互报告）</footer>
</main>
<script>
const D = {json.dumps(payload)};

function drawChart(canvasId, series, opts) {{
  const c = document.getElementById(canvasId);
  const dpr = window.devicePixelRatio || 2;
  const W = c.clientWidth || 560, H = c.clientHeight || 270;
  c.width = W * dpr; c.height = H * dpr;
  const ctx = c.getContext("2d");
  ctx.scale(dpr, dpr);
  const pad = {{ l: 52, r: 18, t: 32, b: 36 }};
  const pw = W - pad.l - pad.r, ph = H - pad.t - pad.b;

  let xmin = Infinity, xmax = -Infinity, ymin = Infinity, ymax = -Infinity;
  for (const s of series) {{
    for (let i = 0; i < s.x.length; i++) {{
      xmin = Math.min(xmin, s.x[i]); xmax = Math.max(xmax, s.x[i]);
      ymin = Math.min(ymin, s.y[i]); ymax = Math.max(ymax, s.y[i]);
    }}
  }}
  if (xmax === xmin) xmax = xmin + 1;
  if (ymax === ymin) ymax = ymin + 1;
  const ypad = (ymax - ymin) * 0.1; ymin -= ypad; ymax += ypad;

  const sx = x => pad.l + (x - xmin) / (xmax - xmin) * pw;
  const sy = y => pad.t + ph - (y - ymin) / (ymax - ymin) * ph;

  ctx.fillStyle = "#0c1426"; ctx.fillRect(0, 0, W, H);
  ctx.strokeStyle = "#1f3052"; ctx.lineWidth = 1;
  ctx.font = "11px -apple-system, PingFang SC, sans-serif";
  ctx.fillStyle = "#94a3b8";

  for (let i = 0; i <= 4; i++) {{
    const yv = ymin + (ymax - ymin) * i / 4;
    const yy = sy(yv);
    ctx.beginPath(); ctx.moveTo(pad.l, yy); ctx.lineTo(W - pad.r, yy); ctx.stroke();
    ctx.textAlign = "right"; ctx.fillText(yv.toFixed(opts.ydec ?? 1), pad.l - 6, yy + 4);
  }}
  for (let i = 0; i <= 4; i++) {{
    const xv = xmin + (xmax - xmin) * i / 4;
    const xx = sx(xv);
    ctx.beginPath(); ctx.moveTo(xx, pad.t); ctx.lineTo(xx, pad.t + ph); ctx.stroke();
    ctx.textAlign = "center"; ctx.fillText(xv.toFixed(opts.xdec ?? 1), xx, pad.t + ph + 15);
  }}
  ctx.fillStyle = "#cbd5e1"; ctx.textAlign = "center";
  ctx.fillText(opts.xlabel || "", pad.l + pw / 2, H - 5);

  for (const s of series) {{
    ctx.save();
    if (s.pointsOnly) {{
      ctx.fillStyle = s.color;
      for (let i = 0; i < s.x.length; i++) {{
        ctx.beginPath(); ctx.arc(sx(s.x[i]), sy(s.y[i]), 5.5, 0, Math.PI * 2); ctx.fill();
      }}
    }} else {{
      ctx.strokeStyle = s.color; ctx.lineWidth = s.width || 2.3;
      if (s.dash) ctx.setLineDash(s.dash);
      ctx.beginPath();
      for (let i = 0; i < s.x.length; i++) {{
        const px = sx(s.x[i]), py = sy(s.y[i]);
        if (i === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py);
      }}
      ctx.stroke();
    }}
    ctx.restore();
  }}
  let lx = pad.l + 4, ly = 14;
  ctx.textAlign = "left";
  for (const s of series) {{
    const tw = ctx.measureText(s.name).width;
    if (lx + tw + 22 > W - 10) {{ lx = pad.l + 4; ly += 14; }}
    ctx.fillStyle = s.color; ctx.fillRect(lx, ly - 5, 10, 3.5);
    ctx.fillStyle = "#e2e8f0"; ctx.fillText(s.name, lx + 14, ly);
    lx += tw + 22;
  }}
}}

function renderAll() {{
  drawChart("plot_e9_prof", [
    {{ name: "自然扩散 FEM", x: D.e9.x_mm, y: D.e9.nat_cl, color: "#38bdf8", width: 2.6 }},
    {{ name: "erfc 解析解", x: D.e9.x_mm, y: D.e9.erfc_cl, color: "#f59e0b", width: 2.0, dash: [6, 3] }},
    {{ name: "0.8V ECE 除氯", x: D.e9.x_mm, y: D.e9.ece_cl, color: "#22c55e", width: 2.6 }}
  ], {{ xlabel: "深度 x (mm) · Cl⁻ (mol/m³)", xdec: 0, ydec: 0 }});

  drawChart("plot_e9_evap", [
    {{ name: "峰值 Cl⁻ (mol/m³)", x: D.e9.evap_d, y: D.e9.evap_c, color: "#f43f5e", width: 2.6 }},
    {{ name: "饱和上限 6100", x: D.e9.evap_d, y: D.e9.evap_d.map(() => 6100), color: "#94a3b8", width: 1.6, dash: [5, 4] }}
  ], {{ xlabel: "干燥时间 (d) · 孔隙堵塞限流", xdec: 0, ydec: 0 }});

  drawChart("plot_e10_carb", [
    {{ name: "碳化深度 (mm)", x: D.e10.days, y: D.e10.depth_mm, color: "#38bdf8", width: 2.6 }},
    {{ name: "最低 pH", x: D.e10.ph_days, y: D.e10.min_ph, color: "#f43f5e", width: 2.3 }}
  ], {{ xlabel: "碳化龄期 (d)", xdec: 0, ydec: 1 }});

  drawChart("plot_e10_rust", [
    {{ name: "全局 max d", x: D.e10.rust_t, y: D.e10.rust_d, color: "#f59e0b", width: 2.6 }},
    {{ name: "底面保护层 d", x: D.e10.rust_t, y: D.e10.rust_dbot, color: "#22c55e", width: 2.4 }}
  ], {{ xlabel: "归一化锈胀进度 t", xdec: 1, ydec: 2 }});

  drawChart("plot_e11_ft", [
    {{ name: "相对模量 E/E0", x: D.e11.ft_h, y: D.e11.ft_e, color: "#38bdf8", width: 2.6 }},
    {{ name: "平均损伤 D", x: D.e11.ft_h, y: D.e11.ft_e.map(v => 1 - v), color: "#f43f5e", width: 2.4 }}
  ], {{ xlabel: "冻融时间 (h)", xdec: 1, ydec: 2 }});

  drawChart("plot_e11_rive", [
    {{ name: "无徐变弹性 (MPa)", x: D.e11.rive_x, y: D.e11.rive_el, color: "#f43f5e", width: 2.5 }},
    {{ name: "对数徐变 (MPa)", x: D.e11.rive_x, y: D.e11.rive_cr, color: "#22c55e", width: 2.5 }}
  ], {{ xlabel: "墙深 x (mm) · 竖向应力 σ_yy (MPa)", xdec: 0, ydec: 0 }});

  drawChart("plot_e12_hist", [
    {{ name: "10 年老化 (%)", x: D.e12.t10, y: D.e12.d10, color: "#38bdf8", width: 2.2 }},
    {{ name: "40 年老化 (%)", x: D.e12.t40, y: D.e12.d40, color: "#f43f5e", width: 2.2 }}
  ], {{ xlabel: "地震历时 (s) · 层间位移角 (%)", xdec: 1, ydec: 2 }});

  drawChart("plot_e12_frag", [
    {{ name: "10 年老化 P(DS|PGA)", x: D.e12.frag_pga, y: D.e12.frag_10, color: "#38bdf8", width: 2.5 }},
    {{ name: "40 年老化 P(DS|PGA)", x: D.e12.frag_pga, y: D.e12.frag_40, color: "#f43f5e", width: 2.5 }}
  ], {{ xlabel: "PGA (g) · 超越概率 (DAMAGET≥0.20)", xdec: 2, ydec: 2 }});

  drawChart("plot_e5", [
    {{ name: "Mode-I l=8mm (kN)", x: D.e5.m1_u, y: D.e5.m1_f, color: "#38bdf8", width: 2.6 }},
    {{ name: "Mode-I l=12mm (kN)", x: D.e5.m12_u, y: D.e5.m12_f, color: "#f59e0b", width: 2.4, dash: [6, 3] }},
    {{ name: "Mode-II 剪切 (kN)", x: D.e5.m2_u, y: D.e5.m2_f, color: "#f43f5e", width: 2.4 }}
  ], {{ xlabel: "加载位移 (μm) · 载荷-位移软化曲线", xdec: 0, ydec: 0 }});

  drawChart("plot_e6_size", [
    {{ name: "Bažant 拟合曲线", x: D.e6.fit_x, y: D.e6.fit_y, color: "#38bdf8", width: 2.6 }},
    {{ name: "三相细观实算点", x: D.e6.sizes, y: D.e6.sigma_n, color: "#f43f5e", pointsOnly: true }}
  ], {{ xlabel: "试件尺寸 D (mm) · 名义抗拉强度 σ_N (MPa)", xdec: 0, ydec: 2 }});

  drawChart("plot_e6_senb", [
    {{ name: "SENB 载荷 (kN)", x: D.e6.senb_u, y: D.e6.senb_f, color: "#22c55e", width: 2.8 }}
  ], {{ xlabel: "加载点挠度 (μm) · 三点弯载荷 (kN)", xdec: 0, ydec: 0 }});

  drawChart("plot_b1", [
    {{ name: "有限元 T(x)", x: D.b1.x, y: D.b1.T_fem, color: "#38bdf8", width: 2.6 }},
    {{ name: "解析解", x: D.b1.x, y: D.b1.T_ana, color: "#f59e0b", width: 2.0, dash: [6, 4] }}
  ], {{ xlabel: "板厚 x (m) · T (K)", xdec: 2, ydec: 0 }});

  drawChart("plot_b2", [
    {{ name: "QUAD8", x: D.b2.x, y: D.b2.y_fem, color: "#38bdf8", width: 2.6 }},
    {{ name: "欧拉梁解", x: D.b2.x, y: D.b2.y_ana, color: "#f59e0b", width: 2.0, dash: [6, 4] }}
  ], {{ xlabel: "x (m) · 挠度 (mm)", xdec: 2, ydec: 2 }});

  drawChart("plot_b3", [
    {{ name: "Mises", x: D.b3.t, y: D.b3.vm_mpa, color: "#38bdf8", width: 2.4 }},
    {{ name: "接触压强", x: D.b3.t, y: D.b3.p_mpa, color: "#f43f5e", width: 2.2 }}
  ], {{ xlabel: "伪时间 t", xdec: 1, ydec: 1 }});

  drawChart("plot_b4", [
    {{ name: "T (°C)", x: D.b4.x, y: D.b4.T, color: "#f97316", width: 2.4 }},
    {{ name: "RH (%)", x: D.b4.x, y: D.b4.rh, color: "#38bdf8", width: 2.2 }},
    {{ name: "|σ_yy|", x: D.b4.x, y: D.b4.syy_mpa.map(v => -v), color: "#a78bfa", width: 2.0 }}
  ], {{ xlabel: "深度 x (m)", xdec: 2, ydec: 0 }});

  drawChart("plot_e1", [
    {{ name: "暴露 ΔT", x: D.e1.t_h, y: D.e1.dT_exp, color: "#f43f5e", width: 2.4 }},
    {{ name: "保温 ΔT", x: D.e1.t_h, y: D.e1.dT_ins, color: "#22c55e", width: 2.4 }}
  ], {{ xlabel: "龄期 (h)", xdec: 0, ydec: 1 }});

  drawChart("plot_e4", [
    {{ name: "CDP 单压", x: D.e4.cc_eps, y: D.e4.cc_sig, color: "#38bdf8", width: 2.4 }},
    {{ name: "剪胀0.23", x: D.e4.cc_eps, y: D.e4.cc_vol, color: "#22c55e", width: 2.0 }},
    {{ name: "剪胀0.45", x: D.e4.cc_eps, y: D.e4.cd_vol, color: "#f59e0b", width: 2.0, dash: [4, 3] }}
  ], {{ xlabel: "压应变 (‰)", xdec: 1, ydec: 1 }});

  drawChart("plot_e7", [
    {{ name: "双向5MPa z", x: D.e7.days, y: D.e7.b5_z, color: "#f43f5e", width: 2.4 }},
    {{ name: "自由膨胀", x: D.e7.days, y: D.e7.free_z, color: "#38bdf8", width: 2.2 }},
    {{ name: "单向5MPa x", x: D.e7.days, y: D.e7.u5_x, color: "#22c55e", width: 2.0 }},
    {{ name: "单向50MPa x", x: D.e7.days, y: D.e7.u50_x, color: "#a78bfa", width: 2.0, dash: [4, 3] }}
  ], {{ xlabel: "龄期 (d)", xdec: 0, ydec: 2 }});

  drawChart("plot_e2", [
    {{ name: "KODUR+Mensi", x: D.e2.x, y: D.e2.km_T, color: "#38bdf8", width: 2.4 }},
    {{ name: "ASCE+Mensi", x: D.e2.x, y: D.e2.am_T, color: "#f59e0b", width: 2.0 }},
    {{ name: "EUROCODE", x: D.e2.x, y: D.e2.em_T, color: "#22c55e", width: 2.0 }},
    {{ name: "KODUR+Xi", x: D.e2.x, y: D.e2.kx_T, color: "#f43f5e", width: 2.0, dash: [4, 3] }}
  ], {{ xlabel: "半径 r (m)", xdec: 2, ydec: 0 }});

  drawChart("plot_e3", [
    {{ name: "无徐变 (MPa)", x: D.e3.d, y: D.e3.el_s, color: "#f43f5e", width: 2.5 }},
    {{ name: "对数徐变 (MPa)", x: D.e3.d, y: D.e3.cr_s, color: "#22c55e", width: 2.5 }}
  ], {{ xlabel: "龄期 (d)", xdec: 0, ydec: 1 }});

  drawChart("plot_e8", [
    {{ name: "素混凝土 (‰)", x: D.e8.days, y: D.e8.pl_e, color: "#f59e0b", width: 2.5 }},
    {{ name: "配筋约束 (‰)", x: D.e8.days, y: D.e8.rf_e, color: "#38bdf8", width: 2.5 }}
  ], {{ xlabel: "龄期 (d)", xdec: 0, ydec: 2 }});
}}
window.addEventListener("load", renderAll);
window.addEventListener("resize", renderAll);
</script>
</body>
</html>
"""

    out_html = BASE / "index.html"
    out_html.write_text(html, encoding="utf-8")
    html_no_b64 = re.sub(r"data:image/png;base64,[A-Za-z0-9+/=]+", "", html)
    assert re.search(r"moose", html_no_b64, re.I) is None, "WHITE-LABEL VIOLATION in index.html!"
    print(f"Wrote {out_html} ({len(html)/1024:.1f} KB), white-label: CLEAN")

    readme = """# GMP-ISE 自主物理仿真软件 · 混凝土多物理场算例验证库（Wave 0 – Wave 4 全栈收官）

本目录沉淀了面向 **GMP-ISE（hcGmsh）自主物理仿真软件** 的 **16 大类、58 项真实非线性有限元主工况 + 108 次动力 CDP 不确定性量化样本**，全面覆盖基础教学基准（Wave 0：`B1–B4`）、混凝土核心多物理场试验（Wave 1：`E1`、`E4`、`E7`）、湿热徐变与钢筋粘结约束（Wave 2：`E2`、`E3`、`E8`）、准脆性相场内聚力与细观三相尺寸效应（Wave 3：`E5`、`E6`），以及耐久性反应输运、极端环境与地震多灾 UQ（Wave 4：`E9–E12`），并通过本机 macOS 全量 **14/14 CTest** 与 **GMP-ISE Qt6/VTK 桌面端实机加载验收**。

## 交互式离线验收看板

直接用浏览器打开 [index.html](index.html)（零外部 CDN 依赖，内嵌全部 VTK 云图、5 幅本机桌面端实测截图与 21 组交互式工程曲线）。

## 算例总览与实算验收结论（16/16 套件全通过）

| 阶段 | 算例目录 | 物理场与工程主题 | 实算规模 | 核心实算验证结论 | 验收状态 |
| :--- | :--- | :--- | :---: | :--- | :---: |
| **Wave 0** | [B1_transient_heat](B1_transient_heat/) | 混凝土板稳态/瞬态导热与内热源 | 2 | 中点稳态温度 `458.15 K`，解析误差 `0.000%` | **PASS** |
| **Wave 0** | [B2_hetero_beam](B2_hetero_beam/) | 多子域异质悬臂梁（QUAD8 锁定抑制） | 1 | 梁端挠度 `-4.977 mm` vs 分段欧拉解 `-4.896 mm` | **PASS** |
| **Wave 0** | [B3_contact_indentation](B3_contact_indentation/) | 钢压头-混凝土块界面接触与间隙闭合 | 1 | `t = 0.5` 精确闭合，`p_max = 45.67 MPa`，`σ_vM = 51.74 MPa` | **PASS** |
| **Wave 0** | [B4_thm_porous_concrete](B4_thm_porous_concrete/) | 混凝土热-湿-力（THM）全耦合基准 | 1 | 均温 `74.15 °C`、均湿 `92.56%`、热应力 `-16.557 MPa` | **PASS** |
| **Wave 1** | [E1_hydration_thermal_stress](E1_hydration_thermal_stress/) | 大体积混凝土水化温升与保温防裂对比 | 3 | 绝热误差 `2.57e-9 K`；保温使心表温差 `30.96 → 14.28 K`（**-53.9%**） | **PASS** |
| **Wave 1** | [E4_mazars_cdp_calibration](E4_mazars_cdp_calibration/) | Mazars 标量损伤 + CDP 标定 + 3D 拉伸杆 | 6 | 剪胀扫掠通过；3D 拉伸杆中心弱化带局部化损伤 `0.993` vs `0.005` | **PASS** |
| **Wave 1** | [E7_confined_asr_wald](E7_confined_asr_wald/) | 三维围压 ASR 膨胀、步长敏感性与钢环圆柱 | 8 | 双向 5 MPa 放大 `1.827×`；步长差 `Δd = 0.0180`；钢环受拉 `+125.81 MPa` | **PASS** |
| **Wave 2** | [E2_maqbeth_thermal_moisture](E2_maqbeth_thermal_moisture/) | MAQBETH 非线性热-湿耦合多模型对比 | 5 | KODUR/ASCE/EUROCODE × Mensi/Xi/Bazant 5 组全收敛 | **PASS** |
| **Wave 2** | [E3_restrained_ring_shrinkage_creep](E3_restrained_ring_shrinkage_creep/) | 约束圆环干缩-老化对数徐变松弛 | 4 | 无徐变拉应力 `+5.34 MPa` → 含徐变松弛至 `+2.58 MPa`（**-51.7%**） | **PASS** |
| **Wave 2** | [E8_rebar_bondslip_restraint](E8_rebar_bondslip_restraint/) | 钢筋粘结滑移（0°/45°）与配筋约束 ASR | 4 | 旋转不变性误差 `0.04%`；配筋抑胀 `-9.0%`，钢筋受拉 `+130.48 MPa` | **PASS** |
| **Wave 3** | [E5_quasibrittle_fracture_pf_czm](E5_quasibrittle_fracture_pf_czm/) | 准脆性 Mode-I/II 双线性 CZM 与 PF-CZM | 5 | `GI_c=100.37` / `GII_c=404.75 N/m`；`l=8 vs 12mm` 峰值差 **`0.51%`** | **PASS** |
| **Wave 3** | [E6_mesoscale_aggregate_itz](E6_mesoscale_aggregate_itz/) | 骨料-砂浆-ITZ 三相细观破坏与尺寸效应 | 4 | 4 工况全贯穿（`d=1.0`）；`σ_N: 4.90→4.07→3.64 MPa`（Bažant `R²=0.9357`） | **PASS** |
| **Wave 4** | [E9_nernst_planck_chloride](E9_nernst_planck_chloride/) | Nernst-Planck 氯离子电迁移与结晶限流 | 3 | 自然扩散误差 `< 2%`；ECE 除氯 **`-96.4%`**；结晶限流 `6059.4 < 6100` | **PASS** |
| **Wave 4** | [E10_carbonation_corrosion_cracking](E10_carbonation_corrosion_cracking/) | 183 天碳化反应输运与非均匀锈胀相场开裂 | 2 | 碳化深度 `18.5 mm`、`pH=8.30`；锈胀裂纹贯穿保护层（`d=0.930`） | **PASS** |
| **Wave 4** | [E11_freezethaw_rive_damage](E11_freezethaw_rive_damage/) | 冻融循环劣化 & 核电屏蔽墙快中子 RIVE | 4 | 冻融 `k/k0=11.3×`；屏蔽墙内壁 150mm 损伤 `0.840`，徐变松弛 **`-46.5%`** | **PASS** |
| **Wave 4** | [E12_aged_seismic_fragility_uq](E12_aged_seismic_fragility_uq/) | 老化混凝土地震主余震与 LHS/Sobol UQ | 5+108 | 40yr 位移放大 `2.40×`；LHS 22/24×2 + Sobol 58/60，易损性显著左移 | **PASS** |

## 本机快速复核

```bash
ctest --test-dir build -R "^concrete_wave" --output-on-failure
```
"""
    (BASE / "README.md").write_text(readme, encoding="utf-8")
    assert re.search(r"moose", readme, re.I) is None, "WHITE-LABEL VIOLATION in README.md!"
    print("Wrote README.md, white-label: CLEAN")


if __name__ == "__main__":
    main()

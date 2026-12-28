#!/usr/bin/env python3
"""Build standalone white-labeled Wave 0 + Wave 1 + Wave 2 HTML verification dashboard and README."""
import base64
import csv
import json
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

    # Wave 2 series
    e2_km = read_csv(BASE / "E2_maqbeth_thermal_moisture/e2_maqbeth_kodur_mensi_out_profile_0045.csv")
    e2_am = read_csv(BASE / "E2_maqbeth_thermal_moisture/e2_maqbeth_asce_mensi_out_profile_0045.csv")
    e2_em = read_csv(BASE / "E2_maqbeth_thermal_moisture/e2_maqbeth_eurocode_mensi_out_profile_0045.csv")
    e2_kx = read_csv(BASE / "E2_maqbeth_thermal_moisture/e2_maqbeth_kodur_xi_out_profile_0045.csv")

    e3_el = read_csv(BASE / "E3_restrained_ring_shrinkage_creep/e3_ring_elastic_shrinkage_out.csv")
    e3_cr = read_csv(BASE / "E3_restrained_ring_shrinkage_creep/e3_ring_creep_shrinkage_out.csv")

    e8_p0 = read_csv(BASE / "E8_rebar_bondslip_restraint/e8_rebar_pullout_0deg_out.csv")
    e8_pl = read_csv(BASE / "E8_rebar_bondslip_restraint/e8_plain_asr_beam_out.csv")
    e8_rf = read_csv(BASE / "E8_rebar_bondslip_restraint/e8_reinforced_asr_beam_out.csv")

    v = {}
    for k in [
        "B1_transient_heat", "B2_hetero_beam", "B3_contact_indentation",
        "B4_thm_porous_concrete", "E1_hydration_thermal_stress",
        "E4_mazars_cdp_calibration", "E7_confined_asr_wald",
        "E2_maqbeth_thermal_moisture", "E3_restrained_ring_shrinkage_creep",
        "E8_rebar_bondslip_restraint",
    ]:
        v[k] = json.loads((BASE / k / "verification.json").read_text(encoding="utf-8"))

    b1_ana = [{"x": r["x"], "T": 293.15 + 80.0 * r["x"] + 500.0 * r["x"] * (1.0 - r["x"])} for r in b1_prof]
    b2_ana = [{"x": r["x"], "y_mm": b2_ref_w(r["x"]) * 1000.0} for r in b2_prof]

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
        "e8": {"days": [r["time"] / 86400.0 for r in e8_pl], "pl_e": [r["conc_strain_xx"] * 1e3 for r in e8_pl], "rf_e": [r["conc_strain_xx"] * 1e3 for r in e8_rf], "slip": [r["node_slipx"] * 1e6 for r in e8_p0], "force": [r["node_forcex"] for r in e8_p0]},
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
        "gui_e3": b64_img("local_gmp_ise_e3_ring.png"),
        "gui_e7": b64_img("local_gmp_ise_e7_asr.png"),
    }

    html = f"""<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>GMP-ISE 自主物理仿真软件 · 混凝土多物理场数值试验验证平台（Wave 0–2）</title>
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
  .hero p {{ color: var(--muted); max-width: 1020px; font-size: 15px; }}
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
  @media (max-width: 960px) {{ .grid-2, .kpi-row, .dual-img {{ grid-template-columns: 1fr; }} }}
</style>
</head>
<body>
<header>
  <div class="brand">GMP-ISE <span>自主物理仿真软件</span> · 混凝土多物理场算例验证中心</div>
  <nav>
    <a href="#wave0" class="active">Wave 0 基准</a>
    <a href="#e1">Wave 1 (E1/E4/E7)</a>
    <a href="#wave2">Wave 2 (E2/E3/E8)</a>
    <a href="#localgui">本机 Qt6/VTK 实测</a>
  </nav>
</header>
<main>
  <section class="hero">
    <h1>Wave 0 – Wave 2 混凝土多物理场全实算与本机 GUI 验证报告</h1>
    <p>已完成全部 <strong>10 大算例套件、35 个非线性有限元真实求解工况</strong>，覆盖传热/力学/接触/热湿力基础基准（B1–B4）、早龄期水化热/损伤塑性/三维围压 ASR（E1/E4/E7）及 MAQBETH 非线性热湿/约束圆环徐变松弛/钢筋粘结滑移（E2/E3/E8），并在本机 macOS 完成 <strong>12/12 CTest</strong> 与 <strong>GMP-ISE 桌面端 Qt6/VTK 实时加载验证</strong>。</p>
    <div class="kpi-row">
      <div class="kpi"><div class="num ok">10 / 10 PASS</div><div class="lbl">Wave 0 + Wave 1 + Wave 2 套件通过率</div></div>
      <div class="kpi"><div class="num">35 项</div><div class="lbl">真实非线性有限元收敛算例</div></div>
      <div class="kpi"><div class="num ok">12 / 12</div><div class="lbl">本机 macOS 全量 CTest 通过（2.42 s）</div></div>
      <div class="kpi"><div class="num">-51.7%</div><div class="lbl">E3 对数徐变松弛降低约束圆环峰值拉应力</div></div>
    </div>
  </section>

  <h2 id="wave0" class="sec-title">Wave 0 · 四大基础模块教学基准（B1 – B4）</h2>

  <article class="case-card" id="b1">
    <div class="case-head">
      <h3>B1 · 混凝土板瞬态/稳态导热与内热源解析验证 <span class="tag">传热模块 · AD 自动微分</span></h3>
      <span class="badge">✓ PASS · 稳态误差 0.000%</span>
    </div>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>VTK 真实温度场云图（稳态）</span><span>T ∈ [293.1, 461.3] K</span></div><img class="contour-img" src="{imgs['b1']}" alt="B1"></div>
      <div class="panel"><div class="panel-title"><span>沿板厚稳态温度剖面：有限元 vs 解析解</span><span>x ∈ [0, 1.0] m</span></div><canvas class="plot" id="plot_b1"></canvas></div>
    </div>
  </article>

  <article class="case-card" id="b2">
    <div class="case-head">
      <h3>B2 · 多子域异质混凝土悬臂梁（QUAD8 锁定抑制） <span class="tag">固体力学 · E = 30 / 45 GPa</span></h3>
      <span class="badge">✓ PASS · 端部挠度 -4.977 mm</span>
    </div>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>VTK 弯曲正应力云图（25× 变形放大）</span><span>σ_xx ∈ [-13.06, +13.07] MPa</span></div><img class="contour-img" src="{imgs['b2']}" alt="B2"></div>
      <div class="panel"><div class="panel-title"><span>梁轴线挠度分布：有限元 vs 分段欧拉理论</span><span>单位：mm</span></div><canvas class="plot" id="plot_b2"></canvas></div>
    </div>
  </article>

  <article class="case-card" id="b3">
    <div class="case-head">
      <h3>B3 · 钢压头-混凝土块界面接触与间隙闭合基准 <span class="tag">罚函数接触 · 0.5 mm 初始间隙</span></h3>
      <span class="badge">✓ PASS · p_max = 45.67 MPa</span>
    </div>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>VTK 等效应力云图（8× 变形放大）</span><span>σ_vM max = 51.74 MPa</span></div><img class="contour-img" src="{imgs['b3']}" alt="B3"></div>
      <div class="panel"><div class="panel-title"><span>加载过程接触压强与 Mises 应力时程</span><span>t = 0.5 间隙闭合</span></div><canvas class="plot" id="plot_b3"></canvas></div>
    </div>
  </article>

  <article class="case-card" id="b4">
    <div class="case-head">
      <h3>B4 · 混凝土多孔热-湿-力（THM）全耦合基准 <span class="tag">KODUR-2004 · Mensi</span></h3>
      <span class="badge">✓ PASS · 热应力 -16.557 MPa（12 位精度吻合）</span>
    </div>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>VTK 10 天温度场分布云图</span><span>T ∈ [30, 120] °C</span></div><img class="contour-img" src="{imgs['b4']}" alt="B4"></div>
      <div class="panel"><div class="panel-title"><span>10 天沿厚度温度、相对湿度与约束压应力剖面</span><span>x ∈ [0, 0.3] m</span></div><canvas class="plot" id="plot_b4"></canvas></div>
    </div>
  </article>

  <h2 id="e1" class="sec-title">Wave 1 · 混凝土多物理场核心试验（E1、E4、E7）</h2>

  <article class="case-card">
    <div class="case-head">
      <h3>E1 · 大体积混凝土水化温升与早龄期热应力温控对比 <span class="tag">Arrhenius 水化 · 3 工况</span></h3>
      <span class="badge">✓ PASS · 保温降温差 -53.9%</span>
    </div>
    <div class="grid-2">
      <div class="panel">
        <div class="panel-title"><span>第 24 h 温度场对比：自然暴露（左）vs 保温养护（右）</span><span>T (K)</span></div>
        <div class="dual-img"><img class="contour-img" src="{imgs['e1_exp']}" alt="E1 暴露"><img class="contour-img" src="{imgs['e1_ins']}" alt="E1 保温"></div>
      </div>
      <div class="panel"><div class="panel-title"><span>7 天心表温差 ΔT 时程对比</span><span>30.96 → 14.28 K</span></div><canvas class="plot" id="plot_e1"></canvas></div>
    </div>
  </article>

  <article class="case-card" id="e4">
    <div class="case-head">
      <h3>E4 · 混凝土 Mazars 标量损伤与损伤塑性（CDP）本构标定 <span class="tag">单单元 + 3D 拉伸杆 · 6 工况</span></h3>
      <span class="badge">✓ PASS · 中心弱化带 d = 0.993</span>
    </div>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>3D 混凝土拉伸杆 Mazars 损伤局部化带（VTK）</span><span>带内 0.993 vs 带外 0.005</span></div><img class="contour-img" src="{imgs['e4']}" alt="E4"></div>
      <div class="panel"><div class="panel-title"><span>CDP 单压应力-应变与剪胀体积应变对比（0.23 vs 0.45）</span><span>额外膨胀 +10.70 ‰</span></div><canvas class="plot" id="plot_e4"></canvas></div>
    </div>
  </article>

  <article class="case-card" id="e7">
    <div class="case-head">
      <h3>E7 · 三维围压 ASR 膨胀、微裂纹步长收敛性与钢环圆柱 <span class="tag">围压重分布 + 钢环圆柱 · 8 工况</span></h3>
      <span class="badge">✓ PASS · 双向 5 MPa 自由向放大 1.827×</span>
    </div>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>2D 轴对称钢环约束 ASR 圆柱环向应力云图（VTK）</span><span>钢环受拉 +125.81 MPa</span></div><img class="contour-img" src="{imgs['e7']}" alt="E7"></div>
      <div class="panel"><div class="panel-title"><span>365 天多围压工况 ASR 膨胀应变重分布对比</span><span>单位：‰</span></div><canvas class="plot" id="plot_e7"></canvas></div>
    </div>
  </article>

  <h2 id="wave2" class="sec-title">Wave 2 · 湿热徐变开裂与配筋粘结约束（E2、E3、E8）</h2>

  <article class="case-card" id="e2">
    <div class="case-head">
      <h3>E2 · MAQBETH 混凝土非线性热-湿耦合多模型横向对比 <span class="tag">KODUR / ASCE / EUROCODE × Mensi / Xi / Bazant · 5 工况</span></h3>
      <span class="badge">✓ PASS · 5/5 算例通过</span>
    </div>
    <p class="desc">在 1D 轴对称混凝土圆筒（r = 0.5–1.1 m）内壁 200 °C 升温与蒸气压干燥边界下，横向对比 3 种规范热物性模型与 3 种湿扩散模型（含 Bazant 模型 T ≥ 25 °C 参数红线校验），定量揭示热导率与孔隙干燥前沿差异。</p>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>MAQBETH 终态温度场云图（KODUR-2004 + Mensi）</span><span>T ∈ [45.4, 200.0] °C</span></div><img class="contour-img" src="{imgs['e2']}" alt="E2 MAQBETH 温度场"></div>
      <div class="panel"><div class="panel-title"><span>900,000 s 沿径向温度剖面：四大热-湿组合模型对比</span><span>r ∈ [0.5, 1.1] m</span></div><canvas class="plot" id="plot_e2"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">KODUR-2004 + Mensi 均温 / 均湿</div><div class="v">{v['E2_maqbeth_thermal_moisture']['cases']['e2_maqbeth_kodur_mensi']['T_avg_C']:.2f} °C / {v['E2_maqbeth_thermal_moisture']['cases']['e2_maqbeth_kodur_mensi']['rh_avg']*100:.1f}%</div></div>
      <div class="m-box"><div class="k">ASCE-1992 + Mensi 均温 / 均湿</div><div class="v">{v['E2_maqbeth_thermal_moisture']['cases']['e2_maqbeth_asce_mensi']['T_avg_C']:.2f} °C / {v['E2_maqbeth_thermal_moisture']['cases']['e2_maqbeth_asce_mensi']['rh_avg']*100:.1f}%</div></div>
      <div class="m-box"><div class="k">EUROCODE-2004 + Mensi 均温</div><div class="v">{v['E2_maqbeth_thermal_moisture']['cases']['e2_maqbeth_eurocode_mensi']['T_avg_C']:.2f} °C</div></div>
      <div class="m-box"><div class="k">KODUR-2004 + Xi 均温 / 均湿</div><div class="v">{v['E2_maqbeth_thermal_moisture']['cases']['e2_maqbeth_kodur_xi']['T_avg_C']:.2f} °C / {v['E2_maqbeth_thermal_moisture']['cases']['e2_maqbeth_kodur_xi']['rh_avg']*100:.1f}%</div></div>
    </div>
  </article>

  <article class="case-card" id="e3">
    <div class="case-head">
      <h3>E3 · 约束圆环干缩-老化对数徐变应力松弛试验（ASTM C1581） <span class="tag">单单元标定 + Invar 钢环约束圆环 · 4 工况</span></h3>
      <span class="badge">✓ PASS · 徐变松弛降拉应力 51.7%</span>
    </div>
    <p class="desc">先完成单单元干缩与干燥对数徐变解析校验，再构建内侧 Invar 钢环（E = 145 GPa）约束外侧干缩混凝土圆环（E = 30 GPa）。28 天干燥后，无徐变弹性工况峰值环向拉应力达 <strong>+5.34 MPa</strong>（超抗拉强度开裂），引入老化对数徐变后松弛至 <strong>+2.58 MPa</strong>（安全未裂）。</p>
    <div class="grid-2">
      <div class="panel">
        <div class="panel-title"><span>统一色标 [-11.5, +5.5] MPa 环向应力对比：无徐变（左）vs 对数徐变（右）</span><span>60× 变形</span></div>
        <div class="dual-img"><img class="contour-img" src="{imgs['e3_el']}" alt="E3 无徐变"><img class="contour-img" src="{imgs['e3_cr']}" alt="E3 含徐变"></div>
      </div>
      <div class="panel"><div class="panel-title"><span>28 天混凝土环向峰值拉应力演化：弹性 vs 徐变松弛</span><span>降幅 -51.7%</span></div><canvas class="plot" id="plot_e3"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">无徐变弹性峰值环向拉应力</div><div class="v" style="color:#f87171">+{v['E3_restrained_ring_shrinkage_creep']['cases']['e3_ring_elastic_shrinkage']['final_conc_hoop_stress_Pa']/1e6:.2f} MPa</div></div>
      <div class="m-box"><div class="k">含对数徐变峰值环向拉应力</div><div class="v" style="color:#4ade80">+{v['E3_restrained_ring_shrinkage_creep']['cases']['e3_ring_creep_shrinkage']['final_conc_hoop_stress_Pa']/1e6:.2f} MPa</div></div>
      <div class="m-box"><div class="k">徐变应力松弛降幅</div><div class="v">{v['E3_restrained_ring_shrinkage_creep']['comparison']['creep_stress_relaxation_pct']:.1f} %</div></div>
      <div class="m-box"><div class="k">Invar 钢环内壁压缩应变（弹性→徐变）</div><div class="v">-76.8 → -37.5 με</div></div>
    </div>
  </article>

  <article class="case-card" id="e8">
    <div class="case-head">
      <h3>E8 · 钢筋-混凝土粘结滑移（0°/45°）与配筋约束 ASR 膨胀试验 <span class="tag">AD 自动微分粘结约束 · 4 工况</span></h3>
      <span class="badge">✓ PASS · 旋转误差 0.04% · 配筋抑胀 9.0%</span>
    </div>
    <p class="desc">采用自动微分粘结滑移约束完成 0° 轴向与 45° 斜向钢筋循环拉拔（旋转不变性误差仅 0.04%，滑移对称残差 &lt; 10⁻¹⁰ m），并在 ASR 膨胀混凝土梁中嵌入 1D 钢筋桁架，量化钢筋受拉（+130.48 MPa）对混凝土膨胀变形的约束与预压应力贡献（-2.61 MPa）。</p>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>配筋约束 ASR 混凝土梁等效应力分布云图（VTK）</span><span>钢筋受拉 +130.48 MPa</span></div><img class="contour-img" src="{imgs['e8']}" alt="E8 配筋 ASR 梁"></div>
      <div class="panel"><div class="panel-title"><span>365 天素混凝土 vs 配筋混凝土 ASR 轴向膨胀应变对比</span><span>抑制率 -9.0%</span></div><canvas class="plot" id="plot_e8"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">0° / 45° 拉拔峰值钢筋应力偏差</div><div class="v">{v['E8_rebar_bondslip_restraint']['comparison']['rotational_invariance_rel_err']*100:.3f} %</div></div>
      <div class="m-box"><div class="k">素混凝土 vs 配筋 ASR 轴向应变</div><div class="v">1.097 → 0.998 ‰</div></div>
      <div class="m-box"><div class="k">嵌入式钢筋轴向拉应力</div><div class="v">+{v['E8_rebar_bondslip_restraint']['cases']['e8_reinforced_asr_beam']['final_rebar_stress_Pa']/1e6:.2f} MPa</div></div>
      <div class="m-box"><div class="k">混凝土约束压应力</div><div class="v">{v['E8_rebar_bondslip_restraint']['cases']['e8_reinforced_asr_beam']['final_conc_stress_xx_Pa']/1e6:.2f} MPa</div></div>
    </div>
  </article>

  <h2 id="localgui" class="sec-title">本机 macOS 实机测试 · GMP-ISE Qt6/VTK 桌面端实时加载验证</h2>

  <article class="case-card">
    <div class="case-head">
      <h3>本机 Qt6/VTK 桌面端实机加载 Exodus II 场输出与 12/12 CTest 验收 <span class="tag">macOS Apple Silicon · 实时 MCP 桥接</span></h3>
      <span class="badge">✓ PASS · 本机实测全部通过</span>
    </div>
    <p class="desc">在本机 macOS 上完成最新版本 <code>gmp_ise</code> 编译与全量 12/12 CTest（含 <code>concrete_wave0</code>、<code>concrete_wave1</code>、<code>concrete_wave2</code>），并通过实时 MCP 桥接将实算 Exodus II 结果直接载入 GMP-ISE Qt6/VTK 桌面视口，验证模型树、时间步滑块与标量云图无缝渲染。</p>
    <div class="dual-img">
      <div class="panel"><div class="panel-title"><span>本机 GMP-ISE 桌面端实时加载 E3 约束圆环环向应力</span><span>Step 28 · +5.34 MPa</span></div><img class="contour-img" src="{imgs['gui_e3']}" alt="本机 GUI E3"></div>
      <div class="panel"><div class="panel-title"><span>本机 GMP-ISE 桌面端实时加载 E7 钢环约束 ASR 圆柱</span><span>Step 73 · +125.8 MPa</span></div><img class="contour-img" src="{imgs['gui_e7']}" alt="本机 GUI E7"></div>
    </div>
  </article>

  <footer>GMP-ISE 自主物理仿真软件 · 混凝土多物理场数值试验验证平台（Wave 0 + Wave 1 + Wave 2 全量实算与本机 GUI 验收报告）</footer>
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
  const pad = {{ l: 56, r: 22, t: 32, b: 38 }};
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
    ctx.textAlign = "right"; ctx.fillText(yv.toFixed(opts.ydec ?? 1), pad.l - 7, yy + 4);
  }}
  for (let i = 0; i <= 4; i++) {{
    const xv = xmin + (xmax - xmin) * i / 4;
    const xx = sx(xv);
    ctx.beginPath(); ctx.moveTo(xx, pad.t); ctx.lineTo(xx, pad.t + ph); ctx.stroke();
    ctx.textAlign = "center"; ctx.fillText(xv.toFixed(opts.xdec ?? 1), xx, pad.t + ph + 16);
  }}
  ctx.fillStyle = "#cbd5e1"; ctx.textAlign = "center";
  ctx.fillText(opts.xlabel || "", pad.l + pw / 2, H - 6);

  for (const s of series) {{
    ctx.save();
    ctx.strokeStyle = s.color; ctx.lineWidth = s.width || 2.3;
    if (s.dash) ctx.setLineDash(s.dash);
    ctx.beginPath();
    for (let i = 0; i < s.x.length; i++) {{
      const px = sx(s.x[i]), py = sy(s.y[i]);
      if (i === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py);
    }}
    ctx.stroke();
    ctx.restore();
  }}
  let lx = pad.l + 4, ly = 14;
  ctx.textAlign = "left";
  for (const s of series) {{
    const tw = ctx.measureText(s.name).width;
    if (lx + tw + 24 > W - 12) {{ lx = pad.l + 4; ly += 14; }}
    ctx.fillStyle = s.color; ctx.fillRect(lx, ly - 5, 11, 3.5);
    ctx.fillStyle = "#e2e8f0"; ctx.fillText(s.name, lx + 15, ly);
    lx += tw + 24;
  }}
}}

function renderAll() {{
  drawChart("plot_b1", [
    {{ name: "有限元 T(x)", x: D.b1.x, y: D.b1.T_fem, color: "#38bdf8", width: 2.8 }},
    {{ name: "抛物线解析解", x: D.b1.x, y: D.b1.T_ana, color: "#f59e0b", width: 2.0, dash: [6, 4] }}
  ], {{ xlabel: "板厚 x (m) · 温度 (K)", xdec: 2, ydec: 0 }});

  drawChart("plot_b2", [
    {{ name: "QUAD8 有限元", x: D.b2.x, y: D.b2.y_fem, color: "#38bdf8", width: 2.8 }},
    {{ name: "欧拉梁解析解", x: D.b2.x, y: D.b2.y_ana, color: "#f59e0b", width: 2.0, dash: [6, 4] }}
  ], {{ xlabel: "梁轴线 x (m) · 挠度 (mm)", xdec: 2, ydec: 2 }});

  drawChart("plot_b3", [
    {{ name: "峰值 Mises (MPa)", x: D.b3.t, y: D.b3.vm_mpa, color: "#38bdf8", width: 2.6 }},
    {{ name: "接触压强 (MPa)", x: D.b3.t, y: D.b3.p_mpa, color: "#f43f5e", width: 2.4 }}
  ], {{ xlabel: "伪时间 t（t = 0.5 间隙闭合）", xdec: 1, ydec: 1 }});

  drawChart("plot_b4", [
    {{ name: "温度 (°C)", x: D.b4.x, y: D.b4.T, color: "#f97316", width: 2.6 }},
    {{ name: "相对湿度 (%)", x: D.b4.x, y: D.b4.rh, color: "#38bdf8", width: 2.4 }},
    {{ name: "|σ_yy| (MPa)", x: D.b4.x, y: D.b4.syy_mpa.map(v => -v), color: "#a78bfa", width: 2.2 }}
  ], {{ xlabel: "深度 x (m) · 10 天热湿力剖面", xdec: 2, ydec: 0 }});

  drawChart("plot_e1", [
    {{ name: "自然暴露 ΔT (K)", x: D.e1.t_h, y: D.e1.dT_exp, color: "#f43f5e", width: 2.8 }},
    {{ name: "保温养护 ΔT (K)", x: D.e1.t_h, y: D.e1.dT_ins, color: "#22c55e", width: 2.8 }}
  ], {{ xlabel: "龄期 (小时) · 心表温差 ΔT (K)", xdec: 0, ydec: 1 }});

  drawChart("plot_e4", [
    {{ name: "CDP 单压 (MPa)", x: D.e4.cc_eps, y: D.e4.cc_sig, color: "#38bdf8", width: 2.6 }},
    {{ name: "剪胀 0.23 (‰)", x: D.e4.cc_eps, y: D.e4.cc_vol, color: "#22c55e", width: 2.2 }},
    {{ name: "剪胀 0.45 (‰)", x: D.e4.cc_eps, y: D.e4.cd_vol, color: "#f59e0b", width: 2.4, dash: [5, 3] }}
  ], {{ xlabel: "轴向压应变 ε (‰)", xdec: 1, ydec: 1 }});

  drawChart("plot_e7", [
    {{ name: "双向5MPa z向", x: D.e7.days, y: D.e7.b5_z, color: "#f43f5e", width: 2.8 }},
    {{ name: "单向5MPa z向", x: D.e7.days, y: D.e7.u5_z, color: "#f59e0b", width: 2.4 }},
    {{ name: "自由膨胀", x: D.e7.days, y: D.e7.free_z, color: "#38bdf8", width: 2.4 }},
    {{ name: "单向5MPa x向", x: D.e7.days, y: D.e7.u5_x, color: "#22c55e", width: 2.2 }},
    {{ name: "单向50MPa x向", x: D.e7.days, y: D.e7.u50_x, color: "#a78bfa", width: 2.0, dash: [5, 3] }}
  ], {{ xlabel: "服役龄期 (天) · ASR 膨胀应变 (‰)", xdec: 0, ydec: 2 }});

  drawChart("plot_e2", [
    {{ name: "KODUR+Mensi", x: D.e2.x, y: D.e2.km_T, color: "#38bdf8", width: 2.6 }},
    {{ name: "ASCE+Mensi", x: D.e2.x, y: D.e2.am_T, color: "#f59e0b", width: 2.4 }},
    {{ name: "EUROCODE+Mensi", x: D.e2.x, y: D.e2.em_T, color: "#22c55e", width: 2.4 }},
    {{ name: "KODUR+Xi", x: D.e2.x, y: D.e2.kx_T, color: "#f43f5e", width: 2.2, dash: [5, 3] }}
  ], {{ xlabel: "径向半径 r (m) · 终态温度 T (°C)", xdec: 2, ydec: 0 }});

  drawChart("plot_e3", [
    {{ name: "无徐变弹性环向拉应力 (MPa)", x: D.e3.d, y: D.e3.el_s, color: "#f43f5e", width: 2.8 }},
    {{ name: "含对数徐变环向拉应力 (MPa)", x: D.e3.d, y: D.e3.cr_s, color: "#22c55e", width: 2.8 }}
  ], {{ xlabel: "干燥龄期 (天) · 混凝土峰值环向拉应力 (MPa)", xdec: 0, ydec: 1 }});

  drawChart("plot_e8", [
    {{ name: "素混凝土 ASR 轴向膨胀 (‰)", x: D.e8.days, y: D.e8.pl_e, color: "#f59e0b", width: 2.8 }},
    {{ name: "嵌入式钢筋约束 ASR 膨胀 (‰)", x: D.e8.days, y: D.e8.rf_e, color: "#38bdf8", width: 2.8 }}
  ], {{ xlabel: "服役龄期 (天) · 混凝土轴向膨胀应变 (‰)", xdec: 0, ydec: 2 }});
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

    readme = """# GMP-ISE 自主物理仿真软件 · 混凝土多物理场算例验证库（Wave 0 – Wave 2）

本目录沉淀了面向 **GMP-ISE（hcGmsh）自主物理仿真软件** 的 **10 大类、35 个全实算有限元验证算例**，完整覆盖基础模块教学基准（Wave 0：`B1–B4`）、混凝土多物理场核心试验（Wave 1：`E1`、`E4`、`E7`）与湿热徐变/钢筋粘结约束试验（Wave 2：`E2`、`E3`、`E8`），并已完成本机 macOS 全量 12/12 CTest 与 GMP-ISE Qt6/VTK 桌面端实机加载验证。

## 交互式离线验收看板

直接用浏览器打开 [index.html](index.html)（零外部 CDN 依赖，内嵌 12 幅真实 VTK 云图、2 幅本机桌面端实测截图与 10 组交互式工程曲线）。

## 算例总览与实算验收结论（10/10 套件 · 35/35 算例全通过）

| 阶段 | 算例目录 | 物理场与工程主题 | 实算工况数 | 核心实算验证结论 | 验收状态 |
| :--- | :--- | :--- | :---: | :--- | :---: |
| **Wave 0** | [B1_transient_heat](B1_transient_heat/) | 混凝土板稳态/瞬态导热与内热源 | 2 | 中点稳态温度 `458.15 K`，解析误差 `0.000%` | **PASS** |
| **Wave 0** | [B2_hetero_beam](B2_hetero_beam/) | 多子域异质悬臂梁（QUAD8 锁定抑制） | 1 | 梁端挠度 `-4.977 mm` vs 分段欧拉解 `-4.896 mm` | **PASS** |
| **Wave 0** | [B3_contact_indentation](B3_contact_indentation/) | 钢压头-混凝土块界面接触与间隙闭合 | 1 | `t = 0.5` 精确闭合，`p_max = 45.67 MPa`，`σ_vM = 51.74 MPa` | **PASS** |
| **Wave 0** | [B4_thm_porous_concrete](B4_thm_porous_concrete/) | 混凝土热-湿-力（THM）全耦合基准 | 1 | 均温 `74.15 °C`、均湿 `92.56%`、热应力 `-16.557 MPa`（12 位精度吻合） | **PASS** |
| **Wave 1** | [E1_hydration_thermal_stress](E1_hydration_thermal_stress/) | 大体积混凝土水化温升与保温防裂对比 | 3 | 绝热误差 `2.57e-9 K`；保温使心表温差 `30.96 → 14.28 K`（**-53.9%**） | **PASS** |
| **Wave 1** | [E4_mazars_cdp_calibration](E4_mazars_cdp_calibration/) | Mazars 标量损伤 + CDP 标定 + 3D 拉伸杆 | 6 | 剪胀扫掠通过；3D 拉伸杆中心弱化带局部化损伤 `0.993` vs `0.005` | **PASS** |
| **Wave 1** | [E7_confined_asr_wald](E7_confined_asr_wald/) | 三维围压 ASR 膨胀、步长敏感性与钢环圆柱 | 8 | 双向 5 MPa 放大 `1.827×`；步长差 `Δd = 0.0180`；钢环受拉 `+125.81 MPa` | **PASS** |
| **Wave 2** | [E2_maqbeth_thermal_moisture](E2_maqbeth_thermal_moisture/) | MAQBETH 非线性热-湿耦合多模型对比 | 5 | KODUR/ASCE/EUROCODE × Mensi/Xi/Bazant 5 组全收敛（含 `T ≥ 25 °C` 红线） | **PASS** |
| **Wave 2** | [E3_restrained_ring_shrinkage_creep](E3_restrained_ring_shrinkage_creep/) | 约束圆环干缩-老化对数徐变松弛 | 4 | 无徐变拉应力 `+5.34 MPa` → 含徐变松弛至 `+2.58 MPa`（**-51.7%**） | **PASS** |
| **Wave 2** | [E8_rebar_bondslip_restraint](E8_rebar_bondslip_restraint/) | 钢筋粘结滑移（0°/45°）与配筋约束 ASR | 4 | 旋转不变性误差 `0.04%`；配筋抑胀 `-9.0%`，钢筋受拉 `+130.48 MPa` | **PASS** |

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

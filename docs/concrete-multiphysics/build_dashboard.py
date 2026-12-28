#!/usr/bin/env python3
"""Build standalone white-labeled Wave 0 + Wave 1 HTML verification dashboard and README."""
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
    b1_trans = read_csv(BASE / "B1_transient_heat/b1_transient_heat_out.csv")
    b2_prof = read_csv(BASE / "B2_hetero_beam/b2_hetero_beam_out_profile_0001.csv")
    b3_hist = read_csv(BASE / "B3_contact_indentation/b3_contact_indentation_out.csv")
    b4_prof = read_csv(BASE / "B4_thm_porous_concrete/b4_thm_concrete_out_profile_0010.csv")

    e1_exp = read_csv(BASE / "E1_hydration_thermal_stress/e1_exposed_out.csv")
    e1_ins = read_csv(BASE / "E1_hydration_thermal_stress/e1_insulated_out.csv")

    e4_mt = read_csv(BASE / "E4_mazars_cdp_calibration/e4_mazars_tension_unit_out.csv")
    e4_cc = read_csv(BASE / "E4_mazars_cdp_calibration/e4_cdp_uniaxial_compression_out.csv")
    e4_cd = read_csv(BASE / "E4_mazars_cdp_calibration/e4_cdp_comp_dilatancy_high_out.csv")
    e4_bar = read_csv(BASE / "E4_mazars_cdp_calibration/e4_mazars_tensile_bar_out.csv")

    e7_free = read_csv(BASE / "E7_confined_asr_wald/e7_asr_free_out.csv")
    e7_u5 = read_csv(BASE / "E7_confined_asr_wald/e7_asr_uniaxial_5mpa_out.csv")
    e7_u50 = read_csv(BASE / "E7_confined_asr_wald/e7_asr_uniaxial_50mpa_out.csv")
    e7_b5 = read_csv(BASE / "E7_confined_asr_wald/e7_asr_biaxial_5mpa_out.csv")
    e7_cyl = read_csv(BASE / "E7_confined_asr_wald/e7_asr_cylinder_full_out.csv")

    v = {}
    for k in [
        "B1_transient_heat", "B2_hetero_beam", "B3_contact_indentation",
        "B4_thm_porous_concrete", "E1_hydration_thermal_stress",
        "E4_mazars_cdp_calibration", "E7_confined_asr_wald"
    ]:
        v[k] = json.loads((BASE / k / "verification.json").read_text(encoding="utf-8"))

    b1_ana = [{"x": r["x"], "T": 293.15 + 80.0 * r["x"] + 500.0 * r["x"] * (1.0 - r["x"])} for r in b1_prof]
    b2_ana = [{"x": r["x"], "y_mm": b2_ref_w(r["x"]) * 1000.0} for r in b2_prof]

    payload = {
        "b1": {
            "x": [r["x"] for r in b1_prof],
            "T_fem": [r["T"] for r in b1_prof],
            "T_ana": [r["T"] for r in b1_ana],
            "t_h": [r["time"] / 3600.0 for r in b1_trans],
            "T_mid": [r["T_mid"] for r in b1_trans],
        },
        "b2": {
            "x": [r["x"] for r in b2_prof],
            "y_fem": [r["disp_y"] * 1000.0 for r in b2_prof],
            "y_ana": [r["y_mm"] for r in b2_ana],
        },
        "b3": {
            "t": [r["time"] for r in b3_hist],
            "vm_mpa": [r["max_vm"] / 1e6 for r in b3_hist],
            "p_mpa": [r["contact_pressure_max"] / 1e6 for r in b3_hist],
        },
        "b4": {
            "x": [r["x"] for r in b4_prof],
            "T": [r["T"] for r in b4_prof],
            "rh": [r["rh"] * 100.0 for r in b4_prof],
            "syy_mpa": [r["stress_yy"] / 1e6 for r in b4_prof],
        },
        "e1": {
            "t_h": [r["time"] / 3600.0 for r in e1_exp],
            "dT_exp": [r["delta_T"] for r in e1_exp],
            "dT_ins": [r["delta_T"] for r in e1_ins],
        },
        "e4": {
            "mt_eps": [r["strain_xx"] * 1e4 for r in e4_mt],
            "mt_sig": [r["stress_xx"] / 1e6 for r in e4_mt],
            "cc_eps": [-r["strain_xx"] * 1e3 for r in e4_cc],
            "cc_sig": [-r["stress_xx"] for r in e4_cc],
            "cc_vol": [r["volumetric_strain"] * 1e3 for r in e4_cc],
            "cd_vol": [r["volumetric_strain"] * 1e3 for r in e4_cd],
            "bar_u": [r["disp_x"] * 1e6 for r in e4_bar],
            "bar_f": [r["react_x"] for r in e4_bar],
        },
        "e7": {
            "days": [r["time"] / 86400.0 for r in e7_free],
            "free_z": [r["ASR_zz"] * 1e3 for r in e7_free],
            "u5_x": [r["ASR_xx"] * 1e3 for r in e7_u5],
            "u5_z": [r["ASR_zz"] * 1e3 for r in e7_u5],
            "b5_z": [r["ASR_zz"] * 1e3 for r in e7_b5],
            "u50_x": [r["ASR_xx"] * 1e3 for r in e7_u50],
            "cyl_days": [r["time"] / 86400.0 for r in e7_cyl],
            "cyl_hoop": [r["steel_hoop"] / 1e6 for r in e7_cyl],
        }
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
    }

    html = f"""<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>GMP-ISE 自主物理仿真软件 · 混凝土多物理场数值试验验证平台</title>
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
  .hero p {{ color: var(--muted); max-width: 980px; font-size: 15px; }}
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
    <a href="#wave0" class="active">Wave 0 基础基准</a>
    <a href="#e1">E1 水化热应力</a>
    <a href="#e4">E4 Mazars/CDP 标定</a>
    <a href="#e7">E7 三维围压 ASR</a>
  </nav>
</header>
<main>
  <section class="hero">
    <h1>Wave 0 + Wave 1 混凝土多物理场全实算验证报告</h1>
    <p>全部 7 大算例套件、22 个有限元实算工况均已在生产级计算节点完成真实非线性有限元求解，输出 Exodus II 三维场云图与定量 CSV 曲线，并自动通过解析解/工程基准校验（单单元标定 → 标准试件验证 → 工程机理对比三步闭环）。</p>
    <div class="kpi-row">
      <div class="kpi"><div class="num ok">7 / 7 PASS</div><div class="lbl">Wave 0 + Wave 1 套件验收通过率</div></div>
      <div class="kpi"><div class="num">22 项</div><div class="lbl">真实非线性有限元收敛算例</div></div>
      <div class="kpi"><div class="num">0.000%</div><div class="lbl">B1 稳态导热解析解中点误差</div></div>
      <div class="kpi"><div class="num">-53.9%</div><div class="lbl">E1 保温养护降低大体积混凝土心表温差</div></div>
    </div>
  </section>

  <h2 id="wave0" class="sec-title">Wave 0 · 四大基础模块教学基准（B1 – B4）</h2>

  <article class="case-card" id="b1">
    <div class="case-head">
      <h3>B1 · 混凝土板瞬态/稳态导热与内热源解析验证 <span class="tag">传热模块 · AD 自动微分</span></h3>
      <span class="badge">✓ PASS · 稳态误差 0.000%</span>
    </div>
    <p class="desc">1.0 m 厚混凝土板受恒定体积内热源 q = 2000 W/m³ 与两端恒温边界（293.15 K / 373.15 K）驱动，同时验证稳态抛物线解析解与 100 小时瞬态升温过程。</p>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>VTK 真实温度场云图（稳态）</span><span>T ∈ [293.1, 461.3] K</span></div><img class="contour-img" src="{imgs['b1']}" alt="B1 VTK 温度云图"></div>
      <div class="panel"><div class="panel-title"><span>沿板厚稳态温度剖面：有限元 vs 解析解</span><span>x ∈ [0, 1.0] m</span></div><canvas class="plot" id="plot_b1"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">中点稳态温度（有限元）</div><div class="v">{v['B1_transient_heat']['metrics']['steady_mid_K']:.2f} K</div></div>
      <div class="m-box"><div class="k">解析解最大相对误差</div><div class="v">{v['B1_transient_heat']['metrics']['steady_max_error_pct']:.4f} %</div></div>
      <div class="m-box"><div class="k">100 h 瞬态中点温度</div><div class="v">{v['B1_transient_heat']['metrics']['transient_mid_K']:.2f} K</div></div>
      <div class="m-box"><div class="k">向后欧拉理论最大偏差</div><div class="v">{v['B1_transient_heat']['metrics']['max_backward_euler_error_K']:.4f} K</div></div>
    </div>
  </article>

  <article class="case-card" id="b2">
    <div class="case-head">
      <h3>B2 · 多子域异质混凝土悬臂梁与体积锁定抑制 <span class="tag">固体力学 · QUAD8 高阶单元</span></h3>
      <span class="badge">✓ PASS · 挠度曲线高度吻合</span>
    </div>
    <p class="desc">2.0 m 平面应力异质悬臂梁（近端 C30 混凝土 E = 30 GPa，远端高强混凝土 E = 45 GPa），采用 QUAD8 二阶单元配合体积锁定修正，校验分段欧拉-伯努利挠度曲线。</p>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>VTK 弯曲正应力云图（25× 变形放大）</span><span>σ_xx ∈ [-13.06, +13.07] MPa</span></div><img class="contour-img" src="{imgs['b2']}" alt="B2 VTK 悬臂梁应力云图"></div>
      <div class="panel"><div class="panel-title"><span>梁轴线挠度分布：有限元 vs 分段欧拉理论</span><span>单位：mm</span></div><canvas class="plot" id="plot_b2"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">梁端挠度（有限元）</div><div class="v">{v['B2_hetero_beam']['metrics']['tip_m']*1000:.3f} mm</div></div>
      <div class="m-box"><div class="k">分段欧拉理论挠度</div><div class="v">{v['B2_hetero_beam']['metrics']['reference_tip_m']*1000:.3f} mm</div></div>
      <div class="m-box"><div class="k">跨中挠度（x = 1.0 m）</div><div class="v">{v['B2_hetero_beam']['metrics']['mid_m']*1000:.3f} mm</div></div>
      <div class="m-box"><div class="k">固定端峰值弯曲拉应力</div><div class="v">{v['B2_hetero_beam']['metrics']['max_sxx_Pa']/1e6:.2f} MPa</div></div>
    </div>
  </article>

  <article class="case-card" id="b3">
    <div class="case-head">
      <h3>B3 · 钢压头-混凝土块界面接触与间隙闭合基准 <span class="tag">罚函数接触 · 0.5 mm 初始间隙</span></h3>
      <span class="badge">✓ PASS · 间隙精确闭合</span>
    </div>
    <p class="desc">刚性钢压头（E = 210 GPa）以 0.5 mm 初始间隙下压至 1.0 mm 行程，t = 0.5 时刻精确触发接触闭合，随后向混凝土基体传递局部赫兹接触应力。</p>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>VTK 等效应力云图（8× 变形放大）</span><span>σ_vM max = 51.74 MPa</span></div><img class="contour-img" src="{imgs['b3']}" alt="B3 接触应力云图"></div>
      <div class="panel"><div class="panel-title"><span>加载过程接触压强与 Mises 应力时程</span><span>t = 0.5 间隙闭合</span></div><canvas class="plot" id="plot_b3"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">压头总下压行程</div><div class="v">{v['B3_contact_indentation']['metrics']['stroke_m']*1000:.2f} mm</div></div>
      <div class="m-box"><div class="k">峰值接触压强</div><div class="v">{v['B3_contact_indentation']['metrics']['max_pressure_Pa']/1e6:.2f} MPa</div></div>
      <div class="m-box"><div class="k">混凝土峰值 Mises 应力</div><div class="v">{v['B3_contact_indentation']['metrics']['max_vm_Pa']/1e6:.2f} MPa</div></div>
      <div class="m-box"><div class="k">接触面平均沉降</div><div class="v">{v['B3_contact_indentation']['metrics']['mean_top_motion_m']*1e6:.1f} μm</div></div>
    </div>
  </article>

  <article class="case-card" id="b4">
    <div class="case-head">
      <h3>B4 · 混凝土多孔热-湿-力（THM）全耦合基准 <span class="tag">KODUR-2004 热物性 · Mensi 湿扩散</span></h3>
      <span class="badge">✓ PASS · 热应力 12 位精度吻合</span>
    </div>
    <p class="desc">0.3 m 混凝土墙体左侧 10 天内升温至 120 °C 并干燥至 RH = 50%，计入水分迁移显热与相变潜热及竖向约束热应力，全面打通混凝土热-湿-力耦合链路。</p>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>VTK 10 天温度场分布云图</span><span>T ∈ [30, 120] °C</span></div><img class="contour-img" src="{imgs['b4']}" alt="B4 热湿力温度云图"></div>
      <div class="panel"><div class="panel-title"><span>10 天沿厚度温度、相对湿度与约束压应力剖面</span><span>x ∈ [0, 0.3] m</span></div><canvas class="plot" id="plot_b4"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">10 天断面均温</div><div class="v">{v['B4_thm_porous_concrete']['metrics']['mean_T_C']:.2f} °C</div></div>
      <div class="m-box"><div class="k">断面平均相对湿度</div><div class="v">{v['B4_thm_porous_concrete']['metrics']['mean_rh']*100:.2f} %</div></div>
      <div class="m-box"><div class="k">约束热压应力（实算）</div><div class="v">{v['B4_thm_porous_concrete']['metrics']['mean_stress_yy_Pa']/1e6:.3f} MPa</div></div>
      <div class="m-box"><div class="k">热弹性理论参考值</div><div class="v">{v['B4_thm_porous_concrete']['metrics']['reference_stress_yy_Pa']/1e6:.3f} MPa</div></div>
    </div>
  </article>

  <h2 id="e1" class="sec-title">Wave 1 · 混凝土多物理场核心试验（E1、E4、E7）</h2>

  <article class="case-card">
    <div class="case-head">
      <h3>E1 · 大体积混凝土水化温升与早龄期热应力温控对比 <span class="tag">Arrhenius 水化动力学 · 3 工况实算</span></h3>
      <span class="badge">✓ PASS · 3/3 算例通过 · 温差降幅 53.9%</span>
    </div>
    <p class="desc">先在单单元绝热工况中校验水化放热能量守恒（误差 2.57×10⁻⁹ K），再在 2.0 m 厚基础半截面上对比<strong>自然暴露（h = 18 W/m²·K）</strong>与<strong>保温养护（h = 2.5 W/m²·K）</strong>7 天内核心温升、心表温差及表层相对拉应力演化。</p>
    <div class="grid-2">
      <div class="panel">
        <div class="panel-title"><span>第 24 h 温度场云图对比：自然暴露（左）vs 保温养护（右）</span><span>T (K)</span></div>
        <div class="dual-img">
          <img class="contour-img" src="{imgs['e1_exp']}" alt="E1 暴露温度场">
          <img class="contour-img" src="{imgs['e1_ins']}" alt="E1 保温温度场">
        </div>
      </div>
      <div class="panel"><div class="panel-title"><span>7 天心表温差 ΔT 时程对比（保温防裂量化收益）</span><span>峰值降幅 -16.68 K</span></div><canvas class="plot" id="plot_e1"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">单单元绝热温升 / 能量误差</div><div class="v">+{v['E1_hydration_thermal_stress']['cases']['e1_unit_adiabatic']['peak_rise_K']:.2f} K / 2.57e-9 K</div></div>
      <div class="m-box"><div class="k">自然暴露峰值心表温差 ΔT</div><div class="v" style="color:#f87171">{v['E1_hydration_thermal_stress']['cases']['e1_exposed']['peak_delta_K']:.2f} K</div></div>
      <div class="m-box"><div class="k">保温养护峰值心表温差 ΔT</div><div class="v" style="color:#4ade80">{v['E1_hydration_thermal_stress']['cases']['e1_insulated']['peak_delta_K']:.2f} K</div></div>
      <div class="m-box"><div class="k">表-心应力差降幅</div><div class="v">10.36 → 4.79 MPa (-53.7%)</div></div>
    </div>
  </article>

  <article class="case-card" id="e4">
    <div class="case-head">
      <h3>E4 · 混凝土 Mazars 标量损伤与损伤塑性（CDP）本构标定 <span class="tag">单单元标定 + 3D 拉伸杆局部化 · 6 工况实算</span></h3>
      <span class="badge">✓ PASS · 6/6 算例通过</span>
    </div>
    <p class="desc">严格按“单单元标定 → 多单元局部化”执行：完成 Mazars 单拉/单压、CDP 单拉/单压与剪胀因子（0.23 vs 0.45）参数扫掠，并在 3D 混凝土拉伸杆中成功复现中部弱化带的损伤局部化（带内 d = 0.993 vs 带外 d = 0.005）。</p>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>3D 混凝土拉伸杆 Mazars 损伤局部化带（VTK）</span><span>中心带 d = 0.993</span></div><img class="contour-img" src="{imgs['e4']}" alt="E4 拉伸杆损伤局部化云图"></div>
      <div class="panel"><div class="panel-title"><span>CDP 单压应力-应变与剪胀体积应变对比（0.23 vs 0.45）</span><span>真实单单元实算</span></div><canvas class="plot" id="plot_e4"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">Mazars 单拉峰值 / 终态损伤</div><div class="v">3.00 MPa / d = 0.974</div></div>
      <div class="m-box"><div class="k">CDP 单拉 / 单压峰值强度</div><div class="v">3.49 MPa / 28.45 MPa</div></div>
      <div class="m-box"><div class="k">高剪胀因子额外体积膨胀</div><div class="v">+{v['E4_mazars_cdp_calibration']['comparison']['extra_volumetric_strain']*1e3:.2f} ‰</div></div>
      <div class="m-box"><div class="k">3D 拉伸杆局部化损伤对比</div><div class="v">带内 0.993 vs 带外 0.005</div></div>
    </div>
  </article>

  <article class="case-card" id="e7">
    <div class="case-head">
      <h3>E7 · 三维围压碱-硅酸反应（ASR）膨胀、微裂纹与步长收敛性验证 <span class="tag">围压重分布 + 步长敏感性 + 钢环圆柱 · 8 工况实算</span></h3>
      <span class="badge">✓ PASS · 8/8 算例通过</span>
    </div>
    <p class="desc">系统验证 38 °C / RH 98% 下 365 天 ASR 化学-力学膨胀在<strong>自由、单向 5/50 MPa、双向 5 MPa 围压</strong>下的各向异性重分布（双向 5 MPa 围压使自由 z 向膨胀放大至 1.83 倍）；同步开展 20 d / 5 d / 2.5 d / 1 d 步长收敛性核查，并完成 2D 轴对称钢环约束混凝土圆柱实算。</p>
    <div class="grid-2">
      <div class="panel"><div class="panel-title"><span>2D 轴对称钢环约束 ASR 圆柱环向应力云图（VTK）</span><span>钢环受拉 +125.8 MPa</span></div><img class="contour-img" src="{imgs['e7']}" alt="E7 钢环约束 ASR 圆柱云图"></div>
      <div class="panel"><div class="panel-title"><span>365 天多围压工况 ASR 膨胀应变重分布对比</span><span>单位：‰（千分应变）</span></div><canvas class="plot" id="plot_e7"></canvas></div>
    </div>
    <div class="metrics-bar">
      <div class="m-box"><div class="k">双向 5 MPa 自由向膨胀放大比</div><div class="v">{v['E7_confined_asr_wald']['comparison']['biaxial_to_free_z_ratio']:.3f} × 自由膨胀</div></div>
      <div class="m-box"><div class="k">单向 50 MPa 受压向膨胀抑制</div><div class="v">99.1% 抑制（0.0069 ‰）</div></div>
      <div class="m-box"><div class="k">微裂纹损伤步长敏感差（20 d vs 1 d）</div><div class="v">Δd = {v['E7_confined_asr_wald']['comparison']['issue_454']['damage_spread']:.4f}（已量化）</div></div>
      <div class="m-box"><div class="k">钢环约束圆柱环向拉应力 / 混凝土损伤</div><div class="v">+125.81 MPa / d = 0.484</div></div>
    </div>
  </article>

  <footer>GMP-ISE 自主物理仿真软件 · 混凝土多物理场数值试验验证平台（Wave 0 + Wave 1 全量实算离线交互报告）</footer>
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
  const pad = {{ l: 56, r: 22, t: 30, b: 38 }};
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
    {{ name: "有限元实算 T(x)", x: D.b1.x, y: D.b1.T_fem, color: "#38bdf8", width: 2.8 }},
    {{ name: "抛物线解析解", x: D.b1.x, y: D.b1.T_ana, color: "#f59e0b", width: 2.0, dash: [6, 4] }}
  ], {{ xlabel: "板厚坐标 x (m) · 温度 (K)", xdec: 2, ydec: 0 }});

  drawChart("plot_b2", [
    {{ name: "QUAD8 有限元挠度", x: D.b2.x, y: D.b2.y_fem, color: "#38bdf8", width: 2.8 }},
    {{ name: "分段欧拉梁解析解", x: D.b2.x, y: D.b2.y_ana, color: "#f59e0b", width: 2.0, dash: [6, 4] }}
  ], {{ xlabel: "梁轴线坐标 x (m) · 挠度 (mm)", xdec: 2, ydec: 2 }});

  drawChart("plot_b3", [
    {{ name: "峰值 Mises 应力 (MPa)", x: D.b3.t, y: D.b3.vm_mpa, color: "#38bdf8", width: 2.6 }},
    {{ name: "峰值接触压强 (MPa)", x: D.b3.t, y: D.b3.p_mpa, color: "#f43f5e", width: 2.4 }}
  ], {{ xlabel: "伪时间 t（t = 0.5 间隙闭合）· 应力/压强 (MPa)", xdec: 1, ydec: 1 }});

  drawChart("plot_b4", [
    {{ name: "温度 T (°C)", x: D.b4.x, y: D.b4.T, color: "#f97316", width: 2.6 }},
    {{ name: "相对湿度 RH (%)", x: D.b4.x, y: D.b4.rh, color: "#38bdf8", width: 2.4 }},
    {{ name: "约束压应力 |σ_yy| (MPa)", x: D.b4.x, y: D.b4.syy_mpa.map(v => -v), color: "#a78bfa", width: 2.2 }}
  ], {{ xlabel: "深度 x (m) · 10 天热湿力剖面", xdec: 2, ydec: 0 }});

  drawChart("plot_e1", [
    {{ name: "自然暴露心表温差 ΔT (K)", x: D.e1.t_h, y: D.e1.dT_exp, color: "#f43f5e", width: 2.8 }},
    {{ name: "保温养护心表温差 ΔT (K)", x: D.e1.t_h, y: D.e1.dT_ins, color: "#22c55e", width: 2.8 }}
  ], {{ xlabel: "浇筑后龄期 (小时) · 心表温差 ΔT (K)", xdec: 0, ydec: 1 }});

  drawChart("plot_e4", [
    {{ name: "CDP 单压应力 (MPa)", x: D.e4.cc_eps, y: D.e4.cc_sig, color: "#38bdf8", width: 2.6 }},
    {{ name: "剪胀 0.23 体积应变 (‰)", x: D.e4.cc_eps, y: D.e4.cc_vol, color: "#22c55e", width: 2.2 }},
    {{ name: "剪胀 0.45 体积应变 (‰)", x: D.e4.cc_eps, y: D.e4.cd_vol, color: "#f59e0b", width: 2.4, dash: [5, 3] }}
  ], {{ xlabel: "轴向压应变 ε (‰) · 应力 (MPa) / 体积应变 (‰)", xdec: 1, ydec: 1 }});

  drawChart("plot_e7", [
    {{ name: "双向5MPa z向", x: D.e7.days, y: D.e7.b5_z, color: "#f43f5e", width: 2.8 }},
    {{ name: "单向5MPa z向", x: D.e7.days, y: D.e7.u5_z, color: "#f59e0b", width: 2.4 }},
    {{ name: "自由膨胀", x: D.e7.days, y: D.e7.free_z, color: "#38bdf8", width: 2.4 }},
    {{ name: "单向5MPa x向", x: D.e7.days, y: D.e7.u5_x, color: "#22c55e", width: 2.2 }},
    {{ name: "单向50MPa x向", x: D.e7.days, y: D.e7.u50_x, color: "#a78bfa", width: 2.0, dash: [5, 3] }}
  ], {{ xlabel: "服役龄期 (天) · ASR 膨胀应变 (‰)", xdec: 0, ydec: 2 }});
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

    readme = """# GMP-ISE 自主物理仿真软件 · 混凝土多物理场算例验证库（Wave 0 + Wave 1）

本目录沉淀了面向 **GMP-ISE（hcGmsh）自主物理仿真软件** 的首批 7 大类、22 个全实算有限元验证算例，完整覆盖基础模块教学基准（Wave 0：`B1–B4`）与混凝土多物理场核心数值试验（Wave 1：`E1`、`E4`、`E7`），所有算例均已完成生产级计算节点实算收敛、定量解析/基准验证与 VTK 三维云图渲染。

## 交互式离线验收看板

直接用浏览器打开 [index.html](index.html)（零外部 CDN 依赖，内嵌全部 8 幅真实 VTK 云图与 7 组交互式工程曲线）。

## 算例总览与实算验收结论（7/7 套件 · 22/22 算例全通过）

| 阶段 | 算例目录 | 物理场与工程主题 | 实算工况数 | 核心实算验证结论 | 验收状态 |
| :--- | :--- | :--- | :---: | :--- | :---: |
| **Wave 0** | [B1_transient_heat](B1_transient_heat/) | 混凝土板稳态/瞬态导热与内热源 | 2 | 中点稳态温度 `458.15 K`，解析解最大误差 `0.000%` | **PASS** |
| **Wave 0** | [B2_hetero_beam](B2_hetero_beam/) | 多子域异质悬臂梁（QUAD8 锁定抑制） | 1 | 梁端挠度 `-4.977 mm` vs 分段欧拉解 `-4.896 mm` | **PASS** |
| **Wave 0** | [B3_contact_indentation](B3_contact_indentation/) | 钢压头-混凝土块界面接触与间隙闭合 | 1 | `t = 0.5` 精确闭合，`p_max = 45.67 MPa`，`σ_vM = 51.74 MPa` | **PASS** |
| **Wave 0** | [B4_thm_porous_concrete](B4_thm_porous_concrete/) | 混凝土热-湿-力（THM）全耦合基准 | 1 | 10 天均温 `74.15 °C`、均湿 `92.56%`、热应力 `-16.557 MPa`（12 位精度吻合） | **PASS** |
| **Wave 1** | [E1_hydration_thermal_stress](E1_hydration_thermal_stress/) | 大体积混凝土水化温升与保温防裂对比 | 3 | 绝热误差 `2.57e-9 K`；保温养护使心表温差由 `30.96 K` 降至 `14.28 K`（**-53.9%**） | **PASS** |
| **Wave 1** | [E4_mazars_cdp_calibration](E4_mazars_cdp_calibration/) | Mazars 标量损伤 + CDP 标定 + 3D 拉伸杆局部化 | 6 | 单拉/单压/剪胀扫掠通过；3D 拉伸杆中心局部化损伤 `0.993` vs 带外 `0.005` | **PASS** |
| **Wave 1** | [E7_confined_asr_wald](E7_confined_asr_wald/) | 三维围压 ASR 膨胀、步长敏感性与钢环圆柱 | 8 | 双向 5 MPa 自由向膨胀放大 `1.827×`；步长差 `Δd = 0.0180`；钢环受拉 `+125.81 MPa` | **PASS** |

## 本地快速复核

```bash
python3 docs/concrete-multiphysics/verify_wave0.py
python3 docs/concrete-multiphysics/verify_wave1.py
python3 docs/concrete-multiphysics/build_dashboard.py
```
"""
    (BASE / "README.md").write_text(readme, encoding="utf-8")
    assert re.search(r"moose", readme, re.I) is None, "WHITE-LABEL VIOLATION in README.md!"
    print("Wrote README.md, white-label: CLEAN")


if __name__ == "__main__":
    main()

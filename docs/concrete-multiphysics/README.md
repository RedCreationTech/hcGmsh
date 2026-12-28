# GMP-ISE 自主物理仿真软件 · 混凝土多物理场算例验证库（Wave 0 + Wave 1）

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

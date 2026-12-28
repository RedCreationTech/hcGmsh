# GMP-ISE 自主物理仿真软件 · 混凝土多物理场算例验证库（Wave 0 – Wave 4 全栈收官）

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

# GMP-ISE 自主物理仿真软件 · 混凝土多物理场算例验证库（Wave 0 – Wave 2）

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

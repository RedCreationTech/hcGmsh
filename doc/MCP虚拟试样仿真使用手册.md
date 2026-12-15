# GMP-ISE (`hcGmsh`) MCP 虚拟试样仿真使用与演示手册

> 面向 **中机试验** 客户演示与远程 AI 工作流集成。  
> 核心定位：**双模 MCP 控制（Live 3D GUI 实时联动 + 远程无头执行）× 双层保真试样仿真（秒级量程防撞机预检 + MOOSE 三维高保真连续介质/断裂/接触/热力耦合）**。

---

## 1. 构建 MCP 服务与测试

```bash
# 仅构建独立无头 MCP 服务与单元测试（无 VTK/GUI 依赖，秒级完成）
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4 --target gmp_mcp gmp_mcp_specimen_test
ctest --test-dir build --output-on-failure

# 完整构建（含 gmp_ise 桌面端 + Live GUI MCP 桥）
./dev.sh
```

---

## 2. 两种运行模式

### 模式 A：客户现场大屏演示（Live 3D GUI 实时联动）

1. 启动桌面端 `gmp_ise` 并开启本机 MCP 桥（默认 `127.0.0.1:18420`）：
   ```bash
   ./build/gmp_ise --mcp-bridge
   # 或指定端口：./build/gmp_ise --mcp-bridge=18420
   # 也可在软件菜单 Tools -> MCP Live Bridge 随时开关
   ```
2. 在 AI 客户端（Antigravity / Claude Desktop / Cursor）配置 `gmp_mcp`（stdio）：
   ```json
   {
     "mcpServers": {
       "hcgmsh-specimen": {
         "command": "/path/to/hcGmsh/build/gmp_mcp",
         "args": [
           "--stdio",
           "--workspace", "/path/to/demo_workspace",
           "--gui-bridge", "http://127.0.0.1:18420"
         ],
         "env": {
           "GMP_LIMS_BASE_URL": "http://127.0.0.1:8200"
         }
       }
     }
   }
   ```
3. 现场直接对 AI 下达自然语言指令，大屏 `gmp_ise` 将实时生成并展示 3D 试样模型、网格、MOOSE 输入与远程结果，且 AI 可调用 `capture_viewport_snapshot` 抓取实时视口 PNG 做结果解说。

### 模式 B：远程服务端 / 中机 AI 工作流（Streamable HTTP 无头模式）

```bash
# 可选启用 Bearer Token 鉴权
GMP_MCP_TOKEN="your-secret-token" \
GMP_LIMS_BASE_URL="http://127.0.0.1:8200" \
./build/gmp_mcp --headless --http 127.0.0.1:18430 --workspace ./out/mcp_specimens
```

- 健康检查：`GET http://127.0.0.1:18430/healthz`
- MCP JSON-RPC 2.0 端点：`POST http://127.0.0.1:18430/mcp`

---

## 3. 内置 6 类国标 / ASTM / MT2.0 标准试样模板

| 模板 ID | 中文名称 | 对标标准 | 物理亮点（超越 MTS 简化虚拟试样） |
| :--- | :--- | :--- | :--- |
| `tensile_dogbone` | 标准狗骨拉伸试样（板状 / 圆棒） | GB/T 228.1 / ASTM E8 | 3D 有限变形弹塑性颈缩（`FINITE` + `volumetric_locking_correction`）、虚拟 Load Cell（`extra_tag_vectors`）、虚拟引伸计、`PIDTransientControl` 闭环、可选 `WebServerControl` |
| `ct_fracture` | CT 紧凑拉伸断裂试样 | GB/T 4161 / ASTM E399 / E1820 | 裂尖距离阈值局部加密、`DomainIntegral`（$J$ 积分 + $K_I/K_{II}$ 交互积分）、ASTM E399 载荷 $F_Q$ 秒级预估 |
| `senb_bending` | SENB 单边缺口三点弯曲试样 | GB/T 21143 / ASTM E1820 | 左右滚轮支座 + 顶部中央加载压头 + 裂尖局部加密 + `DomainIntegral`（$J$ 积分 / $K_I$）与 ASTM E1820 形状因子预估 |
| `compression_cylinder` | 圆柱压缩接触试样 | GB/T 7314 / ASTM E9 | 非共节点上下压盘独立体 + `[Contact]` `mortar` 库仑摩擦，真实再现压缩鼓胀效应（Barreling） |
| `mt20_notched_plate` | MT2.0 异形带孔/双缺口试样 | Material Testing 2.0 | 单次单轴加载激发拉/剪/双轴非均匀应变场 + 虚拟 DIC 表面/线采样，为 DIC-FEMU 本构反演铺路 |
| `tmf_high_temp` | 高温蠕变 / 热机械疲劳（TMF）试样 | GB/T 2039 / ASTM E2368 | 耦合传热与热膨胀本征应变、炉温/夹持端水冷梯度、支持恒温 / 同相 / 反相 TMF 循环 |

内置 6 种工程材料卡：`steel_45`（45# 钢）、`steel_q235`（Q235B）、`ss304`（304 不锈钢）、`al_6061_t6`（6061-T6 铝合金）、`ti6al4v`（TC4 钛合金）、`inconel_718`（GH4169 高温合金），均支持按字段覆写任意参数。

---

## 4. 30 个 MCP 工具速查

- **发现与检查**：`list_specimen_templates`、`list_material_presets`、`check_simulation_backend`
- **秒级预检、主机选型与试验规程（中机试验装备库）**：
  - `estimate_virtual_specimen`（防撞机/防过载毫秒预检）
  - `recommend_testing_machine`（内置 DNS/SDS/RDL/WAW 8 款中机试验主力机型库，按 JJG 139 / ISO 7500-1 黄金量程带自动选型主机、夹具、引伸计/DIC，并预测无引伸计机架柔度误差）
  - `generate_test_procedure`（一键生成符合 GB/T 228.1 / ASTM E399 / E606 / E2368 的试验室 SOP 指导书、安全联锁参数与控制器作动器目标波形 CSV）
- **建模与划网**：`create_specimen_simulation`、`build_specimen_mesh`
- **输入与合同校核**：`get_moose_input_preview`、`validate_simulation_workflow`、`export_job_snapshot`
- **本地与远程求解闭环**：
  - `run_local_moose_job`（直调本机 MOOSE 可执行程序并自动同步 Exodus II / CSV 至 Qt6 桌面视口）
  - `submit_remote_job`（经 LIMS Facade 远程提交，需 `confirm_submit=true` 安全闸门）、`get_job_status`、`fetch_job_results`
- **试验室指标、柔度补偿、疲劳滞回与实测对标**：
  - `extract_test_metrics`（自动提取 $E$、$R_{p0.2}$、$R_m$、$F_{\max}$、$J$/$K_I$）
  - `compare_with_experiment_csv`（仿真 vs 物理试验机 CSV 误差与 RMSE）
  - `correct_machine_compliance`（试验机机架柔度补偿 $\delta_{\text{crosshead}} = \delta_{\text{specimen}} + F / K_{\text{frame}}$，支持剔除柔度与横梁误差模拟）
  - `analyze_cyclic_fatigue_hysteresis`（低周疲劳拉-压滞回环塑性耗散功 $W_p$ 与 Coffin-Manson 寿命 $N_f$ 估算）
- **参数化 DOE 与网格收敛性扫描**：
  - `run_specimen_doe_sweep`（支持 `analytical` 毫秒解析矩阵与 `moose` 逐点实算扫描，自动输出敏感度梯度与网格收敛 `<2%` 判据）
- **Live Qt6/VTK 桌面视口编排与内置 MP4 录屏**：
  - `capture_viewport_snapshot`（实时 3D 视口抓图）
  - `control_gui_viewport`（切换物理场、载荷步动画回放、3D 相机平滑旋转、HUD 字幕与非阻塞 CSV 自动绘图）
  - `record_gui_video`（控制 `GMP-ISE` 进程内 5–30 fps 连续 MP4 录屏引擎）
  - 桌面端亦内置 `Tools → Virtual Specimen Studio (中机试验虚拟试样向导)`，支持零命令现场交互演示。
- **MT2.0 智能反演与试验设计**：
  - `analyze_specimen_identifiability`（Fisher 信息矩阵 + CRLB 试验前参数可辨识度诊断）
  - `calibrate_material_from_csv`（Levenberg–Marquardt 秒级 Voce/双线性标定 + MOOSE Optimization 伴随法 DIC-FEMU 作业包导出）
- **高级断裂扩展**：
  - `create_fracture_propagation_simulation`（相场断裂 `vinewtonrsls` 不可逆求解 / 内聚力 `CohesiveZone` + `BreakMeshByBlockGenerator`）
- **统计虚拟许用值**：
  - `compute_virtual_allowables`（蒙特卡洛 + CMH-17 A-basis / B-basis 虚拟许用值与可靠度 + MOOSE `AffineInvariantDES` MCMC 作业包导出）
- **Track 2 活着的虚拟试验机与虚拟台架联仿**：
  - `interact_live_moose_control`（对接运行中 MOOSE `WebServerControl` REST API，在线读写传感器与调控加载）
  - `export_fmu_hsrc_package`（一键导出 FMI 2.0 `Moose2FMU` 封装与对标 MTS HSRC 的离线迭代混合试验调度器）
- **客户演示报告交付**：
  - `generate_test_report`（零依赖交互式 HTML/SVG 报告，内嵌载荷-位移/应力-应变实测叠图、A/B-basis 分布直方图、Live 3D 视口截图与 Contract v2 SHA-256 溯源）

---

## 5. 中机试验后续高级演进方向（Phase 2–4）

1. **Phase 2（MT2.0 反演与三维裂纹扩展）**：在 `hcMooseApp/Makefile` 开启 `OPTIMIZATION=yes`、`PHASE_FIELD=yes`、`XFEM=yes`，通过 MCP 直接驱动单次异形试样 DIC-FEMU 伴随法本构反演与 3D 韧性相场断裂。
2. **Phase 3（虚拟许用值与 GPU 加速）**：开启 `STOCHASTIC_TOOLS=yes`（`AffineInvariantDES` 贝叶斯 MCMC 虚拟许用值 A/B-basis 置信带）与 NEML2 v3 GPU 并行循环/晶体塑性本构。
3. **Phase 4（直击 MTS MBE 虚拟台架与混合试验）**：基于已预留的 `WebServerControl` 实时在线交互调控、`MOOSEFMU`（FMI 2.0）对接中机试验自研电液伺服液压模型校核油源/阀带宽瓶颈，以及对标 MTS HSRC/MAC 的离线迭代混合试验与 Libtorch 实时补偿代理。

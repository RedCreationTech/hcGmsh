# 从温度场到约束应力：MOOSE 混凝土课程与 GMP-ISE MCP 演示

调研日期 2026-12-21 · 仓库基线 `9753f9a` · 面向结构分析、材料试验与 CAE 开发人员

**第一课先看一个问题。右端只有 325 K，为什么试件内部能达到 357 K？** 翻到第 3 节，先让学员对照两张温度图，再打开输入文件找热源。接着问，整根混凝土棱柱都升高 20 K 时，端部能否滑动会怎样改变应力？第 5 节用一对只差一个约束的输入回答。

**2026-12-21 实算更新。** 通过 GMP-ISE MCP、LIMS 和 node138 的 C06 完成四个作业。MC01、MC02 与历史基准一致，均匀升温 20 K 的棱柱自由伸长 0.200 mm，轴向受限时平均压应力为 −6.000 MPa。见第 5.2 节及[四个作业的校验记录](moose-course/verification.json)。未在本机安装 MOOSE。

| 课堂材料 | 本轮完成的工作 | 证据能支持的结论 |
|---|---|---|
| MC01、MC02 官方算例 | 通过 MCP 提交原始输入、回收并重新载入 Exodus，核对 6 帧数据 | 第 3 节保留历史图，末尾列出新作业与对照结果 |
| 内置热机械试样 TMF | MCP 生成三维网格、项目、输入和快照，校验项目 | 可说明温度边界、热膨胀和夹持条件，材料为 304 钢 |
| 混凝土自由与受限膨胀 | Gmsh 划网，MCP 预览、打包，两份快照均核对文件哈希 | 已实算，核对端面位移、体平均应力以及节点和单元场 |
| BlackBear 收缩与徐变 | 查阅版本化材料文档，设计独立试验和校准顺序 | 还需核对目标程序、试验数据、参数和适用范围 |

## 1. 先在本机复现

在仓库根目录运行。需要现成的 `build/gmp_mcp`、命令行 Gmsh 和 Python 3，脚本只用标准库。若缺少已构建目录，先按[工程说明](../README.md)检查项目依赖，本课无需为此安装 MOOSE。

```bash
python3 docs/moose-course/prepare.py
```

[准备脚本](moose-course/prepare.py) 每次在 `out/moose-course-随机串/` 创建独立目录，首行输出路径。它用标准输入输出与本仓库的 MCP 服务通信，不启动 GUI、不连接 LIMS、不调用求解器。生成的文件如下。

| 相对运行目录 | 课堂用途 |
|---|---|
| `bar.msh`、`free.i`、`restrained.i` | 用文本编辑器比较输入，原始输入指向本机网格 |
| `snapshots/case-*/` 下的两套 `.i`、`bar.msh`、`manifest.json` | 搬到别处时整包复制。按输入文件名识别 A、B，包内网格引用为相对路径 |
| `tmf_lesson.gmp.yaml`、`.work/case/tmf_lesson/` | 用 GMP-ISE 打开钢试样项目并查看输入。保留相邻的隐藏工作目录 |

本次两个混凝土算例共用网格哈希前 12 位 `8b567f564b3c`。输入哈希分别为 `1a0a6151a232`、`9cd304063009`。同次 A/B 的网格必须一致，换 Gmsh 版本重划后可以得到不同哈希。脚本也会预览本机已有的 MC01、MC02 输入。历史包在 `examples/hcMooseApp/qualification/`，被 Git 忽略，换一份检出可能没有；缺包时可直接使用下文截图，也可按[Round A 资料说明](../doc/MOOSE官方算例RoundA产出物说明与人工验证.md)找同版本归档。

## 2. 课程安排

建议六讲，每讲 90 分钟。每讲先用 15 分钟讲模型假设，50 分钟做操作，25 分钟复核数据和讨论误差。第 1 至 4 讲可用本机材料开课。第 5 讲可先完成手算与打包，第 6 讲可先做试验设计。

| 讲次与问题 | 读什么 | 操作与交付 | 课堂验收 |
|---|---|---|---|
| 1 · 边界值如何进入方程 | [Ex01 扩散](https://mooseframework.inl.gov/getting_started/examples_and_tutorials/examples/ex01_inputfile.html) 和 [用户 Workshop](https://mooseframework.inl.gov/user_workshop/) 第 1 步 | 在 `.i` 标出 Mesh、Variables、Kernels、BCs、Executioner、Outputs。给等截面、常系数、无源、侧面绝热的一维练习画出两端值 0、1 和 0、2 的剖面 | 中点分别为 0.5、1。能区分给定值与给定通量 |
| 2 · 热量何时到达中心 | 用户 Workshop 第 6 步与 [Heat Transfer 第 3 步](https://mooseframework.inl.gov/modules/heat_transfer/tutorials/introduction/therm_step03.html) | 阅读 MC01，画出初值、边界随时间的变化和末帧中心线；有求解器后把步长从 1 减到 0.5 | 先验算两端，再比较相同时刻、相同位置的内部温度 |
| 3 · 何种约束会产生热应力 | [固体力学第 1 步](https://mooseframework.inl.gov/modules/solid_mechanics/tutorials/introduction/step01.html)、用户 Workshop 第 7 步与[热力耦合示例](https://mooseframework.inl.gov/modules/combined/tutorials/introduction/thermomech_step01.html) | 分别标出 MC02 的热源、参考温度、位移约束和材料链。画出温度到应力的传递关系 | 解释刚体运动、机械应变与热应变的区别，说明为何 MC02 不能直接当混凝土标定数据 |
| 4 · 云图如何变成可核查的数 | 用户 Workshop 第 9 步、[网格文件导入](https://mooseframework.inl.gov/moose/source/meshgenerators/FileMeshGenerator.html) | 完成第 3、4 节，截图并记录帧号、时间、点场或单元场、量纲及统计方法 | 能分别说清线采样、面平均、体平均和最大值回答什么问题 |
| 5 · 同一温升为何出现两种响应 | [热膨胀本征应变](https://mooseframework.inl.gov/source/materials/ComputeThermalExpansionEigenstrain.html) 与[线弹性应力](https://mooseframework.inl.gov/source/materials/ComputeLinearElasticStress.html) | 执行第 5 节，先交 A/B 手算表和快照，求解后补 CSV、误差和网格复核 | 说明唯一变量和应力符号，区分给定温度与求解传热 |
| 6 · 变形来自干燥还是持续荷载 | [BlackBear 仓库](https://github.com/idaholab/blackbear) 与第 7 节两个模型 | 设计无载干燥、密封恒载、卸载恢复与独立验证四组记录 | 每个参数能追溯到试验、时间单位和版本，能说明外推边界 |

**课程之间如何衔接。** 用户 Workshop 的屏蔽结构示例可按源码目录 `tutorials/shield_multiphysics/inputs/` 下的 `step01_diffusion/step1.i`、`step06_transient_heat_conduction/step6_transient.i`、`step07_mechanics/step7.i`、`step09_postprocessing/step9.i` 阅读。中间若不熟悉导热系数、边界和材料，补读第 2 至 5 步。仓库 MC01、MC02 来自模块入门教程，几何、源项和参数与 Workshop 不同。课堂用它们练相同操作，数值各自按原题验收。

## 3. 演示一 · 在 GMP-ISE 回放热传导和热–力结果

### 3.1 先预测，再打开结果

两份归档均用 2 × 1 的二维区域、10 × 10 网格，初始 300 K，左边保持 300 K，右边为 `300 + 5*t`，时间从 0 到 5 s。先让学员算出末帧右边为 325 K，再展示下图。两图采用各自的色标，读数时请看图例。

| MC01 · 无体热源 | MC02 · 增加体热源并耦合力学 |
|---|---|
| ![MC01 末帧，温度由左端 300 K 升至右端 325 K](moose-course/MC01-T.png) | ![MC02 末帧，内部峰温约 357 K](moose-course/MC02-T.png) |
| 热量从右端进入，中心附近仍接近初温 | 体热源在内部供热，峰值可高于两端 |

**MC01 的读数练习。** 打开 `MC01/therm_step03_out_t_sampler_0006.csv`。这是沿 y = 0.5 的 20 个位置，横轴为 x。末帧左、右端分别为 300 和 325 K，x ≈ 1.895 处为 316.527 K。采样位置不含恰好 x = 1 的点，要读中心温度可改为 21 点后重算，或注明使用插值。文件名末尾的 0006 也不表示 6 秒。

**MC02 的解释。** 在 `thermomech_step01.i` 搜索 `HeatSource`，可见体热源值为 5 × 10⁴。再找 `ComputeThermalExpansionEigenstrain`、`stress_free_temperature = 300` 与 `automatic_eigenstrain_names = true`。温度变化引入热应变，位移协调和约束决定机械应变，材料据此给出应力。这里还改变了热源，不能把两图温差全部归给力学耦合。若要单独检查反馈，在同一热源下对照纯传热和耦合模型。

| MC02 · 节点位移显示 | MC02 · 单元等效应力 |
|---|---|
| ![MC02 位移显示，色标含负值](moose-course/MC02-u.png) | ![MC02 单元 von Mises 应力分布](moose-course/MC02-vm.png) |
| 本机 VTK 返回 `Point: disp_`，色标与 x 分量范围一致 | `Cell: vonmises_stress` 是非负标量，不能凭它判拉压 |

下表来自本机对既有 MC02 Exodus 数据的读取，按课内 SI 约定换算。位移取节点分量极值，应力取单元最大值。图中形状会随位移显示变化，读量值请使用数组。

| 时间 / s | 最高 T / K | 最大 uₓ / m | 最大 uᵧ / m | 最大 von Mises / MPa |
|---:|---:|---:|---:|---:|
| 0 | 300.000 | 0 | 0 | 0 |
| 1 | 312.122 | 0.02995 | 0.01597 | 13.123 |
| 3 | 335.312 | 0.08502 | 0.04687 | 38.012 |
| 5 | 357.209 | 0.13521 | 0.07639 | 61.591 |

MC02 用有限应变，E = 1 GPa，ν = 0.3，α = 0.001 K⁻¹。它用一个点限制 x 位移、底边限制 y 位移。第 5 节采用另一组参数和边界，不能直接沿用这里的位移或应力。需要完整 GUI 建模步骤时，参阅[Round B 人工验证手册第 4、5 节](../doc/MOOSE官方算例RoundB-CAE人工验证手册.md)。

**本次复算。** 通过 `hc_moose-opt` 执行两份 Round A 原始输入，均由输入内部生成网格。为保留原题，直接把原始输入及其 SHA-256、应用档案和空外部文件列表组成提交清单。下列比较对两份 Exodus 使用相同版本的 `ncdump -p 9,17`，核对时间、节点编号与坐标、单元编号与连接、场名及各帧场值。只比较数据，不要求文件头中的生成信息相同。

| 算例 | LIMS 作业号 | 与 Round A 对比 |
|---|---|---|
| MC01 | `job_20261221_135321_bqobnh` | 6 帧 × 121 节点的 T 全部一致。末帧 20 点 CSV 逐字节相同 |
| MC02 | `job_20261221_135338_3gb18o` | 6 帧的 121 个节点 T、uₓ、uᵧ 及 100 个单元的 von Mises 应力全部一致 |

### 3.2 复现截图

1. 启动专用演示窗口 `./build/gmp_ise --mcp-bridge=19427`。将 MCP 客户端的命令设为本仓库 `build/gmp_mcp` 的绝对路径，参数用 `--stdio --gui-bridge http://127.0.0.1:19427 --workspace <独立工作目录绝对路径>`。如设置了 `GMP_MCP_BRIDGE_TOKEN`，窗口和客户端须使用相同值。本次已关闭临时窗口。
2. 用 Results 导入 `MC01/therm_step03_out.e` 或 `MC02/thermomech_step01_out.e`。本轮自动化通过[桌面桥](../src/McpBridgeServer.cpp)的 `POST /rpc` 方法 `load_results` 载入文件，参数为 `exodus_file` 绝对路径、`array="Point: T"`、`time_step=5`。这个方法属于 GUI 桥，不能直接作为 MCP 工具名调用。
3. 在 MCP 客户端依次执行下表。参数列是 `tools/call` 的 `arguments`。先查 `viewport.current_array`，再保存截图。视口索引从 0 开始，时间取自结果文件。

| MCP 工具 | 参数 | 本次返回或观察 |
|---|---|---|
| `control_gui_viewport` | `{"array":"Point: T","time_step":5}` | 两例各 6 帧，末帧索引 5 |
| `control_gui_viewport` | `{"array":"disp_","time_step":5}` | MC02 返回 `Point: disp_`。直接请求 `Point: disp_x` 时本机仍停留在 T |
| `control_gui_viewport` | `{"array":"Cell: vonmises_stress","time_step":5}` | MC02 切到单元应力 |
| `capture_viewport_snapshot` | `{"target":"viewport"}` | 每次切场后调用，PNG 位于返回的 image 内容块 |

独立核查可用现有的 `ncdump`。先核对变量顺序，再读取数据。若使用 ParaView，打开同一 `.e`，选择相同时间，区分 Point Data 和 Cell Data；对比极值时不要先把单元场平滑到节点。

```bash
f=examples/hcMooseApp/qualification/MC02/thermomech_step01_out.e
ncdump -v time_whole,name_nod_var,name_elem_var "$f"
ncdump -v vals_nod_var1,vals_nod_var2,vals_nod_var3,vals_elem_var1eb1 "$f"
```

## 4. 演示二 · 用内置模板看懂热–力输入

按[服务实现](../src/McpServer.cpp)和运行中 `tools/list` 的结果，本机版本 1.0.0 返回 39 个工具。`list_specimen_templates` 返回 7 种试样，`list_material_presets` 返回 6 张金属卡。旧版[虚拟试样手册](../doc/MCP虚拟试样仿真使用手册.md)可用于理解启动方式，工具和参数以当前服务为准。

**给 MCP 客户端的演示指令**

> 先列出试样模板和材料卡。在独立目录用下面的参数创建试样，显示各物理组、网格统计和项目路径。预览输入，逐项指出夹持端和炉面的温度函数、参考温度和顶部位移。校验工作流后停止，保留快照，不提交作业。

调用 `create_specimen_simulation`。下面是准备脚本实际使用的参数；如需联动专用 GUI，按第 3.2 节连接并把 `sync_gui` 改为 `true`。

```json
{
  "case_name": "tmf_lesson", "template_id": "tmf_high_temp",
  "material_id": "ss304", "dim": 3, "mesh_size": 0.004,
  "refined_mesh_size": 0.002, "elastic_only": true,
  "target_displacement_mm": 0, "furnace_temp_c": 60, "grip_temp_c": 20,
  "tmf_phase": "isothermal", "end_time": 60, "num_steps": 12,
  "application_profile_id": "hc_moose-opt", "export_snapshot": true, "sync_gui": false
}
```

1. 查看网格文件。本次 941 节点、2,764 个四面体、252 个表面三角形。体组为 `specimen`，面组为 `grip_bottom`、`grip_top`、`furnace_surface`。把表面单元单独计数，避免将 3,016 条记录全当成体单元。
2. 在同一会话调用 `get_moose_input_preview`，显式传入上一步的 `input_path`。炉面函数为 `293.15 + 40 * min(1.0, t / 12)`，在 0、6、12 s 分别给出 293.15、313.15、333.15 K。夹持端保持 293.15 K。炉温达到平台后，内部仍可能有梯度。
3. 搜索 `actuator_drive`。顶部 z 位移函数为零，底部三向位移受限。要求学员说明为何零加载位移仍可能有反力。此例采用有限应变、钢材和夹持端冷却，不能用它检验自由膨胀公式。
4. 调用 `validate_simulation_workflow`，传回创建时的 `project_path` 和 `snapshot_dir`。本次为 25 个项目对象、0 条错误、0 条警告，快照合同为 2.0.0。项目检查涵盖清单和档案预检；只传快照时服务主要检查清单可读性与版本字段。准备脚本另行校验了文件哈希。上述步骤均未执行 MOOSE 方程检查或收敛检查。

## 5. 演示三 · 混凝土棱柱的自由膨胀与轴向受限膨胀

### 5.1 一次只改变一个条件

用[棱柱几何](moose-course/bar.geo)和[小应变输入](moose-course/bar.i)做第一道验证题。实际物体取长 1 m、截面 0.10 m × 0.10 m 的均质棱柱，沿 x 轴放置。利用 y、z 对称性只划四分之一截面，计算域为 1 × 0.05 × 0.05 m。采用各向同性线弹性，教学假设为 E = 30 GPa、ν = 0.20、α = 10⁻⁵ K⁻¹，无机械外载、无损伤、无收缩徐变。真实材料需要另行标定。

给辅助变量 T 赋均匀终温 313.15 K，以 293.15 K 为无应力参考温度。这个稳态练习将传热误差排除在外。下一阶段再求解随时间变化的 T。

| 物理组 | 几何与本次单元数量 | A 自由膨胀 | B 轴向受限 |
|---|---|---|---|
| `concrete` | 体，805 个四面体 | 同一材料 | 同 A |
| `left` | x = 0，14 个三角形 | uₓ = 0，允许横向滑移 | 同 A |
| `ysym`、`zsym` | y = 0、z = 0，各 166 个三角形 | 分别仅限制 y、z 方向位移 | 同 A |
| `right` | x = 1 m，14 个三角形 | 自由 | 仅增加 uₓ = 0 |

本次共 351 个节点，逐面核对了三角形节点所在坐标平面。其余外侧面自由。左端仅确定轴向位移基准，两个对称面允许径向膨胀。把两端所有位移都锁住会改变应力状态。若按反力与整根试件对照，四分之一模型的单端轴向反力需乘 4，平均应力无需放大。

**MCP 如何接入自定义题目。** Gmsh 输出 ASCII MSH 2.2；脚本给 `get_moose_input_preview` 传入自编输入的绝对路径，再给 `export_job_snapshot` 传入 `input_path`、`mesh_path`、`dest_parent` 和 `application_profile_id="hc_moose-opt"`。按[快照实现](../src/SnapshotService.cpp)，脚本先把源网格引用写成绝对路径，打包时服务复制网格并改为相对引用。最后传 `snapshot_dir` 校验。此流程不需要伪造混凝土材料卡，也不会自动创建混凝土 GUI 项目。

快照内两份输入的差异只有一行。`right_x` 在两份文件中都有定义，生效与否由 `active` 决定。

```diff
-  active = 'left_x sym_y sym_z'
+  active = 'left_x sym_y sym_z right_x'
```

### 5.2 在运行前写下答案

热应变 αΔT = 10⁻⁵ × 20 = 0.0002，即 200 με。横向自由、拉应力记正时，轴向应力 σₓₓ = E(εₓₓ − αΔT)。A 的轴向总应变等于热应变，B 的轴向总应变为零。

| CSV 列及读法 | A 解析目标 | B 解析目标 |
|---|---:|---:|
| `T_mean` 体平均温度 | 313.15 K | 313.15 K |
| `ux_right` 右端面平均位移，m 乘 1,000 | +0.200 mm | 0 mm |
| `sxx_mean` 体平均轴向应力，Pa 除 10⁶ | 0 MPa | −6.000 MPa |

平均值定义见 [SideAverageValue](https://mooseframework.inl.gov/source/postprocessors/SideAverageValue.html) 和 [ElementAverageValue](https://mooseframework.inl.gov/source/postprocessors/ElementAverageValue.html)。上表列出手算值，实测值如下。 建议首轮教学检查非零位移与应力的相对误差是否小于 1%，零位移用绝对值 0.001 mm、零应力用 0.01 MPa 检查。这些为课堂排错起点，不是结构验收标准。若出现正 6 MPa，先确认是否误读了 von Mises 或绝对值；若两组均接近零应力，检查右端是否生效以及温度与本征应变是否关联。

**node138 实算结果** · 两组均收敛，平均温度均为 313.15 K。CSV 取最后一行。稳态输出的 0、1 表示初始帧与求解后帧，后处理器只在步末执行，首行全零不能解释为试件初温。

| 工况与原始数据 | 作业号 | 右端位移 / mm | 平均轴向应力 / MPa |
|---|---|---:|---:|
| [A 自由](moose-course/free_out.csv) | `job_20261221_135350_14x21r` | 0.20000000000126 | +6.33 × 10⁻¹¹ |
| [B 受限](moose-course/restrained_out.csv) | `job_20261221_135400_l0yr0b` | 1.13 × 10⁻³⁶ | −5.9999999999962 |

| A · 位移沿长度线性增加 | B · 整根棱柱承受均匀轴压 |
|---|---|
| ![自由组在 GMP-ISE 中的轴向位移，单位 m](moose-course/free-ux.png) | ![受限组在 GMP-ISE 中的轴向应力，单位 Pa](moose-course/restrained-sxx.png) |

B 图色标各刻度均显示约 −6 × 10⁶ Pa，单色源于应力均匀。把两份 Exodus 末帧逐点与 A 的 uₓ = 0.0002x、B 的 uₓ = 0 对照，351 个节点的最大绝对误差小于 1.3 × 10⁻¹⁵ m。805 个单元的 σₓₓ 对解析值的最大绝对误差小于 6.4 × 10⁻⁵ Pa。两组横向正应力的最大绝对值也小于 6.4 × 10⁻⁵ Pa。本次验证覆盖给定均匀温度下的小应变线弹性响应，未涉及开裂、收缩或徐变。

### 5.3 从给定温度过渡到瞬态传热

1. 复制输入到新目录，把 T 从 `AuxVariables` 移到 `Variables`，初温设 293.15 K。沿用 MC01 的 `HeatConduction` 和 `HeatConductionTimeDerivative`，加入实测导热系数、密度和比热，记录单位。
2. 切换到 `Transient`，为 A/B 施加完全一致的热边界。例如只在右端从 293.15 K 升至 313.15 K 后保温，其余面绝热，保留两套力学约束。跟踪左右端、中心和体平均温度，检查单向耦合下 A/B 的温度历程是否相同。
3. 对比升温途中与温度接近均匀时的结果。瞬态梯度会产生不协调变形，自由端工况也可能出现局部应力。只在全域温度充分接近终温后对照上表。分别减半时间步、细化网格，记录同一时刻三项指标的变化，再讨论材料误差。

## 6. 本机条件与实际求解路线

| 2026-12-21 本机检查 | 结果与影响 |
|---|---|
| 平台 | macOS 26.7.3，Intel Core i7-1068NG7，x86_64，8 个逻辑 CPU，32 GiB 内存。不能使用 Apple Silicon 的原生包 |
| 存储 | 工作区、主目录和临时目录在同一数据卷。总量 466 GiB，可用约 30 GiB，`df` 显示 94% 已用。下载、解压、缓存和结果共享空间 |
| 已有工具 | `build/gmp_ise`、`build/gmp_mcp`、Gmsh 4.15.2-git、Python 3.14.6、`ncdump` 可用。当前 PATH 未找到独立 `paraview` |
| 本地求解器 | PATH 未发现 Conda、Mamba、Micromamba、`moose-opt`、`hc_moose-opt`、`combined-opt`、`blackbear-opt` 或 `DamSafetyApp-opt`。未设置 `GMP_LOCAL_MOOSE_SOLVER`。邻近源码目录不等同于可运行程序 |
| MCP 后端 | `check_simulation_backend` 返回 Gmsh 可用、4 个[应用档案](../templates/moose/profiles/)。用户启动本机 LIMS 后，已恢复 node138 的 C06。通过 `127.0.0.1:8200/api/sim/health` 及作业列表确认指向 `192.168.0.138:8357`。GUI 桥已载入四组新结果 |

**为什么暂缓安装。** [官方开发环境要求](https://mooseframework.inl.gov/getting_started/installation/index.html)列出 30 GB 磁盘空间，这是一般开发要求，不能据此推算预编译环境的实际占用。[预编译安装页](https://mooseframework.inl.gov/getting_started/installation/moose_conda_binary.html)仍列 Intel Miniforge，同时提示 Intel Mac 支持将结束。实查 INL 公共频道 [osx-64](https://conda.software.inl.gov/public/osx-64/repodata.json) 与 [noarch](https://conda.software.inl.gov/public/noarch/repodata.json) 的 `packages` 和 `packages.conda`，没有找到包名恰为 `moose` 的条目；[linux-64](https://conda.software.inl.gov/public/linux-64/repodata.json) 有该包。此结论限于查询时的索引。装上 Miniforge 也不保证能在这台 Mac 上装到预编译求解器。

**优先使用现有 Linux 环境。** 本次四个作业的请求与实际求解器均为 `hc_moose-opt`，HcMooseApp 提交 `2a51c4ece`，MOOSE 提交 `4bce02d91`，二进制哈希与 Round A 记录一致。若改用其他应用，重新导出对应档案的快照，保留程序版本、输入及网格哈希。远程流程为 `submit_remote_job` → `get_job_status` → `fetch_job_results`。提交时需明确目标 `snapshot_dir`、项目和地址，并显式提供 `confirm_submit=true`。不要依赖会话里最后生成的快照，它可能是钢试样。

**已有本地求解器时。** 把每份快照复制到各自干净的运行目录。在 MCP 客户端调用 `run_local_moose_job`，显式指定 `solver_executable` 与 `input_path` 的绝对路径，先用 `check_only=true`，通过后在同一份输入上设为 `false`。检查 `exit_code`、`log_tail`、新生成的 `exodus_file`、`csv_file` 与最终时间。当前代码的自动搜索名单不含 `moose-opt` 和 `blackbear-opt`。历史文件可能被结果扫描命中，不能只凭文件名判定本次成功。

**如果以后考虑本地安装。** 先重新测 `uname -m`、`df -h . "$HOME" /tmp` 和频道索引。在已有 Conda 且目标平台确有候选包时，先执行 `conda create --dry-run -n gmp-course -c https://conda.software.inl.gov/public -c conda-forge moose`。核算下载、包缓存、展开后的环境和输出空间，留出系统余量，再决定安装位置。BlackBear 需单独核对其源码与 MOOSE 版本。本轮未执行安装、清缓存或源码编译。

## 7. 从热膨胀进入收缩、徐变与寿命研究

### 7.1 先把可分离的效应分别测出来

建议保留同配合比、同养护批次和几何信息。记录加载龄期、试件温度、环境相对湿度、内部测点位置、应力历史、标距、应变零点和时间单位。把原始观测与推算量分列保存。下表以拉伸为正，所有模型参数先用独立试验识别。

| 试验 | 控制量和对照 | 优先读取的量 | 解释限制 |
|---|---|---|---|
| 自由温变 | 密封、无载，缓慢升降温 | 均温后 Δε / ΔT | 温度未均匀时不能直接识别 α |
| 干燥与回湿 | 恒温、无载，干燥组和同龄密封组配对 | 轴向应变差、回湿残余变形、内部 RH | 表面环境 RH 不能直接替代全体材料点的 RH |
| 密封加载与卸载 | 恒温、持续单轴应力，另设密封无载对照 | 瞬时弹性跳变、随时间变形、卸载恢复和残余 | 核对加载起点、持续时间与仪器零漂 |
| 留出验证 | 换一组未参与拟合的湿度历程或加载龄期 | 温度、应变、约束应力时程与误差 | 先检查外部验证误差，再决定能否外推 |

### 7.2 对照 BlackBear 时先锁定版本

- [ConcreteDryingShrinkage，2021-05-18](https://mooseframework.inl.gov/releases/blackbear/2021-05-18/source/materials/ConcreteDryingShrinkage.html) 将干燥收缩表示为各向同性本征应变。`humidity` 的范围是 0 到 1，60% 应输入 0.60。先用无载组检查收缩方向与回湿恢复，再识别 `drying_shrinkage_coefficient` 和 `exponent`。仅在回湿数据支持时考虑 `irreversibility_threshold`。历史示例可在该页查找 `shrinkage_quad.i`。
- [ConcreteLogarithmicCreepModel，2021-05-18](https://mooseframework.inl.gov/releases/blackbear/2021-05-18/source/materials/ConcreteLogarithmicCreepModel.html) 区分弹性、可恢复黏弹性和不可恢复徐变。用卸载恢复段约束可恢复项，用较长持载段检查 `long_term_viscosity` 与 `long_term_characteristic_time`。该版要求关联 `LinearViscoelasticityManager`，总小应变路线配 `ComputeLinearViscoelasticStress`。先查程序要求的时间单位，避免把天与秒混用。
- 用[项目 BlackBear 档案](../templates/moose/profiles/blackbear-opt.json)检查路由，用目标二进制核对材料注册和参数。先对匹配版本的原始示例做输入检查和小规模复现，再替换试验数据。对采用内建网格的官方输入，可直接预览或在兼容程序上运行；这里演示的 `export_job_snapshot` 路径要求提供可解析的外部 MSH2 网格。

**课堂作业。** 交一张同时间轴的预测与实测应变图，另列标定组、留出组的 RMSE、末期偏差与卸载残余。按实际测点和采样时间对齐，明示插值区间与缺测处理。MCP 的 `compare_with_experiment_csv` 面向虚拟试样力学曲线，`simulate_creep_rupture` 也不能替代上述混凝土徐变模型。对温湿度和长期应变时程应另做时间对齐与误差计算。

**寿命问题还缺什么。** 给定一条应变曲线还不能确定寿命。应先明确要预测的失效事件和判据、服役温湿与载荷历程、裂缝或劣化机制、参数不确定性和现场独立观测。应力、应变和寿命推断分层报告。课内示例不能作为结构安全结论或剩余年限承诺。

## 8. 进阶阅读及复核记录

| 需要解决的问题 | 推荐材料与练习 |
|---|---|
| 为什么温度和位移能使用类似的离散流程 | [Fish 与 Belytschko](https://onlinelibrary.wiley.com/book/10.1002/9780470510858) 配合 [MIT 2.092](https://ocw.mit.edu/courses/2-092-finite-element-analysis-of-solids-and-fluids-i-fall-2009/)，分别写出一维导热单元与弹性杆单元的边界项 |
| 如何判断网格误差与时间误差 | [Larson 与 Bengzon](https://link.springer.com/book/10.1007/978-3-642-33287-6)，给第 5.3 节制作网格、步长和响应变化表，逐次只改一个量 |
| 需要渗流、热和力学怎样衔接 | [开发者 Workshop](https://mooseframework.inl.gov/workshop/) 第 5、6、9 步依次讨论导热、方程耦合和力学。先画出各方程读取的变量及材料属性，再决定是否开发[自定义 Kernel 与自动微分](https://mooseframework.inl.gov/releases/moose/2024-11-11/getting_started/examples_and_tutorials/tutorial01_app_development/step05_kernel_object.html) |
| 项目报告中如何区分框架与自研能力 | [MOOSE 框架论文](https://www.sciencedirect.com/science/article/pii/S2352711019302973)用于说明框架背景。项目能力另附版本、输入、快照、求解记录与独立对照 |

本轮定向验证使用 `python3 docs/moose-course/prepare.py` 与 `ctest --test-dir build -R '^gmp_mcp_specimen$' --output-on-failure`，准备流程完成，测试 1/1 通过。随后完成四个远程求解作业，逐一下载、读取并在 GUI 载入。第 3 节使用历史回放截图，第 5 节为本次求解截图。完整结果在本机 `out/moose-course-20261221-node138/`，分别位于 `MC01`、`MC02`、`A`、`B` 下的 `results/`，不随 Git 分发。未执行全量巡览或全量 CTest。

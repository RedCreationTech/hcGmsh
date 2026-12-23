# GMP-ISE MCP 与 CAE 原生工程建模、作业及持久化一体化改造

**详细开发方案与任务清单 · v1.2 · 2026-12-21 · M1、M2 已实施，M3～M6 待实施**

调研基线为 `main@9753f9a`，另核对当前工作区的课程算例与 Kimi 执行记录。下文把已验证事实、拟新增设计和待执行验收分开。实现进度见第 8 节。第 2 节描述改造前基线，后续设计不代表已经发布。编号在本方案内有效。

## 1. 决策摘要与交付边界

**验收看工程能否交接。** AI 在空白窗口新建混凝土棱柱工程，工程师关闭软件后能重新打开，看到可以双击编辑的模型对象、第一次作业和结果。工程师把温升从 20 K 改成 30 K，在 CAE 作业模块再次提交。第二次重开后，两个作业分别能追溯到各自的输入、网格和结果，右端伸长量分别为 0.200 mm、0.300 mm。反向交接也必须通过。

| 决策 | 首版做法 | 完成判据 |
|---|---|---|
| 一个工程、一套规则 | 桌面端持有活动文档，菜单、表单和 MCP 调用同一批应用命令。界面负责交互与展示 | 同一操作从两处进入，校验、事务、失效范围、生成输入和作业登记一致 |
| 先做一条完整流程 | 首版采用 Live GUI，覆盖自由热膨胀。保留现有独立试样和无头快照工具 | 原生调用没有 GUI 连接时明确失败，绝不偷偷切到文件提交 |
| 原生输入由模型生成 | 用 `structured` 模式、同一生成器与同一工作流检查，先保存再冻结快照 | 运行不依赖历史 `free.i` 或脚本生成的 YAML。模型可重建等价输入 |
| CAE 作业拥有生命周期 | 通过统一的远程作业命令，经 `SimClient → LIMS Facade → C06` 计算 | 提交后当场出现 Jobs 条目，状态更新和结果归档不依赖 MCP 进程继续存活 |
| 保存与计算分开 | 草稿也能保存，提交须通过校验。历史快照只读，改参创建新快照和新作业 | 可离线重开并查看结果。新旧作业不混用，快照未被覆盖 |

**本期范围。** Qt 6 / C++17 桌面端、`gmp_mcp`、本机 GUI 桥、共享业务库、项目与快照持久化、现有 LIMS 客户端、定向测试与讲义。计算目标沿用 node138 上的 `hc_moose-opt`。地址和求解器身份在运行前核对，不写死在模型里。

**后续范围。** 任意 MOOSE 输入反向建模、支持所有标准试样原生化、无头工程编辑、任意 CAD 特征历史重建、瞬态传热和 BlackBear 收缩徐变分别排期。本期必须能创建、编辑并重划首例的参数化长方体。仅导入网格、复算某个快照或还原作业摘要，均不满足首例验收。

第 2 节定位现状，第 3 节定义首例，第 4～7 节给出实现与接口，第 8 节可直接拆单，第 9～10 节用于验收及发布。

## 2. 已核实现状与根因

### 2.1 同一个算例为何有结果却没有工程

2026-12-21 的 Kimi 会话 `session_24ca4df4-d122-45db-9ac5-f5bd6062e216` 使用 `out/concrete-prism-free-expansion-20261221/`。以下路径相对此目录。该目录被 Git 忽略，自动化测试不得依赖本机历史产物。

| 核查点 | 证据 | 结论 |
|---|---|---|
| 构建输入 | `run_flow.py` 第 241～250 行只向 `export_job_snapshot` 传入输入、网格、目标目录和档案 | 该调用没有创建或打开桌面工程。快照 `input_mode=expert`，`traceability.project_path`、`project_version` 均为空 |
| 校验 | `records/07_validation.json` 只有 `snapshot_dir` 与合同版本 2.0.0 等返回值 | 零错误只说明此次快照清单可读。截图中的工程仍有 9 个错误，两者校验对象不同 |
| 提交 | `records/09_status_final.json` 与 LIMS 查询均为 `job_20261221_140624_o9eh5x`，项目分组 `gmp-concrete-free-expansion-20261221` | 求解成功，请求与实际应用均为 `hc_moose-opt`。LIMS 的 Project ID 不能充当本地工程身份 |
| 窗口 | 脚本先调用 `submit_remote_job`，成功后第 366 行调用 `load_mesh`，再由 `fetch_job_results(sync_gui=true)` 下载 `.e` 和 `.csv` | 当时的 GUI 为 `Untitled *`，档案 `DamSafetyApp-opt`，无项目路径。树上 1 个网格、0 个作业、2 个结果文件。两个文件属于同一作业 |
| 视口 | 窗口状态为 `Cell: phys_id` 和 0 帧，而 `records/14_viewport_final.json` 记录为 `Point: disp_`、索引 1 | 视口已切回网格时仍可能保留旧字幕。字段切换必须核对实际选中值 |

项目内有另一份可交叉核查的 [20 K 求解记录](moose-course/verification.json)，其中 A 的作业号为 `job_20261221_135350_14x21r`。它与上述 Kimi 作业使用相同输入及网格哈希，但作业身份不同。**按输入哈希合并两次作业会丢失历史。**

### 2.2 可复用代码与需要改变的边界

下表行号以调研基线为准。已有 [v0.2 架构设计](../doc/ref/03-v0.2-architecture-design.md)、[工程 v2](../doc/schema/project-v2.md)、[快照 v2](../doc/contracts/input-snapshot-v2.md)、[物理组规范](../doc/contracts/physical-groups.md) 与[既有官方算例任务](../doc/MOOSE官方算例与hcMooseApp开发任务清单.md)继续作为约束。示例字段与实现有差异时，以读写代码及兼容夹具复核。

| 环节 | 已有实现与事实 | 改造落点 |
|---|---|---|
| 工程真源 | [ModelTreeAdapter](../include/gmp/ModelTreeAdapter.h) 持有 [ProjectDocument](../include/gmp/ProjectDocument.h)。[collect_model_entries](../src/MainWindow.cpp#L10975) 已读文档。模型对象有稳定 ObjectId | 共用已有实例，MCP 不持有第二份可写文档。树与属性面板都是投影 |
| 模型编辑 | [MainWindow](../src/MainWindow.cpp#L9260) 的 `execute_document_command / commit_object_edit / add_child_item` 与 [TransactionManager](../include/gmp/TransactionManager.h) 已有创建、改名、属性及回滚机制 | 把基于树项的命令参数改为对象 ID 和数据。合并一次用户意图的修改与失效传播 |
| 失效传播 | [DependencyGraph](../include/gmp/DependencyGraph.h) 的旧边按 kind 传播。[窗口侧](../src/MainWindow.cpp#L8368)跳过运行中对象，其他 Jobs 可能被标 stale | 保持旧工程规则。新工程区分材料/温度和几何改动，历史作业状态独立 |
| 表单和预检 | [PropertyEditor](../src/PropertyEditor.cpp#L1174) 校验材料字段。[collect_workflow_issues](../src/MainWindow.cpp#L8516) 跨对象检查仍依赖窗口、树和表单 | 抽出无窗口校验器，统一字段、组维度、引用、单位、档案和阻断条件。HC 的 MC01 特例不能替代首例规则 |
| 输入生成 | [MooseInputGenerator](../src/MooseInputGenerator.cpp#L1348) 生成各块。[sync_model_to_input](../src/MainWindow.cpp#L11147) 还负责拼装、移除旧块、落盘和登记 Input Cases | 提取完整装配流程，避免只复用局部生成器而留下两套最终文本 |
| 保存与重开 | [save_project](../src/MainWindow.cpp#L12841) 先迁移网格并调用同步，当前未检查同步返回值。[ProjectStore](../src/ProjectStore.cpp#L624) 执行相对路径转换、文档序列化与 QSaveFile 写入 | 明确草稿和可提交版本。同步失败不能沿用旧输入。[当前路径规则](../src/ProjectStore.cpp#L289)不能自动覆盖新增快照目录和历史元数据 |
| 试样工具 | [VirtualSpecimenService](../src/VirtualSpecimenService.cpp#L1210) 生成部分模型条目并保存工程。[MCP 创建试样](../src/McpServer.cpp#L1172) 可要求 GUI 打开。其默认力学和分析步为 FINITE、Transient | 保留已有模板，首例使用 SMALL、Steady，不能直接套用钢试样生成器 |
| 快照 | [MCP 校验与导出](../src/McpServer.cpp#L1306) 可只读 manifest，通用文件导出指定 expert。[SnapshotService](../src/SnapshotService.cpp#L35) 负责归一化及导出 | 原生模式严格绑定当前工程、版本、物理组与档案。文件模式单列检查范围 |
| 作业 | [MoosePanel 提交](../src/MoosePanel.cpp#L1718) 有工作流和当前文本校验。[MCP 提交](../src/McpServer.cpp#L1454) 自建 SimClient。两者走同一传输，只有前者联动[作业树](../src/MainWindow.cpp#L4121) | 提取共享远程作业服务。现有 [Retry](../src/MainWindow.cpp#L4354) 走 `run_job()`，不能据此保证重放所选远程快照 |
| 结果 | [MCP 下载](../src/McpServer.cpp#L1718) 取文件 basename。[桥接](../src/MainWindow.cpp#L23430) 加载网格或结果。[upsert_result_item](../src/MainWindow.cpp#L9990) 按路径更新 | 增加明确的作业外键、制品种类和来源路径，避免同名覆盖。手动导入仍可独立存在 |
| 连接 | [McpBridgeServer](../src/McpBridgeServer.cpp) 提供本机 `/health` 和 `/rpc`，[McpServer](../src/McpServer.cpp#L2848) 对桥调用有超时 | 加入会话选择、读回状态、写入授权和异步操作查询。不能用最后一条横幅代替成功回执 |

### 2.3 需求与追踪

| 需求 | 可验证承诺 | 设计 | 开发任务 | 主要测试 |
|---|---|---|---|---|
| REQ-001 | 两入口共用文档、命令、校验、事务，互相可读可改 | DES-001、DES-002 | TASK-001～004 | TEST-001、002、003 |
| REQ-002 | 从空工程创建完整的可编辑棱柱与热膨胀模型 | DES-003 | TASK-005～008 | TEST-004、005、006 |
| REQ-003 | 草稿、保存、重开、另存和迁移后语义稳定 | DES-004 | TASK-009、010 | TEST-007、008 |
| REQ-004 | 原生远程提交、状态、制品、快照逐次追溯 | DES-005、DES-006 | TASK-011～014 | TEST-009、010、011 |
| REQ-005 | MCP 明确目标工程和权限，无静默降级或重复提交 | DES-007 | TASK-015、016 | TEST-002、010、012 |
| REQ-006 | 20 K 与 30 K 两轮交接通过，旧工具和历史资料可用 | DES-003～007 | TASK-017、018 | TEST-013、014、015 |


## 3. DES-003 首个验收模型与对象合同

### 3.1 把课程算例拆成可编辑对象

参考[课程调研](MOOSE混凝土热力课程与MCP演示调研.md)、[几何基准](moose-course/bar.geo)、[求解基准](moose-course/bar.i)和[首轮 CSV](moose-course/free_out.csv)。基准文件供测试对照。新工程必须能在拿走这些文件后独立生成网格和输入。统一使用 SI。这里验证均匀给定终温下的静力热应变，无热传导过程、外力、徐变或损伤。

下表的树根沿用 [ProjectSchema](../src/ProjectSchema.cpp#L42)。拟新增的角色和字段都要支持表单读取、编辑、取消、提交、MCP 查询、序列化及重开。自动派生量只读并显示来源。

| CAE 位置 | 人工与 MCP 都能检查的内容 | 生成与约束 |
|---|---|---|
| 项目 | 工程名、保存路径、`hc_moose-opt`、SI、结构化输入、远端项目分组 | 标题、档案选择器、作业摘要一致。禁止隐式切到默认应用 |
| Parts / Assembly | 长方体 `bar`，原点 (0,0,0)，X 长 1 m，建模宽高各 0.05 m。实例 `bar-1` 无变换 | 完整截面 0.10 m × 0.10 m，使用 1/4 对称模型。建模尺寸为真值，避免再次折半。保存几何参数与可再生实体 |
| Selections / Mesh | 体 `concrete`，面 `left/right/ysym/zsym`。目标尺寸 0.025 m，三维 TET4，MSH 2.2 ASCII | 通过 [GmshMesher](../include/gmp/GmshMesher.h) 和 [PhysicalGroupService](../include/gmp/PhysicalGroupService.h) 构建与核验。生成一个 FileMeshGenerator 引用 |
| Materials / Sections | `elasticity` 类型 `ComputeIsotropicElasticityTensor`，E = 3×10¹⁰ Pa，ν = 0.20。实体截面指派到 `concrete` 并引用该材料 | `thermal` 和 `stress` 也绑定同一体域。统一解析到有效 block，不创建三个重叠截面，不把截面 ID 传给求解器 |
| Materials / thermal | `ComputeThermalExpansionEigenstrain`，`temperature=T`，`stress_free_temperature=293.15` K，`thermal_expansion_coeff=1e-5` K⁻¹，`eigenstrain_name=thermal_expansion` | 温度字段选择变量引用。界面同时显示参考温度、终温和温升 |
| Materials / stress | `ComputeLinearElasticStress` | 向该体域提供弹性应力，缺失时报错定位到材料 |
| Variables / T | 给定均匀温度，`role=auxiliary`，`initial_condition=313.15` K | 生成 `[AuxVariables]/T`。不参与温度方程求解。R30 改为 323.15 K |
| Physics / solid | `SolidMechanics/QuasiStatic`，`strain=SMALL`，`add_variables=true`，`automatic_eigenstrain_names=true` | `GlobalParams.displacements='disp_x disp_y disp_z'`，动作生成并公开三个位移量和 `stress_xx stress_yy stress_zz`。禁止重复声明 |
| BC / Loads | 只启用 `left_x`、`sym_y`、`sym_z` 三个零值 DirichletBC | 按下表指派。允许右端自由及载荷数为 0。基准中未激活的 `right_x` 可以省略，禁止被默认启用 |
| Steps | `Steady`，`solve_type=PJFNK`，绝对/相对非线性容差 `1e-6 / 1e-10` | `petsc_options_iname='-pc_type'`、`petsc_options_value='lu'`。无瞬态默认参数泄漏 |
| Outputs | 场输出 Exodus，历史输出 CSV。三个可编辑的标量统计对象，均在 `TIMESTEP_END` 执行 | `ElementAverageValue(T) → T_mean`，`SideAverageValue(disp_x,right) → ux_right`，`ElementAverageValue(stress_xx) → sxx_mean` |
| Input Cases / Jobs / Results | 当前输入、版本、生成报告、两次作业、每次的场与表格 | 双击作业查看输入和提交时参数，跳转至所属结果。重新选择 R20 不改变当前 R30 模型 |

| 物理组 | 维数 / 基准编号 | 选择规则与用途 |
|---|---|---|
| concrete | 3 / 1 | 唯一实体体域，弹性、热应变、应力和力学作用域一致 |
| left | 2 / 2 | x = 0，约束 `disp_x=0` |
| right | 2 / 3 | x = L，只做端面位移统计，X 自由 |
| ysym | 2 / 4 | y = 0，约束 `disp_y=0` |
| zsym | 2 / 5 | z = 0，约束 `disp_z=0` |

按几何规则重建选择，不绑定易变的 CAD 面序号。每组核对名称、维数、非空实体和实际单元，面节点坐标与法向位置匹配，体积约为 0.0025 m³。基准编号尽量保持。若重新分配，引用按稳定 ID 解析到本轮清单并核对实际文件。既有网格的 351 个节点、805 个四面体只作诊断值，不限制其他 Gmsh 版本。

### 3.2 具体缺口与最小扩展

1. [HC 档案](../templates/moose/profiles/hc_moose-opt.json) 改造前为 0.4.0，[映射](../templates/moose/mapping-hcmoose-v1.json) 原为 1.3.0。补齐固体路由的 `AuxVariables` 能力、T 初值、两个平均值类型、Steady 容差与 PETSc 选项。同步升版并保留旧版本解析。档案、表单、生成器和 MCP 从同一字段描述读取类型、单位、范围、枚举、引用目标及默认值。
2. `Variables` 未声明角色时沿用主变量。把辅助变量和输出套餐自建的辅助量[合并生成](../src/MooseInputGenerator.cpp#L924)，按名称查重。把动作生成的位移与应力纳入可引用符号表。首次验收的温升编辑器写回唯一字段 `T.initial_condition = thermal.stress_free_temperature + ΔT`。直接编辑参考温度时保持终温并刷新派生温升。
3. `Outputs` 下增加 `role=scalar_postprocessor`，与输出配置分开取数，合入同一个 `[Postprocessors]` 块。沿用 `VectorPostprocessors` 的原语义。编辑器按类型显示变量、区域/边界与执行时刻。避免读到第一条统计对象就覆盖 Exodus/CSV 配置。
4. [材料生成](../src/MooseInputGenerator.cpp#L395) 对普通材料与 CDP 的处理有差异。首例先解析区域与引用，再按映射白名单输出参数。对 [Physics](../src/MooseInputGenerator.cpp#L615) 也过滤内部字段。保留旧工程的高级参数通道。输入报告逐行关联对象和字段，禁止泄漏 `role`、内部 ID、显示单位或失效状态。
5. 提供可选“混凝土自由热膨胀”向导，展开为下节的通用对象命令。无向导时也能逐项操作。向导不能拼算例文本、私建模型树或绕过普通编辑器。首例检查以明确选用的验收配置触发，勿把三条约束等专用条件施加给 MC01、MC02 或普通结构工程。

### 3.3 验收数据与判定

采用小应变自由膨胀解 `εₓ = αΔT`、`uₓ(x) = αΔT·x`、`σₓₓ = 0`。读取最后一个已收敛输出帧及同一时刻的 CSV 行，忽略初始行。稳态输出标记 `time=1` 不解释为实际升温耗时。

| 轮次 | 温升 | T_mean | ux_right（SI） | 界面伸长 | sxx_mean |
|---|---:|---:|---:|---:|---:|
| R20，首次提交 | 20 K | 313.15 K | 0.000200 m | 0.200 mm | 理论 0 Pa |
| R30，重开改参后提交 | 30 K | 323.15 K | 0.000300 m | 0.300 mm | 理论 0 Pa |

拟定首例容差为温度绝对误差 ≤ 10⁻⁶ K，端面平均位移与所有节点 X 位移对解析解的最大绝对误差均 ≤ 10⁻⁶ m，体平均轴向应力绝对值及单元最大绝对轴向应力均 ≤ 10⁴ Pa（0.01 MPa）。独立取 Exodus 原始场进行空间校验，禁止正负应力平均抵消掩盖异常。拒绝缺列、空数组、非有限数和时刻不匹配。两次端面均值之比应为 1.50 ± 0.02。

课程 A 的实测 `ux_right=0.00020000000000126 m`、`sxx_mean≈6.33×10⁻⁵ Pa` 仅说明外部输入可作为基准。课程 B 是 20 K 受限膨胀，不能充当 R30。**两轮原生工程验收均待执行。**

## 4. 让两个入口执行同一条命令

### 4.1 DES-001 分层与迁移路线

建议在 [CMake 现有库](../CMakeLists.txt#L106)上增加 `hc_workflow`，依赖 `hc_core + hc_simulation + hc_mesh`，不引入 Qt Widgets 或 VTK。M1 以 `ModelSession` 合并承载会话和命令职责，`hc_workflow` 通过 `hc_simulation` 引用 `hc_core`。M2 保持网格执行在 hc_mesh，由界面组织进程和回调，hc_workflow 仅依赖纯数据。以下为目标分层。先为旧路径建立特征测试，再依次迁移表单、网格、同步、保存和作业动作。每迁移一个动作就移除该动作的重复逻辑。

```text
菜单 / 树 / 属性表单 / 作业面板 ───────────┐
                                          ├→ ProjectSession + WorkflowService
gmp_mcp → 本机 /rpc → 桌面命令适配器 ─────┘        │
       ┌──────────────────────────────────────────┼──────────────────────────────────┐
  ProjectDocument + TransactionManager       Mesh / Input / Store           Snapshot / RemoteJob
       └────────────────────────── 变更集、诊断、操作状态 ───────────────────────────┘
                                   ↓                        ↓
                        树、属性、作业表、视口         MCP 读回和错误信息
```

| 组件 | 负责 | 约束及替换点 |
|---|---|---|
| `ProjectSession` | 绑定活动文档、工程元数据、档案、路径、会话代次和脏状态 | 从 ModelTreeAdapter 借用同一实例。新建或打开成功后整体切换，失败保留原文档和视口 |
| `ModelCommandService` | 按 ID 创建、修改、重命名、删除和批处理，返回变更集 | 重接 MainWindow 编辑与对话框确定事件。MCP 禁止直接写 YAML、改 QTreeWidget、模拟点击或调用表单内部回调 |
| `ModelValidator / ReferenceResolver` | 统一字段描述、引用图、有效作用域、符号表和诊断 | 将属性检查和工作流检查中依赖控件的值改为显式上下文。树计数、提交按钮和 MCP 使用同一份报告 |
| `MeshWorkflow / InputWorkflow` | 捕获参数、生成网格、清单、装配各输入块、校验和登记 | 复用已有网格器、生成器及 MoosePanel 的托管块替换和清理逻辑。保留生成报告、预览与同步的差异 |
| `ProjectPersistence / RemoteJobService` | 分别编排保存重开、提交监控与制品归档 | ProjectStore 继续独占工程读写。MoosePanel、作业模块、MCP 只调用服务，统一接收事件 |
| `DesktopWorkflowAdapter` | 选择窗口、分发命令、投影变更、结果显示和读回 | GUI 线程唯一写入。`gmp_mcp` 负责协议、参数和转发，避免 hc_simulation 反向依赖新库 |

**统一诊断。** 至少返回 `code / severity / stage / object_id / field / message / remedy`。点击诊断定位到同一属性页。分级为字段与事务检查、模型完整性、网格与可生成性、当前输入与快照一致性、远程提交条件。未做到某层就报 `not_checked`。无可用求解器时不冒充已执行 `--check-input`。对草稿保留可修复的缺项，提交时阻断全部必要层的错误。

### 4.2 DES-002 一致性、并发与失效

1. 对每项修改先检查 `session_id / project_uuid / expected_revision`，再将显示量转 SI、解析引用并校验。批量创建用临时别名绑定新 ID，提交后返回别名到 ID 的映射。名称只承担展示与求解符号，重命名同步重写符号引用。删除被引用对象返回引用者清单。
2. 使用现有非嵌套事务 `begin → execute* → commit`，同一批内包含失效标记和引用变更。失败逆序回滚，提交后只发一次变更集。回滚本身失败时暂停写入并提示恢复。取消表单、不变值和失败请求均不得增加模型版本。未确认的人工表单不被 MCP 覆盖，返回 `EDITOR_BUSY`。
3. `model_revision` 只在建模语义变化时递增。网格、输入、作业和视图分别记自身版本，操作日志、时间戳、轮询和保存不改变模型版本。用 `model_hash` 表示规范化的有效建模数据，稳定排序、显式 SI、统一浮点表示、引用解析为稳定业务符号，排除随机 ID、临时路径、生成时间和历史对象。保留具有业务意义的顺序。
4. 网格和网络操作返回 `operation_id`，在后台执行，Gmsh 进入同一串行队列。回调带工程、会话、操作和对应的依赖摘要。几何依赖改变时丢弃过期网格并清理暂存。远程回执写回原作业日志，不能因用户改参就丢弃，更不能投影到另一工程。
5. 建模事务不横跨网络或磁盘长操作。两次保存之间的并发写入用工程写锁和落盘版本核对。保存成功只清除该次捕获的脏标记。切换有未保存修改的窗口时，人工提供保存、放弃、取消，MCP 默认返回 `UNSAVED_CHANGES`，保留现场。

| 操作 | 网格、选择与清单 | 当前输入与新提交 | 已提交作业和结果 |
|---|---|---|---|
| 温升、E、α、参考温度、求解容差、输出设置 | 保持可用 | 标过期，重新生成与预检 | 原状态不动，显示来自历史版本 |
| BC 改目标到已有面 | 复核引用，网格可复用 | 检查维度、冲突和首例约束后再生成 | 同上 |
| 几何、实例变换、网格尺寸或参与导出的物理组改变 | 标过期，重新划分并绑定 | 新网格通过前禁提交 | 同上 |
| 换应用档案、映射或单位 | 重新核对能力与尺度，几何尺度变更才重划 | 使旧资格失效，逐项修复不兼容设置 | 保留原版本信息 |
| 切换结果、查询状态、重复保存 | 不变 | 不新增输入版本，不反复触发 stale | 按原作业更新允许的状态 |

首版将上述规则应用于已声明原生工作流版本的工程，其他工程保持既有失效规则。历史作业的 `与当前模型一致` 是派生标志，禁止覆盖远端生命周期状态。

## 5. DES-004 工程保存、重开与可移交性

### 5.1 数据布局与版本

按[兼容规则](../doc/ref/03-v0.2-architecture-design.md#L839)保持 `schema_version=2`、原目录约定和 Snapshot v2。给 [ProjectData](../include/gmp/ProjectStore.h) 增加可选 `native_workflow` 元数据，沿用 `model` 各根下的 `id / parent / name / kind / status / params`（YAML 的 `parent` 对应内存的 `parent_id`）。以下为本地合同增量，不扩展 LIMS 必填字段。

| 位置 | 拟新增或明确的内容 | 保持的不变量 |
|---|---|---|
| `native_workflow` | `version, project_uuid, model_revision, model_hash, current_input_id, lims_project_id, endpoint_alias` | 本地 UUID、LIMS 分组、服务端点各自独立。连接凭据只从本机配置读取 |
| `application_profile / unit_contract` | 工程使用实际读写键 `id`，冻结档案、映射版本及换算因子。读取兼容 `profile_id` 别名 | 别名冲突显式报错。缺少相应档案时允许查看和导出诊断，不能悄悄替换求解器 |
| `model / mesh_snapshot` | 角色、参数、ID 引用、选择规则、网格依赖摘要、相对路径、内容 SHA-256、物理组 | ID 重开稳定。可再生几何不依赖原进程内 CAD 句柄 |
| `Input Cases` | 当前条目稳定 ID，`input_revision, mode, path, model_hash, mesh_sha256, input_sha256, generator_version, status` | 一份当前输入，历史冻结在作业快照。保留 `moose.input_snapshots` 字符串列表，避免再维护一套作业表 |
| `Jobs` | 本地 `run_id`、请求号、输入 ID 与版本、快照相对目录及摘要、参数摘要、服务端点别名、LIMS 分组与 `job_id`、状态、时间、实到应用、可选 `retry_of` | 每次明确提交创建独立记录。完整重放所需文件随工程保存，外部作业标出来源与缺项 |
| `Results` | `run_id, remote_path, kind, path, size, sha256, verification, fields, time_range` | 一个作业可有多份文件。独立导入保留 `external` 来源，不能伪造关联 |
| `viewer` | 选中结果 ID、字段、关联类型、分量、帧及单位 | 无有效源时回退到明确的无数据状态，清理过时注释 |

建议目录示例，文件名可沿用已有导出器。交付时须包含隐藏的 `.work`，提供“检查工程完整性”清单及打包指引。

```text
prism.gmp.yaml
.work/case/prism/
  geometry/...
  mesh/<mesh_sha256>/bar.msh
  inputs/<input_revision>/bar.i
  snapshots/<case-id>/manifest.json + 输入、网格与附件
  runs/<run_id>/receipt.json
  runs/<run_id>/artifacts/<经过校验的相对路径>
```

### 5.2 写入与恢复顺序

1. **草稿保存**允许暂缺材料、网格或生成失败。持久化真实对象和诊断，明确 `draft / stale / missing`。旧输入可供对比，绝不能拿它代表本次修改。界面与 MCP 分别返回 `saved`、`input_current`、`ready_to_submit`。
2. **准备可提交版本**从同一文档快照生成，按托管块合并、去重和清除已删除对象。对 `expert/manual` 与未同步手改文本要求明确保留或转换，拒绝静默覆盖。按 [SnapshotService](../include/gmp/SnapshotService.h) 归一化文件引用并记录依赖清单。在同文件系统暂存并复核新文件，发布到未占用目录，最后用 QSaveFile 原子替换 YAML。失败保留上次可打开版本和当前脏状态。孤立暂存文件在恢复时识别，不自动删除历史。
3. **冻结与追踪**保存成功后计算该版 YAML 哈希，连同路径写入快照 `traceability.project_version / project_path`。补接 `SnapshotExportRequest → SnapshotExportConfig.base_model_hash`。记录归一化后 `final_input_hash`、网格及附件摘要。作业登记会改变 YAML，之后比较内容依赖，不以最新 YAML 哈希判定旧快照损坏。保留快照原件，另外保存当次建模参数清单以支持离线核对。
4. **重开**先在临时会话加载、解析路径、恢复 ID 引用和清单，验证当前依赖及历史制品，再一次性投影到树和面板。禁止加载时自动重算、重新提交或生成默认 BC。缺历史文件仅影响对应作业的查看或重放。当前网格缺失时允许重划或定位后核验哈希。离线状态显示上次确认时间。
5. **移动与另存**扩展 ProjectStore 的收编和重定位规则，覆盖快照目录、引用列表、作业回执与结果。文件引用以工程目录为基准，加载时解析绝对路径。历史 manifest 中原始路径只用于审计。整体移动保留 UUID，另存为分配新 UUID 并记录来源，复制历史制品和只读来源关系。未决提交先对账或拒绝另存，不复制可重发请求。目标同名异内容不得覆盖。
6. **兼容**旧 v1/v2 文件保持可读。无扩展时按旧逻辑载入，缺 ID 补齐，显式升级时先备份并预览歧义引用。未知扩展版本只读。旧客户端可能丢弃新字段，发布说明须提示用新版编辑并保留原件。旧快照可关联为“外部历史”，无可靠证据时不推测材料、作业或工程归属。

## 6. 作业与结果必须进入 CAE 原生模块

### 6.1 DES-005 远程提交、恢复与复算

保留 [SimClient](../include/gmp/SimClient.h) 的 Facade、白名单命令拼装与上传合同。新原生工程的作业入口、MoosePanel 提交和 MCP 调用同一个 `RemoteJobService`。更换窗口或关闭 AI 会话不影响已由 LIMS 接受的作业。

| 顺序 | 用户可见动作 | 服务行为与失败处理 |
|---|---|---|
| 1 | 作业 → 准备当前模型 | 显示工程、输入差异、档案、资源目标、LIMS 分组。拒绝无路径、未同步、过期网格或档案不匹配。先完成保存和第 5 节冻结，返回本轮摘要与快照 ID |
| 2 | 作业 → 提交当前版本 | 核对会话、模型、档案、输入、网格、附件、快照和提交目标未变化。落盘本地 `run_id + request_id + payload_digest` 与待提交 Jobs 条目，失败不发请求 |
| 3 | 表中立即显示“提交中” | 发送一次 `submit_snapshot`。收到应答先写回执，再更新同一条目的 `job_id`、作业表和工程索引。回执成功但 YAML 写入失败时提示待恢复，重开按回执合并 |
| 4 | 监控、日志、取消 | 按服务别名和 `job_id` 定向查状态、执行详情、日志、文件。列表仅供发现，不能按默认分组最近 50 条覆盖本地历史。取消在远端确认后才记为已取消 |
| 5 | 成功后收取结果 | 独立展示求解状态与归档状态。可单独重试下载，禁止为修复下载而重新提交。核对实际 solver、节点证据与输入来源，无法确认的字段标为未知 |
| 6 | 退出后重开 | 先离线还原，再按原服务对未终态任务恢复查询。回执只合并到保存版的运行索引，不能把用户尚未保存的建模修改一并落盘 |

**本地状态建议**采用 `prepared → submitting → queued → running → succeeded / failed / cancelled`，保留原始远端状态并允许跳过中间态。另设 `submission_unknown`、连接中断和 `artifacts=pending/partial/verified/local_only/failed`。迟到轮询不能把终态降回运行中。请求按 run ID 关联响应，避免共用信号把 A 的提交回执写到 B。

**重复与超时。** 相同请求号、相同负载返回既有操作，负载不同返回 `REQUEST_CONFLICT`。持久化意图后才允许发出 POST。若 POST 超时或进程在接收回执前退出，先按已有 job ID 查询，否则列出候选并核对远端分组、时间、算例名和输入摘要。不能唯一证明时保留待核对状态，由用户确认关联，不自动重发。没有服务端幂等保证时，客户端无法承诺远程恰好执行一次。

| 作业动作 | 数据源 | 永久记录 |
|---|---|---|
| 按当前模型重新提交 | 当前文档重新校验、生成、保存并冻结。R30 使用此动作 | 新 `run_id`、新快照、新 `job_id`，保留 R20 |
| 按原快照复算 | 显示旧参数和目标，校验原快照全套文件及档案，明确确认后提交原始字节 | 新 `run_id / job_id`，保留原快照引用与 `retry_of`。缺件时阻断，不替换成当前输入 |
| 刷新 / 重新下载 / 显示 | 既有 job ID 或本地缓存 | 同一记录更新，不生成新作业 |

将 [作业菜单](../src/MainWindow.cpp#L4354) 对远端记录的通用 Retry 拆成上述明确动作，本地运行保留原语义。用户能在作业详情看到当次参数、物理组、输入、日志、原始回执和制品完整性。

### 6.2 DES-006 结果归档与真实视口

- 以 `(run_id, remote_path)` 作为制品更新键。按作业分目录保存，同名异目录不扁平化。校验相对路径、实际落点、链接逃逸及大小，临时文件下载完成后再发布。优先使用带预期 SHA-256 的制品包，单文件只有本地摘要时标注 `local_only`，不能声称已与远端核验。
- 作业树按一次运行组织，关联一个场结果与一个表格。结果树按作业分组或提供来源列和过滤。刷新、重复下载、重开不增生 `free_out_2`。缺一份文件要显示缺项，不能把两个文件当两次计算。
- 场结果选择 `disp_x` 时依次解析真实点标量或位移向量的 X 分量，如 `Point: disp_` 的分量索引 0。优先用数组元数据，歧义时列出候选并停止。禁止用向量模、单元物理组或手动标题充当 X 分量。
- 显示后读回 `result_id / run_id / source / association / array / component / frame / time / range / units / warp_factor`。校验终帧、原始量纲、色标数值范围和数据源。切回网格立即清理位移字幕。无可用数组、零帧或读回不符返回 `VIEW_STATE_MISMATCH`。截图只作辅助证据。

## 7. DES-007 原生 MCP 工具合同草案

M1 已实现 `cae_session_get`、`cae_model_read`、`cae_model_apply` 的最小可用范围。M2 新增 `cae_thermal_prism`、`cae_mesh_generate` 和 `cae_input`，详见第 8 节。下表与示例描述最终目标合同。工具描述须明确“修改当前桌面工程”“提交远程计算”或“只读”。能力发现返回协议版本、可用操作、已连接的窗口身份与授权范围。沿用 [McpServer](../src/McpServer.cpp) 的工具注册及 [McpBridgeServer](../src/McpBridgeServer.cpp#L102) 的本机 RPC 分派。使用约定好的动作枚举，拒绝任意方法名或脚本。

| 拟新增工具 | 动作与关键参数 | 必须返回 |
|---|---|---|
| `cae_session_get` | 枚举可用会话，指定目标窗口 | `session_id, project_uuid, path, dirty, model_revision, profile, capabilities` |
| `cae_project` | `create/open/save/save_as/inspect`，路径、档案、单位、LIMS 分组 | 身份、文件位置、保存状态、当前输入资格和缺件 |
| `cae_model_read` | 按 kind、ID 查询对象、字段定义、引用和工作流摘要 | 稳定 ID、当前值、单位、派生来源、依赖和状态 |
| `cae_model_apply` | `create/update/rename/delete` 数组，支持 `dry_run` 和别名 | ID 映射、修改前后值、版本、影响列表及诊断。限制可写对象，禁止伪造 Jobs/Results 或 ready 状态 |
| `cae_mesh_generate` | 实例、选择、网格对象 ID | 操作号、网格路径、哈希、物理组与统计 |
| `cae_input` | `validate/preview/generate/prepare`，最后一步执行保存与冻结 | 分层诊断、生成差异、当前输入 ID、快照 ID、提交摘要 |
| `cae_job_submit` | `current` 传准备好的快照 ID，`replay` 传来源 run ID。都需目标、确认摘要、请求号及显式 `confirm_submit=true` | 本地 run ID、操作号及可用时的远端 job ID |
| `cae_job` | `list/get/refresh/log/cancel/fetch_results`，以 run ID 定位 | 作业、来源、制品、归档状态和失败原因 |
| `cae_result` | `list/inspect/show/probe`，结果 ID、字段、分量、时间 | 实际视口状态、数值与来源 |
| `cae_operation_get` | 按操作号或请求号查询 | `pending/running/succeeded/failed/unknown`、进度、最终响应或恢复建议 |

**写操作约定。** 原生连接限定本机授权的桥接窗口，复用 Bearer 支持，未配置写权限时仅开放授权范围内的只读能力。按配置区分工程写入、远程提交和取消权限。限定工程目录，保护已有文件，不输出凭据。新建或打开先校验目标窗口和原活动工程，成功后返回新会话代次。模型写入与当前版本提交带预期版本，历史任务操作绑定 run ID。长耗时动作先返回 accepted，客户端轮询终态。桥接超时后按请求号查询已受理操作。

以下示例展示在重开 R20 后，对 `cae_model_apply` 的一次修改。示意 ID 需要用查询返回值替换。使用求解单位 K，属性页等价操作为把温升改为 30 K。

```json
{
  "session_id": "gui-2",
  "project_uuid": "96e17d08-425e-4956-a948-133f74c81286",
  "expected_revision": 12,
  "request_id": "prism-edit-r30-01",
  "dry_run": false,
  "operations": [
    {
      "op": "update",
      "object_id": "var-T-7",
      "set": {"initial_condition": 323.15}
    }
  ]
}
```

预期返回下列核心字段。随后按新版本调用 `cae_input.prepare`，核对摘要，再单独调用 `cae_job_submit`。下文点号表示工具的 action 参数。

```json
{
  "ok": true,
  "model_revision": 13,
  "changed": [{"object_id": "var-T-7", "field": "initial_condition", "before": 313.15, "after": 323.15, "unit": "K"}],
  "mesh_current": true,
  "input_current": false,
  "ready_to_submit": false,
  "diagnostics": []
}
```

| 异常 | 要求 |
|---|---|
| `GUI_REQUIRED / SESSION_MISMATCH / READ_ONLY` | 明示连接或权限原因，禁止自动调用外部文件流程 |
| `REVISION_CONFLICT / EDITOR_BUSY` | 返回当前版本或占用对象，先重新读取，禁止最后写入覆盖 |
| `INVALID_REFERENCE / UNSUPPORTED_FIELD / MESH_STALE` | 定位对象和字段，列出允许值或恢复动作 |
| `SNAPSHOT_STALE / FILE_HASH_MISMATCH` | 指出变化的依赖，阻止提交，允许重新准备 |
| `SUBMISSION_UNKNOWN / ARTIFACT_INCOMPLETE` | 返回 run ID 和可安全执行的查询、补下载动作 |

保留原有 MCP 工具 `export_job_snapshot`、`submit_remote_job`、`fetch_job_results` 和桥接动作 `load_mesh`、`load_results`。对独立文件流程，在工具说明和兼容返回中标出 `scope=external_snapshot` 或 `scope=viewer_import`、`project_bound=false` 及实际校验范围。原生工具未发布、桥未连接、无头模式或能力缺失时，明确告知不能交付原生工程。Kimi 历史文件可作为附件导入并对比，禁止根据文件名给当前工程补造一个已成功的作业。

## 8. 可执行开发任务清单

每个勾选项为一张开发单，括号内给出优先级、责任角色、粗估人日和前置任务。前置数字对应 TASK 编号。P0 阻断首例，P1 为发布配套。估算包含对应定向测试，不含外部服务改造、排队与环境故障等待。建议先在桌面端完成可重开的手工算例，再开放 MCP 写操作。

### M1 · 统一命令与校验（4/4 完成，原估 10 人日）

- [x] **TASK-001 固化基准与接口边界**（P0，架构与测试，2 人日，无前置）。在 `tests/fixtures/` 固化最小几何规则、输入、期望值及不含本机路径的旧工程样本。为 CMake 增加定向测试入口。明确比较字段和允许差异，复现“外部结果导入后 Jobs 仍为空”。验收 TEST-001、014。
- [x] **TASK-002 建立工程会话与命令服务**（P0，核心，3 人日，依赖 001）。接入 `ProjectDocument / TransactionManager / ModelTreeAdapter`，增加公共命令、批量事务、引用解析、会话与版本守卫。证明失败回滚后无孤儿条目。验收 TEST-001、002。
- [x] **TASK-003 抽取统一校验**（P0，CAE，2 人日，依赖 002）。迁移 `PropertyEditor / MainWindow::collect_workflow_issues` 的共同规则，提供分层诊断与控件定位。相同错误从两入口返回同一码。验收 TEST-003。
- [x] **TASK-004 改接人工编辑与依赖传播**（P0，桌面，3 人日，依赖 002、003）。替换树菜单和表单保存中的直接写入，按第 4 节更新 DependencyGraph 与投影。取消无副作用，改参不污染历史。验收 TEST-001、003。

#### M1 交付记录 · 2026-12-21

手工交接操作及可复制的新会话提示词见 [M1 测试提示词](M1-MCP与人工建模交接测试提示词.md)。现有程序与 MCP 进程需要重启到本次构建版本才能发现新增工具。

| 任务 | 实际入口和证据 | 验收边界 |
|---|---|---|
| TASK-001 | [几何](../tests/fixtures/native-m1/bar.geo)、[输入](../tests/fixtures/native-m1/bar.i)、[R20 末行](../tests/fixtures/native-m1/free_out.csv)、[复用旧工程](../tests/fixtures/project-v1-minimal.gmp.yaml) | 读取独立夹具并用解析解检查，复现外部 CSV 导入仅新增 Results、Jobs 保持 0。无本机历史输出依赖 |
| TASK-002 | [ModelSession](../src/ModelSession.cpp) 和 [共享应用接口](../include/gmp/ModelSession.h) | 同一文档执行创建、改参、重命名和删除。引用随重命名更新，已引用的对象在确认删除时返回引用者。批次出错回滚，取消、预演和无变化编辑均不递增版本 |
| TASK-003 | [ModelValidator](../src/ModelValidator.cpp)、[PropertyEditor](../src/PropertyEditor.cpp) | 字段校验和工作流预检从控件抽出。浮窗与 MCP 的非法弹性模量均定位为 `INVALID_FIELD / youngs_modulus`。按对象 ID 和字段定位，保留 MC01 分支 |
| TASK-004 | [桌面接入](../src/MainWindow.cpp)、[MCP 工具](../src/McpServer.cpp)、[桌面桥适配](../src/NativeModelRpc.cpp) | 编辑与失效传播合并为一笔事务。新工程修改温度和材料只使当前输入过期，保留网格和成功作业。几何变化使网格过期，网格发布前核对会话与几何版本 |

**接口边界。** 为验证双入口一致性，提前接入 TASK-015 的三项基础工具。实际可写范围以 `cae_session_get.writable_fields` 为准，包含 Materials、Sections、Variables、Functions、BC、Steps、Physics、Outputs 的部分字段。禁止直接写 Jobs、Results、网格与状态字段。新建、打开或关闭桥后写权限默认关闭，须在“工具”中主动勾选。无 GUI 时返回 `GUI_REQUIRED`。只读查询返回整份工程的工作流诊断，写入成功只说明本次编辑生效。

**实现约定。** 新工程通过 v2 的可选 `native_workflow` 保存版本号、工程 UUID 和建模修订号。未带扩展的旧工程返回 `legacy=true`，继续使用旧失效边。会话 ID 每次重开重新生成。单个请求最多 64 个操作，`alias` 用于创建回执，跨对象引用仍用现有的业务名称。成功请求在当前会话内按请求号和负载去重，重启后不保留缓存。表单和 MCP 确认时检查字段完整性，内部草稿和旧夹具允许部分缺项。当前支持明确声明的符号引用，不改写任意表达式。

**定向验证通过。** 使用 [gmp_native_session](../tests/test_native_session.cpp) 与 [native_model_session_contract](../tests/native_model_tour.cpp) 两个入口覆盖 TEST-001～003 的 M1 部分与 TEST-014 的旧工程和外部导入部分。测试用临时回环端口，使用真实 McpServer、桥和属性弹窗，不连接 LIMS。网格并发检查针对防过期的版本令牌，实际长时间划分和远程作业恢复留到后续阶段。现有完整旧版试样回归仍列在 TASK-018。

本次 CTest 通过 1/1，真实点击巡览过滤命中 1 步、退出码 0。MCP 写入 30000000000 Pa，弹窗显示 30000 MPa。人工取消后值不变，确认 31000 MPa 后 MCP 读回 31000000000 Pa。最后用 MCP 写入 32000000000 Pa，弹窗显示 [32000 MPa 和泊松比 0.2](m1/M1-material-32000-MPa.png)。另验证了预演、同号重放、整批回滚、表单占用、过期版本、跨会话拒绝和材料改名后截面引用同步。未做全量巡览或全量 CTest。

```bash
cmake --build build --target gmp_ise gmp_mcp gmp_native_session_test -j4
ctest --test-dir build -R '^gmp_native_session$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_model_session_contract \
  GMP_SCREENSHOT_DIR="$(mktemp -d /tmp/gmp-m1.XXXXXX)" ./build/gmp_ise
```

### M2 · 人工可建模、生成输入（4/4 完成，原估 13 人日）

- [x] **TASK-005 参数化棱柱与物理组**（P0，几何网格，4 人日，依赖 004）。贯通 Parts、Assembly、Selections 与 GmshMesher，复用人工网格设置，建立面规则、清单和回调守卫。从空工程生成并校验五组，修改长度可重划。验收 TEST-004。
- [x] **TASK-006 材料、辅助温度与力学表单**（P0，求解映射，3 人日，依赖 004）。更新 HC 档案、映射、属性页、截面与变量引用。三个材料、动作、BC 和步均可手工重编，温升与绝对温度联动。验收 TEST-005。
- [x] **TASK-007 标量统计与块生成**（P0，输入生成，3 人日，依赖 006）。扩展 Outputs 表单、MooseInputGenerator 和来源报告，合并辅助量与统计量，补齐 Steady 选项。重复名称报错，生成块无重复、无内部键。验收 TEST-005、006。
- [x] **TASK-008 统一同步与输入登记**（P0，CAE，3 人日，依赖 005、007）。从 MainWindow 和 MoosePanel 抽出 InputWorkflow，接通预览、同步、清除失效块和 Input Cases。相同模型反复生成保持语义一致，改温升只变 T 的有效值。验收 TEST-006。

#### M2 交付记录 · 2026-12-21

[跨 AI 测试提示词与连接排查](M2-混凝土自由热膨胀原生建模测试提示词.md) · [桌面巡览截图](m2/native_prism_contract.png)

| 任务 | 当前实现及边界 |
|---|---|
| 005 | 菜单「工具 → 混凝土自由热膨胀」与 `cae_thermal_prism` 调用同一 `MainWindow::create_thermal_prism`。要求已命名的空白结构化工程，允许新建时生成的当前输入占位。用 [ThermalPrism](../src/ThermalPrism.cpp) 一次提交 21 项标准 ModelEdit。当前只接受一个未变换实例和五个几何规则。双击部件可编辑建模尺寸及目标网格尺寸，网格面板同步显示。两个入口均经 [GmshPanel](../src/GmshPanel.cpp)、[GmshMesher](../src/GmshMesher.cpp) 和 PhysicalGroupService。导出前检查模型令牌、面节点坐标、名称、维数、实际单元类型和体积。 |
| 006 | HC 档案升至 0.5.0，映射升至 1.4.0。桌面显示名为「GMP-Mech 求解内核」。[属性表单](../src/PropertyEditor.cpp) 从热应变材料读参考温度，变量 T 仅存终温，温升由差值显示。引用改名和删除走 ModelSession。专用检查由 ThermalPrism 或 PrismRegion 激活，右端不得约束。零外载和零作业不再提示缺失。 |
| 007 | [生成器](../src/MooseInputGenerator.cpp) 通过 HC 映射筛选原生字段，解析材料截面，合并辅助量和标量统计，保留输出套餐与矢量统计。对自动位移、应力、辅助变量和统计量查重。生成报告记录参数来源。 |
| 008 | [InputWorkflow](../src/InputWorkflow.cpp) 负责预览、块替换与删除、清单指纹校验及当前输入登记参数。桌面「工具 → 预览自由热膨胀输入」与 `cae_input` 共用预览。生成经同一个同步入口写入工程工作目录，按路径更新 Input Cases。重复生成保持 ID、摘要和生成时间，编辑长度要求重划，改终温复用网格。 |

**当前 MCP 合同**。M1 的三项工具继续使用。新增 `cae_thermal_prism`、`cae_mesh_generate` 及 `cae_input`。这三项都要求当前工程已授权和 `session_id / project_uuid / expected_revision / request_id`。`cae_input` 还要求 `action` 为 `validate`、`preview` 或 `generate`。生成回执包含 `input_case`、`input_text`、`report`、`mesh_sha256`。可用 `cae_model_read` 取对象 ID。跨工程或跨版本请求会被拒绝。创建工程、保存和重开仍需使用桌面菜单，M2 不提供 `cae_project`、输入冻结或作业提交。

**定向验证**。为遵守一次只运行 1～2 项定向用例的约定，将 TEST-004、005 和 TEST-006 的桌面部分合在 [native_prism_contract](../tests/native_prism_tour.cpp)，另一项为 [gmp_native_input](../tests/test_native_input.cpp)。两项均通过。

- 桌面巡览在隔离端口启动带令牌的桥和真实 `gmp_mcp` 子进程，经 stdio JSON-RPC 发现 45 个工具，其中 6 个为原生 CAE 工具。分别从两个空工程通过 MCP 和人工菜单建模，归一化项目路径后 R20 文本一致。
- 此次基准网格为 353 个节点，813 个 TET4，体积 0.0025 m³。left、right 各 16 个面单元，ysym、zsym 各 166 个面单元。含面单元总数 1177。交换网格文件内的左右组名后指纹校验阻断生成。系数和单元数不作为跨版本固定断言。
- 打开材料、截面、变量、力学、步、边界及统计表单，取消不改模型。人工输入 30 K，读回 323.15 K。MCP 改回 313.15 K 后再改至 323.15 K，只有 T 初值变化，网格 SHA 不变。增加错误右端约束被拒绝。部件改长至 1.2 m 后旧网格失效，重划成功。重复生成维持一个网格、一个输入算例。已验证同路径保存和重开。
- CTest 独立解析生成块，逐字段对照 [bar.i 基准](../tests/fixtures/native-m1/bar.i) 的有效部分，并检查重复名称、内部键、失效块删除和二次装配。未执行全量测试、求解器 `--check-input` 或 LIMS 作业。跨目录迁移、故障恢复、两轮历史及位移云图继续按 M3～M6 验收。

```bash
cmake --build build --target gmp_ise gmp_mcp gmp_native_input_test -j4
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_MCP_BRIDGE_PORT=0 GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_prism_contract \
  GMP_SCREENSHOT_DIR="$(mktemp -d /tmp/gmp-m2.XXXXXX)" ./build/gmp_ise
```


### M3 · 持久化与重开（6 人日）

- [ ] **TASK-009 工程扩展和分阶段保存**（P0，持久化，3 人日，依赖 008）。修改 ProjectData、ProjectStore、窗口保存入口，支持草稿、分阶段写入、模型版本和引用恢复。写入失败不破坏旧工程。验收 TEST-007。
- [ ] **TASK-010 路径迁移与兼容**（P0，持久化，3 人日，依赖 009）。将快照、作业、制品纳入收编清单，补充移动、另存、缺件和旧文件夹具。用预置历史验证后，在 M4 用真实结构再核对。验收 TEST-008、014。

### M4 · 统一远程作业和结果（12 人日）

- [ ] **TASK-011 绑定快照与模型**（P0，求解服务，3 人日，依赖 009）。接通 SnapshotService、MooseSnapshot、提交前依赖校验与只读参数摘要。更改网格字节或档案后拒绝旧准备结果。验收 TEST-009。
- [ ] **TASK-012 原生作业状态与恢复**（P0，远程作业，4 人日，依赖 011）。引入 RemoteJobService、可替换的 SimClient 传输和本地回执。改接提交、刷新、取消、复算菜单及作业监控。模拟超时、退出、重开和重复请求。验收 TEST-009、010。
- [ ] **TASK-013 按运行归档与恢复结果**（P0，远程作业，3 人日，依赖 010、012）。按远端路径收取、核验、去重和关联制品，支持离线重开和单独补下载。两轮同名文件互不覆盖。验收 TEST-008、011。
- [ ] **TASK-014 视口实际字段读回**（P0，后处理，2 人日，依赖 013）。改接结果树、VTK 显示与状态查询，加入分量、终帧、范围、字幕清理及错误提示。复现并拦截截图中的错误着色。验收 TEST-011。

### M5 · MCP 接入（6 人日）

- [ ] **TASK-015 原生工程和建模工具**（P0，MCP，3 人日，依赖 008、009）。在 McpServer、McpBridgeServer 和桌面适配器实现会话、工程、读写、网格和输入动作。加入能力发现、版本冲突、权限、路径检查与操作轮询。验收 TEST-002、012。
- [ ] **TASK-016 作业和结果工具**（P0，MCP，3 人日，依赖 014、015）。共用准备、确认、提交、刷新、归档、显示及读回接口。为旧工具增加作用范围，确保原生请求绝不回落外部快照。验收 TEST-010、012。

### M6 · 交接验收与交付（5 人日）

- [ ] **TASK-017 双向交接及 node138 实算**（P0，测试与计算，3 人日，依赖 016）。在隔离路径完成双入口等价性验证和两轮真实提交，记录数值、工件、作业号、实际节点、重开证据与异常恢复记录。验收 TEST-013、015。
- [ ] **TASK-018 兼容回归与手册**（P1，维护与文档，2 人日，依赖 017）。核对旧工程和旧 MCP 流程，同步 `doc/schema/`、`doc/contracts/`、工具示例及课程讲义。提供工程移交清单、恢复说明和版本限制。验收 TEST-014、015。

**估算合计 52 人日**，其中 P0 为 50 人日。可并行安排 005 与 006、010 与 011、015 与 M4 的作业实现。人日不等同于交付日期，M2 后按实际原生几何和映射改造量重估。若缩减范围，优先延期向导、批量历史导入等便利功能，保留两个入口、两轮真实提交与重开验证。

## 9. 定向验证与首例验收手册

### 9.1 测试矩阵

以下为全程验收矩阵，M1、M2 实测范围与结果见第 8 节。标为“已有”的名称是可复用的定向入口，只覆盖部分基线，须补本方案的增量断言。其余为拟增用例。常规测试使用临时工程、隔离设置和可计数的假 LIMS，保证无意外真实提交。

| 编号 | 入口 / 层级 | 最小操作与通过条件 |
|---|---|---|
| TEST-001 | 已有 `model_tree_projection_contract` + 命令测试 | 两个入口各创建、修改、重命名同型对象。规范化文档、引用、树计数、属性值、失效集相同。批次末尾注入非法字段，全部还原 |
| TEST-002 | 新增 `gmp_native_session` | 并发改同一字段、旧会话指向新窗口、未确认表单、异步网格迟到、相同值重复提交。拒绝冲突，未改变版本与文档，无跨窗污染 |
| TEST-003 | 已有 `workflow_preflight_contract` | 删除必需引用、温度格式错误、组维数错误。人工和 MCP 错误码、字段定位一致。无载荷的合法首例可提交，MC01 规则仍有效 |
| TEST-004 | 已通过 `native_prism_contract` | 从空工程生成五组，逐组读网格坐标、维数与数量。交换 right/left 标记应阻断。改长后重新划分，改 T 后网格 SHA 不变 |
| TEST-005 | 已通过 `native_prism_contract` | 双击检查三个材料、截面、T、力学、BC、步及统计对象。修改并取消无变化，确认 30 K 后读回 323.15 K。错误右端约束被识别 |
| TEST-006 | 已通过 `gmp_native_input` 和 `native_prism_contract` | 解析生成的块与第 3 节比较。自动变量不重复，输出统计齐全，删对象无残留，二次同步不重复登记。两入口同参数等价，R20/R30 仅温度有效值不同 |
| TEST-007 | 新增 `native_project_roundtrip_contract` | 保存不完整草稿、完整工程、模拟写失败再重开。ID、参数、输入和诊断符合保存版本，失败后旧文件仍可用，旧输入无法冒用 |
| TEST-008 | 已有 `project_portable_relative_paths_contract` | 把 YAML 和隐藏工作目录移到中文空格路径，原路径不可用，断网重开并另存。检查 UUID、快照、结果路径和历史哈希。缺件、重名异内容有诊断 |
| TEST-009 | 新增 `gmp_native_snapshot` | 分别替换网格、输入、映射版本、附件。过期提交零 POST。正常提交前 Jobs 已出现，按原快照复算字节一致，按当前模型提交新版本 |
| TEST-010 | 新增 `gmp_native_remote_job` | 假服务覆盖重复请求、接收后超时、崩溃恢复、乱序、取消和两个分组。按请求号核对 POST 次数，未知不重发，旧会话回执不串工程 |
| TEST-011 | 已有 `results_workspace_contract` + 制品测试 | 两作业同名文件、下载中断或摘要错、重复下载、错误数组、切回网格。各自可追溯且无重复，色标与场值相符，旧字幕清除 |
| TEST-012 | 新增 `gmp_native_mcp` | 通过真实 MCP 工具发现和 Live RPC 读写。分别断开桥、缺写权限、错版本、路径越界。拒绝后无文件、模型或提交副作用，作用范围清晰 |
| TEST-013 | 新增 `native_handoff_contract` | 人工建 R20，重启软件与 MCP 后由新 AI 会话只读工程接手并改至 R30。用假服务完成两轮，核对模型等价、同一事件序列及两次提交 |
| TEST-014 | 已有 `gmp_mcp_specimen` 或 `gmp_ise_phase0` | 针对改动选试样、旧快照、旧工程或 HC 档案夹具。旧工具可用且未伪装原生工程。载入历史文件不自动生成 Jobs |
| TEST-015 | node138 真机、桌面 + MCP | 执行第 9.2 节，两个不同远端作业、同一工程、同一网格、两份原生输入、两组可复查结果全部通过。留证后才能勾选 |

**等价性比较方法。** 为人工与 MCP 分配两个独立空工程。逐步输出去标识化的对象图、引用、有效参数、校验码、失效集、物理组、输入块和提交清单。忽略随机 ID、目录、时间戳和纯注释。严格比较单位、类型、作用域、激活状态和数值。相同工程的保存重开则必须逐项保留真实 ID。跨工程独立重划允许节点编号变化，同一工程只改温升必须保持网格字节一致。

### 9.2 真实验收步骤 · MCP 建模，人工接续

1. **准备。** 使用独立空目录、唯一 LIMS 分组与干净窗口。记录构建版本、桥协议、档案和映射版本。通过 LIMS 健康信息与路由核对目标 node138（历史地址 `192.168.0.138`），确认 `hc_moose-opt` 可用。目标不明时记录环境阻塞，不切换节点，也不把历史作业当本轮结果。
2. **MCP 建模。** 新建并命名 `prism.gmp.yaml`，按第 3 节逐项建模，生成网格，读取模型树和工作流诊断。人工抽查 T、材料、截面、约束和分析步的可编辑属性及工程标题。禁止导入现成输入、先在外部求解再导入结果或直接写 YAML。
3. **R20。** 生成并保存输入，检查 `structured`、三条有效约束、右端自由、无阻断错误、追溯字段齐全。经共享作业命令提交，在 CAE 作业模块看到同一 ID 的排队或后续状态。归档 CSV 和 Exodus，核对第 3.3 节并记录原始状态。保存，退出桌面端和 MCP。
4. **人工接管。** 从磁盘重开，先离线查看 R20 的模型和两个结果。用属性页把温升 20 K 改为 30 K。核对网格仍可用、当前输入过期、旧作业仍成功。保存后再重开，确认温升和历史均保留。尝试沿用 R20 的准备凭证提交当前模型，必须被拒绝。
5. **R30。** 在 CAE 作业模块选择“按当前模型重新提交”。检查差异只包含预期温度变化，生成新快照与新作业。核对 `project_uuid` 相同、模型版本递增、网格摘要相同、输入摘要不同、run ID 和 job ID 均不同。分别检查第 3.3 节的数值和比值。
6. **最终交付。** 再次保存并关闭。将整个工程复制到新位置，在原目录不可用的条件下重开。依次选择两次作业的 X 位移终帧，核对约 0～0.200 mm 与 0～0.300 mm，检查两份 CSV，切回 R20 再回模型，当前温升仍为 30 K。新 MCP 会话不依赖原聊天记录即可读回两轮证据。整个过程只发生两次真实求解提交。

**反向验收。** TEST-013 把创建与改参的入口对调。新会话只提供工程路径和修改目标，必须先读取工程身份与版本，不允许重建一个同名工程。反向流程先用假服务覆盖，数值求解证据来自 TEST-015。两条路径都需通过。

**验收证据包。** 保存工程及工作目录、去敏后的两次请求和回执、输入差异、网格与制品摘要、实际 solver 与节点证明、两次终帧状态、CSV 原始行、解析解误差表、重开前后对象对照，以及显示属性页、作业列表和两张云图的截图。记录工具版本、日期、执行人、失败项及复测结论。不得把凭据或完整私人会话打入证据包。

### 9.3 新会话交接提示词（功能上线后使用）

> 打开我指定的 `prism.gmp.yaml`，用 GMP-ISE 原生工程工具读回工程路径、档案、当前温升、网格摘要和第一次作业。若能力不足、工程不符或有人正在编辑，请保留现场并说明。确认这是已完成 20 K 自由膨胀的同一工程后，仅把温升改到 30 K。保持原网格、右端自由和第一次作业，保存、重开并检查生成输入的差异。通过 CAE 作业模块向既定 node138 提交当前模型一次。提交状态未知时先对账，禁止再次发送。归档结果并显示第二次作业的终帧 X 位移点场，核对所选数组、分量、数值范围、端面平均位移和体平均轴向应力。保存工程，列出两次作业号、快照、结果路径和误差。不能使用外部输入快照或单独导入结果来代替工程操作。

此提示词用于独立复测或反向交接，不在 TEST-015 的两次真实提交之外自动执行。

### 9.4 后续实施时的定向命令

遵守仓库 [AGENTS.md](../AGENTS.md)。每次代码修改仅选相关的 1～2 个用例。缺用例先补，合同修改使用定向 CTest，GUI 优先跑过滤后的真实点击。以下是两个已有入口的示例，按改动选用。不得用全量巡览或全量 CTest 代替日常定向验证，不得删减原断言。

```bash
cmake --build build -j4
ctest --test-dir build -R '^gmp_ise_phase0$' --output-on-failure

GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=project_portable_relative_paths_contract \
  GMP_SCREENSHOT_DIR="$(mktemp -d /tmp/gmp-native.XXXXXX)" ./build/gmp_ise
```

## 10. 发布、回退与待确认问题

### 10.1 发布条件

- **M1～M2** 先以定向测试证明现有 GUI 已走共享命令，人工从空工程能生成等价输入。禁止只给 MCP 增加专用算例脚本。
- **M3～M4** 在测试开关下启用原生工程扩展，验证离线重开、改参失效、旧快照复算、超时恢复和多作业归档。假服务全部使用隔离目录。
- **M5～M6** 按桥能力开放原生工具，完成双向交接和真实两轮验收。工程数据丢失、跨项目污染、重复提交、过期输入可提交、错误场图仍报告成功或任一数值越限，均阻断发布。
- **回退** 关闭新增写入和提交入口，保留查询、回执恢复、制品取回与工程只读能力。现有外部工具继续显式可用。回滚前备份增强工程与工作目录，旧版使用升级前副本，禁止降级覆盖。已受理的远程作业单独核对，回退不触发取消或再次提交。

### 10.2 待确认问题与默认决策

| 评审事项 | 本方案默认决策 | 责任角色 / 最迟确认点 |
|---|---|---|
| 原生无头模式是否首发 | 先保证可见桌面工程的双向交接，保留无头外部快照模式 | 产品与架构 / M1 |
| 标量统计入口 | 先用 Outputs 下的可编辑子类型，避免改变现有根节点集合 | CAE 与求解映射 / M2 |
| 旧版写回扩展字段的风险 | v2 增量、显式升级、备份与版本提示。若要求旧版无损回写，先单独评审格式保护 | 持久化负责人 / M3 |
| LIMS 可否提供请求号查询及权威制品摘要 | 首版沿用现有 API，未知提交保留人工对账路径，本地摘要和远端核验分列 | LIMS 与桌面负责人 / M4 |
| 求解误差与可交付证据 | 使用第 3.3 节建议容差。若需要调整，先记录依据并评审，不能在失败后临时放宽 | 计算与测试负责人 / M6 前 |

**文档状态。** M1、M2 共完成 8/18 项，剩余 10 项。已生成原生自由热膨胀 R20/R30 输入并验证同路径重开。尚未向 node138 提交验收作业。

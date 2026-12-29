# GMP-ISE 项目文件 Schema v2

> 状态：Phase 0 冻结基线  
> 版本：`2.0.0`  
> 对应需求：REQ-010、REQ-011、REQ-012、REQ-013

---

## 1. 概述

`.gmp.yaml` 是 GMP-ISE 的项目持久化文件。Schema v2 在 v1 基础上增加：

- 显式 `schema_version` 字段（替代原 `version`）。
- 活动应用档案（`application_profile`）与求解单位合同（`unit_contract`）。
- 网格快照（`mesh_snapshot`）与 Physical Groups 清单。
- 输入快照与结果追溯字段。
- 扩展的模型树节点类型：Assembly、Physics、Constraints、Selections/Sets。

旧版项目文件仍可读；加载时按 v1 处理并迁移为 v2 内存模型，保存时统一输出为 v2。

---

## 2. 顶层结构

```yaml
schema_version: 2
saved_at: "2026-09-02T10:00:00Z"

application_profile:
  profile_id: "DamSafetyApp-opt"
  profile_version: "1.0.0"
  mapping_version: "1.0.0"
  solver_program: "DamSafetyApp-opt"

unit_contract:
  name: "SI"
  length: "m"
  force: "N"
  time: "s"
  mass: "kg"
  pressure: "Pa"
  temperature: "K"
  display_to_solver_factors:
    length: 0.001          # 显示 mm -> 求解 m
    force: 1.0
    pressure: 1000000.0   # 显示 MPa -> 求解 Pa

model:
  Parts: []
  Sketches: []
  Features: []
  Datums: []
  Materials: []
  Sections: []
  Assembly: []
  Physics: []
  Steps: []
  BC: []
  Loads: []
  Interactions: []
  InteractionProperties: []  # 命名接触属性。旧工程缺少此根时，工作区补为空。
  Constraints: []
  Selections: []
  Functions: []
  Variables: []
  VectorPostprocessors: []
  Outputs: []
  Mesh: []
  Input Cases: []
  Jobs: []
  Results: []

mesh_snapshot:
  path: "mesh/case.msh"
  sha256: "..."
  physical_groups:
    - name: "concrete"
      dim: 3
      tags: [1]
      entity_count: 1
      element_count: 1000
    - name: "bottom"
      dim: 2
      tags: [2]
      entity_count: 1
      element_count: 100
  summary:
    mesh_dim: 3
    node_count: 1331
    element_count: 1000
    element_type: "TET4"
    quality_min: 0.15
    quality_max: 1.0
    quality_avg: 0.82

gmsh:
  # GmshPanel 设置，与 v1 兼容
  # Assembly 自定义 Physical Groups 使用标量 JSON 保存，以保持既有 gmsh 设置读写器兼容。
  custom_physical_groups_json: >-
    [{"version":1,"name":"contact_concrete","dim":2,"entities":[{"tag":7,"owner":"instance_concrete","bbox":[0,0,20,100,50,20]}]}]

moose:
  # MoosePanel 设置，与 v1 兼容
  # 新增：input_snapshots（历史快照列表）
  input_snapshots: []

viewer:
  # VtkViewer 设置，与 v1 兼容
```

---

## 3. 模型树节点条目

每个节点条目统一格式：

```yaml
- id: "9d5c0182-7ee6-4dc7-9c2e-1bd3ab1b7f55" # 可选；加载旧项目时生成，首次保存后固化
  parent: "c180f159-e335-46ef-931b-385ce37eae31" # 可选；缺省挂载到 kind 对应根节点
  name: "Material-1"
  kind: "Materials"
  status: "ready"   # 规范值：ready | incomplete | invalid | stale | disabled；兼容保留 Generated/Running/Success 等运行态
  params:
    type: "ComputeIsotropicElasticityTensor"
    youngs_modulus: "30e9"
    poissons_ratio: "0.2"
```

`id` 是全项目唯一的稳定对象身份，与可变的 `name` 分离。旧 schema v2
文件可省略该字段；加载时为对象生成 UUID，首次保存时写回。固定根节点
使用 `root:<kind>` 保留 ID，不重复写入 `model` 对象序列。重命名不改变 `id`，
复制以及删除后重建必须生成新 `id`。重复的非空 `id` 必须拒绝加载。

### 3.1 新增节点类型

| 节点类型 | kind | 说明 |
|---|---|---|
| Assembly | `Assembly` | 装配实例与变换 |
| Instance | `Assembly` 子项 | 部件引用 + 平移/旋转/缩放 |
| Physics | `Physics` | 物理场/求解方程（如 solid_mechanics） |
| Constraint | `Constraints` | 耦合/约束/接触 |
| Selection/Set | `Selections` | 命名的节点/面/体集合 |
| Input Snapshot | `InputSnapshots` | 历史输入快照引用 |

Assembly 子项使用稳定的 `params` 合同：

| 字段 | 类型/缺省值 | 语义 |
|---|---|---|
| `type` | `PartInstance` | 当前实例类型 |
| `part` | string，必填 | 对 `Parts` 子项名称的引用 |
| `translate_x/y/z` | number，`0` | 模型单位下的平移 |
| `rotate_x/y/z` | number，`0` | 角度制欧拉旋转，按 X → Y → Z 顺序应用 |
| `scale_x/y/z` | positive number，`1` | 各轴缩放，必须大于 0 |
| `visible` | boolean，`true` | 是否参与装配模型和后续网格生成 |
| `order` | number | 实例应用顺序；相同值保持模型树顺序 |

实例名称用于生成 Gmsh 顶维物理组 `<instance>`，其边界使用
`<instance>_surface`。Part 几何或实例参数修改后，Assembly 及其下游 Mesh、输入、快照和
Job 必须标记为过期；项目保存重开不得丢失引用和变换。

Assembly 上由用户建立的专用 Physical Group 写入 `gmsh.custom_physical_groups_json`。
每个实体记录 `owner`（所属 Assembly 实例）、`bbox`（六分量几何包围盒签名）和 `tag`
（仅作原始匹配提示）。项目重开重建 Assembly 后，读取器必须先限定 `owner`，再以 `bbox`
重绑定；不得把可能复用的裸 Gmsh tag 当作稳定身份。几何变化导致签名无法匹配时应跳过
该组并给出日志提示，禁止静默绑定到其他实例或其他面。

### 3.2 状态字段

节点 `status` 用于表达其与上游依赖的关系：

- `ready`：配置完整且未过期。
- `incomplete`：缺少必需参数。
- `invalid`：参数校验失败。
- `stale`：上游对象已修改，当前节点结果（网格、`.i`、快照）可能失效。
- `disabled`：用户显式禁用或目标应用不支持。

---

## 4. 兼容性与迁移

### 4.1 读取规则

1. 若文件包含 `schema_version`，按该版本解析。
2. 若文件仅包含 `version: 1`，视为 v1，所有新增字段使用默认值：
   - `schema_version = 2`
   - `application_profile` 为空（需用户后续选择或保留默认值）。
   - `unit_contract` 为空。
   - `mesh_snapshot` 为空。
3. 未知 `schema_version`（>2）应拒绝加载并提示升级。

### 4.2 保存规则

保存时始终输出 `schema_version: 2`。

### 4.3 向后兼容字段

- `gmsh`、`moose`、`viewer` 块保持 v1 字段不变。
- `model` 下各根节点保持为序列，便于 yaml-cpp 直接读取。

---

## 5. 验证检查表

- [ ] 旧版 `.gmp.yaml` 可加载，且保存后带有 `schema_version: 2`。
- [ ] 新 schema 项目保存/重开后，应用档案、单位合同、网格快照字段完整恢复。
- [ ] 未知 schema_version 被拒绝并给出可读错误。
- [ ] 缺少新增字段时，加载不崩溃，使用安全默认值。
- [ ] Assembly 自定义 Physical Groups 保存重开后按所属实例和几何签名恢复；几何不匹配时安全拒绝。


### 共享接触属性

`InteractionProperties` 内的 `ContactProperty` 按对象 ID 引用，保存 `model`、`formulation` 和库仑摩擦的 `friction_coefficient`。面到面接触在创建步或后续步的修改中用 `contact_property_id` 指向属性，保留各对的罚刚度、面积归一化、滑移和搜索容差。在求解前按有效步展开。引用失效时阻止提交，仍有引用（含抑制或后续步）时禁止删除。未设置引用的原有接触继续读取自身参数。

压力相关摩擦使用 `model=coulomb`、`formulation=mortar`，以 `friction_coefficients` 和 `friction_pressures` 保存空格分隔的两列数值。每列至少两项，等长、有限且非负，压力严格递增。表格与常数 `friction_coefficient` 互斥。取消压力依赖后使用单个系数。输入投影在两点之间线性插值，范围外取邻近端点。HC 采用三维接触乘子，投影时去除节点罚刚度、面积归一化与切向容差，重新生成时清理保留前缀 `gmp_mortar_<序号>_` 的派生块。

多对 HC 拉格朗日接触可用相同的 `primary` 表面名。投影只为该主面创建一个低维网格块。各对的 `secondary` 必须独立，且同一步中不能同时作为主面。每对仍有独立的法向和两个切向乘子。按表面名检查，不识别不同名称下重叠的网格面。

共用主面时，求解输入采用完整 SMP 和 MUMPS，避免接触乘子耦合时 LU 分解出现零主元。保留原分析步的存储设置，显式指定不兼容的预处理器会阻止生成。查找接触对的候选、预览和容差均为窗口临时状态。确定后将勾选行作为一次模型编辑提交，沿用 Interactions 与 Constraints 的已有数据结构。

候选表编辑同类型的已有接触或绑定时保留 ID，以 ModelEdit::Replace 逐条替换。修改行与勾选的新建行在同一事务中提交。按名称筛选或排序不影响提交范围。取消勾选“显示已有相互作用和绑定”时暂存其草稿，确认时排除这些已有对象。取消整个对话框则丢弃草稿。

初始步中已解析的命名网格面，若没有跨步修改，可用 ModelEdit::ConvertPair 在 Interactions 和 Constraints 间转移同一 ID 的叶对象。原对象删除与目标对象创建使用同一事务，冲突时整批回滚。保留主从面和抑制状态，目标类型使用对应的参数，旧类型专用字段不随对象转移。名称筛选会从多选范围排除隐藏行，不清除已修改的草稿。宏暂不回放跨类型转换。

接触候选表的间隙是临时测量值，不写入 Interactions 或 Constraints，也不修改求解容差。几何测量依赖对应网格和原始 BREP 的指纹校验及唯一面匹配。移动工程时需保留网格和关联几何文件的相对路径。

合并后的接触用 primary 和 secondary 分别记录去重后的命名网格面，多个成员用空格分隔。沿用排序后第一条记录的名称、标识和参数。确认时同一事务移除并入的其他已有记录。求解输入用 ParsedGenerateSideset 构造额外的合并面，保留原有边界。成员缺失、重叠主从角色或冲突从面须在提交前修复。

自动检测使用同一组 primary、secondary 字段。共享边延伸可以加入未直接检出的邻面，按角度合并只组合检出的候选。两种处理都保留原始网格组，搜索角度、横向错位选项和过闭合提示仅用于当前候选表。

候选表的创建步使用现有 _cae_start，值为 Initial 或分析步的稳定标识。合并相容历史时保留最上行的标识、创建步和 _cae_updates。若后续修改中重复存有旧主从面名称，合并时移除与原定义相同的面字段，让后续步继承并集。后续真正换面、修改记录不同或创建步晚于或等于已有修改步时阻止提交。

首个启用的瞬态步同时设置 _cae_join 与 _cae_switch 时，同一持续有效的三维拉格朗日库仑接触可通过 _cae_updates 改变摩擦系数或压力表。按步解析属性标识，在上一收敛步末到达边界后切换。同步时刻和时间记录由生成器派生。若改变接触面、类型或启停状态，连续输入仍拒绝提交。

E05BA 复用每步的 _cae_force_ramp。为真时新建集中力、力矩默认选线性斜坡，连续有效的拉格朗日摩擦属性在修改步内从上一步常数线性变化到目标值。为假或缺失时保留瞬时变化。已有载荷的显式幅值不重写。E05BA 当时只处理常数起点，压力表起点见 E05BC。仅编辑后续步接触属性时不写入与前一步相同的 primary 和 secondary。

E05BB 沿用两列属性数据。ASCII 数据按系数、压力读入，忽略整行空白的末尾占位，拒绝中间空行和不完整行。起始系数为常数时，斜坡目标在每个点用当前压力查表，后续传递步按新压力继续求值。

E05BC 不新增工程字段。上一有效步为压力表、后一有效步修改摩擦且选择线性变化时，生成 GmpStepContact 和 GmpStepFriction。pressure_snapshots 记录斜坡起始时间。函数 x 为当前法向压力，z 为该节点上一步收敛压力。求解端需加载与当前 MOOSE 匹配的 GmpContact 扩展。瞬时切换、常数起点仍使用原生对象。

E05BD 沿用按步修改记录。使用步末压力的输入由 GmpContactUnion 合并已有面组，保留原始成员与名称。仅在求解器投影中改写主从面，不写回工程。压力快照按时间顺序列出，续算沿用原网格、两个进程和检查点，不向 MCP 写入求解器内部数据。

Jobs 的运行参数 `replay_csv_offsets` 是 JSON 字符串。键为原始 CSV 文件名，值为各次恢复前的字节数数组，兼容此前的单个数值。只在检查点写入中断并从上一完整步恢复时记录。失败或终止后保留已有位置。成功或开始新的完整分析后清理位置记录。

E06BH 沿用这些位置。仅当续写首行与前一行的数值时间完全相等、列数与表头一致、重算行数值有限时，副本在该时刻采用重算行。原件保留。其他位置重复或时间倒退时不生成副本。只读运行信息 `replayed_times` 为 JSON 字符串，按原始 CSV 文件名列出副本采用重算行的时刻，例如 `{"model_history_csv.csv":[6.5,10],"model_early.csv":[6.5],"model_late.csv":[10]}`。没有生成副本时字段缺省。重新完整提交会清除此信息。

# GMP-ISE MCP 跨 AI 会话使用手册

2026-12-29 · E06BP · 54 项工具。适用于 GMP-ISE 桌面程序及同版 `gmp_mcp`。适合换一个 AI 客户端、新开聊天、接手同事工程或从自然语言建立试样。与 UI 改造计划分开维护，见 [CAE 下一阶段优化清单](CAE下一阶段Abaqus交互优化清单.md)。

[新会话速查](#start) · [连接配置](#connect) · [工具选择](#choose) · [材料与截面](#material) · [双销孔试样](#ct) · [热膨胀算例](#heat) · [远端作业查询](#job) · [跨会话交接](#handoff) · [工具速查](#tools) · [故障排查](#help)

**第一次使用**　先按第 1 节接入，再把下方提示词发给 AI。**已接入的会话**　直接复制下方提示词即可。将方括号内内容换成实际值，保留原工程备份。聊天中粘贴文档不会自动安装或连接 MCP 服务。

[45 项工具实测手册](p0-mcp/README.md) · [按工具检索并播放本机录像](p0-mcp/index.html) · [历史测试请求与字段](p0-mcp/cases.json)。48 个用例覆盖 45 项工具。016、017、027 验证失败保护，对应成功路径见 046～048 的本机测试接收端、模拟控制端和参考程序。宏界面及混合撤销请看 [R25～R26](p0-r26/verification.md)。

<a id="start"></a>

## 换到另一个 AI 时，先判断能做什么

**希望 AI 像人工一样留下可编辑的草图和特征**　先检查客户端的工具清单里有 `cae_sketch_draw`、`cae_sketch_edit`、`cae_part_extrude`，再用 `cae_session_get` 确认当前工程和能力。只有 47 项且缺少上述工具时，先核对客户端实际启动的 `gmp_mcp.exe` 路径，与桌面程序一起换成同一新版，重启 MCP 连接并刷新工具清单。不要自动切换成试件模板。可直接参考[狗骨头绘图参数](p0-e07ad/dogbone.json)和[分步演示](p0-e07ad/index.html)。

原生接口把坐标、图元和约束交给桌面的草图及特征逻辑，不需要逐次模拟鼠标点击。OpenCASCADE 构造实体，软件自带的 Gmsh 库生成预览网格和物理组。独立试件模板 `create_specimen_simulation` 则按参数生成几何脚本，调用外部 Gmsh 程序划网格，不会在当前模型树加入可编辑的草图和拉伸特征。

| 新会话的条件 | 第一步 | 可以报告的结果 |
|---|---|---|
| 只有手册，没有本机工具 | 请 AI 根据手册设计流程，列出所需参数、缺项和预期检查点。 | 仅给方案，不能声称已读取或修改工程。 |
| 已连接 MCP，尚未接通桌面 | 调用 `list_specimen_templates` 验证服务，再按第 1 节连接桌面。 | 能列出模板。若遇到 `GUI_REQUIRED`，检查桥接端口和启动参数。 |
| 能看到目标工程 | 复制下方只读提示词，替换工程路径和模型名。 | 列出实际返回的版本、对象和诊断。切换模型后重新读取。 |
| 需要编辑或计算 | 先说明改动对象和单位，区分模型写入、文件生成、求解提交。 | 只有用户授权的动作才执行。第 3 节有建模示例，第 4 节有预检与回读步骤。 |

**当前接口核对**　使用 macOS 构建的 `gmp_mcp --stdio --headless` 进行握手，协议版本 `2025-03-26`。运行时列出 54 个工具、7 个试样模板。无桌面桥时 `cae_session_get` 返回 `GUI_REQUIRED`。有桌面桥的只读自测见 [E06AY 回执](p0-e06ay/checks.txt)。第 5 节列出全部工具。历史 48 个用例的参数中仅 `control_gui_viewport` 的声明与当前版本有差异，详见第 3 节 BE。此轮未重跑全部 48 个用例。

## 先复制这一段，验证新会话能否看到目标工程

```text
请通过 GMP-ISE MCP 只读接手工程。
目标工程绝对路径为 [路径]，活动模型为 [模型名]。这次只做检查。
1. 确认能调用 cae_session_get、cae_model_read。工具名有客户端前缀时按后缀匹配。
   如果工具缺失，报告缺什么并停止，不要改文件、模拟鼠标、猜测模型数据或调用求解器。
2. 调用 cae_session_get，核对 project_path、model_name、profile、legacy、
   editor_busy、write_enabled、model_revision。若路径或模型不符，停止并报告。
3. 用刚读到的 session_id 和 project_uuid 调用 cae_model_read。
   按 kind 汇总对象数量，列出材料、截面、边界条件、作业及 diagnostics 中的阻断项。
4. 再次调用 cae_session_get。若会话、工程、模型或版本发生变化，停止并报告差异。
5. 返回工程、模型、版本、主要对象名称和需要处理的问题。若没有实测结果，明确说明。
   不写入、不生成文件、不提交作业，不输出令牌。
```

**接通判据**　AI 返回的路径、模型名与桌面一致，能读取具体对象和诊断。空工程可以没有材料。只看到工具清单仅能证明服务端已启动。若返回 `GUI_REQUIRED`，先查第 6 节。

<a id="connect"></a>

## 1　连接自己的 AI 客户端

### Windows 下两个程序怎么选

| 你想做什么 | 启动方式 |
|---|---|
| 手工建模、划分网格、提交作业、看结果 | 双击 `gmp_ise.exe` 打开桌面。 |
| 让 AI 读取或修改桌面当前工程 | 打开 `gmp_ise.exe` 和本机桥，在 AI 客户端里配置 `gmp_mcp.exe`。使用 stdio 时，客户端自动启动接口进程。先做只读自测，写入时再授权。 |
| 只让 AI 新建一个空白工程文件 | 客户端启动 `gmp_mcp.exe`，调用 `cae_project_create` 并仅传 `project_path`。可关闭桌面，生成后再用主程序打开。 |

`gmp_mcp.exe` 没有建模窗口。直接双击时，它可能在终端等待协议请求。桌面里的“交换 → MCP 只读自测”也会调用它，请保留同一版本的两个程序和运行库。

### 1.1　先打开目标桌面窗口

1. Windows 解压整个安装包，确认 `gmp_ise.exe`、`gmp_mcp.exe` 和运行库在同一目录。macOS 源码构建产物位于 `build/`。用同一版本的两个程序。
2. 打开工程并保存，确认当前模型名称。选择 **工具 → MCP Live Bridge**，记下菜单显示的实际端口。首次连接保持 **允许本机 MCP 编辑当前模型** 未勾选。
3. 点击上方 **交换… → MCP 只读自测**。出现“只读自测通过”并显示对象数量和版本后，再配置 AI 客户端。“读取 MCP 状态”只看桌面内部状态，不能替代独立进程自测。
4. 两个工程窗口同时打开时，分别指定端口，例如 18420 和 18421。让 AI 连接对应窗口，并再次核对路径。可用以下启动方式代替手动开启桥接。

Windows PowerShell 示例，按实际安装位置调整路径。

```powershell
& 'C:\GMP-ISE\gmp_ise.exe' --mcp-bridge=18420
```

macOS 示例，在仓库根目录运行。

```bash
./build/gmp_ise --mcp-bridge=18420
```

### 1.2　推荐用 stdio

在支持本地 MCP 的 AI 客户端中添加服务，名称可用 `gmp-ise`。客户端负责启动 `gmp_mcp`。下面是支持 `mcpServers` 格式的客户端配置示例。已有其他服务时只合并对应条目。若使用表单，分别填写程序路径和每个参数，不要把整行命令填到程序路径中。

```json
{
  "mcpServers": {
    "gmp-ise": {
      "command": "C:\\GMP-ISE\\gmp_mcp.exe",
      "args": ["--stdio", "--gui-bridge", "http://127.0.0.1:18420"]
    }
  }
}
```

macOS 将 `command` 改成绝对路径，例如 `/Users/a123/Desktop/code/Gmsh-moose-parview/build/gmp_mcp`。参数不变。保存后重连该服务或重启客户端，在新会话运行开头的只读提示词。

### 1.3　可选 HTTP 与无界面模式

| 用途 | 连接方法 |
|---|---|
| 桌面桥接 | 默认 `http://127.0.0.1:18420`，由 `gmp_ise` 提供，供 `gmp_mcp --gui-bridge` 使用。不要把它当作客户端 MCP 地址。 |
| 本机 HTTP 客户端 | 单独启动下方命令。AI 的 MCP 地址填 `http://127.0.0.1:18430/mcp`，使用 HTTP POST。当前不提供 GET 事件流。 |
| 健康检查 | 浏览器访问 `http://127.0.0.1:18430/healthz`。返回成功只说明服务存活，仍要测试授权及工程读取。 |
| 无界面生成 | 用 `--stdio --headless --workspace <独立目录>` 启动服务。可列模板、生成试样文件、创建独立空白工程。读取、编辑、另存当前工程和新建后切换桌面均需桥接。 |

Windows PowerShell，以下命令使用一个独立的本机 HTTP 端口，保持终端运行。

```powershell
& 'C:\GMP-ISE\gmp_mcp.exe' --http 127.0.0.1:18430 --gui-bridge http://127.0.0.1:18420
```

**授权范围**　建议在启动前通过本机环境或客户端的私密配置注入令牌。桌面和 MCP 进程使用相同的 `GMP_MCP_BRIDGE_TOKEN`。HTTP 服务另用 `GMP_MCP_TOKEN`，客户端通过 `Authorization: Bearer <令牌>` 发送。两个令牌用途不同。不要把真实值放进聊天、截图或仓库。仅监听本机回环地址。远程托管的 AI 服务不能直接访问你电脑的 127.0.0.1，需有本机运行的连接器或客户端。

桌面编辑开关控制原生模型写入。开启后，连接该桥的客户端都可能修改当前模型。试样生成、文件导出、GUI 同步、求解是独立动作，不受这个开关统一保护。需要只读时限制 AI 只调用读取工具。工作结束撤权、关闭桥接和独立 HTTP 服务。

### 1.4　按模块接手已有工程

**在同一批次修改刚创建的对象（R24）**

> 请先读取当前工程与版本，确认 HttpSteel 没有重名。在允许写模型后，只用 cae_model_apply 预检下面的 operations，设置 dry_run=true。报告预计的最终弹性模量。未经确认不提交，也不运行作业。

```json
[
  {"op":"create","kind":"Materials","name":"HttpSteel","alias":"test","set":{"type":"ComputeIsotropicElasticityTensor","youngs_modulus":"70000000000","poissons_ratio":"0.25"}},
  {"op":"update","target_alias":"test","set":{"youngs_modulus":"82000000000"}}
]
```

同批次后续 update、rename、delete 可用 target_alias 指向前面 create 的 alias。已有对象用 object_id，二者互斥。别名不跨请求传递。预检通过后若获准提交，重新核对版本，使用新的 request_id 正式执行并读回 82000000000。任何一步失败都应重新读模型和版本。[R24 验收](p0-r24/verification.md) 含 HTTP、stdio、重名回滚与权限检查。文件、队列、求解和取消权限保持原有边界。

**作业与结果交接（R23）**　可在新会话使用以下要求。

> 只读复核当前工程。先用 cae_session_get 确认工程和会话，再用 cae_model_read 读取 Jobs。按作业编号列出状态、输入、场文件、时程及单位。区分历史运行和当前运行。Disconnected 只表示监控中断，提示我在监控中重新连接原编号。没有服务端确认时不要判作终止，不提交、取消或重算。换模型后重新读取会话，缺少的数据明确标为未取得。

[R23 复验](p0-r23/verification.md) 记录两次独立桥接自测及重连后的终止状态核对。接口读取当前工程已有记录，不能单凭文件名确认求解成功。显示单位换算不会改写源 CSV。未新增远端控制权限。

**分析和接触交接（R22）**　可将下列复核要求交给新会话。

> 仅执行只读操作。先调用 cae_session_get，记录 session_id、project_uuid 和 model_revision。用这两个标识调用 cae_model_read，按对象 ID 列出 Steps、Loads、BC、Outputs、Interactions、Constraints 及返回的 diagnostics。按创建步和逐步变更区分新增、传递、修改、停用。把通用接触、小滑移、绑定与内嵌的抑制状态和阻断理由单列。若返回数据缺少步序、覆盖值或求解记录，请写“未提供”，不猜测。最后确认版本未变化。不修改模型、不启动作业。

[R22 复验](p0-r22/verification.md) 中 Loading 的体力为 12 并引用 Ramp，Holding 覆盖为常量 24。该比较发生在恢复传递与删除 Loading 之前，最终工程不能还原所有中间状态。逐步预览仅读取单步输入，求解结果需另行核对。MCP 仍用既有工具与授权范围，未增加自动求解权限。

**网格交接（R21）**　新会话可直接发送下面的请求。

> 只读复核当前网格工程。调用 cae_session_get 取得 session_id、project_uuid 和 model_revision，用该会话和工程调用 cae_model_read。列出所有返回对象的 ID、类型和名称。对 Assembly 中的 Fine 和 Coarse 列出 independent 和 mesh_size。没有返回的字段写“未提供”。再次读取会话，若版本变化请重读。不改模型，不提交作业。

[R21 复验样例](p0-r21/verification.md) 中两个独立实例尺寸分别为 2 和 4 mm。网格文件中各有 216 和 27 个 HEX8，由巡览直接读取 MSH 验证。MCP 对象读取只核对工程交接，不据此推断单元数量、雅可比或验证集内容。验证集只保存在当前机器，未新增 MCP 写工具。可在桌面执行只读自测，核对握手、工具清单、版本和对象。写入保护与幂等测试由隔离巡览执行。

**装配交接（R20）**　可把下面的只读请求交给新会话。

> 先调用 cae_session_get，记录当前工程、会话及版本。用 cae_model_read 读取 Assembly 和 Selections，按 object_id 建索引。列出每个实例的部件或源模型、位姿、independent 和 mesh_size。按 pattern_source_id 和 mirror_source_id 找出阵列种子及镜像原件，按 instance_ids 核对 OriginalOnly 的成员。来源未找到时单列，不按名称猜测，不提交修改。

[复验样例](p0-r20/verification.md) 中，镜像副本和原件 ID 不同，OriginalOnly 只含原件。pattern_index 为从零开始的阵列位置，线性用两项，圆周用一项。来源字段记录创建关系，单成员移动不会重排其余成员。旧工程缺少字段时按未知处理。模型实例的 model_workspace 指向源模型，当前模型读回一条模型实例不等于只有一个几何体。切换模型后重新获取会话再查询。本轮没有扩大写入权限。

**区域与截面交接（R19）**　可把下面这段交给新会话。使用已有的读取接口，操作范围限定在当前模型。

> 只读检查当前工程。先调用 `cae_session_get`，再用 `cae_model_read` 分别读 Parts、Sections、Materials、Assembly 和 Selections。按部件的 `section_assignments` 原顺序排除已抑制项，按 region 列出最后一条记录和重叠项。用 section_id 对应截面对象，标明材料缺失。列出 `beam_axes` 和 `material_axes` 的方向。对名为 BothBeams 的 InstanceSet 核对 `instance_ids` 与装配对象 ID，列出缺失成员。报告模型版本，不修改工程，不提交作业。

补充检查可以这样要求 AI 处理。

> 只读查询 TwinWeb。按 instance_ids 遍历每个成员，用 region_parts 将实例 ID 对应到源部件 ID，检查 instance_regions 里的区域名仍在源部件 cell_groups、region_groups 或 shell_groups 中。分别报告装配成员数和去重后的源部件区域数。读取 material_angles，按区域名核对 material_axes 的附加角度，缺省角度为零。不要改写模型。

[R19 补充示例](p0-r19b/verification.md) 的 TwinWeb 包含两个腹板，映射到同一源部件的一条指派。整实例集没有 `instance_regions` 字段。读到局部集但成员缺失时应提示复核，不要推断为整个实例。圆柱壳按度保存转角，三维样条梁保留参考向量。无需新增工具或修改 MCP 客户端配置。

**混合几何集与嵌套选体（E03D）**　用[实录和复测步骤](p0-e03d/verification.md)创建 Hybrid 或 NestedTip，保存重开后可直接使用以下提示。

> 查询当前会话和版本。只读调用 cae_model_read，分别读取 Selections、Assembly 和 Parts。找到 Hybrid 后，按实例标识列出 regions_by_dim 中“2”的壳面和“3”的实体。检查同一零件的 shell_groups 和 cell_groups，报告悬空引用。查找 SkinOnly，核对它与 Hybrid 的面是否一致。若当前模型是 Top，改查 NestedTip。报告顶层实例、分层引用路径和选中项数，不要把切分标识当作 Gmsh 实体编号。不要修改工程或提交作业。

- 读取时先检查 `params.regions_by_dim`。混合集的 `group_dim` 为 −1，各维度分别保存“实例 ID → 区域名列表”。构建时投影为 Hybrid_faces 与 Hybrid_cells。两种维度可以来自不同实例，不能假定成员相同。
- 单一维度继续使用 `instance_regions`。壳面属于混合部件时读 `shell_groups`。嵌套选区通过实例和部件 ID 路径定位，`@cell:` 后是切分识别信息。直接比对完整引用，不能只取最后一个区域名。读不到其他模型的源部件时标为待核，切换模型后重新获取会话。
- 既无分维度字段又无局部区域字段时，按完整实例集处理。对一个已声明的局部集，若任一成员缺失应报告异常，不能自行扩大到整个实例。

集合记录表示成员关系，实际物理组要在构建装配后核对。材料重绑需从属性模块确认，同一截面的多处指派会一起更新。[本轮自测](p0-r19/verification.md)覆盖集成员与梁轴读回、独立进程只读测试及隔离会话材料写入。沿用既有接口，未增加视口点选命令。

**核对分片后的装配局部集（E03N）**

> 用只读 MCP 找到 ShellSlots，核对它引用的实例、源部件和面组。请分别报告组名数量、壳面片数、总面积，检查是否混入实体外壁。不要修改工程。

先用 `cae_model_read` 读取 Selections。样例的 group_dim 为 2，instance_regions 中该实例只对应一个组名。按 region_parts 找到源部件，再用 `cae_part_faces` 分页取得全部 faces。只统计 shell_group 等于目标组且 cell_groups 为空的面。样例应为 3 片，面积合计约 141.372 mm²。shell_face_count 是整个源部件的独立面总数，存在多个面组时应分别统计。装配物理组的实际成员由桌面生成装配后另行验证。[从选择实例开始](p0-e03n/index.html#E03N-09) · [复测说明](p0-e03n/verification.md)。

**区分同一部件在嵌套装配中的单片引用（E03O）**

> 用只读 MCP 核对当前模型里的 RightOnly。检查是否为二维几何集，是否只有右侧实例的那一片。若没有当前工程的右实例 ID 或下层模型记录，请明确说明还需哪些证据，不要自行补全或更改工程。

1. 先用 `cae_session_get` 确认模型，再用 `cae_model_read` 查 Selections 的 group_dim、instance_ids、instance_regions 和 region_parts。RightOnly 的 group_dim 为 2。源区域集保存整组的组名，几何范围中的单片引用以 `@boundary:2:` 开始，含 `@shell:`。
2. 跨模型的 `@component:` 后面是按层级排列的子实例和源部件 ID。Middle 的 TwinFaces 有两条几何特征相同、子实例路径不同的记录。Top 的 RightOnly 多出中间实例这一级，只应指向右边。比较本次实际 ID，勿写死演示中的值。几何集不指定载荷侧，不能凭引用中的朝向标记推断受力方向。
3. 顶层的本地选择集不包括下层继承集。请分别在对应模型读回，或在桌面复核模型树和生成的物理组。仅凭顶层的本地集无法证明其他组的面积、实例位置或网格。参见[第 14 步起](p0-e03o/index.html#E03O-14)和[复测说明](p0-e03o/verification.md)。

**只读检查同组壳片的有效截面（E07AY）**

> 请核对源模型里同一面组的三片壳。先读取当前工程、模型和版本。按壳片列出有效截面、厚度和被覆盖的记录，报告原面组是否一致。如处于引用模型，请提醒我切回源模型，不要更改工程。

1. 用 `cae_session_get` 确认模型。用 `cae_model_read` 分别查 Parts 和 Sections。检查读取前后版本相同。按部件的 `section_assignments` 原顺序，排除 `suppressed=true`，按 `region` 保留最后一条并记录覆盖关系。用 `section_id` 关联截面对象的 `object_id`，再取 `thickness` 和 `material`。引用缺失要报告，不能沿用已被覆盖的截面。
2. 同一 `shell_group` 内各片分别有独立的 `region` 和带 `@shell:` 的 `shell_ref`。示例中三片共四条记录，最终 Thin 两片、Thick 一片。不要根据名称后缀猜测几何次序。旧工程可能只有整组记录。界面重选前不能从缺少的字段推断单片 ID。
3. 单片指派在桌面属性模块完成。只读回执无法证明实际三角形、壳单元求解或继承后的受力结果。[第 14 步起查看指派](p0-e07ay/index.html#E07AY-14)，[第 31 步起查看装配](p0-e07ay/index.html#E07AY-31)。[复验说明](p0-e07ay/verification.md)列出节点判据。

**切削已有截面的壳片（E07AZ）**

> 请先只读核对双槽部件。逐页查面，以单片区域和有效截面 ID 为依据，报告上片的截面及关联。取得我对切削的授权后，按第三槽样例先预演。只有原厚壳片一分为二、另两片保持不变时才正式提交。不要提交求解作业。

1. 调用 `cae_part_faces`，按 `next_offset` 读完。独立面有 `shell_group` 和 `shell_region`。前者可以相同，后者用于关联指派。若有 `effective_section_id`，它是最后一条未抑制指派指向的截面编号。用 `cae_model_read` 确认对应 Sections 对象和材料存在，不能仅凭返回编号判断可求解。
2. 仅用于 [E07AY](p0-e07ay/verification.md) 的 100 × 60 × 60 演示部件。查找位于 Z=60 且法向 +Z、局部轴 +X 和 +Y 的顶面，显式指定原点 (0,0,60)。用同版 `face_id` 和 `part_id` 调 `cae_part_machine`，按前文补全会话、工程、版本、唯一请求号和下列参数。

```json
{"operation":"cut","end_condition":"blind","depth":24,"flip":true,
 "origin":[0,0,60],"allow_shell_split":true,"dry_run":true,
 "entities":[{"type":"rectangle","points":[[-2,2.25],[20,2.75]]}]}
```

3. `shell_region_map` 只列发生变化的原区域和对应的新区域列表。`shell_regions` 列出加工后的独立区域。本例应只有一项映射，含两个子区域，合计四片。默认不允许拆分。预演后再次核对版本和原指派，正式提交换新请求号并移除 `dry_run`。仅在同一请求的重试中复用请求号。
4. 重新查面及读取指派。两个子区域应保留同一 Thick 截面 ID，另外两片的区域及 Thin 截面 ID 不变。预演、正式回执和回读必须一致。切勿用旧面编号继续操作。参见[第 8 步](p0-e07az/index.html#E07AZ-08)及[文件核对说明](p0-e07az/verification.md)。

**修改中间特征并保留截面（E07BA）**

> 在三槽示例副本里把第二条槽沿局部正 Y 移动 0.1 mm，第三条槽不动。先预演，只有两片壳面更换编号、四片总数和六条截面指派能保留时才提交。报告重建的特征、新旧面域、厚截面及其材料方向。不允许抑制失败特征或提交求解。

1. 读取目标部件及其特征，按第二槽特征的 sketch 找草图。先核对四条边和四个重合约束的实际编号。示例中按序执行四次 `remove_constraint`、四次 `replace`、四次 `constrain`，一次性传给 `cae_sketch_edit`。保留闭环，并设置 `regenerate=true`、`dry_run=true`。详见[具体参数](p0-e07ba/verification.md)。
2. 在 `regeneration` 中按 `part_id` 取对应部件。`shell_regions` 为独立面域，`shell_region_map` 只报告已执行的迁移，键是旧区域，值是新区域列表。无指派的重建可能只返回空映射，仍须重新查询面。多片来源冲突时停止，保留原工程，不要自动调用 `keep_changes_for`。
3. 核对版本后换请求号正式提交。对比预演与正式结果，重新调用 `cae_part_faces` 和 `cae_model_read` 复核实际截面、材料轴与角度。无需再次写入截面。见[实录第 3 步](p0-e07ba/index.html#E07BA-03)。

**槽改缺口，合并后重新切开（E07BB）**

> 在 E07AX 六特征副本中，把第二道贯通槽的右端从 X=20 mm 缩短到 X=15 mm，再恢复到 X=20 mm。分别预演和提交。读取每个壳片的编号及面积，列出合并和拆分的来源、去向。遇到冲突停止，不要抑制特征或提交作业。

使用 `cae_sketch_edit` 和 `regenerate=true`，具体参数见[例子](p0-e07bb/verification.md)。按部件读取 `regeneration`。合并时 `shell_region_map` 的两个旧键可以指向同一新编号，拆分时一个键可以对应多个新编号。用 `shell_regions` 获取本次重建的全部面域，回读 `cae_part_faces` 验证。不能把映射当成一对一字典反转。

同面组的壳片只有在有序指派历史、抑制状态、材料轴和附加角度一致时才能合并。若冲突，应先让用户核对要保留的设置。视频中的特征抑制和恢复通过桌面操作完成，独立进程用例通过编辑原草图改变片数。

**接手已重选支承面的部件（E07BC）**

> 请只读检查我在桌面重新定位过的三槽部件。确认五个特征的 ID、旋转壳与三道槽的支承面原点及法向，按局部位置核对四个面域、六条指派和两个材料方向。列出失效或仍指向旧面域的引用，不修改工程或提交作业。

1. 在桌面完成所有支承面重选并提交后，重新调用 `cae_session_get`，核对会话、工程、版本和编辑状态。重选中途不要写入，取消时保留上一个有效版本。当前没有替代人工重选支承面的专用命令。
2. 用 `cae_model_read` 核对四个后继特征的 `origin`、`normal`、`x_axis`。本例右侧面应分别为 (50,0,55)、(1,0,0)、(0,0,−1)。再分页调用 `cae_part_faces`，按 `shell_group` 找到同组的四个新 `shell_region`，用 `effective_section_id` 核对两薄两厚。
3. 面域名和面编号都可能变化。按新面域核对部件 `section_assignments`、`material_axes`、`material_angles` 及截面 `block`。先核对各片的局部面积和位置，再判断关联是否正确。参见[实际操作](p0-e07bc/index.html#E07BC-13)和[几何判据](p0-e07bc/verification.md)。

**核对壳片方向是否随草图旋转（E07BD）**

> 请只读核对三槽部件。列出各独立壳片的面积、生效截面、参考向量、角度和来源特征。检查下方薄壳的全局方向是否保持，上方厚壳的方向是否跟随草图换面。不要修改或提交。

1. `cae_part_faces` 的独立壳面项使用固定参考轴时返回 `material_axis` 和 `material_angle`。前者是部件坐标系中的单位参考向量，尚未施加附加旋转。后者以度为单位。无方向的壳片省略这些字段。旧客户端或旧服务缺字段时先核对版本与工具说明。
2. 绑定草图时另有 `material_frame_feature_id`。用 `cae_model_read` 确认该 ID 对应生成壳面的特征，按 `shell_region` 对照部件的 `material_frames`、`material_axes`、`material_angles`。部件的 material_datums 记录部件基准绑定。两类绑定都没有的已指派方向按部件坐标解释。不能把参考向量当作求解器输出的单元材料轴。
3. [换面实录](p0-e07bd/index.html#E07BD-01)中局部 X 变为部件负 Z。因此输入同为 (3,4,0)，全局参考向量仍为 (0.6,0.8,0)，绑定草图的方向变为 (0,0.8,−0.6)。本轮提供回读，指派和支承面修复仍在桌面完成。见[逐片验收表](p0-e07bd/verification.md)。

**纯壳与法向轴选择（E07BE）**

> 在当前工程只读核对水平壳和斜壳，列出面组、生效截面、法向轴编号、附加角，以及部件坐标中的两条面内方向。对每个面核对正交性和右手系。缺失的值标明原因，不创建或提交作业。

1. 核对 `cae_session_get` 后按 `part_id` 分页调用 `cae_part_faces`。有几何和已恢复面域的纯壳部件也可查询。纯壳的 `cell_groups` 为空，不能交给实体面加工接口。用 `shell_region` 匹配部件的 `material_normal_axes` 和 `material_angles`。
2. 按全局、草图或直角基准轴定义方向时，`material_normal_axis` 为 1、2 或 3，`material_axis` 分别对应旋转前的轴 2、3 或 1。用 `material_angle` 的度数绕所选轴旋转，再投影到平面得到 `material_direction_1`。平面单位法向 `normal` 与它的叉积为 `material_direction_2`。三者以部件坐标表示。
3. 在这种定义下只为平面返回面级的两条投影方向。曲面各点法向不同，手工指定参考向量也没有法向轴编号。区分省略字段和零角度。详见[斜壳实录](p0-e07be/index.html#E07BE-06)和[核对数值](p0-e07be/verification.md)。

**查询旋转壳的材料方向（E07BF）**

> 在当前工程中只读检查旋转壳。按壳片列出截面、方向来源、法向轴与角度。逐点验证材料方向正交且构成右手系，单独列出未指派、没有采样值或坐标系引用失效的区域。不要替我改动工程。

1. 用 `cae_session_get` 确认路径、模型与版本，使用 `cae_part_faces` 读完同版分页，按 `shell_group` 和 `shell_region` 归类。核对 `effective_section_id`。不要把旧版的面编号用于重建后的查询。
2. 有材料方向的曲面返回 `material_samples`，每片最多五个内部点，每项均含 `point`、`normal`、`direction_1`、`direction_2`。全部用部件坐标表示。检查三个方向的长度为 1、两两点积为 0，第一方向叉乘第二方向应等于法向。消息区给出的参考点方向对应第一项，保留四位小数。这些是几何采样结果，不能当作求解器积分点输出。
3. 有 `material_error` 时保留其他面记录，将该片列为待修复。柱面、球面基准不返回统一的 `material_axis`，请检查 `material_datum_id` 和逐点参考轴。已有参考向量但未返回样本时先核对平面类型与工具版本，不能把缺项填成零。手工向量模式可以有曲面采样但没有法向轴编号。
4. 桌面对照可用属性模块的工具 → 查询 → 材料方向，点选区域后中键完成。参见[换面前查询](p0-e07bf/index.html#E07BF-22)、[换面后查询](p0-e07bf/index.html#E07BF-35)与[独立复核方法](p0-e07bf/verification.md)。

**在壳面查询部件基准（E07BJ）**

> 请用 MCP 只读检查当前工程。旋转壳的四个壳片中，哪一片绑定了草图，哪三片仍使用柱面坐标系 Bore？逐片列出截面、角度、参考点和投影后的材料第一方向。找不到对应基准时请列出失效项，不要自行补成全局方向。

- 用 `cae_part_faces` 查询当前版本的面。按 `shell_region` 区分各片，`material_datum_id` 对应本部件 Datums 中基准的稳定编号。`material_coordinate_system` 为 RECTANGULAR、CYLINDRICAL 或 SPHERICAL。绑定草图的壳片另用 `material_frame_feature_id`，两种来源互斥。
- 直角基准可读取统一的 `material_axis`。柱面或球面基准下，Parts 中的 material_axes 只记录定义时的基向量。要获得实际参考方向，请查每条 `material_samples` 的 `reference_axis`。它是旋转前的参考轴。`direction_1` 和 `direction_2` 已完成旋转与投影，无需再加一次 `material_angle`。平面使用变化基准也返回逐点数据。实体专用的 `material_probe` 不用于壳面。
- [锥壳示例](p0-e07bj/index.html#E07BJ-13)使用柱面系，法向轴 1，附加 30°。在部件坐标约 (12.728,0,72.728) 处，投影后的方向 1 约为 (0.8436,0.2673,−0.4657)。[四片壳对照](p0-e07bj/index.html#E07BJ-22)和[复验方法](p0-e07bj/verification.md)用于核对改绑范围。当前通过桌面指派，MCP 可查。

**检查壳面材料方向的极轴奇点（E07BK）**

> 请只读检查当前部件的壳面，按壳片列出柱面或球面基准、有效方向数、极轴交点和连续重合段。给出每个交点或两端的部件坐标，不跨槽拼接，单独列出无法计算的片。不要据此判定网格或作业通过。

1. 核对会话和版本，分页调用 `cae_part_faces`。按 `shell_region` 分片。面级 `material_error` 表示该片有异常，请先排查引用和几何。有柱面或球面基准时读取 `material_pole_contacts`，缺字段表示没有这项检测结果，空数组表示当前片未检出极轴相交或重合。
2. `type=point` 读取 `point`，`type=segment` 读取 `point` 和 `end`。每项有自己的 `material_error`。在这些位置周向不唯一，不要补零或插值。另查 `material_samples` 的有效三轴。采样点正好落在极轴上时，该点从样本中省略，交点单列。
3. [锥壳的球心](p0-e07bk/index.html#E07BK-11)有 1 处交点、4 组有效方向。[切槽对照](p0-e07bk/index.html#E07BK-16)将极轴沿负 Y 移动 0.5 mm 后，仅一片出现交点。[母线重合](p0-e07bk/index.html#E07BK-24)四片各有 1 段和 5 组有效方向。参见[几何复算](p0-e07bk/verification.md)。

**核对梁方向、桁架覆盖和窄壳片（E07BL）**

> 请对当前部件做只读检查，按边列出实际生效的梁或桁架截面。只为梁列出近似 n₁。注明无截面、无方向、失效引用以及被后续指派覆盖的旧方向。不修改指派，不用截图猜测局部坐标。

- 用 `cae_session_get` 和 `cae_model_read` 读取同版本的 Parts 与 Sections。对 `section_assignments` 按区域取最后一条未抑制记录，用 `section_id` 确认截面存在。仅对梁按边从 `beam_axes` 读取近似 n₁。后续指派桁架时，原梁方向记录可能仍在，不能当成当前梁方向。
- [示例](p0-e07bl/index.html#E07BL-06)中，两条边的参考向量均为 (0,0.7071,0.7071)，截面附加角为零。沿 +Y 的直边中点 n₁ 为 (0,0,1)，半圆弧中点 n₁ 为 (0,0.7071,0.7071)。已知单位切向时可投影并归一化，再绕切向施加截面转角。没有有向几何时，请对照桌面“工具 → 查询 → 梁方向”。`beam_axes` 不提供逐点求解结果。
- [窄壳片查询](p0-e07bl/index.html#E07BL-17)使用 `cae_part_faces`。缩放与旋转会改变屏幕上能放下的轴号数。按 `shell_region` 对照 `material_samples` 与 `material_pole_contacts`，避免由可见标签数推断实际采样数。参见[复测方法](p0-e07bl/verification.md)。

**复查缺失截面集合（E07BM）**

> 用只读 MCP 检查当前模型中的 Repair 集合。分别报告创建时的体域、壳片引用以及现在仍缺失的区域。列出判断依据。如果几何已更改、壳片无法匹配或版本变化，请标为需复核。不要修改模型。

- 在桌面的属性模块选择“工具 → 查询 → 缺失截面的区域”。可以勾选保存并改名。该操作保存当时的区域，后续补齐截面不会清空集合。未新增写集合的 MCP 工具。
- 用 `cae_session_get` 校验工程和模型。用 `cae_model_read` 分别读取 `Selections`、`Parts`、`Sections`。确认读取前后模型版本相同。在 `Selections` 中筛选 `params.type=PartSet`，按 `part_id` 匹配部件的 `object_id`。读取 `part_regions` 的键 `1`、`2`、`3`，分别对应边、面、体。各键只在包含该维度成员时出现。切分后的壳片存几何引用，按指派中的 `shell_ref` 匹配，不按显示次序推断。
- 对每个区域按顺序取最后一条未抑制的 `section_assignments`，确认 `section_id` 存在且截面维度匹配。缺少材料、方向或求解参数需另行检查。旧工程如果只有截面的 `block` 映射，需结合桌面查询复核。参见 [Repair 建集](p0-e07bm/index.html#E07BM-15) 和 [修复后重开](p0-e07bm/index.html#E07BM-21)。

**核对壳单元法向和梁单元切向（E07BN）**

> 只读检查当前部件的单元方向。列出每片壳的几何法向、生效的单元法向和材料方向。按边标出梁切向或轴对称法向是否反转。说明哪些信息还需要在视口或求解输入中核对。

- 先用 `cae_session_get` 核对会话。通过 `cae_model_read` 读取 Parts。沿用同一工程、模型和版本，比较编辑前后两份返回值。单元反向由桌面完成。
- 对壳使用 `cae_part_faces`，按 `shell_region` 对照。`normal` 是平面几何法向，供定位和面上加工使用。`shell_normal_reversed` 描述是否反向，平壳的 `shell_normal` 为当前有效单元法向。曲面结合 `material_samples[].normal` 核对局部值，未返回采样时不要假定为固定向量。示例的第一材料轴不变，第二材料轴随法向反转。参见[平壳复测](p0-e07bn/index.html#E07BN-07)。
- 对线部件，按 `region_groups` 的区域名查 `beam_tangent_reversed`。值为 true 时切向与原几何边相反，未设置则沿原始方向。`beam_axes` 仍是近似 n₁。轴对称线的单元法向标志存放在 `shell_normal_reversed`。若未取得有向几何，不能只凭布尔值断言绝对方向。见[梁切向和局部轴](p0-e07bn/index.html#E07BN-13)。这些字段不能证明求解网格节点顺序已经改变。

**核对导入的独立壳网格（E07BO）**

> 请在当前 Fold 模型只读核对四个壳单元的类型、所属集合及哪些单元相对导入时反转，记录网格摘要。若缺少与项目匹配的原始文件，不要猜测绝对法向。不要改模型或提交作业。

1. 先用 `cae_session_get` 核对会话、工程、模型和版本。分别用 `cae_model_read` 查询 `Parts` 和 `Mesh`。匹配 `mesh` 和 `path`，遇到歧义先停止。部件须为 `OrphanMesh`、`region_dim=2`。它没有 CAD 面，不用 `cae_part_faces`。
2. 解析 Mesh 中两个 JSON 字符串 `inp_shell_types` 与 `inp_sets`。前者以单元编号为键，后者以 E: 和 N: 区分单元集和节点集。记录 `inp_mesh_hash`，它对应当前 MSH 文件。查询前后再次核对版本。重开项目后重新取得会话。
3. 查看部件 `shell_normal_reversed` 中值为 true 的编号。对照[角度与参考法向](p0-e07bo/index.html#E07BO-07)，仅 37 反转。独立复测[两次选集](p0-e07bo/index.html#E07BO-16)后应为 11、37、79、101。反向由桌面操作。查看[导出连接与复测方法](p0-e07bo/verification.md)，切勿用这组状态代替实际求解结果。

**核对二次壳和膜单元（E07BP）**

> 在当前工程中只读检查导入的二次壳或膜网格。按编号返回单元类型、反向标志、节点集 EDGE 和 CENTER，确认是否丢失某一种四边形。另列需要从 INP 文件核对的项目。

- 沿用 E07BO 的会话和版本检查。用 `cae_model_read` 分别读 Parts 与 Mesh。解析 `inp_shell_types` 和 `inp_sets`。不要把 M3D 膜识别成实体或普通壳。当前方向相对导入时是否反转，按部件 `shell_normal_reversed` 查询。
- [二次壳](p0-e07bp/index.html#E07BP-09)的 11、37、79、101 依次为 S8R、S9R5、STRI65、STRI65。反转标志只有 37。[二次膜](p0-e07bp/index.html#E07BP-19)依次为 M3D8R、M3D9R、M3D6、M3D6，两次按集反转后四项均为 true。两组的 EDGE 为 2、3、10，CENTER 为 16。
- 工具不直接给出每个节点的邻接关系。若已获得[输入与导出文件](p0-e07bp/verification.md)，请按无向端点对检查边中点编号，并单独核对九节点单元末位。不能仅由摘要或类型推断节点顺序。

**核对壳膜与实体混合网格（E07BQ）**

> 只读核对本工程的单元集 PATCH 和 CORE。分别列出壳或膜、实体的编号，检查反向记录有没有误改实体，并报告共享节点和网格摘要。

- [混合网格样件](p0-e07bq/verification.md)中的部件维数为 3。用 cae_model_read 读取 Mesh 的 inp_shell_types 与 inp_sets，解析两份 JSON。PATCH 包含 11、12、37。只有 11、37 在壳膜类型表中。CORE 为 12、80，SHARED 为节点 1、2、5。仅凭类型表中缺少编号不能推断其他工程的实体类型。
- 读取 Parts 的 shell_normal_reversed。[壳参考对齐](p0-e07bq/index.html#E07BQ-09)后只出现 37，[膜连续反转](p0-e07bq/index.html#E07BQ-19)后出现 11、37、79、101。两种情形均不应出现 12、80。重开后核对 inp_mesh_hash 和网格有效状态。实体节点顺序另查导出的 INP。

**核对分层选择后的反转结果（E07BR）**

> 请只读核对当前 Layers 工程，给出 STACK 与 COVERED 的成员，按编号列出已反转单元及类型。检查实体 50 是否被误改，保存重开后比较网格摘要。

- 在[同一试样](p0-e07br/Layers.inp)的两个独立副本执行。用 cae_model_read 读取 Mesh 的 inp_sets 与 inp_shell_types，STACK 为 10、21、42，COVERED 为 50、70。按 Parts 的 shell_normal_reversed 核对，[参考对齐](p0-e07br/index.html#E07BR-10)只反转 S4 单元 10，[穿透拖选](p0-e07br/index.html#E07BR-23)反转 S8R 单元 21 与 M3D3 单元 70。
- 这两个实验的 inp_mesh_hash 应各自保持到重开以后。MCP 只读结果不包括临时悬停和候选切换。请用[实录](p0-e07br/index.html)复核交互，用当前导出的 INP 核对 C3D8 单元 50 的连接顺序。

**核对近邻和等深壳膜（E07BS）**

> 只读检查当前 Proximity 工程，列出窄膜、等深壳膜和已反转的单元。重开后比较网格摘要，核对共面的另一片是否保持原方向。

- [同一份 INP](p0-e07bs/Proximity.inp)分别独立导入。用 cae_model_read 读 Mesh 的 inp_sets 和 inp_shell_types。NARROW 只有 8，STACK 为 10、21、42。8 和 42 均为 M3D4，21 为 S8R。
- 用 Parts 的 shell_normal_reversed 检查[近邻实验](p0-e07bs/index.html#E07BS-10)只出现 8，[等深实验](p0-e07bs/index.html#E07BS-23)只出现 42。核对重开前后 inp_mesh_hash。临时高亮与候选顺序见[分章实录](p0-e07bs/index.html)，不能从反转记录推断鼠标命中位置。

**核对混合网格截面（E07BT）**

> 只读检查当前模型中的实体、壳和膜指派。列出对应的单元编号、材料、厚度和厚度积分点。请单独列出未指派的单元，说明导入单位及与原始样件的差别。

- [原始模型](p0-e07bt/LaminateTest.inp)与[编辑后的输入文件](p0-e07bt/changed.inp)分次导入。每次切换后重取 cae_session_get，用 cae_model_read 读 Sections、Materials 和 Mesh。用 block 关联 inp_sets 的 E: 集合，用 material 关联材料名。不能靠单元节点数区分壳、膜和实体。
- SKIN 为壳 21，thickness 从 1.25 改到 1.75，integration_points 从 7 改到 9。FILM 是 42、70，膜厚 0.2，无壳积分点。CORE 是 50，壳 10 未指派。厚度沿用网格长度单位。Mesh 的 inp_stress_unit 和 inp_density_unit 分别为 MPa 和 t/mm³，材料对象中的模量为 Pa，密度为 kg/m³。
- [编辑与回读](p0-e07bt/index.html#E07BT-03)用现有只读接口核对。原工程的 Parts.shell_normal_reversed 标记 21，重新导入导出件时应比较连接顺序，新模型不继承旧模型的反转历史。此自测不提交求解。

**核对常规复合壳（E07BU）**

> 只读检查 SKIN 的铺层，从底面起列出材料、方向角、积分点及上下表面位置，核对对称后的总厚度和导入行数。不要用第一层材料代替整个截面。

- 对照[源文件](p0-e07bu/StackTest.inp)和[修改后](p0-e07bu/changed.inp)。在每个模型重取 cae_session_get，再以 cae_model_read 读取 Sections。查 block 包含 SKIN 的 ShellSection。plies 是实际输入行，按 material、thickness、angle、integration_points 和 name 逐行读回。layup 为 Shield，section_integration 由 SIMPSON 改为 GAUSS。
- symmetric 为真时，在原数组后追加其完整逆序。只展开一次，角度保持原值。示例从底向上为 Outer、Inner、Bond 及镜像的 Bond、Inner、Outer。沿法向从 −0.875 累加厚度，到达 0.875，应与截面的 thickness 1.75 一致。临时高亮及未确认的编辑不属于模型读回范围。
- [分章演示](p0-e07bu/index.html#E07BU-04)通过界面编辑。cae_model_apply 的标量 material 和 type 不能修改复合铺层。MCP 本轮验证读取和版本，不提供逐层写入。

**核对壳截面的积分时机（E07BV）**

> 只读比较 SKIN 和 BACK 的积分时机及理想化。核对修改后两个截面是否错误地沿用了旧积分点。

- 分别打开[原始工程输入](p0-e07bv/Before.inp)和[修改后输入](p0-e07bv/changed.inp)，每次重取 cae_session_get，再以 cae_model_read 读取 Sections，按 block 定位。原始截面省略 integration_method，表示分析过程中积分。SKIN 两层各 3 点，BACK 为 7 点。
- 修改后均为 BEFORE_ANALYSIS。SKIN 的 idealization 为 SMEAR_ALL_LAYERS，symmetric 为真，两层镜像后总厚 1.5。BACK 为 BENDING，厚度 0.625。此时不应补写 section_integration 或 integration_points。其余选项为 NO_IDEALIZATION、MEMBRANE。均质壳不支持铺层均化。
- [实录](p0-e07bv/index.html#E07BV-13)中切回分析过程中再取消。再次读取应仍为分析前积分。这里只检查已提交属性，未提供 MCP 逐层写入或刚度计算。

**核对节点厚度（E07BW）**

> 只读比较修改前后 SKIN 的 7 号节点和 BACK 的 14 号节点。核对复合壳节点 7 的四层厚度及节点编号，反转单元后不要按局部位置重新编号。

- 分别打开[初始输入](p0-e07bw/Taper.inp)和[修改后输入](p0-e07bw/changed.inp)，每次重取 cae_session_get，再用 cae_model_read 读 Sections。按 block 找 SKIN 和 BACK。nodal_thickness 的键是十进制节点编号字符串，值是该节点总厚度。若无节点分布，请先查 element_thickness。两种场都没有时按截面 thickness 读取均匀值。
- SKIN 的 7 号节点由 1.125 改为 2.25，8 号仍为 1.125。BACK 原来均匀为 0.625，后来仅 14 号为 0.875，其余三点仍为 0.625。膜 FILM 一直为 0.2。
- [堆叠预览](p0-e07bw/index.html#E07BW-09)中对称后基准总厚为 1.5。将每层基准厚度乘以 2.25 / 1.5，从底到顶依次为 0.375、0.75、0.75、0.375。此自测仅读已提交的设置，不提供 MCP 节点场写入，不推断求解结果。

**核对单元厚度场（E07BX）**

> 比较修改前后两份模型的 SKIN、BACK 和 FILM 截面。列出 21、10、42、70 号单元的厚度、使用的场、取值来源，并检查复合壳 21 的四层厚度。只读，不提交计算。

- 分别打开[初始输入](p0-e07bx/Gauge.inp)和[修改后输入](p0-e07bx/changed.inp)。每次重取 cae_session_get，用 cae_model_read 读取 Sections。先按 block 核对单元归属，再读 element_thickness。name 是场名，overrides 以十进制单元编号字符串为键，缺少该键时使用 default。共享场的覆盖表可以包含另一截面的单元。
- 初始 SKIN 的 ShellGauge 默认 0.625，21 号最终 1.75。修改后 SKIN 和 BACK 的 ShellGauge 应相同，默认 0.875，只有 21 号覆盖为 2.25。10 号继承 0.875。膜 FILM 的 FoilGauge 默认 0.2，仅 42 号覆盖为 0.3，70 号继承 0.2。
- [堆叠预览](p0-e07bx/index.html#E07BX-09)中 SKIN 的 thickness 是基准总厚 1.5。对称展开后各层分别乘以 2.25 / 1.5，得到 0.375、0.75、0.75、0.375。当前 MCP 读取已提交属性，未开放离散场写入。

**核对复合壳逐层厚度（E07BY）**

> 只读核对 SKIN 的 21 号单元，分别列出各层默认厚度、局部厚度、最终厚度和分界位置。不要调用写入接口或提交计算。

- 分别导入[初始输入](p0-e07by/LayersField.inp)和[修改后输入](p0-e07by/changed.inp)。每次用 cae_session_get 核对会话，再用 cae_model_read 读取 Sections。逐层检查 plies[i].element_thickness，先取 overrides["21"]，缺少覆盖时取 default，整层没有场时直接取该层 thickness。
- 初始外层 OuterGauge 取 0.5，内层为固定值 0.5。修改后外层仍取 0.5，内层 InnerGauge 取 0.25。按截面 element_thickness 的 21 号值 2.25 和两层局部比例 2 比 1 分配，两层分别为 1.5、0.75。[堆叠预览](p0-e07by/index.html#E07BY-14)的层间位置为 −1.125 + 1.5 = 0.375。该读回不验证求解器输出。

**核对逐层旋转角（E07BZ）**

> 只读检查 SKIN 的 21 号单元，列出外层和内层的角度来源、默认角度、实际角度和最终厚度。不要提交作业或修改工程。

- 分别导入[初始输入](p0-e07bz/Rotations.inp)和[修改后输入](p0-e07bz/changed.inp)。每次用 cae_session_get 确认会话，再用 cae_model_read 读取 Sections。按层名匹配 plies，若没有 element_angle，使用 angle。否则检查 quantity 为 ANGLE，优先取 overrides["21"]，键不存在时用 default。单位为度，零度和负角度均有效。
- OuterSpin 默认 0°，21 号覆盖为 −30°。内层起初固定 45°，修改后使用 InnerSpin，默认 12.5°，21 号为 −62.5°。两层最终厚度仍为 1.5 和 0.75。[单元预览](p0-e07bz/index.html#E07BZ-22)按顶面到底面显示。角度相对局部方向，法向反转后需要另查全局材料轴。此例只读，不含角度场写入。

**核对铺层和逐层方向（E07CA）**

> 只读列出 SKIN 的整体方向和各层基准。检查哪些层引用独立直角坐标系，哪些只有相对角度。核对 Weft 的原点、法向轴和附加角。不要切换工程、写入或计算。

- 分别在桌面导入[初始输入](p0-e07ca/PlyAxes.inp)和[修改后输入](p0-e07ca/changed.inp)。每次先用 cae_session_get 核实会话，再用 cae_model_read 读取 Sections。整体 orientation 为 Panel，轴 3、5°。若 plies[i].orientation 存在，使用该层独立方向，angle 已是其 rotation，不要相加。
- 修改后 Outer 引用 Warp，轴 3、15°。Inner 引用 Weft，system 为 RECTANGULAR，points 按 A、B、C 各三项排列。末三项是原点 [10,1,0]，normal_axis 为 2，rotation 为 −20°。Bond 没有独立方向，按整体铺层基准解释 −45°。[对称堆叠](p0-e07ca/index.html#E07CA-15)有六层，实际存储三行。全局材料轴尚需核对壳面投影及求解器输出。

**读取柱面与球面铺层方向（E07CB）**

> 只读核对 Skin 的逐层方向，列出每层的坐标系类型、定义点、法向轴和旋转角。标明相对铺层基准的层，不要修改工程或提交作业。

在桌面分别导入[初始](p0-e07cb/PolarPly.inp)和[修改后](p0-e07cb/changed.inp)样件，每次先用 cae_session_get 确认会话，再用 cae_model_read 读取 Sections。Outer 的 Warp 为 CYLINDRICAL，points 为 [-35,5,0,-35,5,20]，两点确定轴线。修改后 Inner 的 Weft 为 SPHERICAL，球心 [-28,1,10]，极轴点 [-28,0,10]，normal_axis 为 2，rotation 为 −20°。Bond 继承 Panel，附加相对角 −45°。这里读取定义，单元中心的材料方向请在桌面[反转前](p0-e07cb/index.html#E07CB-18)和[反转后](p0-e07cb/index.html#E07CB-26)核对。

**核对视口拾取与独立改角（E07CC）**

> 请只读检查 Skin 的 Panel、Warp 和 PlyCSYS-1。对照两层的坐标系名称、极轴、法向轴和角度。告诉我两层是否共轴，外层角度是否被内层操作改写。

桌面按[实录](p0-e07cc/index.html#E07CC-09)完成操作并提交截面，或导入[导出样件](p0-e07cc/changed.inp)。先用 cae_session_get 核对会话，再用 cae_model_read 读取 Sections。Panel 仍为 5°，两层 orientation.points 相同，normal_axis 都为 3。Outer 引用 Warp，15°。Inner 引用 PlyCSYS-1，−30°。按名称和定义一起核对，不能只按极轴合并。MCP 读取已提交定义，拾取过程在桌面复测。

**恢复后只读复核作业（E06BB）**

> 请只读列出当前工程的 Heat-20 作业及历史副本，区分活动作业与归档记录。报告状态、作业标识、恢复次数及结果引用。未返回的字段写明未提供，不要代我提交或再次恢复。

按[恢复实录](p0-e06bb/index.html#E06BB-11)操作后，用 cae_session_get 确认工程与会话，再用 cae_model_read 查询 Jobs。作业标识和模型版本与桌面核对。要判断是否从指定步继续，查[实际日志与参数](p0-e06bb/runs.json)以及[完整和恢复结果](p0-e06bb/verification.md)。仅凭 Completed 无法确认起算步和数值一致性。

**双进程故障恢复回读（E06BC）**

> 只读查询 Heat-20 和归档作业，核对 use_mpi、mpi_ranks、恢复次数及状态。分别列出接口返回和缺失的字段。不要发起计算。

对照[双进程恢复实录](p0-e06bc/index.html#E06BC-15)，用 cae_session_get 和 cae_model_read 查询 Jobs。界面提交的配置与求解器实际使用的进程数分开核对。后者见[三段日志](p0-e06bc/runs.json)中的 Num Processors 和 Parallel Type。测试标记仅用于隔离环境。

**检查点写入中断后复核时程（E06BD）**

> 仅用 cae_session_get 和 cae_model_read 核对 Heat-20 的会话、恢复次数、状态和结果文件引用。没有返回的字段标记为缺失。请勿覆盖求解器原始文件，不要提交作业。

[恢复实录](p0-e06bd/index.html#E06BD-17) 中第五步会重算。取到结果引用后，在有读取权限时对照[求解器原始时程](p0-e06bd/raw.csv)、[作业结果时程](p0-e06bd/resumed.csv)和[完整时程](p0-e06bd/normal.csv)。原件有两个 1.25 s，结果只有一个。单靠状态和引用不能判断时间是否连续。

**恢复后区分同名历史变量（E06BE）**

> 请先用 cae_session_get 核对工程，再用 cae_model_read 只读查询 Jobs。找到活动的 Heat-20，列出 csv 和所有 history_path_ 开头的字段。分开列出主输出、专用位移、隔步温度。不得重提作业，无法访问文件就只报告引用。

[演示](p0-e06be/index.html#E06BE-21) 中 history_path_model_history_csv.csv 和 history_path_model_ux_only.csv 都有 ux_right，分别核对 9 个时刻。history_path_model_temperature.csv 有 5 个时刻。在有文件读取权限时对照[三组原件与结果](p0-e06be/verification.md)。单份输出仍使用 csv，缺少附加字段不代表失败。

**核对连续两次写入中断后的作业（E06BF）**

> 调用 cae_session_get 和 cae_model_read，只读查询 Jobs。按当前作业名称和标识定位 Heat-20，核对 status 为 Completed、recoveries 为 2、三个 history_path_ 引用分别对应主输出、右端位移和温度。报告引用缺失或恢复次数不符，不重新提交。单靠恢复次数无法判定结果正确。

[第 28 步](p0-e06bf/index.html#E06BF-28) · [复测](p0-e06bf/verification.md)。实际时程点数在桌面和随附复核脚本中分别验证。

**核对两次恢复后的分段时程（E06BG）**

> 连接当前求解会话，先调用 cae_session_get，再用 cae_model_read 只读查询 Jobs。按名称和 ID 定位 Balance，核对 mpi_ranks 和 recoveries 均为 2，step_times 含四步，历史输出引用覆盖主时程、early 和 late。分开列出实读值与缺失项。不要重新提交作业。

[第 47 步](p0-e06bg/index.html#E06BG-47) · [复测](p0-e06bg/verification.md)。引用和时程内容分开验证。随附工程保存在提交前，运行状态需从求解会话读取。桌面绘图和 CSV 复核脚本核对早段 9 点、晚段 4 点。

**核对状态头写入中断后的重算时刻（E06BH）**

> 连接本轮求解会话，调用 cae_session_get 和 cae_model_read，只读查询 Jobs 中的 Balance。核对 status 为 Completed、recoveries 为 2。解析 params.replayed_times 的 JSON 字符串，按文件输出重算时刻。预期 model_history_csv.csv 为 [6.5, 10]、model_early.csv 为 [6.5]、model_late.csv 为 [10]。记录缺失时说明未读到重算信息，不得用预期值填充。不要提交或改写工程。

[第 48 步](p0-e06bh/index.html#E06BH-48) · [复测](p0-e06bh/verification.md)。该字段只在实际生成去重副本时提供，反力数值另用随包脚本核对。

**核对多步作业监控快照（E06BI）**

> 在本轮日志回放会话中调用 cae_session_get 和 cae_model_read，只读查询 Jobs。对照 Balance-Full、Balance-Recovered，解析 step_times。列出四步起止时间、两份快照是否一致以及各自的 recoveries。根据提交快照核算总时间 12 秒对应的步号和步时间。将实读值与推算值分开标记。

[第 14 步](p0-e06bi/index.html#E06BI-14) · [复测](p0-e06bi/verification.md)。本例四步的总时间区间依次为 0～4、4～8、8～11、11～12 秒。MCP 读回提交数据，缩步重试与逐次残差另对照求解日志和监控表。

**核对长日志回放与远端实算（E06BJ）**

> 分别在两次桌面巡览的当前会话中调用 cae_session_get 与 cae_model_read，只读查询 Jobs。第一章核对三份作业的 step_times 和 recoveries。第二章读出 Balance 的 job_id、status 和 solver_id，与监控中的作业编号、完成状态及求解器比对。不要重提作业。

[第 15 步](p0-e06bj/index.html#E06BJ-15) · [第 34 步](p0-e06bj/index.html#E06BJ-34) · [复测](p0-e06bj/verification.md)。桌面巡览对照远端作业编号。日志分页和查找在监控窗口中完成。

**按原编号核对重连结果（E06BK）**

> 调用 cae_session_get 后只读调用 cae_model_read 查询 Jobs。对比 Balance 的 job_id 与断开前的记录，核对同名作业只有一份。不要重提作业。另从下载的时程检查 0 到 6 秒每隔 0.5 秒的一行数据。

[第 23 步](p0-e06bk/index.html#E06BK-23) · [复测](p0-e06bk/verification.md)。独立 MCP 核对作业编号，界面用例检查重连和进度表，CSV 单独比对支座反力。

**离线后核验原作业（E06BL）**

> 使用 cae_session_get 和 cae_model_read 只读查询 Jobs。连接中断时保留原编号，不能把 Disconnected 当作求解失败或完成。不要替我再次提交。待状态为 Completed 时核对 job_id、求解器、时程和场文件，检查没有第二份作业。

[第 27 步](p0-e06bl/index.html#E06BL-27) · [复测](p0-e06bl/verification.md)。MCP 巡览验证完成后的作业编号。代理记录单次提交，另将日志、时程和场文件与服务端逐字节比较。

**异常退出后检查作业（E06BM）**

> 我已在作业管理器恢复原作业。请只读调用 cae_session_get 和 cae_model_read，核对 Jobs 中服务器和 job_id 是否与我提供的记录一致，是否只有一条对应作业。查不到时请提示我检查原工程和恢复监控入口，不要再次提交。

[第 29 步](p0-e06bm/index.html#E06BM-29) · [复测](p0-e06bm/verification.md)。桌面端恢复记录和重新连接后，由独立 MCP 验证模型和编号。MCP 不直接读取本机回执。

**多作业监控（E06BN）**

> 只读调用 cae_session_get 和 cae_model_read，列出当前模型 Jobs 中 Balance 和 Coarse 的名称、服务器编号、状态、输入与结果路径。若编号或目录相同，请列出冲突，不要重提或终止作业。

[第 28 步](p0-e06bn/index.html#E06BN-28) · [离线复查](p0-e06bn/index.html#E06BN-34) · [复测](p0-e06bn/verification.md)。独立进程执行 MCP 只读自测，模型查询另核对两个编号及完成状态。进度表和下载内容由桌面用例及服务端比对验证。

**多份排期与终止后的只读核对（E06BO）**

> 只调用 cae_session_get 和 cae_model_read，读取当前模型的 Jobs。按名称列出 status、scheduled_at、job_id。检验 Balance 已终止且编号为空、RunStop 已终止且有编号、Finish 已完成且编号不同。若缺少记录或字段请逐项说明。不要提交或终止作业。

[第 28 步](p0-e06bo/index.html#E06BO-28) · [复测](p0-e06bo/verification.md)。scheduled_at 是本机计划提交时间。实际请求次数与终止对象另见[请求记录](p0-e06bo/relay.json)。

**历史作业与超长日志复测（E06BP）**

> 只调用 cae_session_get 和 cae_model_read，读取当前模型的 Jobs。核对 Balance-Full、Balance-Recovered 和 Balance-Failed 的 step_times 与 recoveries。三份快照应均包含四个分析步，只有 Balance-Recovered 有两次恢复。缺字段或缺作业请如实报告。

[第 19 步](p0-e06bp/index.html#E06BP-19) · [复测](p0-e06bp/verification.md)。在本例的测试会话中核对。日志分页、命中选区和错误标签由桌面用例单独验证。









**按步核对变幅载荷（E05Q）**

> 请用 cae_session_get 确认已打开 Balance 工程，用 cae_model_read 分别查询 Steps、Loads、Functions 和 Jobs。只读列出 Press、Corner、Twist 的创建步、幅值、停用步及作业输出路径。不要提交新作业。

[参考操作](p0-e05q/index.html#E05Q-13) 中三项均引用 Ramp。先用 Steps 的 object_id 对应步名，读取 _cae_start，解析 _cae_updates 的 JSON。Press 在 Push 创建，Tip 的 _active 为 false。Corner 与 Twist 在 Tip 创建，Release 停用。检查作业状态后，若有文件访问权限，用[平衡脚本](p0-e05q/verification.md)验证时程与场文件，不能从状态单独推断反力。

**曲面总力与反力的区别（E05R）**

> 用 cae_session_get 确认当前工程，只读调用 cae_model_read 查询 Loads 中的 Press。报告 boundary、pressure_total_force、factor 和 pressure_mesh_sha256。核对换面前后的压力和保留的总力。不要修改工程，也不要提交作业。

[曲面示例](p0-e05r/index.html#E05R-08) 最后保存 CurvedBase，总力 −100，压力系数约 −78.948115。总力除以初始曲面面积得到系数。曲面各处的法线不同，沿一个坐标轴的反力需要分量积分。只有读到[独立算例结果](p0-e05r/verification.md)才能报告实际反力。工具清单和权限没有变更。

**独立混阶实体共用总力（E05S）**

> 先用 cae_session_get 核对工程。只读调用 cae_model_read 分别查 Loads 和 Jobs，核对 Press 仍只有一条，受力区域 Roof，总力 100，幅值 Ramp。对照作业编号和结果路径，能读取时程时报告两组竖向反力及合计，否则明确缺少时程。不要改模型或再次提交。

[实算例](p0-e05s/verification.md) 的两组求解压力共用一个压力系数。读回时不要把分区当成两个用户载荷。末帧 support_z 和 support_z_f 各约 44.11788 N，Fixed_reaction_z 是二者合计。MCP 工具与权限保持不变。

**回读绑定方向和离散化方法（E05T）**

> 先用 cae_session_get 确认当前工程。用 cae_model_read 按 kind 分别读 Constraints、Loads 和 Jobs。找到 Bond，报告 primary、secondary、tie_method、adjust、_cae_disabled 及 diagnostics。核对顶面压力和作业编号。有 history.csv 时核对 Fixed_reaction_z 最后一行。没有结果文件时只报告定义与状态，不改模型或提交。

[绑定示例](p0-e05t/index.html#E05T-04) 中主面 Lower、从面 Upper，tie_method 为 surface，adjust 为 true，两个面几何上已经重合。default 为分析默认值，当前小应变映射按面到面处理，node 在 E05Y 的混阶平面算例中已支持求解。不要仅根据绑定对象存在判断传力通过。独立证据见[三帧传力检查](p0-e05t/verification.md)。本次使用已有只读工具，没有开放约束写入。

**检查绑定位置容差（E05U）**

> 用 cae_session_get 确认项目，再用 cae_model_read 读取 Constraints。找到 Bond，列出 primary、secondary、tie_method、tolerance、adjust 和 diagnostics。未指定 tolerance 时报告使用计算默认值。不要把缺省值当成零。查看本次作业和结果是否对应当前版本，只读核对。

[间隙样件](p0-e05u/verification.md) 中 tolerance 为 0.04，adjust 为 true。工具读回的是模型定义。是否真的移动 13 个节点要对比原网格与结果场坐标。该批未新增写接口。

**部分覆盖时核对原始区域（E05V）**

> 先用 cae_session_get 确认工程，再用 cae_model_read 分别检查 Constraints、Loads 和 Jobs。核对 Bond 使用面到面、主面 Lower、从面 Upper，位置容差使用计算默认值。只读报告作业及版本。若能访问本次生成的 model.i，检查三个分量是否均使用覆盖区域 gmp_covered。

[外伸样件](p0-e05v/verification.md) 的原从面有 13 个节点，覆盖区 8 个，外伸区 5 个。MCP 读取的是原始面定义。仅凭 Upper 这个名称无法判断全部节点是否受约束。两组编号可在[区域检查](p0-e05v/index.html#E05V-09)核对，传力应按独立脚本复核。

**核对结果中的绑定内部集（E05W）**

> 请用 cae_session_get 和 cae_model_read 确认当前会话、绑定的主从面、载荷与作业。若有本次求解的场文件访问权限，核对 gmp_tied 和 gmp_untied 两个节点集是否互斥、合并后是否等于 Upper。用坐标对照原网格，不要沿用原网格编号。没有结果文件时请注明只能核对定义。

[查看结果显示组](p0-e05w/index.html#E05W-23) · [独立核验](p0-e05w/verification.md)。本轮保留 54 个 MCP 工具，内部集的坐标与位移由独立脚本读取，模型读回接口不返回场文件的节点集。

**结果树与模型对象的区别（E05X）**

[结果树实录](p0-e05x/index.html#E05X-02) 中的 Bound 和 FreeEnd 属于会话显示组。可在界面内另存、调用和改名。不要通过模型写入接口创建同名边界或选择集来代替显示组。自测只读回工程会话与对象，显示组效果按[复测步骤](p0-e05x/verification.md)在视口中检查。

**核对节点到面绑定（E05Y）**

> 请用 cae_session_get 核实当前工程，用 cae_model_read 分别读取 Constraints、Loads 和 Jobs。确认 Bond 的主面为 Lower、从面为 Upper，tie_method 为 node，未指定 tolerance，载荷 Press 关联 Ramp。核对作业状态和输入版本。若能读取结果文件，请分别核对绑定与未绑定节点集以及三帧支座反力。没有场文件时只报告模型定义和作业信息。

[操作实录](p0-e05y/index.html#E05Y-05) · [实算核验](p0-e05y/verification.md)。节点到面的默认容差按主面典型对角线的 5% 计算。对象读取不会返回插值权重或节点场数据。本批保留 54 项 MCP 工具。

**核对节点到面边缘投影（E05Z）**

> 请先用 cae_session_get 确认当前工程。通过 cae_model_read 读取 Constraints、Loads 和 Jobs，核对 Bond 的主从面为 Lower、Upper，tie_method 为 node，tolerance 为 0.03125，adjust 为 true。检查载荷和作业版本。若无配套场文件，只报告模型定义和作业状态。

[操作实录](p0-e05z/index.html#E05Z-06) · [两组实算复核](p0-e05z/verification.md)。工况切换后应重新生成输入。节点坐标、传力和偏移力矩需通过独立脚本读取场文件验证。工具总数仍为 54。

**核对混阶共享角点（E05AA）**

> 请用 cae_session_get 确认当前工程，再用 cae_model_read 读取 Constraints、Loads 和 Jobs，核对 Bond 的主面 Lower、从面 Upper、tie_method 为 node、未指定 tolerance，载荷 Press 的总力为 100 N，幅值为 Ramp。核对作业状态与版本。若可访问配套场文件和视口读数，再检查共享节点与投影节点是否互斥。

[操作实录](p0-e05aa/index.html#E05AA-06) · [实算和视口核验](p0-e05aa/verification.md)。共享关系来自网格连接表，不能仅根据工程定义断言。执行 tests/verify_shared_tie.py 可核对 4 个共享角点、9 个投影节点和跨帧位移。MCP 工具仍为 54 项。

**核对混阶共享边中点（E05AB）**

> 通过 cae_session_get 确认工程。用 cae_model_read 读取 Constraints、Loads 和 Jobs，核对 Bond 主面 Lower、从面 Upper、tie_method 为 node、默认容差，Roof 上压力 Press 总力为 100 N，幅值 Ramp。确认作业状态与输入版本。若可读取配套网格、结果场及视口记录，再核对共享组和投影组。

[操作实录](p0-e05ab/index.html#E05AB-08) · [实算和视口复核](p0-e05ab/verification.md)。本例和 E05AA 的工程定义相似，网格连接不同。执行 tests/verify_midside_tie.py 核对 6 个共享节点、7 个投影节点、切分线权重和三帧传力。单凭模型定义无法验证位移与反力。本轮保留 54 项工具。

**核对全共享界面（E05AC）**

> 用 cae_session_get 确认当前工程，再用 cae_model_read 读取 Constraints、Loads 和 Jobs。确认 Bond 采用节点到面，Lower 为主面，Upper 为从面，按默认容差检查。核对 Roof 上总力 100 N、幅值 Ramp 及作业状态。请列出已有证据和还需要读取的文件，不修改工程。

[实录](p0-e05ac/index.html#E05AC-06) · [实算复核](p0-e05ac/verification.md)。模型定义无法区分 E05AB 和 E05AC 的网格连接差异。拿到本轮网格、输入、三帧场、反力时程和视口记录后，用 tests/verify_full_tie.py 验证 13 个共享节点、零投影、四面体节点力和显示组。本轮 54 项工具，未新增接口。

**核对 L 形主面共边投影（E05AD）**

> 用 cae_session_get 确认当前工程，再通过 cae_model_read 读取 Constraints、Loads 和 Jobs。确认 Bond 为 Lower 主面、Upper 从面，使用节点到面和默认容差。确认 Roof 压力总力 100 N、幅值 Ramp 和作业状态。若有本轮验收包，请核对三类节点及结果，缺少网格和场文件时列出未能验证的内容。全程只读。

[实录](p0-e05ad/index.html#E05AD-06) · [复算](p0-e05ad/verification.md)。升阶后的求解编号和网格标签不同。模型定义无法证明共边传力。用 tests/verify_notched_tie.py 对照连接表、14 个编号、三帧传力和显示组。现有 54 项工具保持不变。

**核对非共面折边（E05AE）**

> 用 cae_session_get 确认当前工程，通过 cae_model_read 只读核对 Constraints、Loads 和 Jobs。确认 Bond 以 Lower 为主面、Upper 为从面，选择节点到面和默认容差。核对 Roof 总力 100 N、幅值 Ramp 及作业状态。若可访问本轮验收包，再验证折线上的位移连续性和界面传力。缺少文件时说明未验证的项目。

[实录](p0-e05ae/index.html#E05AE-06) · [复算](p0-e05ae/verification.md)。模型定义不含完整的面片连接与求解权重。使用 tests/verify_folded_tie.py 核对折线上的 12 号节点、16 个求解编号、39 条方程及视口读数。本轮沿用 54 项工具。

**核对双线性曲面绑定（E05AF）**

> 请用 cae_session_get 确认工程名与版本，再用 cae_model_read 只读核对 Constraints、Loads 和 Jobs。检查 Bond 是否选择 Lower 主面、Upper 从面和节点到面方法，是否保留默认位置容差。核对 Roof 总力 100 N、幅值 Ramp 和作业终态。如果能读取验收包，复核 12 号点的四个插值权重和三帧传力。请列出证据及无法验证的项目。

[实录](p0-e05af/index.html#E05AF-06) · [复算](p0-e05af/verification.md)。MCP 可查模型定义。求解编号、单元连接和权重需从输入及场文件核对，参见 tests/verify_saddle_tie.py。沿用 54 项工具。

**核对曲面缺口及容差恢复（E05AG）**

> 请用 cae_session_get 核对当前工程与版本，使用 cae_model_read 只读检查 Constraints、Loads、Jobs。确认 Bond 的主面是 Lower、从面是 Upper，采用节点到面，已开启初始调整，未保存试用的 0.13 容差。确认 Roof 总力 100 N、幅值 Ramp 和作业终态。若能读取验收包，请分别复核默认和保留偏移两组结果，并说明哪组属于桌面作业。

[实录](p0-e05ag/index.html#E05AG-06) · [复算](p0-e05ag/verification.md)。默认作业的 22、28 号点都未绑定。offset 目录来自单独的输入副本，28 号投影到 43 号。请用 tests/verify_trimmed_tie.py 比较传力和力矩。单靠 MCP 模型定义不能确认求解权重或节点反力。沿用 54 项工具。

**核对部分覆盖折面和保留偏移（E05AH）**

> 请用 cae_session_get 核对工程与版本，再用 cae_model_read 只读检查 Constraints、Loads、Jobs。确认 Bond 的主面 Lower、从面 Upper、节点到面、默认容差及初始调整已恢复。核对 Roof 总力 100 N、幅值 Ramp 和作业终态。若可读取验收包，请比较两组结果，说明 28 号点是否传力。

[实录](p0-e05ah/index.html#E05AH-06) · [复算](p0-e05ah/verification.md)。默认作业的 22、26、28 号未绑定。offset 目录为单独输入副本，28 号投影到 44、45 号之间。用 tests/verify_bevel_tie.py 比较两组传力和力矩。模型定义只能核对设置，核验实际受力需要场数据。沿用 54 项工具。

**核对带间隙折面的调整范围（E05AI）**

> 请先用 cae_session_get 核对版本，再用 cae_model_read 只读检查 Constraints、Loads、Jobs。确认 Bond 的主面为 Lower，从面为 Upper，采用节点到面，指定容差 0.015，开启初始调整。核对 Roof 总力 100 N、幅值 Ramp 和作业终态。若有验收包，核对 12 号节点的位移与界面力，说明两个工况各自修改了什么。

[实录](p0-e05ai/index.html#E05AI-06) · [复算](p0-e05ai/verification.md)。实录只移动 10 个坡面节点，2、3、12 号未绑定。offset 目录为单独副本，容差 0.015625，关闭调整，13 个节点全部绑定。用 tests/verify_ridge_gap_tie.py 比较实际移动范围和传力。只读模型定义用于核对设置，受力需查场数据。沿用 54 项工具。

**核对带间隙曲面上的初始调整（E05AJ）**

> 请用 cae_session_get 核对工程和版本，再用 cae_model_read 只读检查 Constraints、Loads、Jobs。确认 Bond 为节点到面，主面 Lower、从面 Upper，容差 0.0154，已开启初始调整。核对 Roof 总力 100 N、幅值 Ramp 和作业终态。若有验收包，比较 14 号点的界面力与 12 号点的竖向位移，说明两组工况的唯一区别。

[实录](p0-e05aj/index.html#E05AJ-06) · [复算](p0-e05aj/verification.md)。两组的 1、12、22 号都未绑定。实录调整 10 个节点，offset 副本保留原位。用 tests/verify_saddle_gap_tie.py 核对三帧传力和节点位置。MCP 模型定义只能确认设置，实际受力需检查场文件。沿用 54 项工具。

**核对斜分区曲面的绑定与传力（E05AK）**

> 请用 cae_session_get 核对工程和版本，再用 cae_model_read 只读检查 Constraints、Loads、Jobs。确认 Bond 为节点到面，主面 Lower、从面 Upper，容差 0.0154，已开启初始调整。核对 Roof 总力 100 N、幅值 Ramp 和作业终态。若有验收包，比较 14 号点的界面力与 12 号点的竖向位移，说明两组工况的唯一区别。

[实录](p0-e05ak/index.html#E05AK-06) · [复算](p0-e05ak/verification.md)。两组的 1、12、22 号都未绑定。实录调整 10 个节点，offset 副本保留原位。用 tests/verify_skew_gap_tie.py 核对三帧传力和节点位置。MCP 模型定义只能确认设置，实际受力需检查场文件。沿用 54 项工具。

**核对零间隙斜分区曲面（E05AL）**

> 用 cae_session_get 确认当前工程，通过 cae_model_read 只读核对 Constraints、Loads 和 Jobs。确认 Bond 以 Lower 为主面、Upper 为从面，选择节点到面和默认容差。核对 Roof 总力 100 N、幅值 Ramp 及作业状态。若可访问本轮验收包，再验证斜共边上的位移连续性和界面传力。缺少文件时说明未验证的项目。

[实录](p0-e05al/index.html#E05AL-06) · [复算](p0-e05al/verification.md)。模型定义不含完整的面片连接与求解权重。使用 tests/verify_diagonal_tie.py 核对斜共边上的 12 号节点、16 个求解编号、39 条方程及视口读数。本轮沿用 54 项工具。

**核对两对接触和卸载（E05AM）**

> 请用 cae_session_get 确认当前工程，使用 cae_model_read 只读检查 Interactions 和 Jobs。核对 PairA 从 MainA 指向 SecondaryA，PairB 从 MainB 指向 SecondaryB。两对均为 frictionless、penalty、1e8，normalize_penalty 应分别为 true、false。报告作业编号和状态。能访问验收文件时读取 history.csv，核对两条支座反力曲线的峰值和回零。若只有模型定义，请明确结果尚未验证。

[实录](p0-e05am/index.html#E05AM-25) · [复算](p0-e05am/verification.md)。本轮沿用 54 项工具，场值和历史值由 tests/verify_contact_pairs.py 独立复核。

**检查库仑摩擦与切向反力（E05AN）**

> 请用 cae_session_get 确认当前工程，再用 cae_model_read 只读核对 Interactions 和 Jobs。检查 PairA、PairB 的主从面，确认 model 为 coulomb、formulation 为 penalty，friction_coefficient 依次为 0.2 和 0.35，罚刚度均为 1e8。报告作业标识和状态。如能访问结果文件，请列出第 4、7、8、9 秒两支座的 X 向反力。若只有工程定义，请明确滑移和反力尚未验证。

[实录](p0-e05an/index.html#E05AN-33) · [复算](p0-e05an/verification.md)。使用 tests/verify_friction_slide.py 投影到变形主面的局部方向，检查摩擦极限、反力反向和分离。沿用 54 项工具。

**检查共享命名接触属性（E05AO）**

> 先用 cae_session_get 确认活动工程。在同一模型版本下分别用 cae_model_read 读取 kind 为 InteractionProperties 和 Interactions 的对象。核对 Steel 的 object_id 是否等于 PairA、PairB 的 contact_property_id。报告 contact_property_name、friction_coefficient、penalty 和 normalize_penalty。出现 contact_property_error 时列出失效引用，不要假定无摩擦。保持只读。

本例两处系数均为 0.2，罚刚度均为 1e8，面积归一化分别开启和关闭。返回的系数按创建步解析，不能据此判断后续步或实际滑移。用 [实录](p0-e05ao/index.html#E05AO-36) 和 [十帧复算](p0-e05ao/verification.md) 分别核对接口与求解证据。沿用 54 项工具。

**检查压力相关摩擦（E05AP）**

> 用 cae_session_get 确认活动工程，再用 cae_model_read 分别读取 InteractionProperties、Interactions。核对两对接触都指向 Steel 的 object_id。报告 formulation、friction_pressures、friction_coefficients，按顺序配对两列，检查压力严格递增。不要写入模型。

预期为 mortar、`0 1000 2000` 和 `0.1 0.18 0.3`，没有常数 friction_coefficient。已解析的接触对不应携带罚刚度。接口只能确认定义，实际压力和滑动请核对[十帧数据](p0-e05ap/verification.md)。[独立进程实录](p0-e05ap/index.html#E05AP-42)。

**检查两对接触共用主面（E05AQ）**

> 用 cae_session_get 确认当前工程。用 cae_model_read 读取 Interactions 和 InteractionProperties，按名称列出主面、从面、属性 ID 和压力表。检查是否只有主面相同、从面各不相同，两对引用是否都指向 Steel。不要修改模型。

[第 44 步](p0-e05aq/index.html#E05AQ-44)应读到 PairA 与 PairB 的 primary 都是 Base，secondary 分别为 SecondaryA 和 SecondaryB。属性与压力表沿用 E05AP。实际受力需另查[结果对照](p0-e05aq/verification.md)。

**核对接触检测批量提交（E05AR）**

> 调用 cae_session_get 和 cae_model_read，分别列出 Interactions、InteractionProperties、Constraints。只读核对 PairA 和 PairB 是否各有一条，检查 Base、SecondaryA、SecondaryB 和 Steel 的对应关系，报告是否意外新增了绑定。请勿修改工程。

预期两对共用 Base，各自引用不同的从面。取消的绑定候选不会创建对象。检测和交换在桌面端完成，MCP 读取确认后的定义。[第 27 步](p0-e05ar/index.html#E05AR-27) · [连续底座实算](p0-e05ar/verification.md)。

**核对候选表编辑后的对象引用（E05AS）**

> 桌面确认前、确认后各调用一次 cae_session_get 和 cae_model_read。只读比较 Interactions、Constraints 与 InteractionProperties。按 ID 核对 DraftA、DraftB 改名为 PairA、PairB 后仍处于 Initial 步且共用 Steel。确认 DraftTie 仍抑制，离散化为面到面，调整关闭，位置容差保留为 0.0007。列出新增、丢失或重复对象。

预期工程版本只增加一次，三个 ID 都保留。候选草稿在桌面编辑，MCP 只读取已确认的模型。[第 26 步](p0-e05as/index.html#E05AS-26) · [复测](p0-e05as/verification.md)。

**检查接触与绑定转换前后的对象（E05AT）**

> 在桌面关闭编辑窗口后，用 cae_session_get 和 cae_model_read 读取 Interactions、Constraints 与 InteractionProperties。分别在初始状态、第一次确认、转回接触后保存快照。用 object_id 对照 DraftA、DraftB、DraftTie。检查第一次确认后是否为三条绑定，第二次确认后是否为两条共享 Steel 的接触和一条仍抑制的绑定。检查 PairA、PairB 是否残留调整和绑定离散化字段。只报告差异，不修改工程。

预期三个标识保持不变。两次确认各增加一个工程版本。转换在桌面端进行，独立 MCP 自测读取最终保存结果，未开放新的 MCP 类型转换命令。[第 25 步](p0-e05at/index.html#E05AT-25) · [复测](p0-e05at/verification.md)。

**检查重新计算间隙是否改写工程（E05AU）**

> 在桌面重算前和关闭窗口后各用 cae_session_get 和 cae_model_read 读取模型版本、Interactions、Constraints 与 InteractionProperties。对照 PairA 和 PairB 的 object_id、主从面、Steel 引用以及 FixedTie 的抑制状态。只报告差异，不修改工程。

预期版本和对象均不变。间隙在桌面测量，独立 MCP 自测核对保存结果，未增加测量命令或持久化字段。[第 29 步](p0-e05au/index.html#E05AU-29) · [复测](p0-e05au/verification.md)。

**核对合并后的接触定义（E05AV）**

> 在合并前后分别用 cae_session_get 和 cae_model_read 读取版本、Interactions 和 InteractionProperties。若按 PairA、PairB 顺序合并，检查 PairA 的 object_id 与 Steel 引用是否保留，PairB 是否移除。确认 primary 为 Base，secondary 含 SecondaryA、SecondaryB 且各出现一次。只报告差异，不修改工程。

两个从面成员以空格分隔。确认操作只增加一个工程版本，取消时版本不变。合并在桌面执行，独立 MCP 核对最终模型和作业。[第 28 步](p0-e05av/index.html#E05AV-28) · [复测](p0-e05av/verification.md)。

**核对自动延伸的接触面（E05AW）**

> 只用 cae_session_get 和 cae_model_read 检查 Interactions 与 InteractionProperties。列出 PairA、PairB 的标识、主从面、Steel 引用和压力表。两条 primary 是否均包含 BaseA、BaseB、Bridge，且每个成员只出现一次？secondary 是否分别为 SecondaryA 和 SecondaryB？只报告差异，不改写工程。

桌面搜索和取消不改变模型。确定后保存合并面的成员，MCP 回读最终对象。临时角度和筛选状态不写入工程。[第 31 步](p0-e05aw/index.html#E05AW-31) · [复测](p0-e05aw/verification.md)。

**核对手工补选和自动检测的接触（E05AX）**

> 用 cae_session_get 记录工程和版本，再用 cae_model_read 读取 Interactions 和 InteractionProperties。确认 PairA 与 PairB 的主面都是 Base，从面分别为 SecondaryA 和 SecondaryB。检查两条接触引用同一 Steel，压力 0、1000、2000 对应摩擦系数 0.1、0.18、0.3。报告重复、缺失或引用不一致的对象，全程只读。

选面与候选删除在桌面操作，MCP 读取确定后的对象。临时的手动标记和测量值不会保存在工程中，不能用回读推断操作来源。[第 27 步](p0-e05ax/index.html#E05AX-27) · [复测](p0-e05ax/verification.md)。

**核对跨步合并的接触（E05AY）**

> 对当前工程只用 cae_session_get 和 cae_model_read。读 Steps、Interactions、InteractionProperties，按 object_id 映射步和属性。PairA 的 _cae_start 应指向 Push，主面为 Base，从面包含 SecondaryA 和 SecondaryB。按 JSON 解析 _cae_updates。若当前为 History.gmp.yaml，请确认 Reverse 引用 Glide，且没有把从面缩回单个成员，Release 的 _active 为 false。若当前为 Balance.gmp.yaml，请确认修改表为空，三个步均传递 Steel。缺少引用时列出原标识，不改写工程。

contact_property_name 展开的是创建步引用。后续引用需按分析步顺序解析，不能把创建步的 Steel 当成每步属性。切换工程后重新获取会话。[第 28 步](p0-e05ay/index.html#E05AY-28) · [复测](p0-e05ay/verification.md)。

**核对连续摩擦切换（E05AZ）**

> 打开本轮 Balance.gmp.yaml 后，只用 cae_session_get 和 cae_model_read。确认 Push 开启 _cae_join 和 _cae_switch。按 object_id 关联 Steps、Interactions、InteractionProperties。PairA 的创建属性为 Steel，解析 _cae_updates 应仅在 Reverse 找到 Glide 的标识，Release 延用该值。列出压力表及常数 0.08，若引用无效则报告缺失标识。

以上示例只读模型定义。用[实算记录](p0-e05az/verification.md)独立核对十帧传力。[第 32 步](p0-e05az/index.html#E05AZ-32)。

**核对默认变化与摩擦斜坡（E05BA）**

> 请在本轮 Balance.gmp.yaml 上只用 cae_session_get、cae_model_read。读取 Steps、Interactions 和 InteractionProperties。确认 Push 启用连续求解和按步切换，Reverse 的 _cae_force_ramp 为真。PairA 在 Push 引用 0.2，Reverse 通过 _cae_updates 引用 0.08，不应重复记录主从面。请算出四个一秒增量的目标系数，并注明尚需场值检验。

[第 24 步](p0-e05ba/index.html#E05BA-24) · [复测](p0-e05ba/verification.md)。History 工程仍为瞬时变化。模型里读到的是目标值，实算结果必须另查场值和反力。

**核对压力表目标（E05BB）**

> 在本轮 Balance.gmp.yaml 中只用 cae_session_get 和 cae_model_read。按标识关联 PairA 的 Reverse 修改记录与 Glide。检查 friction_pressures 和 friction_coefficients 分别为 0、1000、2000 和 0.04、0.08、0.12，不能同时存在 friction_coefficient。确认 Release 没有覆盖，Reverse 开启 _cae_force_ramp，列出各步时间范围。

[第 31 步](p0-e05bb/index.html#E05BB-31) · [复测](p0-e05bb/verification.md)。MCP 回读的目标表需结合逐点压力和分析时间求值。

**核对斜坡起点（E05BC）**

> 请在打开的 Balance.gmp.yaml 中只调用 cae_session_get 和 cae_model_read。检查 PairA 的初始 Steel 是否以 0、1000、2000 为压力，摩擦系数依次为 0.1、0.18、0.3。按对象标识查找 Reverse 的修改，确认目标 Glide 为常数 0.08，_cae_force_ramp 已启用，Release 未覆盖。给出步界和求解端依赖，不提交作业。

[第 26 步](p0-e05bc/index.html#E05BC-26) · [复测](p0-e05bc/verification.md)。MCP 可读属性和时间设置。第四秒的收敛压力来自求解结果，不能只凭模型推断。

**核对连续换表和恢复次数（E05BD）**

> 在已经完成恢复的桌面会话中，只调用 cae_session_get 和 cae_model_read。列出 PairA 的原始主从面、两张压力表和对应步标识。确认 Reverse 改用 Glide、Restore 改回 Steel，两个修改步都启用 _cae_force_ramp，Release 无覆盖。核对 Jobs 中本次作业的 mpi_ranks 为 2、recoveries 为 1。未找到运行记录则说明缺少证据，不启动求解。

[第 35 步](p0-e05bd/index.html#E05BD-35) · [复测](p0-e05bd/verification.md)。只打开随附的提交前工程时，无法确认恢复次数。

**核对连续两次恢复（E05BE）**

> 只在已打开并完成两次恢复的桌面会话中调用 cae_session_get、cae_model_read。用 Jobs 中的作业名定位本次运行，确认 mpi_ranks 为 2、recoveries 为 2、状态为 Completed。再核对 Reverse 和 Restore 的属性修改与两次线性变化。若缺运行记录，报告缺少证据，不启动作业。恢复计数记录发起次数，需结合状态、日志和结果判断成功与否。

[第 39 步](p0-e05be/index.html#E05BE-39) · [复测](p0-e05be/verification.md)。桌面监控页的历次日志可核实实际中断位置。


































































**查询实体材料方向（E07BG）**

> 请只读检查当前工程中 Block 截面的材料方向。逐体组给出坐标系、旋转轴、角度和旋转后三轴。报告未指派截面、未指定方向或引用失效的区域，保持工程不变。

用 `cae_session_get` 核对会话，在同一版本通过 `cae_part_faces` 取得 `cell_groups` 和按体组索引的 `cell_orientations`。仅保存了方向的组才有记录。按组去重，勿按外表面数累加。先用 `cae_model_read` 核对生效截面 `effective_section_id` 和部件的 `solid_orientations`。如有 `material_error`，报告该组错误，勿改用默认坐标系。

`datum_id` 为空表示全局部件坐标系，否则对应本部件的基准系。下面的组级三轴只适用于全局及直角系。`rotation_axis` 是附加旋转轴号，`angle` 单位为度。`direction_1`、`direction_2`、`direction_3` 均为旋转后在部件坐标中表示的单位向量，不再投影到表面。例见[Grain 绕轴 3 旋转 30°](p0-e07bg/index.html#E07BG-13)，第一方向约为 (0.5196, 0.6928, 0.5000)。[复核步骤](p0-e07bg/verification.md)包含查询和数值验证。本项只读，不支持通过此查询接口写入材料方向。

**读取三点基准坐标系（E07BH）**

> 只读检查当前工程中 Corner、Bore、Pole、Offset 的原点及三条定义轴。按所属部件列出直角、柱面和球面坐标系。报告无效引用，不要修改模型或替我指派材料。

调用 `cae_session_get` 核对当前工程。向 `cae_model_read` 传入 `session_id`、`project_uuid` 及 `"kind":"Datums"`，筛出 `params.type == "Csys"`。按 `owner_id` 对照 Parts 的 `object_id`，保留基准自身的 `object_id`。同一版本中核对如下字段。

| 参数 | 读法 |
|---|---|
| `coordinate_system` | RECTANGULAR 为直角，CYLINDRICAL 为柱面，SPHERICAL 为球面。E07BG 直角系旧记录可能没有此字段。 |
| `point` | 原点在部件坐标中的位置，单位毫米。 |
| `x_axis`、`direction` | 第一、第三定义轴的单位向量。第三轴叉乘第一轴得到第二轴。检查相互正交。 |

例如 [Bore](p0-e07bh/index.html#E07BH-08) 原点为 (0,0,30)，第一轴为 (0.6,0.8,0)，第三轴为 (0,0,1)，第二轴为 (−0.8,0.6,0)。通过 Datums 读取柱面和球面时只提供定义基，不能把这组三轴当成任意位置的材料方向。此轮通过 MCP 读回，创建在部件模块的工具 → 基准进行。见[四组数据复核](p0-e07bh/verification.md)。

**查询实体内部指定点的材料方向（E07BI）**

> 只读查询当前工程中 Block 截面的实体材料方向。用部件坐标 (12,16,42)、(0,0,30)、(51,0,30) 依次核对方向、极轴与外部点。保留每个结果的坐标和错误信息。不要据此推断求解器积分点结果。

先用 `cae_session_get` 核对工程和版本，从 `cae_model_read` 的 Parts 中取部件编号。用 `cae_part_faces` 取得 `cell_groups` 和 `cell_orientations`，核对所需方向和 `effective_section_id`。替换下面四个占位符后，再调用同一只读工具。

```json
{
  "session_id": "<当前会话>",
  "project_uuid": "<当前工程>",
  "part_id": "<部件编号>",
  "material_probe": {
    "cell_group": "<体域名>",
    "points": [[12,16,42],[0,0,30],[51,0,30]]
  }
}
```

- 一次指定一个已指派方向的体域，提供 1～32 个三维坐标，单位毫米。查询不改变工程。体域失效、坐标格式错误或超限时拒绝请求。重建后请重新读取体域名。
- 查看 `cell_orientations[体域名].probe_samples`。按输入顺序，每项含 `point` 及已完成附加旋转的 `direction_1`、`direction_2`、`direction_3`，或逐点 `material_error`。只接受严格内部点，外部与边界各自报告。位于极轴或球心时周向不唯一，请勿补零。
- `coordinate_system` 为 CYLINDRICAL 或 SPHERICAL 时，`material_samples` 给出最多五个自动内部采样点。没有统一的组级三轴。几何极薄时自动采样可能为空，可指定内部坐标复核。若无坐标系引用或引用已失效，先核对指派状态。
- 在 [E07BI 示例](p0-e07bi/verification.md) 中，球面系 Ball 绕局部 3 轴旋转 90° 后，首点的方向 1 约为 (−0.8,0.6,0)。第二点位于球心，第三点在体外。[对照实录](p0-e07bi/index.html#E07BI-20)中的消息区取自动采样参考点，比较时请先确认坐标相同。














**装配几何混选（E03E）**　按[工字梁复测步骤](p0-e03e/verification.md)保存重开，在切换工程之前发出以下请求。

> 调用 cae_session_get，记下当前会话与版本。只读调用 cae_model_read 查询 Selections 和 Assembly。在 WebDetail 的 params 中检查 group_dim 是否为 −1，按 regions_by_dim 的 3、2、1、0 四个键列出实例 ID、成员数量和原始引用。核对四项是否都属于同一已知实例。保留 @boundary: 开头的完整引用，分别标注实体面、边和顶点。不要将实体面计入独立壳面。缺项或重复请列出，不写入工程，不提交作业。

这里核查模型中的集合定义。实际网格节点数需另查构建后的物理组。

**面上加工与装配切分。** 用 `cae_session_get` 确认当前模型和版本，再通过 `cae_model_read` 核对 Features 中的 `machining_targets`、`distance`、`reverse_depth`、`profile_mode`，以及 Assembly 中独立实例的 `instance_planes`。负深度表示沿草图法向反向加工。撤销、重开或重新生成后请重新读回标识与版本。见 [R18 复验](p0-r18/verification.md)。本轮沿用现有接口，未新增代替鼠标拾取或生成几何的 MCP 指令。

**复核曲线加工和全局切分。** 在 `cae_model_read` 结果中按对象标识核对 `params`。路径扫掠的 `profile_mode=7`，`sweep_path` 是路径草图快照，`fixed_profile` 控制截面方向。放样的 `loft_middle` 按列表顺序保存中间截面，`loft_section` 是末截面。旋转的 `axis_angle` 为从草图 Y 轴旋转的角度。壳加厚的 `profile_mode=8`，`profile_value` 为带符号厚度。“到下一面”按 `contour_limits` 检查每个轮廓的深度，`distance` 记录带符号的最大深度。全局切面在提交时转为每个实例局部的 `normal` 和 `offset`，`assembly_offset` 记录创建时的全局偏移，后续移动时切面随实例移动。字段用于[复验](p0-r18b/verification.md)，请勿把直接改快照当作几何重建。

**草图编辑后交接。** 在桌面完成草图并确认拉伸后，重新读取会话版本及对象。保存重开或修改深度后，再核对特征标识与新参数。R17 测试覆盖独立进程读回、隔离写入、重放与旧版本拒绝，见[自测记录](p0-r17/verification.md)。这次没有增加按样条通过点或裁剪位置操作视口的 MCP 工具。

**特征重建期间先检查忙碌状态。** 若 `cae_session_get` 返回 `editor_busy=true`，等待桌面结束编辑，再重新读取版本和对象。重建取消会保留已暂存的参数。读到 `pending=true` 时需确认是否已重新生成。核对 `suppressed` 和 `regeneration_failed` 可区分手动抑制与重建失败导致的抑制。见 [R16 工字梁示例](p0-r16/verification.md)。

**读回特征链时检查所有父项。** 在对象参数中，`parent_feature` 是主父项，`additional_parents` 列出其余直接父项。旧项目缺少这个列表时按空列表处理。`ShellFromSolid` 表示从实体生成壳，`shell_targets` 记录转换前的目标体域。检查部件的 `region_dim` 与 `gmsh_volume_tags` 是否仍表示有实体，避免把局部转壳当作整个部件转壳。见[刚体与工字梁读回示例](p0-r16b/verification.md)。

**并排视口共用一个桌面桥接端口。** 单击目标视口后先调用 `cae_session_get`，检查 `model_name` 和 `model_attributes`（说明及已填物理常数，旧工程可为空）。切到另一个模型会更新会话，即使工程路径相同也要重取 `session_id`、`project_uuid` 和 `model_revision`，再读回模型。遇到 `SESSION_MISMATCH` 时先确认当前模型，禁止直接重放旧写请求。见 [R15 双视口示例](p0-r15/verification.md)。

<a id="choose"></a>

## 2　按需求选择工具

| 我希望 AI 做什么 | 选用的工具和边界 |
|---|---|
| 新建空白文件或另存当前工程 | `cae_project_create` 或 `cae_project_save_as`，见第 3 节。 |
| 继续编辑眼前的工程 | `cae_session_get` → `cae_model_read` → `cae_model_apply`。先预检、再提交、最后读回。修改内存中的模型后保存或另存。 |
| 从中文要求创建标准复杂试样 | `list_specimen_templates` → `estimate_virtual_specimen`（可选）→ `create_specimen_simulation`。会生成独立工程，`sync_gui:true` 可能切换当前桌面工程。只需网格用 `build_specimen_mesh`。 |
| 在空工程建立热膨胀模型 | `cae_thermal_prism` → `cae_mesh_generate` → `cae_input`。后两项目前限定原生自由热膨胀棱柱。 |
| 在当前工程画草图并拉伸 | `cae_sketch_draw` → 按需 `cae_sketch_edit` → `cae_part_extrude`，见第 3 节。旋转和扫掠用 `cae_part_revolve`、`cae_part_sweep`。在已有部件上加工用 `cae_part_faces` → `cae_part_machine`。切分、部件间布尔、阵列仍由 GUI 完成。 |
| 提交已有作业或分析结果 | 新建计算、读取既有作业、下载文件分开授权。显式指定本次输入、快照、服务地址、作业号和目标目录。不要依赖前一聊天的“最近一次”。 |

## 3　可复制的操作实例

### 在当前工程绘制狗骨头并拉伸

先打开同版 gmp_ise 和 gmp_mcp，开启本机桥。确认工具清单包含 `cae_sketch_draw`、`cae_sketch_edit` 和 `cae_part_extrude`，再由用户在工具菜单允许本机 MCP 编辑。新工具在 `cae_session_get.capabilities` 中公布。`writable_fields` 只描述 `cae_model_apply` 可改的属性，不能通过它写入草图 YAML、BREP 路径或网格路径。

**给另一个 AI 的提示词**

```text
在当前已打开的 hello 工程中，通过 GMP-ISE 原生 MCP 画一个可继续编辑的狗骨头试样。
先用 cae_session_get 核对当前工程路径、模型、写权限和编辑状态。若目标不符请停止。
所有尺寸用毫米。以原点为中心，X 为拉伸试样的长轴，总长 100，左右夹持端各长 20、宽 20，
中间等宽段长 50、宽 10，四处用 R5 四分之一圆弧过渡。草图名 Dogbone-Sketch。
用 cae_sketch_draw 先 dry_run 后正式画图，核对 12 个图元、1 个闭环、0 个开口或分支。
用返回的 sketch_id 调 cae_part_extrude 沿正 Z 拉伸 5，部件名 Dogbone。
每次写入前读取最新版本，使用新 request_id。回读 Sketches、Features、Parts，
报告对应 ID、深度和关联，保留当前工程供人工检查。不要调用模板、新建其他工程、另存或提交作业。
```

[可直接读取的草图 JSON](p0-e07ad/dogbone.json) 仅含新草图名和八条绘制指令。两条折线各展开为三段直线，共八条直线和四段圆弧。示例尺寸用于演示，未指定试验标准。[本机实录与自测](p0-e07ad/index.html) 展示先画一半再续画的操作。

**客户端调用顺序**

1. 调 `cae_session_get`，确认 `project_path`、`model_name`、`write_enabled=true`、`editor_busy=false`。每次请求携带 `session_id`、`project_uuid`、`expected_revision` 和 `request_id`。其中版本取最新 `model_revision`。预演和正式写入分别用不同请求号。仅在原请求超时、参数完全相同时重用原号。
2. 把以下内容合并到上述四个字段，调用 `cae_sketch_draw`。先加 `"dry_run": true`，再移除此字段正式执行。预演只做图元与连接检查，无法保证后续实体一定有效。

```json
{
  "name": "Dogbone-Sketch",
  "entities": [
    {"type": "polyline", "points": [[-30,10],[-50,10],[-50,-10],[-30,-10]]},
    {"type": "arc", "center": [-25,-10], "radius": 5, "start_deg": 90, "end_deg": 180},
    {"type": "line", "points": [[-25,-5],[25,-5]]},
    {"type": "arc", "center": [25,-10], "radius": 5, "start_deg": 0, "end_deg": 90},
    {"type": "polyline", "points": [[30,-10],[50,-10],[50,10],[30,10]]},
    {"type": "arc", "center": [25,10], "radius": 5, "start_deg": 270, "end_deg": 360},
    {"type": "line", "points": [[25,5],[-25,5]]},
    {"type": "arc", "center": [-25,10], "radius": 5, "start_deg": 180, "end_deg": 270}
  ]
}
```

3. 读取返回的 `sketch_id`，确认 `entity_count=12`、`closed_loops=1`、`open_or_branch_points=0`。也可以先传前四条指令新建，再用 `sketch_id` 和剩余四条指令追加，追加时去掉 `name`。通过 `cae_model_read` 按 `object_id` 检查已提交的草图。中途允许有开口。
4. 更新四个公共字段后，给 `cae_part_extrude` 传入 `{"sketch_id":"换成刚返回的 ID","name":"Dogbone","depth":5}`。负值沿反向 Z 拉伸。正式拉伸需要闭合轮廓，成功后返回 `part_id` 和 `feature_id`。按 ID 用 `cae_model_read` 分别核对部件、特征的 `sketch`、`part` 和 `distance`。可在桌面双击草图继续手工编辑。
5. 写入只改变当前桌面模型并生成必要的几何和预览文件。由用户保存工程，或按授权用 `cae_project_save_as` 另存新文件。完成后关闭写权限。

| 图元 type | 参数和方向 |
|---|---|
| line | points 提供两个端点 |
| polyline | points 按顺序连接，closed 为 true 时封闭 |
| rectangle | points 提供两个对角点，生成四条边 |
| circle | center 和正数 radius |
| arc | center、radius、start_deg、end_deg，正 X 为 0°，逆时针。整圆用 circle |
| spline | points 为 3n+1 个三次贝塞尔控制点 |

坐标为 XY 平面的 `[x,y]`。每次请求至少一项，每张草图通过本接口最多绘制 512 个展开后的图元。支持新建和向未关联的独立草图追加。已有图元替换与约束求解见下文。部件平面上的切削和加料见下文的 cae_part_machine。已关联草图使用下文的显式重建流程。遇到 `READ_ONLY`、`EDITOR_BUSY` 或 `REVISION_CONFLICT` 先核对当前会话，勿强行重试。`INVALID_ENTITY` 的 field 指出从零开始的错误位置。`EXTRUSION_FAILED` 时保留已提交的草图，可修复后重试。`SKETCH_IN_USE` 表示继续追加可能破坏已有特征。

### 在同一张草图上改孔位、加约束和改尺寸

**给 AI 的指令示例**

> 请在当前 GMP-ISE 工程画一块中心在原点的 100 × 50 mm 矩形板。两孔圆心为 (−20, 0)、(20, 0)，半径均为 5 mm。固定圆心，两孔等半径，左孔驱动，右孔和孔距只作参考。把左孔半径改到 8 mm，确认右孔跟随、孔距仍是 40 mm。每步先预演再提交。确认三个闭环，没有开口或分支后沿 Z 拉伸 5 mm。保留可编辑的原生草图，报告草图、特征和部件编号，不要另建算例或提交求解。

[示例请求数据](p0-e07ae/plate.json) 故意将右孔初始位置和大小画偏，用来验证修正。可按[十二步实录](p0-e07ae/index.html)操作。[回执](p0-e07ae/checks.txt)覆盖独立进程和桌面交接。

1. 用 `cae_session_get` 核对工程、编辑权和能力。执行 `cae_sketch_draw` 后，给 `cae_model_read` 传会话、工程标识和 `object_id=sketch_id`。按 `objects[0].sketch.entities` 和 `constraints` 中的 `entity_id`、`constraint_id` 定位，勿把数组下标当编号。矩形展开的四条边共享 `shape_id`。
2. 调 `cae_sketch_edit`。把示例的 `align`、`constrain`、`resize` 数组依次用作不同请求的 `operations`。每次填写最新的四个公共字段及 `sketch_id`。先用 `dry_run=true` 检查返回的 `sketch`、`closed_loops`、`open_or_branch_points`。确认版本未变，再用新请求号去掉预演标志提交，读回核对。版本变化时重新读取并确认操作。正式编辑只修改内存中的当前工程。
3. 每批 1～64 项，按序执行，最后统一求解。每张 XY 草图最多 512 个图元、512 项约束。长度单位为毫米，角度为度。以下编号仅适用于示例。举例把左孔驱动半径改到 8 mm 时，合并公共字段后提交以下参数。

```json
{"sketch_id":"换成实际草图编号","dry_run":true,
 "operations":[{"op":"dimension","constraint_id":4,"value":8}]}
```

| 操作 | 填写要点 |
|---|---|
| `replace` | 指定 `entity_id` 和同类型 `geometry`，支持单条直线、圆、圆弧、样条，保留原编号。已有关联约束时先改驱动尺寸，确需解除时显式删除相应约束。 |
| `constrain` | `type` 指定约束类型。用 `entity1`、`entity2` 指定图元。固定点 `fixed` 需 `role1`，重合 `coincident` 和两点距离 `distance` 需两个角色 `role1`、`role2`，分别选适用的 `start`、`end` 或 `center`。单线距离只传一条线。 |
| `constrain` 的其他类型 | 单线 `horizontal`、`vertical`，双线 `parallel`、`perpendicular`、`equal_length`、`angle`，圆或弧 `radius`、`equal_radius`、`tangent_internal`、`tangent_external`。线与圆或弧相切 `tangent_line_circle` 须先线后圆。 |
| `dimension` | 按 `constraint_id` 修改半径、距离或角度。驱动尺寸传正值 `value`，角度小于 360°。参考模式传 `driving:false` 并省略值，切回驱动须同时传 `driving:true` 和数值。新建尺寸时同样适用，默认驱动。 |
| `remove_constraint` | 仅指定要移除的 `constraint_id`，之后按实际编号重新读取。 |

`INVALID_SKETCH_EDIT` 的 `field` 指到从零起算的错误操作。`SKETCH_SOLVE_FAILED` 表示求解冲突或结果无效，检查 `conflicting_entities` 和具体提示。两者均不写入半成品。样例中的 `conflict` 专用于验证回滚，不属于正常建模步骤。桌面编辑中会返回 `EDITOR_BUSY`。先完成草图修改再拉伸，已关联特征的草图受 `SKETCH_IN_USE` 保护。

### 修改已经拉伸的草图，并重建引用它的部件

E07AF 当期有 50 项工具。先在 `tools/list` 中确认 `cae_sketch_edit.inputSchema.properties.regenerate` 是布尔字段。只看工具数量无法区分 E07AE 及之后的版本。请同时升级桌面和 MCP 程序。

**给 AI 的指令示例**

> 在当前工程读取 Shared 草图。先确认它是 100 × 50 mm 的居中矩形，上板和下板都引用它，下板沿 X = 0 切分。保留相同编号，将宽度改到 120 mm，高度和中心不动。先预演重建，检查受影响的两个部件、三项特征和需要重新检查的对象。若范围与预期不同就停止。确认通过后一次提交，再读回体积、体域和版本。不另建部件，不提交求解。

1. 通过 `cae_session_get` 确认模型、可写状态和版本。按对象编号读回草图，核对图元的起终点、走向和约束。用 `cae_model_read` 查询 `Features` 与 `Parts`，检查 `params.sketch`、`path_sketch`、`part` 和父特征。先处理桌面的未完成编辑与待重建特征。
2. 取[示例数据](p0-e07af/shared.json)的 `widen` 数组作为 `operations`，将下列字段与四个公共字段合并。仅适用于样例实际编号与走向。下面四项在同一请求内更新全部边，拆开会造成轮廓未闭合。

```json
{
  "sketch_id": "替换成实际草图编号",
  "regenerate": true,
  "dry_run": true,
  "operations": [
    {"op":"replace","entity_id":1,"geometry":{"type":"line","points":[[-60,-25],[60,-25]]}},
    {"op":"replace","entity_id":2,"geometry":{"type":"line","points":[[60,-25],[60,25]]}},
    {"op":"replace","entity_id":3,"geometry":{"type":"line","points":[[60,25],[-60,25]]}},
    {"op":"replace","entity_id":4,"geometry":{"type":"line","points":[[-60,25],[-60,-25]]}}
  ]
}
```

3. 检查 `regeneration` 数组每项中的 `part_id`、`name`、按重建顺序排列的 `feature_ids`、`volume`（mm³）、`cells` 和 `shared_interfaces`。本例 Upper 一项特征、体积 30000，Lower 两项特征、体积 18000，两个体域之间有共节点界面。检查 `invalidated` 中需要重新检查的对象。预演会临时构造几何和网格，完成后清理，模型版本保持不变。
4. 如果预演后的项目、版本和影响范围都符合预期，保留 `regenerate:true`，令 `dry_run:false`，换新请求号并使用原先核对的版本提交。所有关联部件合并为一次修改。按原编号读回，并按需保存。超时只可用相同参数及请求号核对重放，勿直接用新号再次提交。
5. `SKETCH_IN_USE` 表示未显式同意重建，`SKETCH_NOT_LINKED` 表示选中的草图没有关联部件。`REGENERATION_FAILED` 应检查 `failed_feature_id`、`failed_feature` 及 `error`。失败或收到 `REGENERATION_CANCELLED` 时保留原模型。若体域无法唯一匹配、存在待处理历史或直接引用特征被手工抑制，先在桌面核对。受支持的失败情形可以按下一节保留更改。

[12 步实录](p0-e07af/index.html) · [复测和边界](p0-e07af/verification.md) · [自测回执](p0-e07af/checks.txt)。已验证共享矩形、两次实体拉伸与中面切分。通过 `cae_sketch_draw` 向关联草图追加图元仍受保护。

### 失败后保留更改，修正时自动恢复

E07AG 仍使用 `cae_sketch_edit`。打开同版的两个程序，刷新 MCP 工具，核对 `inputSchema.properties.keep_changes_for` 为字符串数组。默认整批撤销。需要保留更改时，必须明确指定失败特征及受影响后继的编号。

**给 AI 的指令示例**

> 在工程副本里把 Shared 矩形的 X 范围改到 10～130 mm，保持高度和厚度。预演后检查失败原因。如果只有下板第一道切分和依赖它的第二道切分受影响，允许保留新轮廓并抑制这两项。不要改变我之前手工抑制的第三项。先确认预演结果再提交。保存重开后把轮廓恢复至 X = −55～55 mm，确认前两项自动恢复，第三项仍然抑制。

1. 按[复测手册](p0-e07ag/verification.md)建立两板和三次切分。使用[共享样例](p0-e07af/shared.json)的 `miss` 作为 `operations`。传入四个公共字段、草图编号、`regenerate:true` 和 `dry_run:true`。首次请求省略 `keep_changes_for`，失败时检查 `failed_feature_id`、`error` 和 `required_suppression_ids`。
2. 用 `cae_model_read` 逐个核对这些编号的名称、父项、所属部件和现有抑制状态。未获授权、原因不明确或回执没有列出可抑制项时，保留原工程并报告原因。不得自行把全部特征填入列表。
3. 若用户要求保留这一组更改，使用相同操作、相同已核对版本和新请求号，将下面三个字段合入编辑请求。实际编号取自失败回执。若发现其他分支失败，按新回执重新核对完整范围。

```json
{
  "regenerate": true,
  "dry_run": true,
  "keep_changes_for": ["第一道切分的实际编号", "第二道切分的实际编号"]
}
```

4. 核对 `regeneration` 内各部件的 `failures`（直接失败项和原因）、`suppressed_feature_ids`（本次保留更改所需抑制的项）和 `feature_ids`（实际重建项）。核实预演未改变工程，用新号改为 `dry_run:false` 提交。已手工抑制的特征应留在原状态。可在模型树悬停查看原因，也可按编号读取 `params.regeneration_error`。
5. 修复时省略 `keep_changes_for`，改用 `recover` 数组并保持 `regenerate:true`，先预演再提交。检查 `resumed_feature_ids`、原体域名、体积与网格，确认原有手工抑制项不在自动恢复列表。
6. 重复编号、空数组或关闭重建时仍传该列表会返回 `INVALID_FIELD`。缺少应抑制的编号会返回 `REGENERATION_FAILED`，多选或沿用过期列表会返回 `SUPPRESSION_MISMATCH`。基本特征失败、取消、保存几何文件失败或网格生成失败仍然撤销，不能用此参数绕过。

[保留更改与自动恢复实录](p0-e07ag/index.html) · [定向测试回执](p0-e07ag/checks.txt)

### 多个部件共享截面时，同时检查失败的后继

> 把 Shared 上圆半径改为 1 mm，先预演。逐个列出失效的部件、特征和原因，并另列所有需要抑制的编号。默认撤销，未确认前不要跳过任何特征。若我选择保留更改，请只按确认过的完整列表重建。修复半径到 3 mm 后报告自动恢复的孔和各体域体积。

1. 读取[双孔输入](p0-e07al/branches.json)。定位原草图、上圆半径约束和两个切削。示例约束编号 4 只适用于按该文件顺序创建的新草图。把 shrink 数组传给 `cae_sketch_edit.operations`，指定 `regenerate:true` 与 `dry_run:true`。
2. 收到 `REGENERATION_FAILED` 时，逐项读取顶层 `failures` 中的 `part_id`、`part`、`feature_id`、`name` 和 `error`。兼容字段 `failed_feature_id` 只指向第一项。直接失败的特征和其依赖项可能不同，抑制范围取 `required_suppression_ids`。未给出该列表时先解决原始错误。
3. 此例两个孔同时失效。只传一个编号会被拒绝。核实两项后，使用完整编号集合填写 `keep_changes_for`，先预演再提交。每次换新请求编号，并检查会话和版本未改变。也可以留给桌面选择“撤销更改”或“保留更改”。
4. 保存重开后刷新会话、工程版本和写权限，改用 restore 且省略 `keep_changes_for`。核对两个部件各自的 `resumed_feature_ids`，再用 `cae_part_faces` 按原体域名核对体积。

[两处切削恢复实录](p0-e07al/index.html) · [步骤和体积验算](p0-e07al/verification.md)

### 判断同一部件上多个孔的依赖和恢复范围

> 在一个部件中创建三个独立圆盘，分别钻偏心孔。在左孔底续钻一个小孔，再同时给中盘和右盘各补一个孔。先预演缩小两侧圆盘，告诉我哪些孔直接失效、哪些随父项失效。保留中盘自己的孔，等我确认后再提交。修复时先恢复左盘，最后恢复右盘。

1. 读取[三盘样例](p0-e07am/cells.json)，用 profile 绘图、stock 拉伸。查询 `cae_part_faces`，用顶面位置和 `cell_groups` 确定体域。每次加工后重新查面。左、中、右三个盘心分别位于 X = −30、0、30 mm。
2. 给 `cae_part_machine` 传部件、当前面编号、目标体域和 bore 的参数。用左孔底面执行 pilot，最后选中盘顶面，用 pair 同时切中、右两盘。预演和正式加工都会返回 `parent_feature_ids`，第一项是主父特征。读回特征时按编号对照 `parent_feature` 和 `additional_parents` 中的名称。
3. 新建在分离体域上的指定深度直线切削，当支承面属于加工目标、前序操作也可按体域区分时，按目标体域跟踪直接父项。左孔底的续钻依赖左孔。联合切削依赖中孔和右孔。共享界面、跨体借用支承面或无法确认旧历史时，保留整件依赖。旧项目中已建特征的父子关系不会自动改写。
4. 将 left 和 right 数组合并，传给 `cae_sketch_edit`，设 `regenerate:true` 和 `dry_run:true`。预期 `failures` 有两项，`required_suppression_ids` 有四项，中盘原孔不在其中。按前述规则确认后保留更改。只修复左端时需要重新核对剩余抑制范围，右孔和联合切削仍需抑制。修复右端时省略 `keep_changes_for`，核对 `resumed_feature_ids` 和 `cell_volumes`。
5. 本例的非独立实例在桌面装配模块创建。切回装配模块，检查原实例编号、源部件和外形。装配网格、集合或作业如有失效标记，仍须重新核验。

[独立切削与装配恢复实录](p0-e07am/index.html) · [体积和边界验收表](p0-e07am/verification.md)

### 在当前部件上找面、画轮廓与加工

**面上旋转加料、切削和追加壳**

> 在空白测试工程内按[旋转加工样例](p0-e07av/turn.json)画矩形并拉伸成板。选顶面、以右边定向，绕局部正 Y 轴向外旋转加料，再在上方另一位置向内旋转切削，最后追加壳面并保留内部边界。每步先预演，正式写入后重新查面。核对净体积、壳面积和父特征，留下可编辑的工程，不要调用模板或提交作业。

1. 客户端仍有 54 项工具。核对 `cae_part_machine.inputSchema.properties.end_condition.enum` 包含 `revolve`。先核对当前工程和权限，用 base 调 `cae_sketch_draw`，将 sketch_id 填入 extrude 调 `cae_part_extrude`，记下 part_id。
2. 用 `cae_part_faces` 找正 Z 方向、Z=10 的最大平面。对 add 取两端 X=40 的直边编号填入 edge_id。给样例 add、cut、shell 依次补上 part_id、最新 face_id 和四个公共写字段。shell 增加 `keep_internal=true`。每步先设 `dry_run=true` 调用 `cae_part_machine`，确认后换请求号提交并重新查面。预演额外比较 add 带 keep_internal 时的两体域结果，正式加料省略该选项。
3. `end_condition="revolve"` 时传有符号 angle_deg，依据局部构造线的右手定则，不能混传 depth、flip 或 target_face_id。构造线多于一条时显式传 axis_entity_id。正螺距 pitch 单位为每圈毫米，flip_pitch 仅反转平移，normal_to_path 控制截面方向。附加壳用 `operation="shell"`，可用开放截面。keep_internal 仅限加料和壳。选面编号、局部构造线编号和模型对象 ID 不可互换。
4. 依次核对 axial_travel 为 +3、−1.5、+3，净体积约 40125.664 mm³，shell_area 约 169.646 mm²，shell_groups 有一项。[视频第 14 步](p0-e07av/index.html#E07AV-14) · [验收说明](p0-e07av/verification.md)。

**带壳面的实体如何继续加工**

> 在空白工程按[安装板样例](p0-e07aw/hybrid.json)画板、拉伸、附加旋转壳。保留面组和体域，在两侧分别做路径法向旋转加料和切削，最后只修剪壳面的外缘。请先预演，再提交。把壳的源线段下端延长 1 mm，重建后报告体积、壳面积和共享边。不要使用试件模板。

1. 沿用上面的公共字段和建板步骤。依次选择样例中的 shell、add、cut、trim 调用 `cae_part_machine`。每次用 `cae_part_faces` 重查顶面和面组，为 add 重新选 X=40 的直边。通过 shell_group 识别独立壳面。每次预演后换请求号正式提交，使用最新版本。
2. 两个旋转操作都设 `normal_to_path=true`。加料后体积约 40254.342 mm³，切削后约 40127.935 mm³。trim 后体积不变，壳面积从 54π 减到 27π mm²。split 是负例坐标，代替 trim 的 points 会分割壳面，默认拒绝，勿自动重试。
3. 用创建壳时返回的 sketch_id 读回源草图，找到直线的 entity_id。调用 `cae_sketch_edit`，设 `regenerate=true`，operations 中传 op=replace、entity_id 及 geometry（样例的 resize）。预演成功再提交。核对 regeneration 中 5 个特征、壳面积 36π mm² 和原组名。共享边长 5.5 mm 由验收程序读 BREP 复核。[第 13 步起](p0-e07aw/index.html#E07AW-13) · [复测说明](p0-e07aw/verification.md)。

**在同一壳面上连续开槽**

> 按[分片样例](p0-e07ax/split.json)在测试工程里建立带壳面的板，完成法向加料和切削。允许两次切槽把原壳面分成三片。保留原组名和共享边，先预演再提交，核对面数和总面积。把原线段下端向下延长 1 mm，重建并复核。

1. 按上节完成 base、extrude、shell、add、cut。检查 `cae_part_machine` 的输入结构含可选布尔字段 `allow_shell_split`。它只适用于 cut。旧版、缺省或 false 均拒绝会分割壳面的操作。不要看到拒绝后自行放宽客户要求。
2. 取本节样例 trim 的矩形，在实际请求中加入 `"allow_shell_split": true`。指定最新 part_id、face_id 及公共写字段。预演时核对 `shell_face_count=2` 和原组名，确认后提交。重新查面，把矩形 points 改用 second，按相同步骤切第二条槽。erase 仅供测试删除保护。
3. 分页读取 `cae_part_faces`，按 shell_group 汇总。独立面数变为 3，shell_groups 仍为原来的一个组。面积合计 45π mm²。沿用上节 resize 方法重建，核对 6 个特征、3 片壳和 54π mm²。整片删除或断开原共享边仍将拒绝。[第 17 步起](p0-e07ax/index.html#E07AX-17) · [复测说明](p0-e07ax/verification.md)。



**面上拉伸切削**

> 在打开的 Mount 安装板上加工。先确认它长 80、宽 50、厚 10 mm，顶面是 Z=10，中心为 (0,0,10)。取顶面右边的直边作为定向边，用局部原点画半径 5 mm 的圆，向内贯穿。先预演，报告所选面、方向、预计体积和受影响的对象。若只有一个体域且预计体积约 39214.602 mm³，提交一次，读回新增的草图、切削特征和原部件 ID。保留工程供我手工编辑，不另建试样或提交作业。

1. 用 `cae_session_get` 和 `cae_model_read` 核对当前工程、模型、部件和尺寸。调用 `cae_part_faces` 传 `session_id`、`project_uuid`、`part_id`。只读也能查面。默认从 `offset=0` 开始，`limit` 取 1～100。按返回的 `next_offset` 翻页。各页必须同版。
2. 在 `faces` 中找 `type=plane`、外法向为正 Z、面积 4000 的顶面。检查 `origin`、`x_axis`、`y_axis` 及 `straight_edges`。取两端 X 都为 40 的直边。面号只在当前版本的当前部件内有效，边号属于该面。候选不唯一时先核对，不按列表次序猜测。
3. 调用 `cae_part_machine`。合并四个公共写字段（`session_id`、`project_uuid`、`expected_revision`、`request_id`）、原 `part_id`、查到的整数 `face_id` 和 `edge_id` 以及下面的参数。将查面时的 `model_revision` 作为 `expected_revision`。

```json
{
  "operation": "cut", "end_condition": "through_all",
  "orientation": "right", "dry_run": true,
  "entities": [{"type": "circle", "center": [0, 0], "radius": 5}]
}
```

4. 检查局部坐标系、`volume_before`、`volume`、`cells` 和 `invalidated`。预演会计算实体与网格，工程不变。确认后保持同版，用新请求号改为 `dry_run=false`。提交成功会返回新 `sketch_id`、`feature_id` 和原 `part_id`。按 ID 回读。需要改孔径时编辑返回的草图并显式启用重建。遇到版本冲突应重新查面和预演。

| 参数 | 规则 |
|---|---|
| 轮廓 | `entities` 传局部平面内的闭合、无分支轮廓，或用 `profile_id` 复制已有 XY 草图。两者选一。复制后独立编辑。 |
| 坐标 | `origin` 可指定平面上的三维点。省略定向边时使用返回的默认坐标轴。传边时可选 `right/left/top/bottom`，默认右侧。 |
| 方向和范围 | `cut` 切削和 `intersect` 求交默认向内，`add` 加料默认向外。`flip=true` 反向。多体时明确指定 `target_groups`。 |
| 终止 | `blind` 要求正 `depth`，`up_to_face` 要求另一个 `target_face_id`。`next_face` 到下一面，`through_all` 贯穿。加料不支持贯穿。 |

[安装板参数](p0-e07ah/machine.json) · [十二步演示](p0-e07ah/index.html) · [核对体积与重建](p0-e07ah/verification.md)

### 多体加工后改尺寸，核对每个体域

> 在工程副本里画两个独立体域。左环圆心 (−30,0)，外半径 20，内半径 4。右盘圆心 (30,0)，半径 16。一起拉伸 10 mm。只在左环 (−20,0) 切 R3 通孔。再选中右盘和左环，一次切出两个深 3 mm 的盲孔，右盘中心 R5，左环 (−40,0) 处 R2。把左环外半径改成 23，右盘半径改成 13。每次加工和修改先预演。按原体域名称列出各自体积，核对新增的孔和重建顺序。目标不唯一时停止。

1. 载入[参数片段](p0-e07ai/cells.json)。用 `base` 对应的三个圆创建一张草图，再用 `extrude` 拉伸为一个部件。查面时按面朝向、位置、面积识别顶面，分别保存其 `cell_groups` 中唯一的实际组名。不要把参数数组的顺序当作实体身份。
2. 每次提交后重新查面。用 `left` 加左顶面编号和只含左环组名的 `target_groups` 切通孔。用 `both` 加右顶面编号和按右、左顺序排列的两个组名切双盲孔。两次的局部原点都取 (0,0,10)。使用上节公共写字段与预演流程。
3. 对基础草图调用 `cae_sketch_edit`，传 `regenerate=true`，`operations` 取 `resize`。预演和提交均应返回同样的三个特征编号、两组名称。检查 `regeneration` 中该部件的 `cell_volumes`，左环应为 5028π mm³，右盘为 1615π mm³。用 `cae_part_faces` 回读确认。
4. `cae_part_machine` 的 `cell_volumes` 是本次预计或实际结果。查面返回的是当前值。该字段以组名为键，值为 mm³。旧版本缺少字段、组名缺失或返回空对象时，不能用总体积代替逐体确认。E07AI 当期工具数为 52。
5. 多体拉伸重建会检查原外环和内孔的图元编号、内孔归属及实体几何。改变体域数、将内孔移入另一外环或无法唯一识别时停止。收到 `REGENERATION_FAILED` 时检查 `failed_feature_id`，不要用旧编号强行重试。

[逐体体积表与失败用例](p0-e07ai/verification.md) · [十二步实录](p0-e07ai/index.html)

### 用同一截面创建旋转件和扫掠件

> 请在当前工程先画路径 Route。从 (0,0) 水平向右到 (50,0)，再以 (50,30) 为圆心画 R30 圆弧，起止角 −90° 和 0°。另画截面 Twins，在 (14,−8) 和 (14,8) 各画一个 R3 圆。用 Twins 绕 Y 轴旋转 180° 生成 Rings，再沿 Route 扫掠同一截面生成 Rails。保留两张原草图。预演把第二个圆改到 R4，确认只影响这两个部件后提交，按组名回读四个体积。不要新建工程或提交作业。

先在 `tools/list` 与 `cae_session_get.capabilities` 核对两个接口并确认桌面写权限。[示例参数](p0-e07aj/forms.json) 需合并公共写字段 `session_id`、`project_uuid`、`expected_revision`、`request_id`。每次写入后刷新版本。创建接口会直接修改当前内存工程，不支持 `dry_run`。请按用户授权范围调用。

| 工具 | 业务参数 | 返回和限制 |
|---|---|---|
| `cae_part_revolve` | `name`、截面 `sketch_id`、可选 `shape`（默认 Solid 须闭合，Shell 可开放）、有符号角度 `angle_deg` | 绕 XY 草图中的构造线，多条时传 axis_entity_id，无构造线时 MCP 默认绕正 Y 轴，负值反向，绝对值 0.000001～360°。轮廓不可跨轴。指定正螺距 `pitch` 时可超过一圈，另可传 `flip_pitch`、`normal_to_path`。 |
| `cae_part_sweep` | `name`、闭合截面 `sketch_id`、另一张路径草图 `path_id` | 沿单条连续、有方向的开放 XY 路径扫掠。截面原点在路径起点，局部 X 为全局正 Z，局部 Y 由起点切线叉乘全局正 Z 得到。 |

1. 用 `cae_sketch_draw` 分别提交 path 与 profile，记录两个返回的草图编号。核对路径两个开放端点，截面两个闭环。
2. 合并 turn 和截面编号调旋转接口。合并 sweep、截面编号及路径编号调扫掠接口。两个创建请求各返回 `part_id`、`feature_id`、`sketch_id` 和角度或路径编号。用 `cae_model_read` 检查特征参数 `sketch`、`path_sketch` 的名称关联及 `type`。用 `cae_part_faces` 回读 `cell_groups`、`cell_volumes`。两根弯杆内外弯的中心线长度不同。
3. 在 `cae_sketch_edit` 中用原截面编号和 resize 数组作为 `operations`，显式设置 `regenerate=true`，先预演后提交。检查 `regeneration` 覆盖两个部件。改路径则用 Route 编号与 lengthen 数组，只有扫掠部件应出现在回执中。
4. `REVOLUTION_FAILED` 检查轴与截面，`SWEEP_FAILED` 检查路径连通性、方向及截面。重建错误用 `failed_feature_id` 定位。工程重开后重新取得会话与权限，再核对原编号。

[操作视频与章节](p0-e07aj/index.html) · [逐体计算与复测](p0-e07aj/verification.md)

### 在同一张草图指定旋转轴

打开同版桌面和 MCP 服务，用 `tools/list` 确认 `cae_sketch_draw` 的 `entities.items.properties.type.enum` 含 `axis`。E07AN 仍是 54 个工具，应核对字段。开启本地编辑后，可把下面这段交给 AI。

> 在当前工程绘制一张原生 XY 草图 Rings。以毫米为单位，在 (9,2) 画半径 2 的圆，在 (15,10) 画半径 3 的圆。再从 (−14,−12) 向 (16,28) 画一条旋转轴。核对两个闭环且无开口或分支。用同一张草图分别旋转 180° 和 −180°，命名为 Forward、Reverse。回读两个部件的体域和体积。保留可编辑草图，不提交作业。

1. 使用[示例](p0-e07an/axis.json)中的 profile 新建，或把 axis 追加到 profile.entities 一次性绘制。轴的格式为 `{"type":"axis","points":[[-14,-12],[16,28]]}`。首点到次点确定正方向，正角遵循右手定则。直线延长后不得穿过截面。轴计入图元总数，不计入闭环和开口。每张草图仅允许一条旧格式的 `axis`，多条候选请使用下节的 `construction_line`。重复添加 `axis` 会返回 `INVALID_ENTITY`。
2. 读取正式绘制回执的 `sketch_id` 和 `axis_entity_id`。给 forward 和 reverse 分别补上同一 `sketch_id`，调用 `cae_part_revolve`。每次写入都补齐会话、工程、最新版本和新请求号。
3. 替换无约束的轴时，使用 `cae_sketch_edit`，指定 `sketch_id`、`regenerate=true`。操作示例为 `{"op":"replace","entity_id":3,"geometry":{"type":"axis","points":[[-14,-8],[26,-8]]}}`，把 3 换成实际编号，放进 operations 数组。先预演，确认影响两个部件再正式提交。轴穿过圆心时应返回 `REGENERATION_FAILED`，原工程保留。
4. 手工绘制时，在草图工具栏选择“旋转轴 · 两点构造线”，依次选两点或输入两组坐标。虚线箭头表示方向。已打开桌面编辑器时请先完成或取消编辑，再由 MCP 接手。

[12 步演示](p0-e07an/index.html) · [几何验算和边界](p0-e07an/verification.md)

### 一张草图中用不同的构造线旋转

检查 `cae_sketch_draw` 的图元类型包含 `construction_line`，且 `cae_part_revolve` 提供 `axis_entity_id`。E07AO 没有增加工具总数。下面这段可直接交给其他 AI。

> 请先核对当前工程和编辑权限。在原生 XY 草图 Directions 中，画过原点的竖轴、通过 (0,−12) 的水平轴、经过 (0,−5) 且角度 −45° 的斜轴。在 (10,4) 画半径 2 的圆，在 (18,10) 画半径 3 的圆。识别三个候选轴编号，分别绕斜轴、水平轴和竖轴正转 180°。三个部件共用一张草图。回读每一项特征的轴编号和六个体域的体积。只预演上移水平线 4 mm，报告体积变化。不要保存或提交求解。

1. 读取[示例输入](p0-e07ao/guides.json)。将 profile 加上四个公共字段调用 `cae_sketch_draw`。构造线可用 `{"type":"construction_line","origin":[0,-5],"angle_deg":-45}`，也可用 `{"type":"construction_line","points":[[-30,-12],[30,-12]]}`。两种格式二选一，角度从正 X 轴起算，逆时针为正。回读统一为两点形式，方向由首点指向次点。
2. 读取 `construction_line_ids`，用 `cae_model_read` 的 `object_id` 定位草图，按 `sketch.entities` 的点坐标确认方向。候选编号是草图内的整数 `entity_id`，不要用数组位置或工程对象 ID。混用单条 `axis` 和普通构造线时也要选轴。
3. 每次用原 `sketch_id` 和相应的 `axis_entity_id` 调 `cae_part_revolve`。多线漏选或传圆编号会返回 `REVOLUTION_FAILED`，编号非正整数返回 `INVALID_FIELD`。正式回执和特征的 `params.axis_entity_id` 都会记录所选轴。
4. 用 `cae_sketch_edit` 的 replace 替换水平构造线，geometry 取示例 move。保持 `regenerate=true`，用 `dry_run=true` 预演。核对所有关联部件，只有水平件体积应改变。正式提交需新请求号和最新版本。将 cross 用作 geometry 会使水平轴穿过小圆，应整体回滚。

[桌面选轴与 MCP 演示](p0-e07ao/index.html) · [逐项验算](p0-e07ao/verification.md)

### 在当前工程创建带螺距的基本旋转实体

> 检查会话、当前模型和写权限。用同一张 XY 草图画过原点的正 Y 构造线和圆心 (10,0)、半径 2 mm 的圆。创建两件，每转平移 12 mm。第一件旋转 −450°，沿正轴平移，截面保持与轴平行。第二件旋转 +450°，沿负轴平移，截面垂直路径。核对两件的轴向总平移分别为 +15 和 −15 mm，再预演将圆心移到 (12,0)。不要保存或提交求解。

1. 在 `tools/list` 中检查 `cae_part_revolve` 的三个新可选字段。读取[示例](p0-e07ap/pitch.json)，用 profile 调用 `cae_sketch_draw`。分别将 parallel、normal 加上返回的 `sketch_id` 调用 `cae_part_revolve`。每次写入都补齐会话、工程、最新模型版本和新请求号。
2. `pitch` 指每转的轴向距离，单位毫米，范围 0.000001～10⁹。指定后转角绝对值上限为 36000°，这是本软件的输入上限。负角只反转旋转方向。设 `flip_pitch=true` 可单独反转平移。回执的 `axial_travel` 为带符号的总平移。设 `normal_to_path=true` 使截面垂直于螺旋路径，默认保持与轴平行。不平移时省略三个字段。
3. `cae_model_read` 核对特征 params，再取实际圆编号，用 move 替换圆，调用 `cae_sketch_edit` 时指定 `regenerate=true` 和 `dry_run=true`。预期两件一起重建，工程不变。截面跨轴、接触轴或相邻圈重叠时应修正轮廓或螺距。见[演示](p0-e07ap/index.html)与[验算](p0-e07ap/verification.md)。

**从 MCP 接手旋转特征**

桌面选择模型树中的旋转特征，打开“编辑特征”。橙色弧箭头表示旋转方向，启用“包含平移”后青色箭头表示轴向平移。分别点击“旋转方向”和“螺距方向”旁的图标反转相应箭头。MCP 里对应的输入是 `angle_deg` 的符号和 `flip_pitch`。例如从 +450° 改为 −450° 且保持 `flip_pitch=true`、`pitch=12`，总平移仍为 −15 mm。完成编辑后重新读取会话和特征，核对 `params.distance`、`params.pitch`、`params.flip_pitch` 和 `params.normal_to_path`。见[交接演示](p0-e07aq/index.html#E07AQ-10)。

**斜轴双圆和多视口验收**

> 请检查当前工程和写权限。在一张原生 XY 草图中，绘制从 (2,1) 指向 (12,11) 的构造线。在该线同侧画圆心 (8,−5)、半径 2 mm 的圆，以及圆心 (14,−11)、半径 2.5 mm 的圆。两圆一次绕该轴旋转 135°，每转正向平移 30 mm，截面垂直于路径。核对两个体域、轴编号和总平移，保留草图与旋转特征供人工接手，不另存或提交求解。

1. 读取[示例](p0-e07ar/oblique.json)，用 `cae_sketch_draw` 提交 profile。给 body 补充正式返回的 `sketch_id`，调用 `cae_part_revolve`。各次写入都补齐当前会话、工程、最新模型版本和新请求号。核对 `normal_to_path=true`、`axial_travel=11.25`。若有多条构造线，须显式给出 `axis_entity_id`。
2. 人工创建另一视口并开启联动。编辑特征，调整螺距，观察当前视口两条黄色轮廓的倾角和另一视口的原实体。取消后可继续联动。关闭联动，切换视口，再改为 −135°、螺距 48 mm，保持正向平移。提交后重新读取会话和特征，核对 `distance=-135`、`pitch=48`、`flip_pitch=false` 和 `normal_to_path=true`。按转角绝对值计算总平移为 +18 mm。
3. [双视口演示](p0-e07ar/index.html) 中的视口切换、取消和编辑由桌面巡览完成。本次未新增 MCP 视口命令。参见[逐点验算](p0-e07ar/verification.md)。
4. [三视口演示](p0-e07as/index.html) 使用相同输入。桌面创建三个不同观察方向的视口，开启联动后可同步平移、旋转和缩放。在管理器取消某个视口的勾选可单独操作。重新加入时保留其当前视角。AI 接手时用 `cae_session_get` 和 `cae_model_read` 核对当前模型、特征编号、角度和版本。桌面视口操作不会创建新特征。

**带孔非圆截面的旋转与重建**

> 请在空白测试工程中用原生 MCP 按 [四层轮廓示例](p0-e07at/nested.json) 画一个梯形框和孔中的独立矩形岛，岛内留偏心圆孔。先核对四个闭环，再绕正 Y 轴旋转半圈，螺距 36 mm，截面垂直于螺旋路径。回读草图、特征和两个体域，保留当前工程供人工编辑。禁止切换试件模板或提交求解。

用 `cae_sketch_draw` 提交 profile，将正式返回的 sketch_id 补入 body 再调 `cae_part_revolve`。桌面将螺距改为 54 并反转平移后，用 `cae_session_get` 和 `cae_model_read` 重新核对版本、编辑权、圆的实体编号及特征参数。用 `cae_sketch_edit` 传 `operations=[{"op":"replace","entity_id":14,"geometry":{"type":"circle","center":[19,0],"radius":1.4}}]` 和 `regenerate=true`，先预演后正式执行。编号 14 仅适用于本例的初始顺序。touch 和 cross 是负例，禁止当作正式尺寸。参见[分步实录](p0-e07at/index.html)与[几何复核](p0-e07at/verification.md)。

**从开放草图建立带螺距的壳**

> 在当前空白工程中，按[槽形截面样例](p0-e07au/shell.json)画三条相连线段和一条竖直构造线。绕构造线转 450°，每圈上升 16 mm，生成没有厚度的旋转壳。核对三个面组和两端开口，保留草图供人工修改。若客户端不支持 Shell，请停止并报告版本，不要改用试件模板。

在 `tools/list` 检查 `cae_part_revolve.inputSchema.properties.shape` 包含 Shell。同样是 54 项工具的旧版本可能没有该参数。先按本节流程核对权限，给 `cae_sketch_draw` 传 profile，再给 `cae_part_revolve` 传 body 和刚返回的 sketch_id。省略 shape 默认为实体，开放截面将失败。每次写入均补齐最新公共字段。核对 `axial_travel=20`，分别读取部件的 `region_dim=2`、`region_groups` 和特征的 `distance=450`。几何壳没有实体体积，分析厚度需另行指派。

用 `cae_sketch_edit` 传 `regenerate=true` 和 `operations=[{"op":"replace","entity_id":2,"geometry":{"type":"line","points":[[7,-2],[13,-2]]}}]` 可以将下翼缘延长 2 mm。先核对实际编号，用 dry_run 预演，检查 regeneration 中的 shell_area、三个面组和零个体域，再正式执行。仅支持独立的基本旋转壳，连接关系改变需重新检查面组。[实录](p0-e07au/index.html) · [验收步骤及限制](p0-e07au/verification.md)。

**AI 绘制后，桌面改尺寸，再交回 AI**

若客户端只看到 47 个工具，请先核对桌面和服务端版本。要在 hello 内继续编辑，请明确要求使用原生草图和特征。缺少工具时停止并说明缺少哪一项，避免自动换用独立试样模板。

1. [共享截面示例](p0-e07ak/handoff.json) 用两次 `cae_sketch_draw` 画路径和截面，`cae_sketch_edit` 的 `operations` 传入 dimensions。将同一个截面 ID 分别用于旋转和扫掠。
2. 在模型树双击 Rings 特征下的 Shared，修改尺寸。应用后先点完成退出尺寸工具，再点完成查看受影响的部件。取消重新生成保留当前草稿。基础旋转因截面跨轴而失败时，返回草图修正，两个原部件均保留。
3. 收到 `EDITOR_BUSY` 时暂停写入，让操作者完成或取消编辑。重新取会话、版本、权限和草图约束。确认下圆驱动半径编号后再用 `cae_sketch_edit` 提交 resume 所示操作和 `regenerate: true`。核对两个重建部件及各自的 `cell_volumes`。不要重发人工编辑前的旧请求。

[12 步接力实录](p0-e07ak/index.html) · [验收与体积公式](p0-e07ak/verification.md)

**为什么此前会要求 Gmsh**

`create_specimen_simulation` 按试样模板生成几何脚本，再调用外部 gmsh 程序完成网格划分。适合需要模板化试样和独立算例的情形。新绘制接口使用桌面 SketchDocument，拉伸复用桌面 OpenCASCADE 几何和内置 Gmsh 库生成实体及显示网格。此路径无需额外配置 gmsh.exe，仍需完整桌面安装包中的运行库。生成的显示网格不代表已经完成分析网格、载荷和求解设置。

### 新建空白工程与另存为

升级桌面应用和 MCP 服务后，重启客户端并刷新工具列表。若仍显示旧版 45、47 或 49 项，核对启动配置是否指向新的 gmp_mcp.exe。请先确认目标文件不存在。

**只创建一个新文件**　可直接复制给 AI。

```text
请用 cae_project_create 在 D:\workspace\cae\hello.gmp.yaml 新建空白工程。
不套用模板，不启动 Gmsh，不切换桌面，不覆盖文件。
请返回实际保存路径、project_uuid、model_name、model_revision、object_count 和 gui_synced。
```

对应的工具参数如下。

```json
{"project_path":"D:\\workspace\\cae\\hello.gmp.yaml"}
```

路径属于运行 MCP 服务的主机。父目录可以自动创建。成功时返回 Model-1、版本 0、对象数 0 和 gui_synced=false。此时 cae_session_get 仍指向原桌面会话。没有桌面也可以创建文件。

**将当前工程另存为**　桌面新建后尚未命名的空白工程也可保存。若当前已有内容，另存会保留这些内容。想得到空白文件请用上面的新建命令。先通过桌面桥读取 cae_session_get，确认窗口、工程、模型和 write_enabled=true，再调用 cae_project_save_as。把示例中的标识和 0 替换为刚读到的 session_id、project_uuid 和整数 model_revision。每次新操作使用新请求号。

```json
{
  "project_path": "D:\\workspace\\cae\\hello-copy.gmp.yaml",
  "session_id": "<当前会话>",
  "project_uuid": "<当前工程>",
  "expected_revision": 0,
  "request_id": "save-hello-001"
}
```

成功后桌面路径随之切换，工程标识保留。用 cae_session_get 确认路径和 dirty=false，结束时撤销编辑权限。仅保存当前快照，不触发网格生成或作业提交。

**新建并切换到空白工程**　调用 cae_project_create，按另存为示例填写五项参数并加上 "sync_gui": true。若出现 UNSAVED_CHANGES，请先保存当前改动。切换后工程和会话标识更新，写权限自动关闭。重新读取会话，按新标识调用 cae_model_read，确认 objects 为空。

两个工具都要求 .gmp.yaml 绝对路径。PROJECT_EXISTS 表示文件已存在，WORKSPACE_EXISTS 表示同名工作目录已存在，请换名。无桌面桥时另存为返回 GUI_REQUIRED。桌面写入被拒绝时先核对权限、会话和版本，不要自动丢弃未保存的修改。参见 [实录与复测](p0-e07ac/verification.md)。


<a id="material"></a>

### A　给已有模型新增材料和截面

先做只读检查，核实目标工程后再在“工具”菜单启用编辑。下面提示词只允许做一次预检。预检也需要写权限。

```text
接续只读检查。在已经核对的原生工程中，拟新增 Steel_Demo 材料和 Solid_Demo 实体截面。
弹性模量 210 GPa，泊松比 0.30。截面引用 Steel_Demo，不给任何区域指派。
重新获取会话。若工程或模型改变、legacy 为真、编辑器忙、无写权限或已有同名对象，停止并报告。
读取 writable_fields，以当前 model_revision 为 expected_revision，生成全新 request_id。
只调用一次 cae_model_apply，使用 dry_run=true 和下面两项 operations。
再读回确认对象数量和版本没变。列出变更计划、失效项及诊断，等待我确认。
```

把下面数组与提示词一起发送。它是 `operations` 的值。

```json
[
  {"op":"create","kind":"Materials","name":"Steel_Demo","alias":"steel","set":{"type":"ComputeIsotropicElasticityTensor","youngs_modulus":210000000000,"poissons_ratio":0.3}},
  {"op":"create","kind":"Sections","name":"Solid_Demo","alias":"section","set":{"type":"SolidSection","material":"Steel_Demo"}}
]
```

确认预检结果后发送第二段。

```text
允许提交刚才预检的两项操作一次。先确认工程、会话、模型、版本均与预检时一致。
如果有变化，停止并重新列出差异。使用新的 request_id 和 dry_run=false，整批提交。
读回两个对象的 object_id、模量、泊松比、截面引用和版本，列出 invalidated 与 diagnostics。
不要指派区域、删除对象或提交求解。提醒我在桌面保存并撤回写权限。
```

**核对**　材料参数为 210000000000 Pa 和 0.3，截面 `material` 为 `Steel_Demo`。创建截面后仍需单独指派。需要测试人工修改、同一请求重试与版本冲突时，见 [M1 交接测试提示词](M1-MCP与人工建模交接测试提示词.md)。

<a id="ct"></a>

### B　自然语言建立双销孔、尖缺口试样

[第 14 章视频与实际参数](p0-guide/index.html#mcp)从 29:59 开始。AI 将中文需求转换为模板和结构化参数。请使用空白测试窗口，先保存其他工作。首次可用 `sync_gui:false` 只生成文件。

```text
请在 [独立输出目录] 新建三维紧凑拉伸试样 CT-25。只做建模，禁止提交求解。
先用 list_specimen_templates 确认 ct_fracture 支持三维。确认目标目录没有同名工程。
宽度参数 W 为 50 mm，厚度 12 mm，裂纹长度 25 mm，两个销孔直径均为 12 mm。
全局网格 4 mm，裂尖局部尺寸 0.9 mm。使用米传参，生成工程、网格和输入文件。
本次允许同步到已保存的空白测试窗口。返回 project_path、mesh_path、input_path、
resolved_geometry、physical_groups、node_count、element_count 和 gui_synced。
若没有同步成功，保留已生成文件并报告原因，不要重复创建。
```

对应 `create_specimen_simulation` 的参数示例。按实际可写目录替换 `workspace_dir`，已有工程时换用新名称。

```json
{
  "case_name": "CT-25",
  "template_id": "ct_fracture",
  "dim": 3,
  "geometry": {"width_W": 0.05, "thickness_B": 0.012, "crack_length_a": 0.025, "pin_diameter": 0.012},
  "mesh_size": 0.004,
  "refined_mesh_size": 0.0009,
  "workspace_dir": "C:/GMP-Examples/CT",
  "sync_gui": true
}
```

```text
保留 CT-25，另建 CT-30。只把 crack_length_a 改为 0.030 m，其他尺寸和网格设定不变。
同样允许同步到测试窗口。对照两个独立工程的路径、裂纹长度比 a/W、节点数、单元数、
裂纹前缘和两个销孔物理组。确认当前工程为 CT-30。不要提交求解。
```

录像回执为 CT-25 的 a/W = 0.50、2329 节点、9678 单元，CT-30 为 0.60、2358 节点、9786 单元。不同网格版本可能产生不同计数。优先核对尺寸、两份独立工程、`crack_front`、`pin_top` 和 `pin_bottom`。本例未计算断裂参量。

<a id="heat"></a>

### C　从热膨胀模型到结果

[第 15 章](p0-guide/index.html#solve)从 31:11.50 开始。另建空白**结构化**工程，先保存，再开启原生模型编辑。不要沿用 A 或 B 的工程。

```text
在已保存的空工程 [路径] / [模型名] 建立混凝土自由热膨胀棱柱。仅允许建模、划网和生成输入。
每步重新获取会话及版本，核对目标与写权限，使用独立 request_id，遇错停止并列出诊断。
先用 cae_thermal_prism 创建 20 K 算例，读回部件、材料、温度和约束。
用 cae_mesh_generate 生成 TET4 网格，核对 manifest 和物理组。
依次调用 cae_input，action 分别是 validate、preview、generate。核对 mesh_sha256、
输入文件和 input_case。提醒我保存工程并关闭写权限。禁止启动本地和远程求解。
```

桌面接手后进入作业管理器，建立 Heat-20，核对运行程序、输入和网格，提交并监控，从该作业打开末帧位移与 `ux_right` 历史。录像用仓库内的[专用参考求解程序](../tests/r11_prism_solver.py)，需要 Python、NumPy、SciPy、meshio 和 netCDF4，不能假定 Windows 包自带该程序或 MOOSE。长度 1 m、线膨胀系数 0.00001/K、温升 20 K，右端理论伸长为 0.0002 m，即 0.200 mm。显示放大倍数不改变读数。

<a id="job"></a>

### D　新会话接手既有远端作业

```text
仅查询 [LIMS 服务根地址] 上已有的作业 [job_id]。
使用 get_job_status，显式传 lims_base_url 和 job_id，返回状态、日志尾部和可用结果。
若找不到该编号、权限不足或连接失败，请停止并报告原始错误。
禁止调用 submit_remote_job、run_local_moose_job，禁止重提、终止、下载或更改当前工程。
```

若另有下载授权，调用 `fetch_job_results` 并指定同一服务、编号、新的 `dest_dir` 和 `sync_gui:false`。先核对输出来源，再决定是否切换视图。服务地址应指向 LIMS Facade，不要把 C06 Agent 地址直接当作 Facade。

### E　只读复查多节点集中力

在桌面按 [E05D 试件步骤](p0-e05d/verification.md)完成编辑和重开后，可复制以下提示。此例只检验当前模型中保存的单步定义。

```text
只读检查 e05-node-set。先调用 cae_session_get 核对工程路径、活动模型和版本。
使用本次的 session_id、project_uuid 调用 cae_model_read，kind 传 Loads。
逐条返回对象名、params.node_set、node_targets 的节点编号、各自的 block 和 point，以及 components。
对集合中每个节点分别使用三个分量。按集合汇总合力，不把重叠节点上的不同载荷相互覆盖。
检查 JOINT 是否为 3 个节点、合力 (360, 0, −120) N，PAIRLOAD 是否为 2 个节点、合力 (0, 20, 0) N。
若缺少字段或模型不符，报告实际回执中的差异。禁止写入和提交作业。
```

### F　复算共享节点合力

使用 [E05E 试件](p0-e05e/verification.md)，在导入和修改后分别执行。

> 只读调用 cae_session_get 和 cae_model_read。核对当前模型为 e05-add，读取 Loads 的 node_set、node_targets、components 和 _cae_start。确认两条载荷属于 Push，均未被抑制，且本例没有额外的后续修改。按网格摘要和节点编号连接两组成员，检查重合节点的坐标和实体组一致。各方向分别相加，列出每个节点的合力和总力。若前提不成立，请报告差异，不写入也不提交求解。

两个共享节点各自的 CF1 初值应为 130 N，编辑后为 0。第三个节点保持 (120, 0, −30) N。不要把一组的分量平均分给各节点。

### G　核对重叠区的材料

在 [E07F 试件](p0-e07f/verification.md)中，抑制中间单元上的铜指派并保存重开，再发出以下请求。

> 只读调用 cae_session_get 和 cae_model_read。确认模型为 e07-overlap，读取 Mesh、Parts、Sections 和 Materials。将 inp_sets 解析为 JSON，分别列出 E:BEAM.BASE、E:BEAM.CAP 和 E:GMP_SHARED_1 的成员。按原顺序读取 section_assignments，用 section_id 关联截面，再关联材料。列出重叠区的已抑制项及最后一条有效指派，与两个材料的 block 比较。若任一对象或字段缺失，单列为待核。不修改工程，不提交作业。

预计原两组交集只有单元 2。重开后中间单元归 Steel，最右单元仍归 Copper。

### H　逐步复核集中力历史

使用 [E05F 五步试件](p0-e05f/verification.md)保存重开后执行。

> 用 cae_session_get 确认模型为 e05-history，只读调用 cae_model_read 读取 Steps 和 Loads，按分析步顺序建立对象 ID 与名称的对应表。对每个载荷从 _cae_start 起生效，将 _cae_updates 字符串解析为按步 ID 索引的 JSON。未指定更新的步沿用前一步状态。遇到 _active 为 false 后停止计入。对含 components 的修改，_cf_mask 的低三位依次表示 CF1、CF2 和 CF3，只有置位的方向覆盖前值。没有掩码时替换整个向量。按步列出载荷名称、节点集、每节点向量和总力。遇到缺失步 ID、节点信息或未知掩码请标记，不修改工程，不提交求解。

编辑后 JOINT 在 Push 为 (120, 0, −40)，Trim 和 Hold 为 (60, 0, −40)。Off 的总力应为零，Return 的两条新载荷合计 (0, 20, 135) N。核对求解输入仍需打开连续预览。

### I　核对按步位移和总时间曲线

完成 [E07G 三步位移](p0-e07g/verification.md)第 4 步后，可以将下面这段说明交给另一个会话。

> 先用 cae_session_get 确认 e07-displacement，再用 cae_model_read 只读查看 Steps、Functions 和 BC。按模型中的分析步顺序检查 TOP 的 disp_y 和 disp_z。将 _cae_updates 的 JSON 按分析步 ID 匹配。未修改时沿用前一步定义，空值表示移除旧字段。分别列出每步的 function、amplitude_scale 及幅值引用的 _cae_time。按步计时的 LoadY 在 Hold 保持末值，Release 在 Unload 从局部时间零开始。总时间曲线 Drift 跨步继续。给出 0、1、2、3 秒的两列位移。缺少证据时标为待核对，不修改模型、不提交求解。

应得到 U2 为 0、0.002、0.002、0，编辑后的 U3 为 0、−0.0005、−0.001、−0.002。数值由输入表线性插值，实算场值需另验。

### J　复查四步默认位移斜坡

完成 [E07I 四步位移](p0-e07i/verification.md)第 5 步后，向另一个会话发送下面的要求。

> 用 cae_session_get 确认当前模型是 e07-ramp。用 cae_model_read 只读查看 Steps、BC、Functions，检查四个分析步、九条边界和一条用户幅值。找到 TOP 的 disp_y、disp_z，按分析步 ID 解析 _cae_updates，保留传递项，空值清除旧字段。列出 displacement_ramp、value、function、amplitude_scale 和 Drift 的 _cae_time。斜坡从前一步的实际终值开始，总时间曲线在保持步继续计时。按 0、1、2、3、4 秒给出两个方向的目标位移和状态。缺少证据时标为待核对。不修改会话，不提交作业。

编辑后的 U2 应为 0、0.003、0.003、−0.001、0。U3 应为 0、−0.001、−0.002、0、0。最后一格仍有位移约束。这里只复核输入，实算结果需另验。

### K　核对同一节点集两个方向的集中力幅值

按 [E05H 集中力](p0-e05h/verification.md)完成编辑并重开工程。向另一个会话发送下面的指令。

> 用 cae_session_get 确认模型为 e05-amplitude，通过 cae_model_read 只读检查 Steps、Loads 和 Functions。核对 JOINT 两条载荷的 node_targets 是否是同三个节点。分别读取 components、function，按分析步 ID 解析 _cae_updates，空字段表示清除旧引用，_active 为 false 表示停用。按 _cae_time 区分步时间与总时间，插值计算 0、1、2、2.5、3、4 秒每个节点的 CF1 和 CF3，给出整个集合的合力。交界点取前一步终值，并另列 Reset 开始后的力。不修改模型、不提交作业，缺证据时说明缺哪一项。

应读到四个分析步、两条载荷、三条用户幅值。编辑后 Hold 结束时每个节点的 CF1 为 80 N，CF3 为 −20 N，集合合力为 (240, 0, −60) N。2.5 秒合力为 (60, 0, −75) N，Reset 开始后为 (0, 0, 30) N。以上是按输入计算的外力。

### L　核对静力步的集中力斜坡

按 [E05I 集中力斜坡](p0-e05i/verification.md)完成重开，向另一个会话发送以下指令。

> 用 cae_session_get 核对当前模型为 e05-force-ramp。用 cae_model_read 只读检查 Steps、Loads 和 Functions，核对四步、两条 JOINT 载荷、Drift 的总时间表和三个实际节点。按步 ID 解析 _cae_updates。force_ramp 为真时从上一步实际终值线性加载。_active 为假且 _cf_unload 为真时，在这一分析步内由前值线性降到零。给出 1、2、3、3.5、4 秒时两个方向的每节点力和合力，说明修改 Push 后 Reverse 的起点如何变化。只核对输入，不改模型，不提交作业。

编辑后 Reverse 的 CF1 从 160 N 开始，CF3 从 −20 N 开始。卸载到一半时单个节点为 (−15, 0, 25) N，JOINT 合力为 (−45, 0, 75) N，步末为零。

### M　反算实体力偶的合力和力矩

按 [E05J 力矩](p0-e05j/verification.md)完成重开。可把以下要求交给另一个会话。

> 用 cae_session_get 确认模型为 e05-moment，通过 cae_model_read 读取 Steps、Loads、Functions。核对 Twist 的类型、node_a、node_b、point、point_b 和 components。按分析步 ID 解析 _cae_updates，检查总时间曲线 Drift、Reverse 线性斜坡和 Off 卸载标记。列出 1、2、2.5、3、3.5、4 秒的目标力矩。令 r 为 point 减 point_b，检查 r 与力矩垂直。节点 A 的力为力矩与 r 的叉积除以 r 的长度平方，节点 B 的力相反。列出两端的力，独立反算合力和力矩。证据缺失时标记待核对。只读会话，不写入，不提交求解。

应得到 A 为节点 4，B 为节点 5。2.5 秒时 A 的力为 (−1, 0, −1) N，B 的力为 (1, 0, 1) N，合力为零，力矩为 (0.5, 0, −0.5) N·m。这里复算输入，实际反力须另验。

### N　复算同方向的两条幅值

按 [E05K 同方向多幅值](p0-e05k/verification.md)编辑并重开。向另一个会话发送以下指令。

> 用 cae_session_get 确认模型为 e05-add-curves，然后用 cae_model_read 只读检查 Steps、Loads 和 Functions。核对 TIPS 的两条载荷是否包含同样的两个节点和同一方向。列出各自的 components、function 和 _cae_time。分别计算 Short 的步末保持和 Drift 的总时间变化，在每个节点相加。读取 _cae_updates 的 Off 停用与卸载标记。给出 1、2、3、3.5、4 秒的每节点合力和两节点合力。只读回执，不修改工程，不提交求解。

修改后两个参考力分别为 +120 和 −100 N。1、2、3 秒时每节点合力依次为 95、70、45 N。3.5 秒时每节点合力为 22.5 N，集合合力为 45 N。4 秒时两条载荷均卸完。以上为输入值。

### O　核对视口直接选择的受力节点

按 [E05L 视口选区](p0-e05l/verification.md)或 [E05M 拖选](p0-e05m/verification.md)创建集中力并重开。向另一会话发送以下指令。

> 用 cae_session_get 确认当前模型为 e05-moment，使用 cae_model_read 只读查看 Loads 中的 TipPair。核对 node_selection 为 viewport，node_targets 中两个节点的编号、所属实体和位置，记录 node_mesh_sha256。核对 components 和创建步，计算每节点力和合力。不要创建命名集合、修改工程或提交作业。

预期节点 4、5 分别位于 (0, 0, 1) 和 (0, 0.5, 1)，各施加 (12, 0, −3) N，合力 (24, 0, −6) N。载荷没有 node_set 字段。若网格已变化，请在当前网格重新选择节点后再复核。

### P　核对同一屏幕位置下的两个受力节点

按 [E05N 重叠节点](p0-e05n/verification.md)创建集中力 TipPair，保存重开后向另一会话发送指令。

> 用 cae_session_get 检查模型 e05-depth，使用 cae_model_read 只读查看 TipPair 的 components 和 node_targets。列出每个编号、三维坐标和所属实体，确认没有选中底面节点 5，核对 Z 向合力。不要修改模型或提交作业。

应读到 14 (1,1,1) 和 23 (1,1,2)，各自受力 (0,0,−8) N，合力 (0,0,−16) N。顶视图中这两个节点投影重合，验收以编号和三维坐标为准。

### Q　复查第二次镜像后边界集的归属

按 [E03F 镜像几何集](p0-e03f/verification.md)保存重开，再向另一会话发送指令。

> 先用 cae_session_get 确认当前工程，再用 cae_model_read 只读查找 Selections 中的 MirrorRim。列出 instance_ids、regions_by_dim 下 2、1、0 各维的实例标识与局部引用，和两个装配实例逐一比对。指出是否有原件误入，缺少依据时列出待核对项。不要改模型或提交作业。

应仅引用副本，每维各一个成员。实例变换后集合继续使用同一局部引用。不要用临时 Gmsh 编号跨次匹配，也不要把局部引用读作全局坐标。网格节点位置另按实录及定向回执确认。

### R　区分三级装配中贴合面的两侧

按 [E03G 三级装配](p0-e03g/verification.md)操作，在移动副本前后，分别打开 Top 模型进行下面的只读检查。

> 用 cae_session_get 核对当前模型，再用 cae_model_read 读取 MirrorJoint 和顶层装配实例。按面、边和顶点分别列出 regions_by_dim 的实例标识、局部引用和 @component: 后的路径。检查三条路径是否完全一致，和上一次结果比对。只报告当前会话可以证实的内容，不修改模型或提交作业。

三个维度应指向同一顶层实例。每条路径依次包含中间模型中的实例 ID、镜像件 ID 和源部件 ID。副本移开后这些标识与局部引用保持不变。当前会话若未列出源模型对象，需切回源模型核对镜像件 ID。几何归属与节点坐标另查定向回执。

### S　确认顶层和源模型分别拥有的集合

按 [E03H 只读集合](p0-e03h/verification.md)分别在 Top、Middle 和源模型停留。每次切换后重新发送以下请求。

> 每次都重新调用 cae_session_get，使用返回的会话和项目标识调用 cae_model_read，读取 Assembly、Selections。列出本模型拥有的集合名、实例标识和成员维度，注明引用的模型。不要复制集合、编辑或提交作业。

本例中 Top 引用 Middle，本地选择集为空。Middle 拥有 Both，源模型拥有 MirrorRim。Top 树中的只读条目来自下层模型，不能据此重复创建同名对象。最终网格用验收手册中的完整物理组路径另行复核。

### T　检查两个贴合面的归属和主从关系

按 [E03I 实体表面](p0-e03i/verification.md)建立 MainFace 和 OtherFace。分别在源模型和顶层 Top 执行以下请求。

> 先调用 cae_session_get 获取当前会话和项目标识，再调用 cae_model_read 读取 Assembly、Selections、Interactions。对 InstanceSurface 列出名称、instance_ids、instance_regions、group_dim 和 surface_side。对 Joint 列出 primary 和 secondary 的完整路径。只读检查，不写模型，不提交作业。

源模型应显示两个不同实例各自的一张外表面，维度均为 2。切换到 Top 后需重新获取会话。Top 的 Joint 主面应为 Middle-1.Model-1-1.MainFace，从面应为 Middle-1.Model-1-1.OtherFace。下层表面在顶层只读继承。MCP 核对的是对象记录，两组节点是否分离另查网格。

### U　检查二阶实体的边中点载荷

分别打开 [E05O 二阶实体](p0-e05o/verification.md)的四面体与六面体项目，在每个项目中独立执行以下请求。

> 调用 cae_session_get 核对模型，使用当前会话和项目标识调用 cae_model_read，读取 Loads 下的 TipPair。列出 components、node_targets 中每个节点的编号、point 和 block。按节点数计算合力。不要修改或提交模型。

| 算例 | 第一个受力节点 | 第二个受力节点 | 合力（N） |
|---|---|---|---|
| e05-c3d10 | 14 (1, 1, 1) | 23 (1, 1, 2) | (0, 0, −16) |
| e05-c3d20 | 29 (1, 1, 1.5) | 30 (0.5, 1, 2) | (0, 0, −16) |

各节点的分量均为 (0, 0, −8) N。六面体的节点 14 是角点，不能替换边中点 29。MCP 读取的是已保存的选区，所有候选节点的内外位置由定向巡览另验。

### V　核对按固定间隔定义的载荷曲线

按 [E07J 等间隔幅值](p0-e07j/verification.md)操作，保存并重开，在其他会话中发送以下指令。

> 用 cae_session_get 取得本次会话与项目标识，调用 cae_model_read 只读查看 Functions、Steps 和 Loads。对每条曲线列出 _cae_time、_cae_interval、_cae_smooth、x 和 y。用首行时间加行号乘固定间隔复核 x，行号从零开始。区分传递和修改，推算 Hold 结束时 JOINT 的每节点 CF1 和 CF3。不要改动项目或提交作业。

| 名称 | 时间跨度 | 首时刻 / 间隔（s） | 幅值序列 |
|---|---|---|---|
| Rise | step | 0 / 0.25 | 0、0.5、1 |
| Drift | total | 0 / 1 | 0、0.25、0.5、0.75、1 |
| Release | step | 0 / 0.5 | 1、0.25、0 |
| Check | step | 0.5 / 0.125 | 0、1、−1 |

Rise 保存平滑系数 0.05，其他三条沿用默认值。Check 不参与载荷。Hold 步末应得到每节点 CF1 为 120 N，CF3 为 −20 N。静力输入只需要 PiecewiseLinear 的采样点，界面间隔与平滑字段保存在项目里。

### W　核对平滑阶跃的跨步传递

按 [E07K 平滑阶跃](p0-e07k/verification.md)操作并保存重开。向连接同一会话的 AI 发送以下指令。

> 用 cae_session_get 核对会话和项目，再用 cae_model_read 读取 Functions、Steps 和 Loads。列出 _cae_smooth_step 为真的各曲线及其 _cae_time、x 和 y。按相邻时间点间的五次多项式计算 JOINT 每个节点在 Push 中点、Hold 结束和 Unload 中点的 CF1 与 CF3。区分传递和重设，不修改项目或提交作业。

应有四条曲线。Rise 末点为 2 秒，Drift 按总时间从 0 到 4 秒，Release 在步内 0.5 秒时为 0.25，Check 未指派。表格的存储类型沿用 PiecewiseLinear，判断插值时须先检查平滑阶跃标记。三个时刻的 CF1 应分别为 12.421875、60 和 15 N，CF3 见每节点载荷核算表。

### X　核对周期、调制与指数衰减

按 [E07L 三类幅值](p0-e07l/verification.md)完成换绑并恢复 Wave，保存重开。在已连接同一项目的会话输入以下指令。

> 用 cae_session_get 确认项目，再通过 cae_model_read 只读查看 Functions、Steps 和 Loads。按 _cae_definition 识别类型，按 _cae_time 区分分析步时间和总时间。列出 Wave 前两阶系数和 Check 当前引用，计算 JOINT 每个节点在总时间 0.25、0.5、1.5、2.25 和 2.5 秒的 CF1 与 CF3。不要写入、运行外部命令或提交作业。

| _cae_definition | _cae_parameters 的字段顺序 |
|---|---|
| PERIODIC | 项数、圆频率、起始时间、初始幅值、逐阶 A 和 B |
| MODULATED | 初始幅值、幅值、起始时间、圆频率 1、圆频率 2 |
| DECAY | 初始幅值、幅值、起始时间、衰减时间 |

预期 Wave 两阶系数为 (0.5, 0.5) 和 (0, 0.125)。Check 已解除指派，Hold 中 CF1 保持 90 N。Fade 在总时间 2.25 秒达到 60 N。以复测表核对其他分量。模型内的 expression 是由数值参数派生的未缩放表达式，计算每节点力时还要乘载荷分量并考虑生效时间窗。

### Y　核对回折样条上的右侧相切

按 [E02J 回折样条](p0-e02j/verification.md)另存 Fold-G1 并从模型树重开。在同一工程的 AI 会话中使用下面的只读指令。

> 先用 cae_session_get 确认工程与会话，再用 cae_model_read 读取 Sketches，在 Fold-G1 的 data 中定位 tangent_spline。列出两端图元编号、固定约束数量、spline_t1 的整数段号与小数部分。按对应三次贝塞尔段的四个控制点计算切点坐标，检查切点是否落在线段内且切向平行。不要改动模型。

应有五个固定点。右侧切点属于从零计数的第 3 段，参数约 3.17992873，坐标约 (44.8373, 33.7619) mm。点击坐标只在选择时使用，保存的是求解后的曲线参数。

### Z　核对批量自动约束

按 [E02K 大批量草图自动约束](p0-e02k/verification.md)另存 Grid-120 并重开。在连接该工程的 AI 会话中执行以下只读检查。

> 用 cae_session_get 确认工程，调用 cae_model_read 读取 Sketches。找到唯一的 Grid-120，解析 data，按图元和约束类型分别统计。逐对核对相切对象是否为线段和圆，计算圆心到有限线段的距离与半径之差。只列汇总、最大绝对误差和异常编号，不改动模型。

应有 120 条线段、120 个圆，平行与等半径各 119 条，线圆相切 120 条。最大绝对误差小于 0.0000001 mm。如果数据不全，请报告缺失对象或字段。

### AA　核对金属塑性分组和截面

按 [E07M 金属塑性](p0-e07m/verification.md)导入试件，修改最后一行并重开，向已连接的 AI 会话输入以下指令。

> 先用 cae_session_get 确认工程和会话，通过 cae_model_read 只读查看 Materials 和 Sections。找 Steel，列出模量、密度、作用域及引用它的截面。解析 cae_behavior.data，按应变率和温度分组，检查每组塑性应变是否从零开始并严格递增，给出各组末行屈服应力。不要写入或提交作业。

应有 LEFT.BODY 与 RIGHT.BODY 两个体域。cae_behavior.kind 为 2，plastic_rate 与 plastic_temperature 均开启，列顺序为屈服应力、塑性应变、应变率、温度。若存在 plastic_fields，其数值为后续场变量列数。表中共 8 行，最后一行为 310000000, 0.02, 10, 200。密度约 7850 kg/m³。材料已读回并不表示当前 MOOSE 接口能计算此行为。

### AB　核对组合硬化与循环硬化子选项

按 [E07N 组合硬化](p0-e07n/verification.md)编辑 Steel，保存重开后向已连接的 AI 会话输入以下指令。

> 用 cae_session_get 确认工程与会话，只读调用 cae_model_read 查看 Materials 和 Sections。找到 Steel，检查两个体域，列出 cae_behavior 主表及 cyclic_hardening 子表。按温度配对，输出 C1、γ1、C2、γ2、Q∞ 和 b。只把应力量从 Pa 换为 MPa。不要保存修改、启动计算或提交作业。

主表的 plastic_hardening 应为 COMBINED，plastic_data_type 为 PARAMETERS，plastic_backstresses 为 2。主表 data 顺序为初始应力、C1、γ1、C2、γ2、温度。子表 cyclic_hardening.data 顺序为等效应力、Q∞、b、温度。20 度行的 C1 为 16000 MPa，γ1 为 120，Q∞ 为 −30 MPa，b 为 8。若只确认子选项再取消材料，C1 和 Q∞ 应保持 15000 与 −25 MPa。

### AC　核对 Johnson-Cook 硬化与应变率

完成 [E07O 硬化与应变率](p0-e07o/verification.md)的编辑并保存重开后，向已连接的 AI 会话发送以下指令。

> 先用 cae_session_get 确认会话与工程。只读调用 cae_model_read，查看 Materials 和 Sections，找出 Steel 的两个体域及硬化模型。按顺序列出 A、B、n、m、熔化温度、转变温度，再列出 C 和参考应变率。仅将 A、B 换算为 MPa。若没有应变率子选项就写未定义。不要改动工程或提交作业。

检查 LEFT.BODY 与 RIGHT.BODY 的材料。cae_behavior 中 plastic_hardening 应为 JOHNSON COOK，data 应为 `350000000, 520000000, 0.3, 1.1, 1500, 20`，plastic_johnson_rate 应为 `0.03, 2`。若未保存修改，原 B 为 500 MPa，速率参数为 0.025 和 1。MCP 回读只验证模型参数，求解映射待实现。

### AD　区分幂律、屈服比与分速率曲线

按 [E07P 幂律和屈服比](p0-e07p/verification.md)导入 Steel。导入后和保存重开后分别在已连接的 AI 会话中运行下列指令。

> 用 cae_session_get 核对会话和工程。只读调用 cae_model_read 查询 Materials 和 Sections。检查 Steel 的两个实体截面，列出塑性主表与应变率子选项，说明每行各列含义。只将主表的应力从 Pa 换为 MPa。对比导入值与编辑后值，标明缺失信息，不改工程、不提交计算。

LEFT.BODY 与 RIGHT.BODY 都使用 Steel。cae_behavior.data 两行对应 250 MPa 与 280 MPa。rate_dependent.type 导入时为 POWER LAW，重开后为 YIELD RATIO。temperature 应为 true，fields 应为 1。重开后的 rate_dependent.data 两行为 `1, 0, 20, 1` 与 `1.25, 10, 20, 1`。依次表示屈服比、等效塑性应变率、温度和场变量 1。此时不应同时启用 plastic_rate 或 plastic_johnson_rate。前者表示主表中直接按速率分组，后者保留原 Johnson-Cook 速率字段。分速率循环硬化表则查看 cyclic_hardening.plastic_rate 和该子表的第三列。

### AE　核对关键字修改前后的材料参数

按 [E07Q 关键字编辑](p0-e07q/verification.md)保存并重开后，在已连接的 AI 会话中输入以下指令。

> 先用 cae_session_get 核对工程和会话。只读调用 cae_model_read 查看 Materials 和 Sections。找到 Steel，按背应力编号列出 C、γ、ξ、R̄、m，另列初始屈服应力、温度、Chaboche 参数和两个实体截面的指派。对照 keyword_base 说明哪些参数发生改变，只把应力量从 Pa 换为 MPa。不要写入、保存或提交作业。

检查 cae_behavior 中的 plastic_static_recovery 为 true，plastic_backstresses 为 2。data 依次存初始屈服应力、两组各五个参数和温度。第一组 R̄ 从 90 改为 95 MPa，第二组仍为 60 MPa。rate_dependent.type 为 CHABOCHE，data 为 `1, 120000000, 5, 300`，其中 K 为 120 MPa。keyword_base 用于放弃编辑，只代表恢复基线。两条实体截面应仍对应 LEFT.BODY 和 RIGHT.BODY。

### AF　核对跨页材料修改与冲突处理

按 [E07R 缓冲区与冲突处理](p0-e07r/verification.md)操作，在冲突保存重开和解决后各执行一次。

> 先用 cae_session_get 核对工程和会话。只读调用 cae_model_read 查看 Materials 和 Sections。找到 Steel，检查 cae_behavior.keyword_conflicts 是否有待处理版本。分别列出速率 0、12、24 在零塑性应变处的应力及其来源，以 MPa 显示。核对 LEFT.BODY、RIGHT.BODY 的材料指派。不要写入、保存或提交作业。

存在冲突时，data 只包含模型生成值。检查 keyword_conflicts 中速率 24 的两个版本分别为 278 和 276 MPa，等用户选定后再报告最终值。按实录解决后，keyword_conflicts 应消失，25 条曲线共 50 行。data 第 1、25、49 行的应力从 Pa 换算后依次为 252、265、276 MPa。keyword_base 中恢复基线为 250、265、278 MPa。两条实体截面均应使用 Steel。

### AG　核对多场变量和数据续行

完成 [E07S 多场变量录入](p0-e07s/verification.md)后，保存并重开。向已连接的 AI 会话发送以下指令。

> 请先用 cae_session_get 确认是 e07-fields 模型，再用 cae_model_read 只读查看 Materials 和 Sections。对 Steel，分别列出塑性和幂律的行数、场变量个数、温度、最后两个场变量及原始应力单位。确认 LEFT.BODY 和 RIGHT.BODY 的材料指派，逐行说明与预览关键字的对应关系。不要修改工程或提交作业。

核对 cae_behavior.plastic_fields 为 15，data 每行 17 项，应力分别为 250000000 和 280000000 Pa，最后两项均为 14、15。温度未启用，INP 的空占位不计入 MCP 数据项。rate_dependent.fields 为 14，temperature 为 true，data 每行也有 17 项。两行温度为 20、200，末两项分别为 23、24 和 23、25。两实例均使用 Steel。与[预览](p0-e07s/fields-preview.inp)比对时，每三行拼成一个数据点。

### AH　检查绘图前后的材料值

按 [E07T 材料表绘图](p0-e07t/verification.md)执行。在创建 XY 数据前、修改副本后和重开工程后分别执行以下只读检查。

> 用 cae_session_get 核对当前模型和会话。用 cae_model_read 读取 Materials 和 Sections，找到 Steel，按原始行序列出塑性应变和屈服应力，分别显示 Pa 和 MPa。指出 LEFT.BODY 与 RIGHT.BODY 所用的材料。不要修改、保存或提交工程。

应读取一个 Steel。cae_behavior.data 的第 2 列依次为 0、0.01、0.02、0.04、0.06、0.08，第 1 列换算成 MPa 为 250、290、310、325、335、340。两实例均应使用 Steel。XY 数据是界面会话对象，cae_model_read 仅用于检查原模型。核对副本请查看管理器和[叠图点对](p0-e07t/xy-pairs.csv)，Steel-B 的每个值比 Steel-A 低 30 MPa。

### AI　双视口与原始材料

按 [E07U 双视口绘图](p0-e07u/verification.md)导入试件。分别在创建曲线前和删除视口后向 AI 发出同一请求。

> 只读检查当前模型。调用 cae_session_get 记录模型和修订号，再用 cae_model_read 核对 Materials 中 Steel 的六组数据及指派。比较两次输出，列明是否出现了名为 Steel-A、Steel-B 或 Steel-C 的材料。不要开启写权限或提交作业。

两次应有相同的模型、修订号和 AH 节列出的原始数据，只有一份 Steel。XY 曲线属于图形会话，视口编号、曲线组合和显示状态请与[巡览记录](p0-e07u/xy-views.csv)比对，不能从材料接口推断。

### AJ　坐标范围与材料末点

按 [E07V 坐标轴](p0-e07v/verification.md)把左侧最大应变设为 0.06，右侧恢复自动计算。向 AI 发出以下请求。

> 先读 cae_session_get，再用 cae_model_read 读取 Materials，按源数据顺序列出 Steel 中的六组塑性应变和屈服应力。分别给出应变 0.06、0.08 两行的应力及单位。只读，不写入模型或提交作业。

0.06 对应 335000000 Pa，0.08 对应 340000000 Pa。左侧只显示前五个点，右侧应显示六个点。视口标题与数字格式请对照[标签清单](p0-e07v/xy-axes.csv)。材料接口只能证明原表保持完整。

### AK　核对图例极值和原始材料

按 [E07W 图例](p0-e07w/verification.md)完成叠图，切换视口后只读比较。

> 调用 cae_session_get 和 cae_model_read 读取当前材料。请按塑性应变和应力配对，报告 Steel 的最小、最大屈服应力与对应应变。另算每行减去 30 MPa 后的两个极值，并说明这组计算值是否已经写入原材料。不要开启写权限或提交作业。

原曲线在应变 0 和 0.08 处分别为 250 和 340 MPa。仅计算得到的对照值为 220 和 310 MPa。与[图例](p0-e07w/xy-legend.txt)中的 Pa 值换算核对。只读模型接口用于核对源表，实际显示位置和可见性请在图面逐侧查验。

### AL　核对曲线改名后的源表与指派

按 [E07X 曲线](p0-e07x/verification.md)完成配色和改名，保持当前模型打开。

> 请用 cae_session_get 和 cae_model_read 只读核对 Steel 的硬化表行数、首尾屈服应力和两个指派区域。假如按输入行顺序从第一点起每隔两个点显示一个符号，请列出对应的应变。不要修改材料或提交作业。

应有 6 行，首尾为 250 和 340 MPa，区域为 LEFT.BODY 和 RIGHT.BODY。第 1、3、5 点的应变为 0、0.02 和 0.06。符号位置由源表推算，界面上还需对照[两视口记录](p0-e07x/xy-curves.csv)检查左右图例和标记数，模型只读回执不能证明图形显示正确。

### AM　核对壳面选侧与双侧定义

按 [E03J 壳面](p0-e03j/verification.md)创建 Skin 与 DoubleSkin，保存重开后，在源模型中发出以下请求。

> 通过 cae_session_get 获取当前会话和项目标识。用 cae_model_read 只读查询 Selections，找到 Skin 和 DoubleSkin。逐个 instance_ids 比对 instance_regions 和 surface_sides，以面引用为键报告方向，标出缺失项。不要按数组下标配对，不要修改模型或提交作业。

两者均为 InstanceSurface，surface_side 为 Oriented。Skin 的顶面为 Front，右侧面为 Back，DoubleSkin 的两个方向均为 Both。另在内部面模型核对 Interface，第一次选紫色保存为 Back，重编选棕色保持 Back，再选紫色变为 Front。Top 中的下层定义通过实例引用，返回源模型后重新获取会话再核对。网格面组只能核对成员，无法单凭节点推出选侧。

### AN　核对镜像圆柱壳与原件的选侧

按 [E03K 镜像](p0-e03k/verification.md)中的步骤分别打开源模型和顶层反选后的副本。每次切换后重新读取会话。

> 请只读调用 cae_session_get 和 cae_model_read，读取 Assembly 与 Selections。先通过 mirror_x 找到镜像实例，再按实例 ID 和面引用分别核对 Pair 中三项 surface_sides。切换到 Top 后核对 LocalPair，按包含 @component: 的完整路径列出方向。请不要把两个实例中的同一份源面引用合并，不修改模型或提交作业。

源模型的原件侧壁和顶面都是 Front，镜像件侧壁是 Back。顶层 LocalPair 反选后，原件的两张面均为 Back，镜像件侧壁为 Front。继承表面的定义保留在源模型。两组是否使用同一批单元请运行复测手册中的网格脚本核对。

### AO　核对同一表面中的壳面和实体外表面

按 [E03L 共选](p0-e03l/verification.md)分别停在选择双侧后、改成紫色后和重开取消后。每次重开先获取当前会话。

> 只读调用 cae_session_get 和 cae_model_read，读取 Assembly 与 Selections。找出 Mixed，将 instance_regions 中的实例 ID 对应到实例名，逐项列出面引用、是否有 @shell: 标记，以及 surface_sides 中同一实例、同一面的值。检查实体顶面没有选侧字段、壳面有且只有一条方向记录。不要修改模型，也不要提交作业。

预期第一次为 Both，后两次为 Back。实体顶面方向固定，仍计入两个选中面。切换 Top 后重新查询 Assembly，确认引用源模型。继承表面的几何成员请用复测页的网格脚本检查，方向以源模型中的 Mixed 为准。

### AP　核对壳面与内部面各自保存的方向

按 [E03M 穿透轮选](p0-e03m/verification.md)操作，在翻转切面并保存后执行一次。重开反选两面、再次保存重开后，在源模型内再执行一次。

> 只读调用 cae_session_get 和 cae_model_read，读取 Assembly 与 Selections 中的 Mixed。按实例 ID 和完整面引用连接 instance_regions 和 surface_sides。将带 @shell: 的壳面和带 @inner: 的切面分别列出，确认各有且只有一个方向，且都未使用 Both。不要修改模型或提交作业。

第一次壳面为 Front，内部面为 Back，第二次应依次为 Back 和 Front。这些值以源面方向为基准。切换 Top 后重新获取会话并确认 Assembly 引用源模型。上下两层是否共用节点，另用复测手册中的网格脚本验证。

### AQ　核对压力分布、总力和初始面积

在 [E05P 总力](p0-e05p/verification.md)操作中，分别在换面、重开和确认均布后运行以下只读核对。

> 先调用 cae_session_get 获取会话与项目标识，再用 cae_model_read 读取 Loads，找到 Press。列出 type、boundary、pressure_total_force、pressure_mesh_sha256 和 factor。只有总力模式才应有后两个 pressure_ 字段。请把总力除以相应的未变形面积，和 factor 进行数值比较。不要写入对象或提交求解。

以示例杆件为准，right 的面积为 0.0025，ysym 的面积为 0.05。同样的总力 10 对应 4000 和 200。保存重开时 ysym 的总力为 −15，系数为 −300。确认均布 75 后，只保留系数 75 和边界等普通压力字段。源数据采用一致单位，其他网格不可沿用这两项面积。

本例在界面“逐步输入预览”中核对生成的压力片段。通用模型读取不授予写权限，cae_input 的热膨胀棱柱适用范围未变。

### AR　视口重排前后的源数据

复现 [E07Y 视口操作](p0-e07y/verification.md)。导入材料后和关闭视口 2 后分别执行以下只读核对。

> 用 cae_session_get 取得当前会话和项目，再用 cae_model_read 读 Materials。记录模型版本、Steel 的 block 和 cae_behavior。比较操作前后六行应力和塑性应变、材料数与区域引用。不要写模型或提交作业。

示例中原材料仍只有一份，指派为 LEFT.BODY RIGHT.BODY。两条会话曲线共用一份源数据。视口位置、遮挡和当前编号请对照[坐标记录](p0-e07y/window-positions.csv)和实录，模型接口不返回这些界面状态。

### AS　多视口共享曲线与材料数据

按 [E07Z 四视口](p0-e07z/verification.md)准备算例，导入后和删除视口 2、删除 Steel-A 后分别核对一次。

> 请调用 cae_session_get，再按当前会话和工程标识调用 cae_model_read，读取 Materials。输出 Steel 的材料条数、block、cae_behavior 中的六行塑性数据和模型版本。检查跨视口编辑是否误改材料，不要执行写操作或提交作业。

预期两次均只有一份 Steel，作用范围为 LEFT.BODY RIGHT.BODY，版本相同。首末屈服应力为 250000000 和 340000000 Pa。视口 3 显示的 Steel-C 是从副本改名的曲线。曲线和窗口不会成为新的材料对象。重开后应重新读取会话标识。窗口编号和内容以[界面记录](p0-e07z/multi.csv)核对。

### AT　跨模型同名作业

按 [E06D 跨模型场结果联动](p0-e06d/verification.md)打开归档工程。在 Thermal 和 Mechanical 各激活一次视口，分别执行下列请求。

> 用 cae_session_get 获取当前 session_id 和 project_uuid，调用 cae_model_read，指定 kind 为 Jobs，列出作业名、job_id 和结果文件名。只读取，不提交新作业。切换模型后先尝试使用上一组标识读取，记录返回码，再取当前标识重读。

Thermal 中只有 Run。Mechanical 中有 Run 与 Push，两个 Run 的 job_id 不同。跨模型用旧会话读取应得到 SESSION_MISMATCH。对照[视口记录](p0-e06d/linked.csv)中的模型、作业名与编号，区分重名作业。同一模型中选择不同视口无需假定会话已失效。

### AU　多视口动画与活动模型

按 [E06E 播放](p0-e06e/verification.md)准备三幅场结果，先后在打开结果及结束动画后核对活动模型。

> 用 cae_session_get 获取会话和工程标识，调用 cae_model_read 并按 Jobs 筛选，只返回作业名、job_id、状态和版本。核对两次结果，不提交计算，不启用写权限。

两次均为 Thermal 模型的一份 Run，编号 job_20261227_091143_ng3w2k。另两幅图来自 Mechanical，显示它们不会将作业复制到 Thermal。MCP 用来复核模型和会话，播放游标与时间另见[逐帧记录](p0-e06e/movie.csv)。

### AV　活动帧播放和定位

按 [E06F 筛选](p0-e06f/verification.md)前四步准备 Thermal / Run，保持当前结果打开并连接 Live Bridge。可把下面这段发给其他会话。

> 用 control_gui_viewport 在当前窗口播放 disp 的活动帧，play_animation 为 true，step_delay_ms 为 500。然后分别指定 time_step 为 3 和 6。给出播放次数、文件总帧数、活动帧数和每次实际到达的帧号。不要修改模型、提交作业或写入文件。

预期 animated_steps 为 4，按 0、2、4、6 播放。后两次调用中，viewport.time_step_count 为 7，active_frame_count 为 4，current_time_step 依次为 4 和 6。time_step 使用从 0 起算的原始帧号。请求已停用帧会顺延到下一个活动帧，没有后续帧时停在最后一个活动帧。筛选由 UI 设置，MCP 复用该选择。[测试记录](p0-e06f/checks.txt)包括临时认证桥的调用和独立 stdio 只读自测。

### AW　区分比例动画和真实求解帧

按 [E06G 双视口](p0-e06g/verification.md)设置当前结果。在只激活 F2 的阶段，播放器的 7 个位置都来自 F2。切换回时间历程后，按末帧，再把下面这段发给其他会话。

> 通过 cae_session_get 和 cae_model_read 读取活动模型的 Jobs。核对 Thermal / Run 及其编号，保留原始帧号和模型版本。不要提交求解、修改模型或把动画画面的缩放值用作物理结果。

Run 的编号为 job_20261227_091143_ng3w2k。GUI 桥 get_state 的 current_time_step 对应原始帧号，最后为 6。control_gui_viewport 的 play_animation 逐个访问活动的求解帧。比例动画由 GUI 启动。对照[测试记录](p0-e06g/checks.txt)查看本地状态与独立 stdio 回执。

### AX　核对时变曲线、播放时间和当前场帧

按 [E06H 时变 XY](p0-e06h/verification.md)激活场图，在时间历程的 2.75 秒暂停。可以向另一会话提出以下请求。

> 用 cae_session_get 和 cae_model_read 只读核对 Thermal 模型的 Run 作业、作业编号及模型版本。若能访问 GUI 桥，再读 get_state 并报告场帧号和总帧数。不要改帧、写入或重新求解。

归档编号为 job_20261227_091143_ng3w2k。GUI 桥的 current_time_step 应为 3，time_step_count 应为 7。接口给出当前场图帧，不能据此推断另一视口的两条曲线都在 3 秒取样。曲线另查[历史输出](p0-e05b/history.csv)和[分段录像](p0-e06h/index.html#E06H-09)。[自测回执](p0-e06h/checks.txt)覆盖模型只读访问、GUI 帧号和独立 stdio 握手。

### AY　区分组合曲线和原始作业应力

按 [E06I 组合曲线](p0-e06i/verification.md)激活左侧 Thermal / Run 的第 5 帧。将原始历史输出和组合曲线读数提供给下一会话。

> 用 cae_session_get 和 cae_model_read 只读核对 Thermal / Run 作业编号和版本。若可用，查 GUI 桥 get_state 的原始帧号。用附带的 history.csv 与 combine.csv 比较第 5 秒的原始平均应力和隔帧线性插值，保留单位并说明来源。不要重新求解。

应读到 job_20261227_091143_ng3w2k、F5、总帧数 7。原始 sxx_mean 约 −2.58×10⁻⁹ Pa。隔帧曲线用第 4、6 秒的均值，约 −1.5×10⁶ Pa。GUI 桥只核验场图帧号，组合曲线为会话数据。参见[原始文件](p0-e05b/history.csv)、[曲线读数](p0-e06i/combine.csv)和[自测回执](p0-e06i/checks.txt)。

### AZ　复核位移平滑与原始峰值

按 [E06J 曲线处理](p0-e06j/verification.md)切回 Thermal / Run 的原始场图。向下一会话提供[原始历史](p0-e05b/history.csv)和[导出的曲线](p0-e06j/process.csv)。

> 只读调用 cae_session_get 和 cae_model_read 核对作业编号和版本，若已连接 GUI 桥则用 get_state 核对总帧数。从两个 CSV 提取第 2 秒 U、Avg、EMA 的值，说明选取的窗口和系数，不提交计算。

应读到 job_20261227_091143_ng3w2k，场图 7 帧。原始位移 0.0004 米，每侧一点移动平均约 0.00023333 米，系数 0.75 的指数平滑为 0.0003375 米。后两项由本地 XY 会话运算产生，MCP 作业读取不直接返回这些坐标。参见[回执](p0-e06j/checks.txt)。

### BA　复核滤波会话与抗混叠读数

按 [E06K 滤波实录](p0-e06k/index.html)切回 Thermal / Run，提供[归档历史](p0-e05b/history.csv)和[滤波采样表](p0-e06k/filter.csv)。

> 请只读调用 cae_session_get 和 cae_model_read，确认原始作业及模型版本。用 GUI 桥 get_state 核对场图总帧数。核对 U 是否来自归档，然后从采样表比较 Mix、BW、Thin 的点数和第 2.5 秒读数。解释高频信号为什么会混叠，不重新提交作业。

预期作业 job_20261227_091143_ng3w2k，场图 7 帧。U 为原始位移。Mix、BW、Thin 为 GUI 合成与处理结果，分别为 193、193、49 点，第 2.5 秒依次约为 0.6、0.999984 和 0.999975。只读 MCP 检查原作业身份与会话，曲线从本次导出的表格取得。见[自测回执](p0-e06k/checks.txt)。

### BB　只读核对复数历史数据和投影结果

打开 [E06L 复数历史输出](p0-e06l/index.html)同目录的 [sweep.gmp.yaml](p0-e06l/sweep.gmp.yaml)，保留[原始输入](p0-e06l/sweep.csv)和[投影表](p0-e06l/numeric.csv)。

> 用 cae_session_get 和 cae_model_read 只读确认 FrequencySweep / Response 及版本。读取配对列 U1.real 和 U1.imag，在 20 Hz 计算幅值、相位及 −90° 投影，逐项对照 numeric.csv。区分 Hz 和时间。不要提交计算。

应读到示例编号 example_frequency_sweep。这是本地合成作业，未连接远端求解器。幅值 5 mm，相位约 53.13°，−90° 为 4 mm。MCP 只读自测核对作业与版本，数值来自文件，未通过会话接口导出曲线。见[回执](p0-e06l/checks.txt)。

### BC　核对谐波动画前后的作业与版本

打开 [E06M 谐波样例](p0-e06m/harmonic.gmp.yaml)，同目录保留[合成场](p0-e06m/harmonic.e)。按[分章录像](p0-e06m/index.html)操作。

> 在动画开始前与完成后各用一次 cae_session_get 和 cae_model_read，只读对照 HarmonicBeam / Response、作业编号和模型版本。用随包的 tests/verify_harmonic.py 独立复算 harmonic.csv 中的节点量、变形和单元场极值。不要提交求解。

应见一个作业 example_harmonic，版本不变。[显示值](p0-e06m/harmonic.csv)由 GUI 巡览从渲染管线采集，MCP 只读工具负责回读作业。见[回执](p0-e06m/checks.txt)。

### BD　区分同频模态、扫频与 Riks 帧

打开 [E06N 混合步工程](p0-e06n/domains.gmp.yaml)，保留[场文件](p0-e06n/domains.e)。按[实录](p0-e06n/index.html)筛选到 20 Hz 后执行以下操作。

> 用 control_gui_viewport 选 S，令 play_animation 为 true，step_delay_ms 为 640。然后分别用 time_step 2、3、4 请求原始帧。请比较 viewport.current_time_step 和 viewport.frame_details，区分 20 Hz 的两个模态和扫频帧。不要提交计算。

预期 animated_steps 为 3，定位结果依次是 2、3、5。frame_details 的 step 为 Modes、Modes、Sweep，domain 为 modal、modal、frequency，frequency_hz 均为 20，只有前两项带 mode。local_frame 为步内帧号。基态用 base_state 标记。单独选择 Riks 并把周期设为 1.6 后，请求帧 8，应读到 arc_length 为 0.5、load_factor 为 0.7。没有步元数据时，frame_details 为空对象，旧会话仍可按原始帧号读取。[回执](p0-e06n/checks.txt)与[八组数值](p0-e06n/domains.csv)可供复核。

### BE　E06O 只读打开输出数据库

连接 GUI 前先按[实机说明](p0-e06o/verification.md)配置本机 Abaqus Python 3。将下例路径和变量名替换为自己文件中的实际值。

> 调用 control_gui_viewport，令 odb_file 为 D:/CAE/two-steps.odb，array 为 TEMP，time_step 为 3。请报告 odb.read_only、viewport.current_time_step、viewport.frame_details 的步名和时间。若启动器缺失或读取失败，请保留当前工程并报告原始错误。不要提交作业。

重复打开未变更的文件会复用会话中的活动帧选择，已停用帧会顺延。[模拟接口实录](p0-e06o/index.html)中第 3 帧顺延到第 4 帧，新副本则定位到第 3 帧。[回执](p0-e06o/checks.txt)仅证明模拟接口下的本机操作。真实 ODB、许可及 Windows 启动器须另验。

以下为 `control_gui_viewport` 的工具参数。在客户端已接通同一桌面窗口、用户同意切换视口且文件已存在时使用。先核对绝对路径及变量，打开 ODB 会改变当前显示内容。

```json
{
  "odb_file": "D:/CAE/two-steps.odb",
  "array": "TEMP",
  "time_step": 3,
  "play_animation": false
}
```

- `time_step` 是从 0 开始的原始帧号。目标帧停用时顺延，无后续活动帧时取最后一个活动帧。用返回的实际帧号和 `frame_details` 核对步名、步内时间或频率。
- `play_animation: true` 按活动帧顺序播放。仅定位单帧时保持关闭。不要用播放顺序代替求解帧号。
- E06P～E06AY 的显示组、材料方向、壳截面点、铺层和探查操作在桌面验收。当前 `tools/list` 中没有独立的节点探查、切换铺层或设置平均阈值工具。需要核对数值时，先由桌面导出 `.rpt`，把报告附给新会话。若只收到截图，应明确读数精度及不可见的数据。

### BF　让另一个 AI 核对已导出的节点报告

> 请依据本次附带的节点探查报告，按步、帧、部件实例和节点号分组。将共享单元和实际参与计算的贡献单元分开列出。对比原始坐标、变形后坐标及其差值。把「—」标为缺值，保留未平均的多行结果。若未提供区域、阈值或单位，写“未提供”，不要推定。不要修改工程或运行求解。

可用[示例报告](p0-e06ay/nodes.rpt)练习。Load 步第 1 帧的 West-1 和 East-1 都有节点 119，TEMP 分别为 297 和 304。西侧未平均的 PRESS 为 10.25 和 10.75，合并为 10.5。仅计显示单元 41 时为 10.75。详见[样件条件](p0-e06ay/verification.md)。这些数值仅用于该模拟样件。

<a id="handoff"></a>

## 4　写入、保存和跨会话交接

| 场景 | 执行规则 |
|---|---|
| 身份与版本 | 每轮先取 `cae_session_get`。读对象传本次 `session_id`、`project_uuid`，必要时用 `kind` 或 `object_id` 过滤。原生写入另带整数 `expected_revision` 和非空 `request_id`（最多 128 字符）。人工修改、重开或切换模型后重新读取。 |
| 预检和提交 | `cae_sketch_draw`、`cae_sketch_edit`、`cae_part_machine`、`cae_model_apply` 支持 `dry_run`。下述批量规则适用于 `cae_model_apply`。每批 1～64 项，先显式传 true，再用新请求号传 false。检查 `ok`、`changed`、`invalidated`、`aliases` 和读回对象。其他原生工具不要附加 `dry_run`。 |
| 修改与命名 | `create` 传 kind、name、set，可加 alias。已有对象用稳定 object_id 执行 `update` 加 set、`rename` 加 name 或 `delete`。名称以英文字母或下划线开头，后续允许数字和连字符。先核对 `writable_fields`。Parts 当前仅支持更新 ThermalPrism，不支持通用特征创建。 |
| 超时与重试 | 先查对象和版本。同一原生会话内，仅对原样请求用同一请求号重试，命中缓存时 `replayed=true`。改任何参数要换号并重新核对。远端作业提交没有这项保障，超时先查服务器，不要重提。 |
| 作业授权 | `cae_input` 只处理输入。若用户明确要求实际求解，先核对后端、文件与资源范围。远端用 `validate_simulation_workflow` 核对项目或快照，按需 `export_job_snapshot`，指定 `snapshot_dir`、`project_id`、`lims_base_url` 和 `confirm_submit:true` 才实投。记录返回编号。本地工具 `run_local_moose_job` 默认实际运行，`check_only:true` 也会启动求解程序做输入检查。 |
| 保存和交接 | 原生编辑后在 GUI 保存或用 cae_project_save_as 另存新文件，确认当前模型和路径，再撤权。试样模板的输出和原生内存编辑分别核对。换客户端或重启进程时不要依赖服务缓存的上个工程或作业。 |

**给客户端开发者的请求示例**　以下是一次只读 `tools/call` 的 JSON-RPC 消息。已接入的 AI 客户端会自行封装调用。两个占位值都来自同一次 `cae_session_get`，不要把完整会话响应原样填入写请求。

```json
{
  "jsonrpc": "2.0",
  "id": 3,
  "method": "tools/call",
  "params": {
    "name": "cae_model_read",
    "arguments": {
      "session_id": "<本次会话ID>",
      "project_uuid": "<本次工程UUID>",
      "kind": "Materials"
    }
  }
}
```

**复制给下一会话的交接卡**

```text
工程绝对路径 = [...]
当前模型 / 应用档案 = [...]
上次保存时间 / 当时版本 = [...]
已完成动作 / 关键对象 ID 和名称 = [...]
网格、输入、快照、结果路径 = [...]
LIMS 服务与已存在的 job_id = [没有则填无]
允许的下一步 = [默认只读]。禁止的动作 = [...]
先重新获取会话，核对工程、模型、对象和版本差异。不要沿用旧会话 ID 或请求号。
```

<a id="tools"></a>

## 5　工具速查

本次通过 stdio 实际读取到 54 项工具、7 个试样模板。以下按使用目的分组。具体可用参数看当前进程的 `tools/list` 和 `inputSchema`。列出工具不保证当前机器已经安装对应求解器、具备硬件或完成工程验证。

| 目的 | 工具名 |
|---|---|
| 原生工程 | `cae_sketch_draw`、`cae_sketch_edit`、`cae_part_extrude`、`cae_part_revolve`、`cae_part_sweep`、`cae_part_faces`、`cae_part_machine`、`cae_project_create`、`cae_project_save_as`、`cae_session_get`、`cae_model_read`、`cae_model_apply`、`cae_thermal_prism`、`cae_mesh_generate`、`cae_input` |
| 模板、材料与预估 | `list_specimen_templates`、`list_material_presets`、`estimate_virtual_specimen`、`check_simulation_backend` |
| 试样、网格与输入 | `create_specimen_simulation`、`build_specimen_mesh`、`create_fracture_propagation_simulation`、`get_moose_input_preview`、`validate_simulation_workflow`、`export_job_snapshot` |
| 实际运行与结果 | `submit_remote_job`、`run_local_moose_job`、`get_job_status`、`fetch_job_results`、`interact_live_moose_control` |
| 视口与录制 | `capture_viewport_snapshot`、`control_gui_viewport`、`record_gui_video` |
| 数据分析与报告 | `extract_test_metrics`、`compare_with_experiment_csv`、`generate_test_report`、`analyze_cyclic_fatigue_hysteresis`、`correct_machine_compliance` |
| 试验设计与标定 | `analyze_specimen_identifiability`、`calibrate_material_from_csv`、`auto_calibrate_digital_twin`、`run_specimen_doe_sweep`、`compute_virtual_allowables`、`update_bayesian_allowables_active_learning` |
| 设备与联仿 | `recommend_testing_machine`、`generate_test_procedure`、`simulate_servo_pid_tracking`、`export_fmu_hsrc_package`、`export_sinomach_lims_bundle`、`run_hsrc_hybrid_iteration` |
| 专项材料模型 | `compute_biaxial_yield_locus`、`simulate_creep_rupture`、`simulate_hydrogen_embrittlement`、`simulate_chaboche_ratcheting` |

试样模板为狗骨拉伸 `tensile_dogbone`、紧凑拉伸 `ct_fracture`、三点弯曲 `senb_bending`、十字双轴 `cruciform_biaxial`、圆柱压缩 `compression_cylinder`、缺口板 `mt20_notched_plate` 和高温热机械 `tmf_high_temp`。创建前按模板核对可用维度和字段名。原生字段按 SI 值读取。带 `_mm`、`_c` 等单位后缀的工具参数按对应单位传入。

<a id="help"></a>

## 6　故障排查

| 现象或错误码 | 下一步 |
|---|---|
| 无法找到工具或启动服务 | 检查绝对路径、可执行权限、Windows 同目录 DLL、客户端是否启用了该服务。重启服务后重新列工具。工具清单缺少 `cae_*` 时核对两端版本。 |
| HTTP 401 或 GET /mcp 失败 | 检查客户端 HTTP 令牌和 POST 地址。若客户端只支持 GET 事件流，改用 stdio。不要将 HTTP 端口填到桌面桥接地址。 |
| `GUI_REQUIRED` 或自测超时 | 核对窗口、端口和桥接令牌，去掉 `--headless`，确保桌面窗口可响应。先在“交换…”中自测，再用 AI 读工程。 |
| `READ_ONLY` / `EDITOR_BUSY` | 先确认需要写入的目标，只有用户允许时才开启编辑。关闭属性编辑器、模态框，等待划网或当前事务结束，再获取最新会话。 |
| `SESSION_MISMATCH` / `REVISION_CONFLICT` | 工程、会话或版本变化。停止旧操作，重读对象并比较差异，再做预检。不要只把版本号强行换成新值。 |
| `REQUEST_CONFLICT` | 请求号相同但参数不同。先核对原操作是否执行，再为新操作分配新号。 |
| `UNSUPPORTED_KIND` / `UNSUPPORTED_FIELD` / `UNSUPPORTED_OPERATION` / `INVALID_FIELD` | 查当前会话的可写清单、对象类型、名称、单位和允许范围。返回不支持时不要自行替换为改工程文件。 |
| `OBJECT_NOT_FOUND` / `OBJECT_REFERENCED` / `OBJECT_HAS_CHILDREN` | 从当前模型重新取 ID，列出父子项和引用。先处理依赖，不要尝试级联强删。 |
| `EMPTY_PROJECT_REQUIRED` / `PROJECT_NOT_EMPTY` | 棱柱示例需要已保存的原生空白结构化工程。另建工程，保留原有内容。 |
| `THERMAL_PRISM_REQUIRED` / `MESH_FAILED` / `INPUT_INVALID` | 核对算例类型、网格、物理组及诊断，修正后再验证输入。不要直接进入提交。 |
| 服务调用有返回，但任务未完成 | 同时检查 MCP 的 `isError`、返回内容的 `ok`、错误字段、`gui_synced` 和实际对象或文件。拿到作业号只代表提交，最终检查终态和结果来源。 |

**维护与验收依据**　[命令行选项](../src/mcp_main.cpp) · [工具注册与调用](../src/McpServer.cpp) · [原生工程接口](../src/NativeModelRpc.cpp) · [R13 联调记录](p0-r13/checks.txt) · [R13 录制定向验收](p0-r13/verification.md)。本手册核对了工具发现与无界面试样生成。原生写入、HTTP、远程计算引用各批已有记录，换客户端、系统或服务后需重新验证。

# GMP-ISE 对标 Abaqus 的 CAE 操作改造目标与任务清单

**v1.14 · 2026-12-24 · 25 项已部分实施，25 项仍有待验收子项**

[八章自测视频](cae-ui-self-test.mp4) · [视频索引和验证范围](CAE交互功能自测.md) · [剩余任务清单](CAE交互改造剩余任务清单.md)

[逐条验证手册](CAE用户交互逐条验证手册.md) · [按片段播放并记录验收](CAE交互逐条验收.html) · [客户原文逐项遗留与 Abaqus 差距](CAE客户需求遗留与Abaqus交互差距.md)

[逐项对标开发与验收清单](CAE逐项对标开发与验收清单.md) · [R01 切分与 MCP 自测记录](p0-r01/verification.md) · [R01 视频](p0-r01/cae-ui-tour.mp4) · [R02 模型库与 MCP 验收记录](p0-r02/verification.md) · [R02 视频](p0-r02/cae-ui-tour.mp4)

[R03 部件与特征验收记录](p0-r03/verification.md) · [R03 本地视频](p0-r03/cae-ui-tour.mp4)

[R04 草图与 MCP 验收记录](p0-r04/verification.md) · [R04 本地视频](p0-r04/cae-ui-tour.mp4)

[R05 面上加工与 MCP 验收记录](p0-r05/verification.md) · [R05 本地视频](p0-r05/cae-ui-tour.mp4)

[R06 复杂切分与 MCP 验收记录](p0-r06/verification.md) · [R06 本地视频](p0-r06/cae-ui-tour.mp4)

[R07 区域、材料、截面与 MCP 验收记录](p0-r07/verification.md) · [R07 本地视频](p0-r07/cae-ui-tour.mp4)

[R08 装配、实例变换、阵列与 MCP 验收记录](p0-r08/verification.md) · [R08 本地视频](p0-r08/cae-ui-tour.mp4)

[R09 网格、种子、扫掠、质量与 MCP 验收记录](p0-r09/verification.md) · [R09 本地视频](p0-r09/cae-ui-tour.mp4)

[R10 分析步、载荷、边界、接触、约束与 MCP 验收记录](p0-r10/verification.md) · [R10 本地视频](p0-r10/cae-ui-tour.mp4)

[R11 作业、后处理与 MCP 验收记录](p0-r11/verification.md) · [R11 本地视频](p0-r11/cae-ui-tour.mp4)

[R12 显示组、恢复、性能及 MCP 验收](p0-r12/verification.md) · [R12 本地视频](p0-r12/cae-ui-tour.mp4)

依据 `cae_notes(1).md`《CAE 自研软件优化问题点总结文档》第 1～13 节，结合仓库 `56d9770` 整理。本文编号仅在本方案内有效。会议反馈用于确定目标，第 2 节为改造前基线。P0 本机实测见第 3 节，P1、P2 实测见第 4 节。可查看 [A 批录屏](p0-a/part-ui-tour.mp4)、[B 批录屏](p0-b/part-ui-tour.mp4)和 [C 批录屏](p0-c/part-ui-tour.mp4)。视频和工程压缩包仅存本地。[~] 表示仅部分场景已实现或通过，完整勾选以第 5 节为准。

## 1. 改造目标与范围

**本轮目标是以 TASK-001～025 为范围，一比一对标 Abaqus/CAE 的用户交互体验和相关功能。** 熟悉 Abaqus 的工程师应能按原有操作习惯找到同一入口，按同一顺序选择对象、输入参数、查看预览、确认或退回，最终在树、视口和管理器里看到一致的操作结果。首条验收路径为工字梁建模、选面开孔、切分、截面指派、重复装配及重开编辑。

**本轮只改 UI 交互。** 可调整布局、模型树显示、工具与菜单、对话框、快捷键、鼠标事件、选择过滤、预览、状态反馈及已有命令的调用顺序。沿用现有文档、存储格式、几何与网格内核、约束求解、MOOSE 输入和作业服务。下文保留原 25 项能力目标及 10 个验收场景，便于追踪差距。涉及新算法、数据结构、文件格式、求解或调度能力的内容单列依赖，不在本轮实现。

| 优先级 | 本轮 UI 交付 | 功能对齐的证据 |
|---|---|---|
| P0 · TASK-001～013 | 模块与模型树、部件内草图、面上加工、切分、属性、装配、重开反馈 | 按 §1.3 逐步走查。首次打开、操作中、确定、退回和取消均可对照 |
| P1 · TASK-014～022 | 先对齐网格质量检查，再到网格控制、分析管理器、相互作用、作业、结果及建模扩展 | 对照选择范围、动态可用项、编辑器回显、检查报告及结果定位 |
| P2 · TASK-023～025 | 模型切换、工况比较、帮助、进度、导入导出与调度入口 | 明确当前对象、可用操作、执行状态和失败恢复路径 |

### 1.1 参考版本与使用顺序

1. **操作基准**采用 [Abaqus/CAE 2025 User’s Guide](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-ov.htm)（Virginia Tech 托管的 SIMULIA 文档）。优先依据具体操作章节核对默认值、鼠标语义、步骤顺序和提交时机。§1.2～1.3 直接链接到对应章节，实施时可逐项打开。
2. **中文界面参照**采用仓库 [Abaqus/CAE 2020 操作图集](../doc/UI重构需求记录.md#10-abaqus-操作对标图附录) 中的 44 张截图，原始资料见 [Abaqus 建模流程简介](../doc/Abaqus建模流程简介.docx)。对照控件位置、字段分组、列表、图标密度、选中状态和按钮排列。先看[创建部件](../doc/images/abaqus-workflow/01-part-create-concrete-cube.png)、[截面指派](../doc/images/abaqus-workflow/13-section-assign-concrete.png)、[创建实例](../doc/images/abaqus-workflow/15-assembly-create-instances.png)和[场输出管理器](../doc/images/abaqus-workflow/20-output-field-manager.png)。
3. **现状差距**参考[既有 UI 对标审计](../doc/UI视觉交互对标审计.md)和第 2 节代码入口。2020 截图与 2025 手册有差异时，行为取 2025 手册并记录差异。手册和截图未覆盖的细节标为“待实机核对”。本稿未运行 Abaqus 实机对照。

### 1.2 全局交互基准

| 对标位置 | UI 必须复现的行为 | 对照依据 |
|---|---|---|
| 主工作区 | 顶部菜单、工具栏和上下文栏，左侧模型树与结果树切换，视口左缘为模块工具箱，底部提示区与消息区分开。切换模块同步菜单、工具箱、模型及部件或分析步选择器 | [主窗口](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-topmainabqwindow.htm) · [上下文栏](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-topcontextbar.htm) |
| 模块导航 | Part → Property → Assembly → Step → Interaction → Load → Mesh → Job → Visualization 作为本任务主要路径。模块可按需切换。Sketcher 随部件命令进入，保留独立草图入口 | [模块职责](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-topwhatismodule.htm) · [创建部件](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtcreatebtn.htm) |
| 树与上下文 | 右键菜单加粗默认动作。双击或选中后 Enter 执行默认动作，通常容器创建、对象编辑。右键切换上下文与默认动作分开。树、菜单、工具箱进入同一命令后，字段、当前对象和结果一致 | [模型树与结果树菜单](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-topmodeltreeshortcuts.htm) |
| 视口选择 | 需要多选的步骤支持 Shift 加选、Ctrl 减选、中键结束选择。框选默认“内部及相交”，可选仅内部、仅相交、外部及相交、仅外部。遮挡时可关闭最近对象优先，逐一切换并高亮候选 | [组合选择](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-piccombination.htm) · [框选规则](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-picconcfiltersdragnet.htm) · [遮挡选择](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-picconcfiltersposition.htm) |
| 视图操控 | 默认按住 Ctrl + Alt 配合左键旋转、中键平移、右键缩放。松开后返回当前命令，不丢失已选区域，不触发中键完成。无中键设备提供可见的等效操作 | [视图快捷键](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-optviewmanip.htm) |
| 提示与退出 | 提示区随步骤显示当前要选什么、输入什么和下一动作。首步禁用“上一步”，后续可退一步重选。取消退出当前流程，清理未提交预览，保留已应用操作。中键依当前提示结束选择、接受默认值或结束工具，不能统一绑定为确定整个对话框 | [提示区与数据输入](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-intprocusing.htm) · [连续绘线](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-skelinesbtn.htm) |

**模型树按用户所见对齐。** 模型数据库 → 模型 → 当前模型下显示部件及特征、材料、截面、装配、分析步、场输出请求、历史输出请求、相互作用、载荷、边界条件、草图等。场输出与历史输出为各自的入口，按步查看状态。作业从分析分支访问，结果从结果树访问。模型、区域与作业间的引用沿用现有数据。R02 用同一工程容纳多个模型，在当前视口中切换活动模型，已有独立草图可从部件引用，保留高级工程对象的访问路径。

### 1.3 按任务逐项对标的操作脚本

表中编号对应原 TASK 编号。每行先复现主路径，再按第 5 节走退回、取消、错误和重进路径。链接给出可直接核查的手册章节或截图，未覆盖的扩展功能仍需补证。

| TASK | 基准操作与可观察结果 | 参考 |
|---|---|---|
| 001、002 | 双击 Parts 或 Part → Create → 填名称、建模空间、类型、基本特征和大约尺寸 → Continue → 当前视口出现草图网格 → 画轮廓 → Done → 填拉伸深度 → OK。编辑特征时回显参数，核对默认勾选的 Regenerate on OK | [新建部件](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtcreatebtn.htm) · [特征编辑](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-prthelpeditfeature.htm) · [拉伸图 05](../doc/images/abaqus-workflow/05-part-extrude-depth.png) |
| 003 | Line 工具逐点连画，也能在提示区输入坐标。Undo 撤回最近一段。中键结束当前折线，仍可开始下一条，再按中键退出工具。区分结束线链和完成整个草图 | [线与多边形](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-skelinesbtn.htm) |
| 004 | 约束工具 → Add Constraint → 选择约束类型 → Apply → 依提示选择图元 → 显示对应符号。单独核对框选、增减选与可作用对象 | [添加约束](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-skeconstrainbtn.htm) · [约束图 03](../doc/images/abaqus-workflow/03-sketch-rectangle-constrained.png) |
| 005 | Auto-trim 悬停只亮出最近两个裁剪点间的待删段，点击删除，可连续裁剪。若仅有两端点则预示整边删除。中键退出，再核对撤销和重做 | [自动裁剪](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-skeautotrimbtn.htm) |
| 006、007 | Shape → Cut → Extrude → 选平面或基准面 → 选定向边与朝向，默认边竖直在右 → 视口转正 → 画闭环 → Done → 恢复原视角并显示方向箭头及 Edit Cut。对照 Blind、Up to Face、Through All。选择到面时点 OK 后再拾取终止面 | [拉伸切削全过程](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtcutextrudebtn.htm) |
| 008、009 | Tools → Partition → Cell → Define cutting plane → 多体时选择目标体 → 在提示区选点与法向、三点或边法向 → 按提示拾取 → Create Partition。确认前检查选中体和切面，确认后检查区域拾取与所属部件 | [平面切体](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-parsptcellplanebtn.htm) · [拖框选择](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-picmulti.htm) |
| 010、022 | Property 中建材料、截面，Assign → Section → 视口选区域并中键结束，或从 Sets 选择 → Edit Section Assignment 仅列兼容截面 → OK。已指派为绿、重叠为黄、引用截面已删除为红。管理器能回查区域 | [截面指派](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignsection.htm) · [指派管理器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignsectionmanage.htm) · [材料图 08](../doc/images/abaqus-workflow/08-material-concrete-elastic.png) |
| 011 | Instance → Create → 选部件与实例类型 → 按需勾选 Auto-offset from other instances → Apply 创建并留窗继续，OK 关闭。普通三维装配的自动错位沿 X 方向，保留原位放置选择 | [创建实例](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-asmcreateinstancebtn.htm) |
| 012 | Instance → Linear Pattern → 选实例 → 中键 → Direction-1、Direction-2 分别设方向、数量和间距。默认 X、Y，数量含原实例。改变数量立即预览，单个种子 2 × 3 共六个。确认后可定位单个实例。按该版本手册，已创建的线性阵列不能整体编辑 | [线性阵列](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-asmlinearpatternbtn.htm) |
| 013 | 编辑上游特征 → 核对重新生成选项 → 确认或取消 → 树与视口显示实际状态。失败后能回到原对象。重开回显、另存和丢失引用按本工程验证，另记差异 | [特征编辑](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-prthelpeditfeature.htm) |
| 014～017 | Mesh 内分开种子、网格控制、单元类型、生成与验证。局部种子选边后进入 Local Seeds，按数量输入。Mesh → Verify 选区域、指标及条件，核对高亮单元、总数、异常数及最差值 | [边种子](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-mgnedgebynobtn.htm) · [网格控制](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-mgnbasicsattributes.htm) · [质量检查](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-mgnverifybtn.htm) |
| 018 | Step 下分别进入场输出和历史输出管理器，创建时选分析步，Continue 后编辑变量、区域与频率。Load 下 BC → Create → 选分析步、类别及类型 → Continue → 选区域 → 填分量 → OK。再次编辑需回显 | [输出请求](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-simodbcreatebtn.htm) · [边界条件](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-lbihelptopicscreatebc.htm) · [分量图 41](../doc/images/abaqus-workflow/41-bc-displacement-components.png) |
| 019 | 从 Interaction 进入接触或约束。对照创建表单及区域拾取。编辑双面区域时区分主面红色和次面品红色，允许单独重选，取消后还原 | [编辑作用区域](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itnhelpeditreg.htm) · [接触图 29](../doc/images/abaqus-workflow/29-interaction-edit-surface-contact.png) |
| 020 | Job → Create → 名称、来源 → Continue → 作业编辑器。分别核对提交、监控、日志、打开结果，再在 Visualization 选择场量并显示云图。创建与提交分开 | [创建作业](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anajobmancreatebtn.htm) · [监控](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-anaconcmonitor.htm) · [云图](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-conproduce.htm) |
| 021 | Instance → Radial Pattern → 选实例 → 中键 → 配置数量、总角度、轴及预览。数量含原实例。其他扩展工具按所属模块分别补证 | [圆周阵列](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-asmradialpatternbtn.htm) |
| 023 | 切换模块或当前模型，核对上下文栏、对象列表、树选中项和当前视口。已验同一模型的历史工况比较，待验同库多模型和跨模型比较 | [模型内容](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dbsundermodelcontain.htm) · [上下文栏](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-topcontextbar.htm) |
| 024 | 主窗或对话框选中目标，F1 进入对应帮助主题。大模型加载与取消按项目实测记录差异 | [键盘帮助](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-intdialogkbd.htm) |
| 025 | 对照部件导入的文件选择、格式选项与导入反馈，核对菜单和命令入口。仅展示本端支持的格式和脚本能力。云端调度等特有入口单列 | [部件导入示例](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dbsimportpartcatia.htm) · [脚本接口与界面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECMDRefMap/simacmd-c-aclintintrointerface.htm) |

### 1.4 原需求与手册不一致时的处理

- **默认交互按手册执行。** 附件提出的左右方向框选、回车或双击结束折线列为可选快捷方式，保留提示区坐标输入和中键操作。标准模式以 §1.2～1.3 为准。
- **显式记录业务差异。** 手册的[截面重叠规则](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignsection.htm)为后指派优先。原方案提出同域重复主截面阻断提交。UI 需显示重叠与现有校验结果，保留工程真实规则，差异单列。网格质量强制门槛同理。
- **缺能力仍保留目标。** 例如切体、布尔求交、特殊单元和多模型，先核实已有命令能否执行。若缺少支撑，明确标出受阻步骤、缺少的能力及影响范围，界面给出原因。入口灰显、静态预览或只改名称都不能算功能对齐。

## 2. 现有基础与改造边界

| 领域 | 已核对的实现入口 | 完整目标所需能力（实施前核实） |
|---|---|---|
| 对象和模型树 | [ProjectDocument](../include/gmp/ProjectDocument.h) 已有稳定 ID 和父子关系。[ProjectSchema](../src/ProjectSchema.cpp) 中 Parts、Sketches、Features 等并列，[MainWindow](../src/MainWindow.cpp) 按根类别构树 | 增加 Model 归属和部件内特征顺序，兼容按类别查找、旧工程加载及 [ModelTreeAdapter](../src/ModelTreeAdapter.cpp) 投影 |
| 草图 | [SketchDocument](../include/gmp/SketchDocument.h) 已有图元、重合等约束、闭环识别。[SketchViewport](../src/SketchViewport.cpp) 有端点和圆心捕捉，窗口已有撤销与重做入口 | 连续绘制、方向框选、约束可视化、裁剪及编辑回退一致性 |
| 实体特征 | [PartFeaturePanel](../include/gmp/PartFeaturePanel.h) 和 [OccBridge](../include/gmp/OccBridge.h) 已有拉伸、旋转、扫掠、放样。基本拉伸采用 XY 草图和有符号 Z 距离 | 引入局部草图平面、目标实体、布尔操作、可重建的特征历史和切分。先区分内环拉伸成孔与在已有实体上切孔 |
| 装配 | [AssemblyGeometryService](../include/gmp/AssemblyGeometryService.h) 已能应用平移、旋转、缩放并生成实例组 | 增加放置预览、阵列、单实例更新，验证分区在各实例间互不混淆 |
| 属性与输入 | [MooseInputGenerator](../src/MooseInputGenerator.cpp) 已有从截面指派解析体组的路径，[PhysicalGroupService](../src/PhysicalGroupService.cpp) 管理物理组 | 从几何 Cell 跟踪到实例、网格体组和输入 block，检查未分配、冲突和失效引用 |
| 网格 | [GmshMesher](../src/GmshMesher.cpp) 已有结构化资格检查、单元阶次及 minSICN 最小值、均值、最大值 | 将统计下钻到问题单元和区域，支持分区网格控制及提交前复查 |
| 分析与作业 | [ModelSession](../src/ModelSession.cpp)、[MoosePanel](../src/MoosePanel.cpp)、[ResultViewport](../src/ResultViewport.cpp) 提供建模、提交及查看结果的基础 | 衔接[原生工程一体化方案](<GMP-ISE MCP 与 CAE 原生工程建模、作业及持久化一体化改造.md>) 的 M1、M2，和待实施的 M3、M4 共用持久化、作业与结果设计 |

[早期草图与部件方案](../doc/功能实施方案-Sketcher与Part模块.md) 第 11 节曾将特征编辑、切分和基准面列为后续项。本次建议前移支撑工字梁操作的最小范围。附件 §4.2 提到已有多种切削方式，当前核对的草图特征接口不足以确认这些入口可在已有实体上使用，B 批已按 TEST-004 部分复现，差距见第 3 节。

## 3. P0 交互改造任务

第 3、4 节的“本轮 UI 任务”列用于本轮排期。“完整功能目标”列保留原需求，缺少的底层能力另行跟踪。附件节号沿用原文，依赖使用任务编号的数字部分。验收同时对照 §1.3 与第 5 节。建议按 A、B、C 三批交付，每批均保留可独立演示的工程。

### A. 先把草图和特征放回部件

**2026-12-23 进度**　[观看定向巡览录屏](p0-a/part-ui-tour.mp4) · [查看实测记录](p0-a/verification.txt) · [查看巡览代码](../tests/part_ui_tour.cpp)

从模型树双击“部件”，选三维可变形实体拉伸并继续。用左侧工具绘制轮廓，底部输入框可输入 `X, Y`。连续直线用中键结束当前线链，再按一次中键退出工具。无中键时用“结束工具”。点击“完成”填写拉伸深度。展开部件可见草图和拉伸特征，双击拉伸特征可修改深度。

本批按 2025 手册和 2020 界面资料实现主路径。以下状态表示本机已验证的范围，按 §5.1 保留未完成的完整任务复选框。尚未用 Abaqus 实机逐屏对照。

| 任务 | 需求与附件 | 本轮 UI 任务 | 完整功能目标 | 依赖 | 验收 |
|---|---|---|---|---|---|
| [~] TASK-001 · **模型树已接入** · 模型归属 | REQ-001 · §1、12.1 | 对齐模型树、切换器及菜单。切换后核对高亮、模块和可用命令 | 新旧工程进入默认模型。统一模块导航、类别查找和对象定位。保留 Physics、Selections、Functions、Variables 等入口。旧工程归属不明确的对象列为待关联 | — | TEST-001 |
| [~] TASK-002 · **部件与特征操作已定向复测** · 部件特征树 | REQ-002 · §3.1～3.3、3.6～3.7 | 双击创建或编辑，按部件展示特征顺序与失效标志，回显参数 | 部件内创建、编辑草图，按生成顺序列特征。区分归属和共享引用。改名、双击改距离、抑制、删除和重建均列出受影响对象 | 001 | TEST-001、004 |
| [~] TASK-003 · **连画已通过** · 连续绘制与捕捉 | REQ-003 · §2.1、2.5、2.7～2.8 | 连画、坐标输入、捕捉标记、中键收尾与退出 | 连续点取，中键结束线链，回到起点可闭合。相邻端点建立重合约束。补中点、交点、网格捕捉和临时关闭。近点提示、确认闭合、开口定位分开处理 | — | TEST-002 |
| [~] TASK-004 · **框选与水平约束已通过** · 框选与约束 | REQ-003 · §2.2～2.4 | 选择过滤、框选预览、约束对话框、符号显示和错误定位 | 默认框选内部及相交，方向框选为可选扩展，选择前高亮。批量水平、垂直、等长。约束图标可隐藏、悬停反查。保留拖动后的方向，标出欠约束和冲突对象，失败可回退 | 003 | TEST-002 |
| [~] TASK-005 · **直线裁剪已通过** · 裁剪与撤销 | REQ-003 · §2.6、2.9 | 先高亮待删段，再点击裁剪，核对连续操作和撤销栈反馈 | 先支持交点间快速裁剪、删除段和保留段。重算闭环，提示孤边及失效约束。绘制、拖动、约束、裁剪、删除共用多步撤销和重做 | 003 | TEST-003 |

**A 批完整功能演示目标**　两个部件各有自己的草图和拉伸特征。完成三个矩形裁剪成工字形的演示，重开后仍能双击修改指定部件。

#### A 批实测与差异

录屏关键帧可直接放大查看。[创建部件](p0-a/create.jpg) · [尺寸冲突](p0-a/dimension.jpg) · [开放边定位](p0-a/open.jpg) · [连续裁剪](p0-a/trim.jpg) · [200 mm 工字梁](p0-a/extrude.jpg) · [重开并改为 240 mm](p0-a/reopen.jpg)

| 任务 | 已实施或实测结果 | 尚未通过完整验收的部分 |
|---|---|---|
| TASK-001 | [部件导航](../src/PartWorkflow.cpp) 使用既有对象 ID 定位树节点，按工程中记录的部件名和草图名匹配归属，无法唯一匹配的特征归入“待关联特征”。新工程保存重开后，两个部件各自关联的特征保持独立。网格显示实体与单元边，可视化通过顶部主变量选择场量，返回部件恢复几何显示 | [R02](p0-r02/verification.md) 已验同库切换和重名待关联。多视口、客户历史样本、高级对象入口和多语言布局待验 |
| TASK-002 | 菜单、侧栏及树入口共用创建流程。验证了双击、完成、取消、重开、回显深度和原位重建。第一件从 200 改为 240 mm，第二件保持 35 mm | [R03](p0-r03/verification.md) 已扩展空间、类型、基本特征和尺寸，支持内嵌草图与受支持特征链的抑制、恢复和延迟生成。复杂分支和重新定位仍待完成 |
| TASK-003 | [草图交互](../src/SketchInteraction.cpp) 支持坐标输入、捕捉标记和网格开关。用例验证四段连续线、四个重合约束、单段撤销、两次中键的不同作用，开放边与未连接端点高亮，以及取消后零残留 | [R04](p0-r04/verification.md) 已验八类捕捉、连续点击闭合、双击与空输入回车、网格和临时禁用。复杂分支与多显示比例待复核 |
| TASK-004 | 同一框选区默认选中 5 条线，切换“仅内部”选中 4 条。通过“添加约束 → 水平 → 应用 → 选线”新增约束。其余三种过滤依次选中 1、1、0 条。已有 80 mm 驱动尺寸时拒绝 70 mm 冲突输入，原草图不变，撤销只退回 80 mm 尺寸。支持符号显示及悬停高亮 | [R04](p0-r04/verification.md) 已验方向框选、批量等长、拖角和多线冲突回退。复杂尺寸冲突与候选解预览仍待验证 |
| TASK-005 | 三个矩形经过 8 次裁剪，撤销再重做恢复相同草图，最终只有一个 12 边闭环。裁剪时提示移除的失效约束数。截面积 2,000 mm²。200 mm 和 240 mm 两次拉伸的四面体体积求和分别为 400,000 和 480,000 mm³ | [R04](p0-r04/verification.md) 已验圆、圆弧和直线裁剪、保留段、角部与半圆闭环拉伸。样条和复杂约束迁移仍待验证 |

**测试边界**　两个用例在 macOS Qt 6 桌面程序内执行。巡览用 Qt 鼠标与键盘事件驱动控件，部分字段赋值、尺寸约束、保存、重开和模块切换直接调用现有接口。录屏随巡览采集应用窗口和对话框，黄色圆圈表示测试操作位置。体积另从本次生成的三维网格中按四面体顶点坐标累加核对。本次验证同机保存重开，部件的预览网格仍可能引用临时目录，未验证跨机迁移。没有调整工程格式、几何内核、约束求解器或 MOOSE 求解流程。

**复测方法**　`part_ui_a_sketch` 覆盖连续绘制、五种框选、约束冲突、开口定位及取消。`part_ui_a_beam` 覆盖工字梁、双部件、重开编辑及显示切换。以下过滤词只命中 A 批两个步骤。需要同步采集带时间戳的应用画面时附加环境变量 `GMP_PART_RECORD=1`，选用空的输出目录。录制帧与最终 MP4 分开保存。

```bash
cmake --build build -j4 --target gmp_ise
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=part_ui_a_ \
  GMP_SCREENSHOT_DIR=/tmp/gmp-part-ui-a ./build/gmp_ise
```

### B. 在已有实体上加工、切分和指派属性

| 任务 | 需求与附件 | 本轮 UI 任务 | 完整功能目标 | 依赖 | 验收 |
|---|---|---|---|---|---|
| [~] TASK-006 · **选面定向已通过** · 面草图与方向 | REQ-004 · §3.4、4.1、4.3 | 引导选面、定向、视角转正和返回，显示法向 | 选平面面片，以参考边定局部 U 轴，显示法向及翻转预览。保存父特征、面引用和局部坐标。父面失效可重新指定 | 002、005 | TEST-004 |
| [~] TASK-007 · **贯穿开孔已通过** · 实体拉伸与切削 | REQ-004 · §3.5～3.6、4.1～4.3 | 按终止类型切换字段，支持箭头翻向、重选和失败提示 | 新建、合并、切削、求交明确目标体。先做单向、反向、给定深度、贯穿、到指定面。逐轮廓检查方向与终止面，失败指出具体轮廓并允许拆分操作 | 006 | TEST-004 |
| [~] TASK-008 · **工字梁三域本机通过** · 部件内切分 | REQ-005 · §5、8.1 | 按对象类型列切分方法，逐步提示拾取，最后单独确认 | 先以已有平面或点和法向定义切分面，切分 Cell。保存可抑制、撤销、删除的特征。保留同一 Part 下独立可选的体域及共享界面 | 002、006 | TEST-005 |
| [~] TASK-009 · **双体映射与三域引用恢复本机通过** · 区域引用与网格关联 | REQ-005 · §5.3、7.4、12.2～12.4 | 区域过滤、树与视口联动，显示已有引用和过期状态 | 按部件、实例、体、面、边、点过滤选择。维护区域到物理组的映射。上游变化后复核引用，无法唯一对应时要求重选，旧网格标为过期 | 008 | TEST-005、008 |
| [~] TASK-010 · **铜钢指派已通过** · 材料与截面指派 | REQ-006 · §7.1～7.2、7.4 | 材料、截面、指派三步分开，筛选兼容项，颜色与文字同步 | 常用材料按弹性、密度、热膨胀、混凝土损伤塑性分类。实体区走 Material → Solid Section → Region。树和视口反查，漏配、重叠、维度不符时定位并阻止提交 | 009 | TEST-006 |

**B 批完整功能演示目标**　能在实体面开孔，切分后给同一部件的两个体域指派不同材料，并检查生成输入中的有效体组。先用单实例核验，再进入 C 批。

#### B 批实测与差异

**2026-12-23 交付记录**　[本地演示视频](p0-b/part-ui-tour.mp4) · [实测记录](p0-b/verification.txt) · [开孔件材料输入](p0-b/cut-materials.i) · [无孔件材料输入](p0-b/materials.i) · [操作实现](../src/PartOperations.cpp) · [定向巡览](../tests/part_ui_tour.cpp)

操作依据为 §1.3 的 Abaqus/CAE 2025 手册及 2020 中文图集。按 §5.1 将本机功能结果和交互一致性分开记录，未使用 Abaqus 实机逐屏比对。第一批和第二批 MP4 只在本地保存，远端可查看以下关键帧和复测步骤。

| 任务 | 本机已实现或验证 | 交互差异和剩余验收 |
|---|---|---|
| TASK-006 | 从“形状 → 切削 → 拉伸”或左侧“切削”进入。点选 [YZ 平面](p0-b/face.jpg)，选择直边，默认竖直在右。视口转到[面上草图](p0-b/sketch.jpg)，以面包围盒中心为原点。完成后恢复视角，显示轮廓和箭头 | [R05 复测](p0-r05/verification.md) R05 已验自选原点、会话默认、XY 偏移面、参考轴和父面失效重选。待任意基准特征、失效边定位和密集拾取 |
| TASK-007 | [编辑切削](p0-b/direction.jpg) 可翻向。给定深度显示深度框，贯穿和到指定面隐藏深度框。到指定面先确定再选面，误选起始面不会提交特征。退回改为贯穿，得到 [X 向圆孔](p0-b/hole.jpg) | [R05 复测](p0-r05/verification.md) R05 已验盲孔、到面、翻向、到下一面、到单体、部分轮廓失败、合并与求交。待多体、斜面与曲面终止、双向切削、混合目标分组、拔模与扭转 |
| TASK-008 | 工具 → 切分 → 体 → 定义切割平面 → 点和法向。拾取顶边中点和法向直边，在[切面预览](p0-b/partition.jpg)后点“创建切分”。取消保留原件，确认生成一个部件的两个体域 | [R06 记录](p0-r06/verification.md) R06 已验多体框选与加减选、三点、直边与曲边法向、基准点轴面、平面延伸、工字梁三域与抑制恢复。待非平面延伸、自动推荐、分支依赖、跨特征撤销与装配级切分 |
| TASK-009 | 部件树显示体域及组名，点选可定位。体域选择按操作过滤，支持 Shift 加选、Ctrl 减选。切分后生成新体组，管理器列出过期引用。两次保存重开均复核组名、截面和材料输入 | [R06](p0-r06/verification.md) 已验切分后组名及引用恢复。[R07](p0-r07/verification.md) 已验三域铜钢的作用范围和保存重开。待跨实例映射、旧项目无物理组迁移、混合拓扑过滤与多边顺序核验 |
| TASK-010 | 属性 → 材料 → 创建，填写各向同性弹性参数。截面 → 创建 → 实体、均质 → 继续 → 选择材料。指派 → 截面 → 点选体 → 中键 → 选兼容截面 → 确定。已指派显示绿色，[重叠显示黄色](p0-b/overlap.jpg)。[管理器](p0-b/manager.jpg)可定位和删除指派 | [R07](p0-r07/verification.md) 已验维度过滤、失效、抑制恢复与重叠。最后有效指派决定材料，MOOSE 预检仍拦截主截面重叠。待跨实例和同语言实机核对 |

**两条用例的判据**

- `part_ui_b_cut` 用 100 × 60 × 60 mm 长方体，沿 X 方向开半径 10 mm 的贯穿孔。几何体积应为 360,000 − π × 10² × 100 ≈ 328,584.073464 mm³。再沿 X = 0 切分、指派铜和钢、保存并重开。几何体积按 OCC 结果核对。四面体网格以平面近似曲面，各半体相对解析体积的允许偏差为 0.2%。
- `part_ui_b_regions` 独立使用无孔长方体，先取消再确认切分。故意漏配、制造重叠、删除错误指派，再分别给两侧指派截面。铜位于 X ∈ [−50, 0]，钢位于 X ∈ [0, 50]，各为 180,000 mm³。检查两组网格在 X = 0 共享三角形。
- 两例均通过已有材料输入生成器输出 `[Materials]`，核对重开前后文本、截面与体组关系。独立脚本从工程保存的 MSH 4.1 读取实体、物理组和四面体并与输入交叉验证。只验证了材料片段，未运行求解、提交作业或全量巡览。测试数据按建模尺寸 mm 和模量 Pa 给出，未校验求解单位体系。
- 同步录屏采集运行中的 Qt 窗口及对话框，黄色圆圈标出测试鼠标位置。测试用 Qt 事件点击工具和视口，部分表单赋值、相机定位、模块切换及保存重开直接调用接口。录像无音频。

**复测与生成视频**　启用 Gmsh 和 VTK 构建。使用全新目录，以免混入上次录屏帧。最后一步使用带 drawtext 的 FFmpeg，非 macOS 环境可用 `--font` 指定中文字体。

```bash
cmake --build build -j4 --target gmp_ise
run_dir=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=part_ui_b_ GMP_PART_RECORD=1 \
  GMP_SCREENSHOT_DIR="$run_dir" ./build/gmp_ise
python3 tests/verify_part_regions.py "$run_dir"
python3 tools/encode_part_ui_tour.py "$run_dir"
```

### C. 批量装配与重开验证

| 任务 | 需求与附件 | 本轮 UI 任务 | 完整功能目标 | 依赖 | 验收 |
|---|---|---|---|---|---|
| [~] TASK-011 · **从属与独立实例本机定向通过** · 实例放置与编辑 | REQ-007 · §6.1～6.2、6.4 | 建实例、错位选项、Apply 留窗、定位和隔离 | 新建时预览自动错位，允许明确保留原位并提示重合。双击改平移、旋转后即时刷新。支持锁定、隔离、树与视口双向高亮 | 002 | TEST-007 |
| [~] TASK-012 · **双种子线性和圆周阵列本机定向通过** · 实例阵列 | REQ-007 · §6.3 | 方向、数量、间距和阵列预览，取消不新增实例 | 一至两个方向分别填写数量和间距，预览总数。每个成员有独立 ID 和变换，共用源 Part。单独调整成员时保留其他成员的位置 | 011 | TEST-007 |
| [~] TASK-013 · **工字梁改长与回退已通过** · 重建与工程往返 | REQ-008 · §3.6、12.2～12.4 | 统一重建反馈、出错定位和重开后的状态回显 | 串联特征、区域、实例、网格和输入的失效传播。保存、重开、另存后核对引用。失败保留上次稳定几何并列出对象、原因和修复入口 | 004、007、010、012 | TEST-008 |

**C 批完整功能演示目标**　完成第 1 节的整条操作路径，交付可重开的工字梁工程、一次改参记录和一次人为破坏父面引用后的修复记录。

#### C 批实测与差异

**2026-12-23 交付记录**　[本地演示视频](p0-c/part-ui-tour.mp4) · [本地工程包](p0-c/beam-projects.zip) · [定向巡览与网格复核](p0-c/verification.txt) · [材料输入](p0-c/materials.i) · [装配交互](../src/AssemblyWorkflow.cpp) · [重建流程](../src/PartOperations.cpp)

以 §1.3 所列 Abaqus/CAE 2025 手册和 [2020 中文创建实例图](../doc/images/abaqus-workflow/15-assembly-create-instances.png) 为参照。本次使用 GMP-ISE 的 Qt 窗口录制，未做 Abaqus 实机并排走查。巡览通过 Qt 鼠标与键盘事件操作工具和视口，部分数值、视角、删除、保存及重开直接调用控件或现有接口。视频按实测时间合成并加步骤说明。完整任务的勾选仍按 §5.1 判定。

| 任务 | 本机已实现和实测 | 差异及剩余验收 |
|---|---|---|
| TASK-011 | 在装配模块通过“实例 → 创建实例”或左侧“创建”选择部件。默认从属、原位，临时几何显示重合提示。“应用”建实例后保留窗口，勾选[自动偏移](p0-c/offset.jpg)沿 X 正向放置。“确定”关闭。双击树节点[编辑位置](p0-c/edit.jpg)，可锁定位置、隔离和恢复。已检查视口选中回到树节点 | [R08](p0-r08/verification.md) R08 已验独立实例尺寸、单层模型引用、实体错位、手柄、锁定、镜像及撤销。待核对非实体错位、独立网格生成、嵌套模型、跨实例区域和源模型更新 |
| TASK-012 | “实例 → 线性阵列” → 选中种子 → 中键结束选择。默认 X、Y 正方向。数量包含种子，可拾取直边、翻向、切换预览。单种子按 80、65 mm 间距[预览 2 × 3](p0-c/pattern.jpg)，取消后仍为一个，确认后[共六个](p0-c/six.jpg)。单独调整第四个，其余五个参数未变 | [R08](p0-r08/verification.md) R08 已验框选双种子、遮挡边拒选、基准轴、200 个实例预览、整圆与部分圆、成员编辑及撤销。待实机复核密集投影、极限规模及性能 |
| TASK-013 | 双击树中的基本拉伸修改深度。按既有命令顺序重放拉伸、贯穿切削和单次平面切分。用草图原点与面法向核对支承面，以切面两侧的体心匹配原组名。任一步失败均不提交这组编辑。提示[失败对象及原因](p0-c/failure.jpg)，点“重新编辑特征”可修正。成功时回显[重建结果](p0-c/repaired.jpg) | [R05 复测](p0-r05/verification.md) R03 已验回退、抑制与延迟重建。R05 已验基体改短后重选父面并保持草图和特征 ID。待失效边重选、多次切分、跨机重开、装配级分区输入和历史作业追溯 |

**两条用例的判据**

- `part_ui_c_instances` 创建 40 × 30 × 48 mm 部件。验证应用留窗、原位警告、自动错位、直边方向和预览开关。阵列生成六个唯一 ID，第四个绕 Z 转 30°、沿 Z 平移 23 mm。保存重开后把源高度改为 64 mm，六个实例仍引用原部件，装配最高点为 87 mm。
- `part_ui_c_rebuild` 绘制高 100、宽 60、腹板和翼缘厚度均为 10 mm 的工字梁，拉伸 200 mm。在腹板中心沿 X 方向开半径 10 mm 的贯穿孔，沿 Z = 100 mm 切分，两侧分别指派铜和钢。沿 X 正向间隔 120 mm 放置两个从属实例。保存并打开 `beam200.gmp.yaml`。试改为 60 mm 使父面不再覆盖孔中心，确认原体积、网格路径和摘要均未变化。通过提示改为 240 mm，另存并重开 `beam240.gmp.yaml`。复核[两实例](p0-c/beam.jpg)的 ID、间距、体组、材料及新旧网格和输入状态。
- 工字梁解析体积为 2000 × 长度 − 1000π mm³，改长后增加 80,000 mm³。独立读取源部件 MSH 4.1，按材料 block 核对两侧坐标范围、四面体总体积和共享界面，体积允许偏差 0.2%。另核对生成输入及网格的 SHA-256。旧网格和输入标记为 Stale，新版本为 Generated。**装配预览跟随几何更新，树中装配仍可标为 Stale**，求解前需构建装配并复核网格。本次只验证源部件两区材料输入，未验证整套装配的四区输入或提交求解。
- 工程包完整解压后保留 `.work` 和 `features`，打开上述任一工程或 `instances.gmp.yaml`。打包副本将预览网格和输入引用改为相对路径，同步更新输入摘要。原始工程由应用重开验证，压缩包解压后另做文件与网格校验。

**定向复测和录制**

```bash
cmake --build build -j4 --target gmp_ise
tour_dir=$(mktemp -d /tmp/gmp-p0c.XXXXXX)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=part_ui_c_ GMP_PART_RECORD=1 \
  GMP_SCREENSHOT_DIR="$tour_dir" ./build/gmp_ise
python3 tests/verify_part_regions.py "$tour_dir" beam200 beam240
python3 tools/encode_part_ui_tour.py "$tour_dir" --batch C
```

## 4. P1、P2 交互改造任务与依赖

### 4.1 P1 网格质量、分析和求解

| 任务 | 来源与前置 | 本轮 UI 任务 | 完整功能目标 |
|---|---|---|---|
| [~] TASK-014 · **R09 面边和混合验证、定位与加密复查已测** · 网格质量检查 | REQ-009 · §8.5、12.4，依赖 009 | 核对校验条件、异常统计、高亮和复查入口 | 在现有质量摘要上增加单元定位、最小雅可比、体积符号、长宽比、扭曲、正交质量和内角等适用指标。提交前校验当前网格，区分阻断和告警，修复或局部重划后重新检查。见 TEST-009 |
| [~] TASK-015 · **R09 偏置、约束、顶点选边与独立尺寸已测** · 切分与种子 | REQ-009 · §5、8.1、8.4，依赖 008、009 | 种子选择、数量或尺寸切换、预览及冲突提示 | [R06](p0-r06/verification.md) 已验点分边、线分面、三点定面、点与边法向定面。装配级切分待补。控制全局和局部种子、强制节点、数量、尺寸、曲率、弧长与过渡。相邻分区共享边节点一致 |
| [~] TASK-016 · **R09 三域梁、通孔混合扫掠与五层楔形已测** · 网格算法 | REQ-009 · §5.2、8.2～8.3，依赖 014、015 | 区分网格控制和生成，按选区展示可用技术和失败位置 | 从手选源面与目标面的扫掠起步，验证结构化六面体和自由四面体。再做多源面、六面体主导、自底向上与切分建议。严格模式失败能定位不可映射边或孔洞。见 TEST-009 |
| [~] TASK-017 · **R09 六种单元生成和回读已测，求解映射待验** · 单元能力表 | REQ-009 · §8.2、8.6，依赖 014 | 按区域、形状、阶次过滤单元，说明不可用原因 | 按 Hex、Wedge、Tet、Quad、Tri 和阶次列出可生成、可导入、可求解的组合。完全积分、减缩积分、非协调、杂交分别验证。薄板和近不可压缩材料给出适用性提示。未验证组合禁用并说明原因 |
| [~] TASK-018 分析步与输出 | REQ-010 · §9、10.1，依赖 001、010 | 对齐分析步、载荷、边界条件和输出管理器的创建与编辑 | Step 管理顺序、复制、抑制。区分物理、边界条件、载荷和幅值。按步配置场与历史输出的变量、频率和区域。常用参数优先，高级参数可展开。先验证已有分析类型，再逐项评估扰动、模态、显式及热力耦合。见 TEST-010 |
| [~] TASK-019 相互作用 | REQ-010 · §10.2，依赖 009、018 | 区分作用区域，主次面分色、重选与取消 | 独立管理接触、绑定与内嵌。先用钢筋与混凝土区域核验选择、容差、宿主关系和输入支持。滑移、耦合、刚体、连接器及方程约束逐项验证，禁止无提示忽略配置 |
| [~] TASK-020 作业与后处理 | REQ-011 · §11，依赖 014、018，衔接原生工程 M3、M4 | 创建、提交、监控、日志和结果切换各有明确入口 | 统一提交、队列、重启、监控、日志、输入快照和结果索引。先验证云图、变形、探针及时程，再扩展矢量、等值线、路径、能量、接触压力与质量显示。见 TEST-010 |
| [~] TASK-021 建模工具扩展 | REQ-003～007 · §2～7，依赖 013 | 按各自工具逐项核对预览、应用与退出 | 分批补角部裁剪、垂足与切线等捕捉优先级、参考网格样式、候选解预览、二维草图复用和导入导出。扩展对称及双向拉伸、到体或下一面、旋转等特征布尔运算、几何清理、圆周阵列、镜像、手柄与筛选。每种操作检查预览、确认、撤销和重开 |
| [~] TASK-022 截面与材料扩展 | REQ-006 · §4.4、7，依赖 010、017 | 按几何维度切换材料及截面表单，展示方向 | [R07](p0-r07/verification.md) 已验七种轮廓、局部方向、实体、壳、梁、桁架、膜、塑性、超弹性、超泡沫、各向异性、热参数和 CDP 输入。非实体仅关键字片段，待完整算例、曲梁、厚壁扭转和求解回读 |

#### P1 第一批 · TASK-014 网格质量检查

**2026-12-23 交付记录**　[本地录屏](p1-a/mesh-ui-tour.mp4) · [测试记录](p1-a/verification.txt) · [反转样例](p1-a/verify.msh) · [修复样例](p1-a/repair.msh) · [验证界面与预检](../src/MeshVerification.cpp) · [定向巡览](../tests/mesh_verification_tour.cpp)

[进入网格时的实际首帧](p1-a/entry.jpg)采用渐变背景、实体和单元边线。原先只有打开验证工具才切换显示，导致进入和退出时出现旧数据视图。现在建模模块统一使用渐变视口。网格模块没有旧数据视图开关，点模块标签、双击网格树节点或退出验证都留在主视口。需要检查字段时进入可视化或结果模块。工作流明细移至悬浮提示，次要命令在“更多”中。两段巡览都先核对默认状态、数据切换、跨模块返回和重载，并在退出后复查。

按第 1 节先检查网格质量。第一批覆盖 TEST-009 中的反转单元定位、阻断与修复复查。直梁播种、扫掠、单元类型与共享界面检查见下方第二批。P0 第三批已推送至 main，提交为 0c9ab0f。

**操作与对标依据**

| 操作 | 本机结果 | 差异与边界 |
|---|---|---|
| 网格 → 验证 → 单元 | 连续点查 101、407，消息区输出原始单元编号、几何区域、形状、内角、边长、长宽比、形状因子、雅可比行列式、体积和 minSICN。[中键结束点查](p1-a/element.jpg) | 按 [Abaqus/CAE 2025 验证步骤](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-mgnverifybtn.htm) 核对。支持当前 Gmsh MSH 文件的最高维二维或三维单元。点查与网格工作流采用文件单元编号 |
| 网格 → 验证 → 部件或几何区域 → 点选 → 中键 | 空选停留提示，Shift 加选、Ctrl 减选。可[验证区域 11](p1-a/region.jpg)，再点“重新选择”改为区域 22 或整个部件 | 部件范围为当前文件，几何区域按 Gmsh 实体编号分组。未实现 Abaqus 的装配实例多选、实体网格的边面子选或基于 CAD 的几何偏差 |
| 形状指标、[尺寸指标](p1-a/size.jpg)、分析检查 → 高亮 | 按 [Abaqus 形状指标与默认值表](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-mgnconcpartitionverify.htm) 设置三角形、四面体形状因子下限 0.01、0.0001，三角面内角 5°～170°，四边面 10°～160°，长宽比上限 10。跨页组合条件，[红色错误、黄色警告](p1-a/highlight.jpg)，消息区统计总数、命中数、百分比、平均及最差值 | 本地分析检查使用 [Gmsh 单元质量接口](https://gmsh.info/doc/texinfo/gmsh.html#index-gmsh_002fmodel_002fmesh_002fgetElementQualities) 与 VTK，未运行 Abaqus/Standard 或 Explicit 的输入处理器。稳定时间增量、声学频率不可用。偏斜度与 Quad/Hex 中心正交性为本端附加指标，后者按 1 − max abs(cos θ) 表示，默认关闭。高阶单元的形状和边长按角点近似 |
| 创建集 → 高亮 → 按编号定位 → 默认值或关闭 | 非空结果可按网格内容摘要保存在本机设置中，关闭后可用左侧“集”调回。点击结果行可[定位 407](p1-a/located.jpg)。非巡览模式下点高亮保存条件 | 集合只在本机按相同文件内容恢复，不写工程或求解输入。布局、焦点、译名和大网格性能待实机对照 |
| 作业预检 → 定位 → 修复后重检 | [提交报告](p1-a/blocked.jpg)列出反转错误和长宽比警告。按输入网格文件全量复核，选区和高亮开关均不改变提交判据。[修复后](p1-a/repaired.jpg)只有 903 的网格质量警告 | 最小雅可比行列式或有向体积、面积非正，或受检文件无法评估时，阻断本端提交。长宽比大于 10 仅提醒。未覆盖 Exodus、一维单元及求解器专有检查 |

**定向测试**

- `mesh_ui_p1a_verify` 点查两个编号，核对区域 11 共两单元、一个错误，区域 22 共一单元、一个警告。局部选区不会清除全网格阻断。全件三单元，改变长宽比上限至 30、最短边下限至 1，联合检查高亮两个，复核平均值、最差值、集合恢复与退出清理。
- `mesh_ui_p1a_repair` 走提交入口打开报告并定位反转单元 407。去掉错误高亮仍阻断。巡览将同一路径文件中的 407 号单元前两节点由 6、5 调整为 5、6，重新读取并验证。反转错误从 1 变为 0，903 号警告仍在，未启动作业。样例缺少完整分析配置，材料、边界和网格清单等其他预检错误仍存在。未测试人工局部重划、完整模型提交或求解。

录屏采集 Qt 主窗口和对话框。工具、视口和按钮使用 Qt 鼠标事件，夹具加载、部分数值、视角及调用提交入口由巡览代码完成。未执行全量巡检。视频仅存本地，截图、两份 MSH 和测试记录可随代码管理。

```bash
cmake --build build -j4 --target gmp_ise
tour_dir=$(mktemp -d /tmp/gmp-p1a.XXXXXX)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=mesh_ui_p1a_ GMP_PART_RECORD=1 \
  GMP_SCREENSHOT_DIR="$tour_dir" ./build/gmp_ise
python3 tools/encode_part_ui_tour.py "$tour_dir" --batch P1A
```

#### P1 第二批 · TASK-015～017 部件播种、控制、单元类型与生成

以下为早期 P1 样例。当前网格入口、扩展验证和保留限制见 [R09 验收记录](p0-r09/verification.md)。

**2026-12-23**　[本地录屏](p1-b/mesh-ui-tour.mp4) · [定向测试报告](p1-b/verification.txt) · [双区梁几何](p1-b/sweep.geo) · [带孔板几何](p1-b/free.geo) · [直梁网格](p1-b/sweep.msh) · [带孔板网格](p1-b/free.msh) · [网格工具](../src/MeshControls.cpp) · [定向巡览](../tests/mesh_controls_tour.cpp)

第一批已推送 0692ba4，随后 dcf476f 移除手动切回旧视图的入口。第二批检查[进入网格模块](p1-b/entry.jpg)、同模块更换部件、生成确认与取消、生成后打开并退出验证。始终使用渐变背景，生成后保持选定方向和单元边线。单独进入可视化或结果模块可查字段。高级 Gmsh 设置仍通过专用工作窗访问。

| 任务及操作 | 本机结果 | Abaqus/CAE 2025 依据与差异 |
|---|---|---|
| TASK-015 · 种子 → 部件 | 输入近似尺寸，设置曲率、偏差和最小尺寸比例，应用预览白色种子。局部种子优先 | [全局种子](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-mgnpartbtn.htm)。R09 按采样弧长布置预览，实例可用独立尺寸。自由网格以生成结果为准 |
| TASK-015 · 种子 → 边 → 选边 → 中键或完成 | [按数量播种](p1-b/seeds.jpg)或按尺寸播种，品红显示局部种子。对边固定数量不一致会[标出冲突](p1-b/conflict.jpg)并禁用确定。取消编辑或删除预览均保留上一次确认值 | [局部种子](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-mgnedgebynobtn.htm)。R09 已测单向和双向偏置、自由、部分约束和固定，冲突取决于约束 |
| TASK-016 · 网格 → 控制 → 选区 → 中键 | 同维区域可 Shift 加选、Ctrl 移除。六面块支持结构化及扫掠。通过[重新定义扫掠路径](p1-b/path.jpg)逐区接受高亮、反向或另选边，也可按任务清单选择源面和目标面 | [网格控制](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-mgnattributescontrols.htm)与[扫掠方向](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-mgnattributessweeppath.htm)。使用 Gmsh 的有序角点映射。选两面为本端补充。带孔件[标红孔边](p1-b/hole.jpg)，禁用映射并提示切分或改用 Tet。R09 可改选六面体主导或楔形，支持相同截面平移与自底向上分层 |
| TASK-017 · 网格 → 单元类型 | 按选区与控制显示 Hex、Wedge、Tet、Quad、Tri 的可用性。切换线性和[二次阶次](p1-b/type.jpg)，显示生成、MSH 读取及求解状态，提示厚度划分与体积锁定风险 | [单元类型与选区](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-mgnattributestype.htm)。分析族仅供查询。未验证的求解器、积分、非协调与杂交选项禁用。R09 增测 WEDGE6、QUAD4、TRI3、HEX27 生成和回读 |
| TEST-009 · 网格 → 部件 → 是 | 取消不写文件。确认后检查[双区直梁](p1-b/hex.jpg)和[带孔板](p1-b/tet.jpg)。从输出文件独立读取类型、物理组、节点与最小雅可比行列式 | [生成网格](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-mgncreatemesh.htm)。同一部件要求形状和阶次一致。未核验逐像素布局、焦点、全部快捷键和 Abaqus 实机差异 |

**测试与范围**

- `mesh_ui_p1b_sweep` 使用已切分的 60 × 20 × 10 直梁，分界为 x = 30。全局尺寸 5，左段局部 8 等分。对边输入尺寸 3 导致 10 段冲突后取消。左段 8 × 4 × 2，右段 6 × 4 × 2，合计 112 个 HEX8。共享面核验 5 × 3 个相同的节点编号及其坐标。
- `mesh_ui_p1b_free` 使用 44 × 24 × 10 板，孔半径 5。尺寸 3，曲率偏差因子 0.035，最小尺寸比例 0.1。含 7 个面的体域无法直接映射。自由划分得到 4,143 个 TET4 和 1,152 个节点。
- 两例使用 Qt 鼠标事件点击工具、视口及确认按钮。夹具导入、部分下拉选择和数值输入由巡览设置。仅录制应用窗口与对话框。未运行全量巡检或求解。切分几何来自夹具，本次未测试交互切分。
- 局部设置按本次会话的几何身份保存。复用现有 Gmsh 生成流程，向本次作业传递边分段、曲率与有序角点参数，沿用原有尺寸预检、文件回读和物理组清单。未新增工程格式或修改求解器。R09 已将种子和路径写入现有网格设置，测过独立实例和全局尺寸重开。局部种子及路径跨复杂拓扑重开待验。

```bash
cmake --build build -j4 --target gmp_ise
tour_dir=$(mktemp -d /tmp/gmp-p1b.XXXXXX)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=mesh_ui_p1b_ GMP_PART_RECORD=1 \
  GMP_SCREENSHOT_DIR="$tour_dir" ./build/gmp_ise
python3 tools/encode_part_ui_tour.py "$tour_dir" --batch P1B
```

#### P1 第三批实施记录

[P1 第三批证据](p1-c/verification.md) · [本地视频](p1-c/cae-ui-tour.mp4)

- TASK-018 [R10](p0-r10/verification.md) 已测增量冲突、排序与引用迁移、跨步覆盖和停用、表格幅值、固支与位移、体力与压力、两组场变量和不同边界的历史请求。待连续多步求解、更多分析过程、载荷类型及输出结果核验。
- TASK-019 [R10](p0-r10/verification.md) 已测面面接触分色、交换、距离搜索、摩擦和罚参数生成、绑定及内嵌定义、宿主节点检查和阻断。待真实接触求解、绑定与内嵌输入、一般接触、小滑移及其他约束。
- TASK-020 [R11](p0-r11/verification.md) 已测两级创建、编辑、本地启动失败、终止、重新提交、远端监控和两组独立结果。已复核变形、矢量、探针、路径和时程。待远端终止及断线恢复实测、检查点续算、能量、接触压力、质量叠加和实机对照。

#### P1 第四批实施记录

[P1 第四批证据](p1-d/verification.md) · [本地视频](p1-d/cae-ui-tour.mp4)

- TASK-021 R04 已验直线角部，R05 已验拉伸合并、求交及壳。R08 已验阵列自选轴、正缩放、平面镜像、手柄、筛选及撤销。待测复杂捕捉、曲线角部裁剪、旋转扫掠放样布尔和薄壁加厚。
- TASK-022 R07 已验七种轮廓、局部方向、实体、壳、梁、桁架、膜、塑性、超弹性、超泡沫、各向异性、热参数和 CDP 输入。非实体仅关键字片段，待完整算例、曲梁、厚壁扭转和求解回读。

### 4.2 P2 工程扩展

| 任务 | 来源与前置 | 本轮 UI 任务 | 完整功能目标 |
|---|---|---|---|
| [~] TASK-023 多模型与工况 | REQ-012 · §1.1、11、13，依赖 013、020 | 同步模型上下文、工况选择和结果来源 | 复制模型后改其中一套材料，原模型及其作业结果不变。重开后按工况对比同一物理量，显示单位与来源 |
| [~] TASK-024 交互帮助与性能 | REQ-012 · §11～13，依赖 013 | 上下文帮助、进度、取消和恢复反馈 | 录制高频操作短视频。扩展分层、透明和隔离显示。以同一大工程对比打开、保存、导入、重建和结果加载耗时，提供进度与取消，取消后能继续编辑 |
| [~] TASK-025 数据互通与自动化 | REQ-012 · §11、13，依赖 020 | 导入导出、调度与脚本入口显示真实支持范围和执行结果 | 逐格式验证 CAD/CAE 导入导出并报告丢失字段。统一本地、远程、云端调度入口。脚本或 MCP 可重放一个人工建模案例并追踪结果 |

#### P2 第一批实施记录

[P2 第一批证据](p2-a/verification.md) · [本地视频](p2-a/cae-ui-tour.mp4)

- TASK-023 [R11](p0-r11/verification.md) 同库两次实算已核对结果切换、来源、时程对齐和错误单位拦截。待并排多视口、更多变量的单位识别与换算及大结果集。
- TASK-024 [R12](p0-r12/verification.md) 已测 F1、几何与网格分层、装配多选、悬停、隐藏隔离、旧工作窗回归及五项计时。待实机逐控件比对、跨层保存命名显示组、全部命令引导和客户规模长时测试。
- TASK-025 R12 已核对两个工程的独立只读进程、隔离授权、预检、幂等回放、过期拒绝、删后撤权回读与输入算例失效。已测草图 YAML 复用、部件 BREP 往返、错误阻止、取消及 MCP 读取、预检与弹性材料创建回放。R01 新增独立 MCP 进程自测，R02 已验模型切换、隔离授权写入和旧会话拒绝，R05 已验加工链的两次独立读取和隔离授权写入。R06 已验三域梁与八域零件的独立读取和隔离写入。R07 已验区域、属性及材料的独立读取与隔离写入。R08 已验装配、阵列与模型实例的独立进程读取及隔离授权写入。R09 已验两个网格场景的独立读取和隔离授权回归。R10 已验分析及接触工程重开的独立进程读取和隔离授权写入。R11 已验作业工程的两次独立进程读取、授权修改温升、重复请求回放、旧版本拒绝和撤权。后续每批保留接口并复核，待验 Windows 包、外部写入、更多格式和组合操作、远程及云端调度。

## 5. 一比一对标验收与功能用例

### 5.1 每项 UI 任务如何验收

1. **固定起点。** 选定相同语言、窗口尺寸、显示缩放、初始对象和数据，记录参考版本、章节或图号。准备正常、空选、非法选择及中途取消场景。
2. **逐步对照。** 先记 Abaqus 的操作，再走 GMP-ISE。逐项核对入口及布局、默认焦点与值、键鼠手势、选择范围、提示语义、预览与高亮、完成与回退、最终结果及再次编辑。记录额外弹窗、点击、模块跳转和手工重建步骤。正常路径不应多出强制操作。
3. **留存证据。** 对入口、操作中、确认后、取消或失败四种状态分别保留同视角截图。连续动作附步骤记录或短录屏。仅有手册文字时，标明可确认的行为，布局和未描述的响应保持待核。
4. **分别判定。** 交互结论用“对齐 / 有差异 / 待核”，功能结论用“通过 / 受阻 / 未测”。必经步骤均一致、有真实结果且再次打开可编辑时，才可勾选完整任务。底层受阻时列出最后一个成功步骤和缺失能力，保留未完成项。平台样式、译文、单位及业务校验差异单列说明。

| 记录示例 | 基准行为 | GMP-ISE 实测与证据 | 交互 / 功能 | 差异跟踪 |
|---|---|---|---|---|
| TASK-003 · TEST-002 | 折线中键收尾，第二次中键退工具。撤销只退最近一段 | [录屏第一段](p0-a/part-ui-tour.mp4) | 对齐 / 通过 | 两次中键分别结束线链和退出工具 |
| TASK-006、007 · TEST-004 | 选面、定向、画圆、完成、翻向、贯穿 | [方向预览](p0-b/direction.jpg) · [贯穿结果](p0-b/hole.jpg) | 待核 / 通过 | R05 补测有效到面、盲孔与失效重选，见 [R05 索引](p0-r05/verification.md) |
| TASK-008、009 · TEST-005 | 中点和直边定义切面，最终确认切分 | [切面](p0-b/partition.jpg) · [体积复核](p0-b/verification.txt) | 有差异 / 通过 | R01 已去除额外确认。[R06](p0-r06/verification.md) 已验翼缘两次切分、引用恢复与共节点，待实机复核 |
| TASK-010 · TEST-006 | 中键结束体域选择，管理器反查指派 | [重叠](p0-b/overlap.jpg) · [管理器](p0-b/manager.jpg) | 有差异 / 通过 | [R07](p0-r07/verification.md) 已验同部件三域、主截面覆盖及抑制、材料和截面失效修复。重叠仍阻断 MOOSE 提交 |
| TASK-011 · TEST-007 | 应用留窗，自动错位，双击编辑实例 | [错位](p0-c/offset.jpg) · [编辑](p0-c/edit.jpg) | 有差异 / 通过 | [R08](p0-r08/verification.md) 已验独立实例、单层模型实例、通孔错位、手柄和镜像 |
| TASK-012 · TEST-007 | 以单个实例预览 2 × 3，取消后仍为一个，确认后共六个 | [预览](p0-c/pattern.jpg) · [确认](p0-c/six.jpg) | 有差异 / 通过 | [R08](p0-r08/verification.md) 已验框选、遮挡拒选、基准轴及双种子阵列 |
| TASK-013 · TEST-008 | 上游改参，父面失效后回退，再修复并另存重开 | [失败](p0-c/failure.jpg) · [重开](p0-c/beam.jpg) · [网格](p0-c/verification.txt) | 有差异 / 通过 | 限贯穿切削与一次平面二分，未验完整装配求解 |
| TASK-014 · TEST-009 | 区域与单元验证、反转定位、修复后复查 | [高亮](p1-a/highlight.jpg) · [预检](p1-a/blocked.jpg) · [复检](p1-a/repaired.jpg) | 有差异 / 反转分支通过 | [R09](p0-r09/verification.md) 增测面、边、体组、混合统计与局部加密。反转分支限 TET4，待实机分析检查 |
| TASK-015～017 · TEST-009 | 分区播种、方向、区域单元与共享节点 | [种子冲突](p1-b/conflict.jpg) · [扫掠](p1-b/path.jpg) · [回读记录](p1-b/verification.txt) | 有差异 / 双区直梁通过 | [R09](p0-r09/verification.md) 增测偏置、独立尺寸、结构化梁、通孔混合与五层楔形。待复杂扫掠与单元公式 |
| TASK-018～020 · TEST-010 | 创建分析步、修改载荷、选主次面、监控并切换结果 | [分析与作业](p1-c/verification.md) | 有差异 / 部分通过 | [R10](p0-r10/verification.md) 分析及接触输入已复查，实际连续多步与约束求解待验。作业及结果见 [R11](p0-r11/verification.md) 实测记录 |
| TASK-021～022 | 圆周阵列、弹性材料、实体与轮廓库 | [阵列和截面](p1-d/verification.md) | 有差异 / 部分通过 | [R07](p0-r07/verification.md) 已验线域截面及方向。[R08](p0-r08/verification.md) 已验双种子圆周阵列、镜像和撤销 |
| TASK-023～025 | 复制、保存、切换、对比、导入取消及建模回放 | [工程操作](p2-a/verification.md) | 有差异 / 部分通过 | 原片使用独立文件。[R02](p0-r02/verification.md) 已替换为同库模型，云端未测 |

### 5.2 真实功能场景

以下为完整验收设计。A 批已覆盖 TEST-003 主流程和 TEST-002 的部分操作。B 批覆盖 TEST-004 的贯穿主流程、TEST-005 的单次平面切分和 TEST-006 的双体指派、漏配及重叠。C 批覆盖 TEST-007 从属实例与 TEST-008 工字梁指定特征链。P1 前两批验证了 TEST-009 的反转与切分直梁分支。第三批已核对 TEST-010 的输入片段、预检和历史结果，尚未做两次真实提交。旧工程 TEST-001 已在 R02 用历史双部件工程和重名夹具验证，待客户样本复验。尺寸采用 mm，方便复算。测试工程分别构造，避免一条长流程中前序失败遮蔽后续问题。

| 用例 | 操作 | 通过判据 |
|---|---|---|
| TEST-001 旧工程与归属 | 打开含两个部件、独立草图和历史特征的旧工程，改名、另存、重开 | 只有一个默认模型。能确定归属的特征位于正确部件下，无法判断的记录仍可见。ID 和引用保持，树与文档一致 |
| TEST-002 连续绘制与框选 | 画四边闭合多段线，拖动一个角。另画一条跨过选择框的线，用默认模式和“仅内部”分别框选。添加相互冲突的尺寸 | 四角保持重合。默认时跨框线入选，“仅内部”时排除。合法批量约束生效，冲突可定位并撤销。另留一个开口时，实体拉伸前提示缺口 |
| TEST-003 三矩形工字形 | 上下翼缘各宽 60、厚 10，总高 100。居中宽 10 的腹板向上下翼缘各伸入 5。裁去内部线段，撤销、重做，拉伸 200 | 得到一条无内部残线的闭合外轮廓。截面积为 2 × 60 × 10 + 10 × 80 = 2,000 mm²，未开孔实体体积为 400,000 mm³ |
| TEST-004 选面加工与失效 | 在长方体 YZ 端面选边定向、画圆、翻转后向内贯穿。再测试两个轮廓仅一个能到达指定面。抑制生成父面的特征后恢复 | 切削沿 X 轴，孔贯穿目标体。非法轮廓单独标明，失败不留下半成品。父面消失时能定位子特征，恢复或重选后可重建 |
| TEST-005 同部件切分 | 对 TEST-003 的无孔工字梁沿上下翼缘内侧平面各切一次，再抑制和恢复最后一次切分 | 始终为一个 Part。两次切分后为三个可选择的 Cell，体积之和仍为 400,000 mm³。抑制后失效引用可见，恢复后重新校验 |
| TEST-006 铜钢分区 | 长方体等分成两个 Cell，分别通过实体截面指派铜、钢。划网并生成输入。依次制造漏配、同域重复主截面、将实体截面指派给面 | 两体组均非空且互不串用，输入中两材料的 block 与可视区域一致。漏配提示位置，重叠显示黄色并提示实际生效规则，维度不符时不可选。同域的热膨胀与应力计算对象可共存 |
| TEST-007 重复实例 | 试放两个同源实例，检查自动错位与原位警告。另从一个实例按 2 × 3 阵列，数量含种子，移动其中一个 | 阵列共六个实例、一个源部件。其余五个位置不变。重开后变换和区域归属一致，修改源部件后六个实例同步更新 |
| TEST-008 综合交接 | 工字梁腹板开孔、分区、指派两种截面、装配、划网并保存。重开后将长度从 200 改为 240，再另存重开 | 孔和分区能重建，实例保留各自变换。旧网格和输入不能冒充当前版本。重划后逐区核对材料，引用歧义必须要求重选，历史作业仍可追溯 |
| TEST-009 网格质量 | 对切分后的直梁指定扫掠方向与边种子。另导入含已知反转单元的测试网格并尝试提交 | 前者核对单元类型、共享界面节点与区域。后者能按编号定位并阻止提交，修复、重检后解除对应阻断 |
| TEST-010 分析到结果 | 在支持的分析配置中设置分步载荷、区域场输出和反力时程，核对生成输入。改载荷再提交一次 | 输出范围和频率与配置一致，两次作业的输入、网格、日志、曲线及场结果分别可查。切换历史结果不覆盖当前模型 |

### 5.3 验证安排

- 优先复用 [MainWindow 巡览步骤](../src/MainWindow.cpp) 中的 `model_tree_projection_contract`、`sketch_nested_loop_hole_extrude`、`section_assignment_contract`、`assembly_instance_contract`。它们提供相邻功能的回归依据，新增场景需补独立夹具和断言。
- 按 [AGENTS.md](../AGENTS.md) 每次代码修改只选直接相关的 1～2 个定向用例。缺用例先补。涉及数据合同时用定向 CTest，原生会话和输入可分别参考 `gmp_native_session`、`gmp_native_input`。仅在明确要求时进行全量巡检。
- 每项完成后记录工程样例、实际操作、期望与实测差异、对应巡览或 CTest 名称。涉及输入的任务同时保留体组与生成输入的对照记录。

## 6. 风险与待确认问题

| 待确认问题 | 建议决策与风险控制 | 建议确认方 / 时点 |
|---|---|---|
| 旧工程中仅按名称关联的草图或特征如何归属？ | 只自动迁移唯一匹配项，歧义项列清单供人工关联。用旧工程副本验证另存和重开，避免同名误挂 | 工程存储、建模负责人 / A 批前 |
| 重建后如何识别同一面或 Cell？ | 以来源特征及几何关系复核，不单靠临时编号。分裂、合并或多解时标明受影响指派。先验证改长度、抑制切分、删除父面三种变化 | 几何、网格负责人 / B 批前 |
| 首版必须支持哪些切分与阵列形式？ | 建议 P0 先完成平面切体和双方向线性阵列，自动切分、边面切分及圆周阵列排入 P1。若首个业务样例依赖这些操作，再提前对应子项 | 产品、工程用户 / 排期前 |
| 哪些质量指标和单元配置允许提交？ | 明确反转、退化和无法评估的处理规则，按单元类型及应用档案确定阈值。C3D8、C3D8R 等仅作对照名，需单独验证积分方案和求解支持 | 网格、求解负责人 / P1 前 |

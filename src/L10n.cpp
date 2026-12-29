#include "gmp/L10n.h"

#include <QAbstractButton>
#include <QAction>
#include <QComboBox>
#include <QDockWidget>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QHash>
#include <QSettings>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolBar>
#include <QTreeWidget>
#include <QVector>
#include <QWidget>

namespace gmp {
namespace l10n {
namespace {

// 英 -> 中 字典: 键为界面英文原文, 未收录的文本不会被翻译
const QHash<QString, QString>& zh_dict() {
  static const QHash<QString, QString> dict = {
      // ===== 菜单 =====
      {"File", "文件"},
      {"New Project", "新建项目"},
      {"Open...", "打开…"},
      {"Open Project...", "打开项目..."},
      {"Save Project", "保存项目"},
      {"Save Project As...", "项目另存为..."},
      {"Project saved.", "项目保存成功。"},
      {"Project saved as.", "项目另存为成功。"},
      {"Recent Projects", "最近项目"},
      {"Clear Recent", "清空最近记录"},
      {"Export Debug Bundle...", "导出调试包..."},
      {"Save Screenshot...", "保存截图..."},
      {"Model", "模型"},
      {"Edit Properties...", "编辑属性..."},
      {"Sync Model -> MOOSE Input", "同步模型到 MOOSE 输入"},
      {"Mesh", "网格"},
      {"Generate Mesh", "生成网格"},
      {"Preview Mesh...", "预览网格..."},
      {"Job", "作业"},
      {"Run", "运行"},
      {"Check Input", "检查输入"},
      {"Stop", "停止"},
      {"Demos", "演示案例"},
      {"Load V01 Uniaxial Tension", "载入 V01 单轴拉伸"},
      {"Run V01 Uniaxial Tension", "运行 V01 单轴拉伸"},
      {"Settings", "设置"},
      {"Tools", "工具"},
      {"Help", "帮助"},
      {"About GMP-ISE", "关于 GMP-ISE"},
      {"User Manual", "用户手册"},
      {"Contents", "目录"},
      {"Search", "搜索"},
      {"Search manual pages...", "搜索手册内容…"},
      {"Type a keyword to search the manual.", "输入关键词以搜索手册全文。"},
      {"No results found.", "未找到匹配结果。"},
      {"Search data is not available.", "搜索数据不可用。"},
      {"%1 hits", "命中 %1 次"},
      {"%1 page(s) matched.", "匹配到 %1 个页面"},
      {"The user manual is not available in this build "
       "(Qt Help missing or manual not generated).",
       "当前构建未包含用户手册（缺少 Qt Help 或手册未生成）。"},
      {"Language", "语言"},
      {"Chinese", "中文"},
      {"English", "English"},
      {"Toolbars", "工具栏"},
      {"Project", "项目"},
      {"Edit", "编辑"},
      {"Display", "显示"},
      {"Display Group", "显示工具组"},
      {"Cycle Display Mode", "切换显示方式"},
      {"Clear Selection", "清除选择"},
      {"Play the time-step animation.", "播放时间步动画"},
      {"Pause the time-step animation.", "暂停时间步动画"},
      {"Stop playback and return to the first time step.",
       "停止播放并回到第一个时间步"},
      {"Step backward one time step.", "后退一个时间步"},
      {"Step forward one time step.", "前进一个时间步"},
      {"Reset Tool Layout", "恢复默认工具布局"},
      {"Tool layout reset to default.", "已恢复默认工具布局。"},
      // ===== 模块页签 =====
      {"Part", "部件"},
      {"Property", "属性"},
      {"Material", "材料"},
      {"Section", "截面"},
      {"Assembly", "装配"},
      {"Step", "分析步"},
      {"Interaction", "相互作用"},
      {"Load", "载荷"},
      {"Sketch", "草图"},
      {"Sketches", "草图"},
      {"Features", "特征"},
      {"Datums", "基准"},
      {"Mesh Module", "网格模块"},
      {"Job Module", "作业模块"},
      {"Visualization", "可视化"},
      {"Results", "结果"},
      {"Input Cases", "输入算例"},
      // ===== 模型树根节点（仅显示层翻译；数据查找走 kKindRole）=====
      {"Parts", "部件"},
      {"Materials", "材料"},
      {"Sections", "截面"},
      {"Physics", "物理"},
      {"BC", "边界条件"},
      {"Loads", "载荷"},
      {"Interactions", "相互作用"},
      {"InteractionProperties", "相互作用属性"},
      {"Constraints", "约束"},
      {"Selections", "选择集"},
      {"Functions", "函数"},
      // ===== 面板标题与通用按钮 =====
      {"Model Tree", "模型树"},
      {"Object", "对象"},
      {"Status", "状态"},
      {"Result / Job", "结果 / 作业"},
      {"Filter model objects...", "按名称筛选模型对象..."},
      {"Filter jobs and results...", "按名称筛选作业和结果..."},
      {"Clear model filter", "清除模型筛选"},
      {"Clear results filter", "清除结果筛选"},
      {"Viewport", "视口"},
      {"Plot Preview", "曲线预览"},
      {"Table Preview", "表格预览"},
      {"Current Module", "当前模块"},
      {"Module:", "模块:"},
      {"Project:", "项目:"},
      {"App:", "应用:"},
      {"Object:", "当前对象:"},
      {"Untitled", "未命名"},
      {"Unselected", "未选择"},
      {"Not configured", "未配置"},
      {"Select the active MOOSE application profile.",
       "选择当前 MOOSE 应用档案。"},
      {"No application profile directory was found.", "未找到应用档案目录。"},
      {"Select the active work module.", "选择当前工作模块。"},
      {"Current project (read-only).", "当前项目（只读）。"},
      {"Select the active object for the current module.",
       "选择当前模块的活动对象。"},
      {"No object selector is available in this context.",
       "当前上下文没有可选择的对象。"},
      {"Add", "添加"},
      {"Duplicate", "复制"},
      {"Rename", "重命名"},
      {"Remove", "删除"},
      {"Refresh", "刷新"},
      {"Open", "打开"},
      {"Reload", "重新加载"},
      {"Load Selected", "加载所选"},
      {"Retry", "重试"},
      {"Open Log", "打开日志"},
      {"Open Result", "打开结果"},
      {"Open Mesh Workspace", "打开网格工作窗"},
      {"Open Job Workspace", "打开作业工作窗"},
      {"Open Sketch Editor", "打开草图编辑器"},
      {"Open Part Editor", "打开部件编辑器"},
      {"Open Results Workspace", "打开结果工作窗"},
      {"Expand All", "全部展开"},
      {"Collapse All", "全部折叠"},
      {"Refresh Results", "刷新结果"},
      {"Open Visualization Workspace", "打开可视化工作窗"},
      {"Open Module Workspace", "打开模块工作窗"},
      {"Focus Viewport", "聚焦视口"},
      {"Apply", "应用"},
      {"Clear", "清除"},
      {"Pick", "拾取"},
      {"Pick Output", "选择输出"},
      {"Select a job to view details.", "选择一个作业查看详情。"},
      {"No results yet.", "暂无结果。"},
      {"No quick actions", "暂无快捷操作"},
      // ===== 模块页按钮 =====
      {"Open Parts Root", "打开根节点"},
      {"Open Part Root", "打开根节点"},
      {"New Part", "新建部件"},
      {"Open Gmsh Panel", "网格面板"},
      {"Open Mesh Module", "打开网格模块"},
      {"Open Job Module", "打开作业模块"},
      {"Open Materials Root", "打开根节点"},
      {"New Material", "新建材料"},
      {"New CDP Material", "CDP 材料"},
      {"Import Exodus Mesh...", "导入 Exodus 网格..."},
      {"Import Exodus Mesh", "导入 Exodus 网格"},
      {"Open Property Editor", "属性编辑器"},
      {"Open Sections Root", "打开根节点"},
      {"New Solid Section", "新建实体截面"},
      {"Open Mesh Root", "打开根节点"},
      {"Open Assembly", "打开装配"},
      {"Create Assembly Alias", "创建装配别名"},
      {"Open Assembly Root", "打开根节点"},
      {"Create Instance", "创建实例"},
      {"Build Assembly", "构建装配"},
      {"Open Steps Root", "打开根节点"},
      {"Add Static Step", "静力步"},
      {"Add Transient Step", "瞬态步"},
      {"Add Steady Step", "添加稳态分析步"},
      {"Open Interactions Root", "打开根节点"},
      {"Add Interaction", "相互作用"},
      {"Add Tie Interaction", "添加绑定约束"},
      {"Add Surface Contact", "面接触"},
      {"Open Loads Root", "打开根节点"},
      {"Add Generic Load", "通用载荷"},
      {"Add Body Force", "添加体力"},
      {"Add Surface Pressure", "面压力"},
      {"Open BC Root", "边界条件"},
      // ===== 草图/特征 (WS0 骨架) =====
      {"New Sketch", "新建草图"},
      {"Open Selected Sketch", "打开所选草图"},
      {"Open Sketches Root", "打开草图根节点"},
      {"No sketches yet. Click 'New Sketch' above to create one.",
       "暂无草图，点击上方「新建草图」创建。"},
      {"Select a sketch first.", "请先选择一个草图。"},
      {"Select sketch for the new part:", "为新部件选择草图:"},
      {"No sketches yet. Create a sketch in the Sketch module first.",
       "暂无草图。请先在草图模块中创建草图。"},
      {"Create and manage 2D sketches on the XY plane. Parts reference sketches as the basis for feature operations (extrude, revolve, ...).",
       "在 XY 平面上创建和管理 2D 草图。部件以草图为基础进行特征操作 (拉伸、旋转等)。"},
      {"Open the selected sketch for editing (2D view; drawing tools land in WS1).",
       "打开所选草图进行编辑 (2D 视图; 绘制工具将在 WS1 实装)。"},
      {"Feature Operations", "特征操作"},
      {"Extrude", "拉伸"},
      {"Revolve", "旋转"},
      {"Sweep", "扫掠"},
      {"Loft", "放样"},
      {"Cut Feature", "切除"},
      {"Fillet/Chamfer", "圆角/倒角"},
      {"Planned in WS3.", "计划在 WS3 实装。"},
      {"Feature operations land in WS3.", "特征操作将在 WS3 实装。"},
      // ===== 草图编辑工具区 (WS1) =====
      {"Tools:", "工具:"},
      {"Select", "选择"},
      {"Move", "移动"},
      {"Line", "直线"},
      {"Circle", "圆"},
      {"Arc", "圆弧"},
      {"Delete", "删除"},
      {"Constraints:", "约束:"},
      {"Horizontal", "水平"},
      {"Vertical", "竖直"},
      {"Parallel", "平行"},
      {"Perpendicular", "垂直"},
      {"Coincident", "重合"},
      {"Dimension:", "尺寸:"},
      {"Add Distance", "添加距离"},
      {"Add Radius", "添加半径"},
      {"Finish Edit", "完成编辑"},
      {"Rectangle", "矩形"},
      {"Undo", "撤销"},
      {"Redo", "重做"},
      {"Cursor: --", "光标: --"},
      {"Selection: shape by default; Option/Alt = sub-entity; Shift = multi-select.",
       "选择粒度：默认完整图形；Option/Alt 选择子图元；Shift 多选。"},
      // ===== 部件特征面板 (WS3) =====
      {"Part Features", "部件特征"},
      {"Create 3D features from closed sketch profiles: extrude, revolve, loft and sweep. The result is imported into the mesh model and can be written to a BREP file.",
       "从闭环草图轮廓创建 3D 特征: 拉伸、旋转、放样、扫掠。结果会导入网格模型, 并可写出 BREP 文件。"},
      {"Sketch:", "草图:"},
      {"Distance:", "距离:"},
      {"Extrude along +Z", "沿 +Z 拉伸"},
      {"Extrude the closed profile along +Z; a negative distance reverses the direction.",
       "沿 +Z 拉伸闭环轮廓; 负距离反向。"},
      {"Profile sketch (also used by Revolve).", "轮廓草图 (旋转功能共用)。"},
      {"Angle:", "角度:"},
      {"Revolve about Y axis", "绕 Y 轴旋转"},
      {"Revolve the profile about the Y axis through the origin. The profile must not intersect the axis.",
       "绕经过原点的 Y 轴旋转轮廓。轮廓不得与轴相交。"},
      {"First section:", "第一截面:"},
      {"Second section:", "第二截面:"},
      {"Section 2 Z lift:", "第二截面 Z 抬升:"},
      {"Z lift:", "Z 抬升:"},
      {"Loft (solid)", "放样 (实体)"},
      {"Loft a solid between two sections; the second section is lifted by the Z offset.",
       "在两个截面之间放样出实体; 第二截面按 Z 偏移抬升。"},
      {"Z lift applied to the second section.", "应用于第二截面的 Z 抬升。"},
      {"Profile sketch:", "轮廓草图:"},
      {"Path sketch:", "路径草图:"},
      {"Sweep profile along path", "沿路径扫掠轮廓"},
      {"Path sketch must be a single connected chain of lines/arcs.",
       "路径草图必须是单条连通的线/弧链。"},
      {"Add Thermal Source", "热源"},
      {"Generate 2D Mesh", "生成 2D 网格"},
      {"Generate 3D Mesh", "生成 3D 网格"},
      {"Generate & Submit", "生成并提交"},
      {"Prepare Workflow Defaults", "补齐流程默认节点"},
      {"Sync to Input", "同步到输入"},
      {"Submit (Mesh + Sync + Run)", "提交 (网格+同步+运行)"},
      {"Open Visualization Tab", "打开可视化页签"},
      {"Show Plot Preview", "显示曲线预览"},
      {"Show Table Preview", "显示表格预览"},
      {"Open Viewport", "打开视口"},
      {"Open Plot", "打开曲线"},
      {"Open Table", "打开表格"},
      {"Open Results Root", "打开根节点"},
      {"Refresh List", "刷新列表"},
      {"Open in Viewer", "在视图中打开"},
      {"Open as Text", "以文本打开"},
      {"Open Job Log", "打开作业日志"},
      {"Sync Model to Input", "同步模型到输入"},
      // ===== PropertyEditor =====
      {"General", "常规"},
      {"Parameters", "参数"},
      {"Validation", "校验"},
      {"Preview", "预览"},
      {"Kind", "类型"},
      {"Status", "状态"},
      {"Name", "名称"},
      {"Summary", "摘要"},
      {"Quick Parameters", "快捷参数"},
      {"Advanced Parameters", "高级参数"},
      {"Add Param", "添加"},
      {"Remove Param", "移除"},
      {"Apply Groups", "应用分组"},
      {"Template", "模板"},
      {"Apply Template", "应用模板"},
      {"Restore Type Defaults", "恢复类型默认值"},
      {"Overwrite template-controlled fields with their default values; group assignments are kept.",
       "用默认值覆盖模板控制的参数；分组指派保持不变。"},
      {"Type Defaults", "类型默认值"},
      {"Template Info", "模板说明"},
      {"Validation Summary", "校验汇总"},
      {"Go To Node", "跳转到节点"},
      {"Current Type Only", "仅当前类型"},
      {"Only With Issues", "仅显示问题项"},
      {"Properties updated.", "属性已更新。"},
      {"Select an editable model object first.", "请先选择可编辑的模型对象。"},
      // ===== GmshPanel =====
      {"Gmsh Panel", "Gmsh 面板"},
      {"Model", "模型"},
      {"Geometry", "几何"},
      {"Open Geometry", "打开几何"},
      {"Clear Model", "清空模型"},
      {"Auto mesh after import", "导入后自动剖分"},
      {"Auto reload geometry on project load", "打开项目时自动重载几何"},
      {"Entities", "实体"},
      {"Primitives", "几何基元"},
      {"Add Primitive", "添加基元"},
      {"Transform", "变换"},
      {"Translate", "平移"},
      {"Rotate", "旋转"},
      {"Scale", "缩放"},
      {"Boolean", "布尔运算"},
      {"Fuse", "布尔合并"},
      {"Cut", "剪切"},
      {"Intersect", "交"},
      {"Remove Object", "删除对象"},
      {"Remove Tool", "删除工具"},
      {"Physical Groups", "物理组"},
      {"Physical Groups & Fields", "物理组与网格场"},
      {"Update Selected", "更新所选"},
      {"Delete Selected", "删除所选"},
      {"Clear Stage Filter", "取消视口筛选"},
      {"Mesh Fields", "网格场"},
      {"Apply Field", "应用场"},
      {"Clear Fields", "清除场"},
      {"Mesh Size", "网格尺寸"},
      {"Generate Dim", "生成维度"},
      {"Entity Size", "实体尺寸"},
      {"Element Order", "单元阶数"},
      {"High-Order", "高阶优化"},
      {"MSH Version", "MSH 版本"},
      {"Algorithm 2D", "2D 算法"},
      {"Algorithm 3D", "3D 算法"},
      {"Recombine (quad/hex)", "重组 (四边形/六面体)"},
      {"Smoothing", "光顺"},
      {"Optimize Mesh", "优化网格"},
      {"Mesh Output", "网格输出"},
      {"Export Geometry", "导出几何"},
      {"Use Sample Box", "使用示例盒"},
      // ===== MoosePanel =====
      // "Jobs" 一词多义：模型树/结果导航根节点译“作业”，
      // 作业工作窗页签改用 "Job List" 键，避免互相覆盖。
      {"Jobs", "作业"},
      {"Job List", "作业列表"},
      {"MOOSE Setup", "MOOSE 设置"},
      {"MOOSE Panel", "MOOSE 面板"},
      {"Case Setup", "算例设置"},
      {"Execution", "执行配置"},
      {"Input", "输入文件"},
      {"Log", "运行日志"},
      {"Paths", "路径"},
      {"Executable", "可执行文件"},
      {"Input File", "输入文件"},
      {"Work Dir", "工作目录"},
      {"Mesh File", "网格文件"},
      {"Insert Mesh Block", "插入网格块"},
      {"Insert BCs From Groups", "由物理组生成边界"},
      {"Use mpiexec", "使用 mpiexec"},
      {"MPI Ranks", "MPI 进程数"},
      {"Runner", "运行器"},
      {"Extra Args", "额外参数"},
      {"Input Editor", "输入编辑器"},
      {"Input Mode", "输入模式"},
      {"Structured (read-only)", "结构化（只读）"},
      {"Expert (Custom Blocks)", "专家（自定义块）"},
      {"Manual (legacy)", "手工（兼容模式）"},
      {"Auto-detect MOOSE executable", "自动检测 MOOSE 可执行文件"},
      {"Input file path (*.i)", "输入文件路径 (*.i)"},
      {"Working directory (optional)", "工作目录 (可选)"},
      {"Path to mesh file (.msh)", "网格文件路径 (.msh)"},
      {"No boundary groups yet. Generate or sync a mesh first.",
       "尚未检测到边界分组，请先生成或同步网格。"},
      {"Extra args (e.g. --n-threads=4)", "额外参数 (如 --n-threads=4)"},
      {"No generated input. Configure and sync the Model Tree, or apply a "
       "template.",
       "暂无生成的输入。请配置并同步模型树, 或应用模板。"},
      {"Sync the Model Tree to view block provenance and mapping details.",
       "同步模型树以查看块来源与映射详情。"},
      {"(no job submitted)", "（尚未提交作业）"},
      {"submitting...", "提交中..."},
      {"submit failed", "提交失败"},
      {"Validate & Preview Merge", "校验并预览合并"},
      {"Generated Input", "生成输入"},
      {"Custom Blocks", "自定义块"},
      {"Generation Report", "生成报告"},
      {"Diff", "差异"},
      {"Merged Input", "合并输入"},
      {"Expert Merge Preview", "专家扩展合并预览"},
      {"Workflow Validation Report", "工作流校验报告"},
      {"Validate Workflow", "校验工作流"},
      {"Severity", "级别"},
      {"Object", "对象"},
      {"Field", "字段"},
      {"Message", "说明"},
      {"Locate", "定位"},
      {"Write Input", "写出输入"},
      {"Export Job Snapshot", "导出任务快照"},
      {"Remote Job (via LIMS Facade)", "远程作业 (经 LIMS Facade 提交)"},
      {"Server", "服务器"},
      {"Project ID", "项目 ID"},
      {"Submit Job", "提交作业"},
      {"Refresh Status", "刷新状态"},
      {"Open Remote Artifact", "打开远程制品"},
      {"Remote Artifacts", "远程制品"},
      {"Download && Open", "下载并打开"},
      {"Close", "关闭"},
      // ===== VtkViewer =====
      {"Scalar", "标量"},
      {"View", "视图"},
      {"Slice", "切片"},
      {"Time", "时间"},
      {"Vector", "向量"},
      {"Vector arrays", "向量数组"},
      {"Deformation", "变形"},
      {"Probe", "探针"},
      {"Plot", "曲线"},
      {"Table", "表格"},
      {"Faces", "面"},
      {"Edges", "边"},
      {"Shell", "外壳"},
      {"Nodes", "节点"},
      {"Quality", "质量"},
      {"Scalar Bar", "色标条"},
      {"Bar Pos", "色标位置"},
      {"Preset", "色标"},
      {"Repr", "显示方式"},
      {"Auto Range", "自动范围"},
      {"Axes", "坐标轴"},
      {"Outline", "外框"},
      {"Clear Filters", "清除过滤器"},
      {"Apply View", "应用视角"},
      {"Auto Refresh", "自动刷新"},
      {"Enable Deformation", "启用变形"},
      {"Enable Probe", "启用探针"},
      {"Variables", "变量"},
      {"VectorPostprocessors", "向量后处理"},
      {"Outputs", "输出"},
      {"Open Visualization", "打开可视化"},
      // ===== MainWindow 模块页 =====
      {"Current entries:", "当前条目:"},
      {"Double click item to jump to model tree.", "双击条目跳转到模型树。"},
      {"Open Selected part", "打开所选"},
      {"Open Selected material", "打开所选"},
      {"Open Selected section", "打开所选"},
      {"Open Selected step", "打开所选"},
      {"Open Selected interaction", "打开所选"},
      {"Open Selected load", "打开所选"},
      {"Open Selected Assembly Instance", "打开所选"},
      {"Manage part-level entities. Use Part Features below to turn a sketch into 3D (extrude, revolve, loft, sweep); the result is meshed and shown in the viewport.",
       "管理部件级实体。使用下方\"部件特征\"将草图变为 3D (拉伸、旋转、放样、扫掠), 结果会自动划分网格并显示在视口。"},
      {"Create material definitions, tune constitutive laws, and keep properties ready for sections.",
       "创建材料定义、调整本构关系, 并为截面准备好属性。"},
      {"Create section assignments to bind materials and options to part regions or sets.",
       "创建截面指派, 将材料与选项绑定到部件区域或集合。"},
      {"Combine and instantiate parts into assembly-level units, then map mesh/topology for job-level binding.",
       "将部件组合实例化为装配级单元, 并映射网格/拓扑以供作业级绑定。"},
      {"Create analysis steps, control time integration and execution options in the current model setup.",
       "创建分析步, 控制当前模型设置中的时间积分与执行选项。"},
      {"Setup contact, ties, and other coupling behaviors between sets/parts.",
       "设置集合/部件之间的接触、绑定及其他耦合行为。"},
      {"Create loads, body forces, pressure and thermal sources and map them to mesh groups.",
       "创建载荷、体力、压力与热源, 并将其映射到网格分组。"},
      {"Control tabs live in this side panel; the viewport stays clean for the 3D scene.",
       "控制页签位于此侧边栏; 视口保持简洁以展示 3D 场景。"},
      {"Review generated outputs and quickly open results in the viewer.",
       "查看生成的输出, 并在视图中快速打开结果。"},
      {"No parts yet. Click 'New Part' above to create one.",
       "暂无部件，点击上方「新建部件」创建。"},
      {"No materials yet. Click 'New Material' above to create one.",
       "暂无材料，点击上方「新建材料」创建。"},
      {"No sections yet. Click 'New Solid Section' above to create one.",
       "暂无截面，点击上方「新建实体截面」创建。"},
      {"No parts available for assembly yet.", "暂无可用于装配的部件。"},
      {"No part entries available for assembly.", "暂无可用于装配的部件条目。"},
      {"No assembly instances yet. Click 'Create Instance' above to create one.",
       "暂无装配实例，点击上方「创建实例」创建。"},
      {"Instance", "实例"},
      {"Translation", "平移"},
      {"Rotation (degrees, X → Y → Z)", "旋转（角度，X → Y → Z）"},
      {"Scale", "缩放"},
      {"Visible", "可见"},
      {"Order", "顺序"},
      {"No steps yet.", "暂无分析步。"},
      {"No steps yet. Click 'Add Static Step' above to create one.",
       "暂无分析步，点击上方「静力步」创建。"},
      {"No interactions yet. Click 'Add Interaction' above to create one.",
       "暂无相互作用，点击上方「相互作用」创建。"},
      {"No loads yet. Click 'Add Generic Load' above to create one.",
       "暂无载荷，点击上方「通用载荷」创建。"},
      {"No step blocks yet.", "暂无分析步块。"},
      {"Step sequence preview (Executioner uses first step; remaining shown for check):",
       "分析步序列预览 (Executioner 使用第一个分析步; 其余仅供检查):"},
      {"Add Step Preset: steady", "预设: steady"},
      {"Plot Preview (from active dataset)", "曲线预览 (来自当前数据集)"},
      {"Table Preview (from active dataset)", "表格预览 (来自当前数据集)"},
      {"Tip: full visualization is in Visualization module.",
       "提示: 完整可视化功能位于“可视化”模块。"},
      {"Select a result item for quick preview.", "选择结果条目以快速预览。"},
      {"No file path for this result.", "此结果没有文件路径。"},
      {"Job/Message Console", "作业/消息控制台"},
      {"Job Log", "作业日志"},
      {"Project: Untitled", "项目: 未命名"},
      {"Saved", "已保存"},
      {"Modified", "已修改"},
      {"(None)", "(空)"},
      // ===== 表头 =====
      {"Start", "开始"},
      {"Duration", "耗时"},
      {"Exec", "程序"},
      {"Result", "结果文件"},
      {"Key", "键"},
      {"Value", "值"},
      {"Node", "节点"},
      {"Issues", "问题"},
      {"Dim", "维度"},
      {"Tag", "标识"},
      {"Elements", "单元数"},
      // ===== 通用下拉项/标签 =====
      {"All", "全部"},
      {"New", "新建"},
      {"Type", "类型"},
      {"Group", "组"},
      {"Groups", "分组"},
      {"Entity", "实体"},
      {"Mode", "模式"},
      {"Variable", "变量"},
      {"Function", "函数"},
      {"Boundary", "边界"},
      {"Templates", "模板"},
      {"Reset", "重置"},
      {"Front", "前视"},
      {"Right", "右视"},
      {"Top", "顶视"},
      {"Iso", "轴测"},
      {"Local", "本地"},
      {"Remote", "远程"},
      {"Automatic", "自动"},
      {"Auto", "自动"},
      {"Linear (1)", "线性 (1)"},
      {"Quadratic (2)", "二次 (2)"},
      {"Cubic (3)", "三次 (3)"},
      {"Quartic (4)", "四次 (4)"},
      {"High-Order Optimize: Off", "高阶优化: 关"},
      {"High-Order Optimize: Simple", "高阶优化: 简单"},
      {"High-Order Optimize: Elastic", "高阶优化: 弹性"},
      {"High-Order Optimize: Fast Curving", "高阶优化: 快速曲面化"},
      {"Solver (.e/.exo)", "求解器 (.e/.exo)"},
      {"Mesh (.msh)", "网格 (.msh)"},
      {"Text (.txt/.csv/.log/.yaml/.yml)", "文本 (.txt/.csv/.log/.yaml/.yml)"},
      // ===== PropertyEditor =====
      {"No Selection", "未选择"},
      {"Select physical groups to apply.", "选择要应用的物理组。"},
      {"Selected:", "已选:"},
      {"Selection to apply:", "待应用选择:"},
      {"Sync", "同步"},
      {"Bidirectional (Recommended)", "双向 (推荐)"},
      {"Quick Form Wins", "快捷表单优先"},
      {"Controls how Advanced Parameters sync with Quick form",
       "控制高级参数与快捷表单之间的同步方式"},
      {"No issues.", "无问题。"},
      {"No validation issues.", "无校验问题。"},
      {"Selected item preview:", "所选条目预览:"},
      {"Select a node in the model tree.", "在模型树中选择一个节点。"},
      {"Apply selection to boundary.", "将所选应用到边界。"},
      {"Apply selection to block.", "将所选应用到块。"},
      {"Apply selection to assigned volumes.", "将所选应用到指派的体。"},
      {"Boundary Groups", "边界分组"},
      {"Volume Groups", "体分组"},
      {"Physical Volumes", "物理体"},
      {"Assigned Physical Volumes", "已指派物理体"},
      {"Assigned Boundaries", "已指派边界"},
      {"Surface Pressure", "面压力"},
      {"Factor", "系数"},
      {"Component", "分量"},
      {"Use Displaced Mesh", "使用变形后网格"},
      {"Formulation", "算法"},
      {"Primary Surface", "主面"},
      {"Secondary Surface", "从面"},
      {"Friction Coefficient", "摩擦系数"},
      {"Normal Smoothing Distance", "法向平滑距离"},
      {"Tangential Tolerance", "切向容差"},
      {"Penalty", "罚参数"},
      {"Normalize Penalty", "归一化罚参数"},
      {"Available Physical Volumes", "可选物理体"},
      {"Available Boundary Groups", "可选边界分组"},
      {"Available Volume Groups", "可选体分组"},
      {"Apply Selected Volumes", "应用所选"},
      {"Apply Selected Boundaries", "应用所选边界"},
      {"Apply Selected Groups", "应用所选分组"},
      {"Select one or more physical volumes below, then apply the selection.",
       "请在下方选择一个或多个物理体，然后应用所选内容。"},
      {"Select one or more boundaries, then apply the selection.",
       "请选择一个或多个边界，然后应用所选内容。"},
      {"Select one or more volume groups, then apply the selection.",
       "请选择一个或多个体分组，然后应用所选内容。"},
      {"Choose from the available physical volumes below.",
       "请从下方的可选物理体中选择。"},
      {"Choose from the available boundary groups below.",
       "请从下方的可选边界分组中选择。"},
      {"This value is updated by Apply Selected Volumes below.",
       "该值由下方的“应用所选”按钮更新。"},
      {"Select physical volumes above and apply them to update this value.",
       "请在上方选择物理体并应用，以更新该值。"},
      {"No volume groups yet. Sync the mesh first.",
       "暂无可选物理体，先同步网格。"},
      {"No boundary groups yet. Sync the mesh first.",
       "暂无可选边界组，先同步网格。"},
      {"This value is updated by Apply Selected Boundaries below.",
       "该值由下方的“应用所选边界”按钮更新。"},
      {"Solid section assigning material.", "将材料指派给实体截面。"},
      {"New Selection from Physical Group...", "从物理组新建选择集..."},
      {"New Selection from Physical Group", "从物理组新建选择集"},
      {"Physical Surface (2D)", "物理面 (2D)"},
      {"Physical Volume (3D)", "物理体 (3D)"},
      {"Dimension", "维度"},
      {"No physical groups available; generate or import a mesh first.",
       "没有可用的物理组；请先生成或导入网格。"},
      {"(none)", "(无)"},
      {"Applies defaults for the selected type.", "应用所选类型的默认值。"},
      {"No description.", "无说明。"},
      {"Prop Names", "属性名"},
      {"Prop Values", "属性值"},
      {"Expression", "表达式"},
      {"Property Name", "属性名称"},
      {"Coupled Vars", "耦合变量"},
      {"Diffusivity", "扩散系数"},
      {"Displacements", "位移"},
      // ===== W-03a CDP 材料表单 =====
      {"Young's Modulus (MPa)", "弹性模量 (MPa)"},
      {"Poisson's Ratio", "泊松比"},
      {"Dilation Angle (deg)", "剪胀角 (度)"},
      {"Eccentricity", "偏心率"},
      {"fb0/fc0 Ratio", "双轴/单轴抗压强度比"},
      {"Tensile Meridian Ratio", "拉子午线比"},
      {"Viscosity", "黏性系数"},
      {"Tension Recovery", "受拉恢复"},
      {"Compression Recovery", "受压恢复"},
      {"Max Substeps", "最大子步数"},
      {"Compression Hardening CSV", "受压硬化 CSV"},
      {"Compression Damage CSV", "受压损伤 CSV"},
      {"Tension Stiffening CSV", "受拉刚化 CSV"},
      {"Tension Damage CSV", "受拉损伤 CSV"},
      {"Browse...", "浏览..."},
      {"Select CSV file", "选择 CSV 文件"},
      {"Displayed in MPa; stored as SI (Pa) in node parameters.",
       "以 MPa 显示；在节点参数中以 SI（Pa）存储。"},
      {"CDP Concrete (Abaqus)", "CDP 混凝土 (Abaqus)"},
      {"Abaqus CDP concrete: generates ComputeIsotropicElasticityTensor + "
       "ComputeMultipleInelasticStress + AbaqusCDPStressUpdate; E is "
       "entered in MPa and stored as SI (Pa); pick the 4 CSV curves.",
       "Abaqus CDP 混凝土：生成 ComputeIsotropicElasticityTensor + "
       "ComputeMultipleInelasticStress + AbaqusCDPStressUpdate 三件套；"
       "E 以 MPa 输入、SI（Pa）存储；请选择 4 张 CSV 曲线。"},
      // ===== W-03c 函数/BC 类型扩展 =====
      {"X Values", "X 值"},
      {"Y Values", "Y 值"},
      // ===== W-03e Step→Executioner 表单分组 =====
      {"Basic", "基本"},
      {"Solve Control", "求解控制"},
      {"Time Stepping", "时间步进"},
      {"Preconditioning", "预处理"},
      // ===== W-03b Physics action 表单 =====
      {"Physics Action", "物理场作用"},
      {"Block", "作用区域"},
      {"Strain", "应变"},
      // ===== W-03d 场/历史输出套餐表单 =====
      {"Field Output", "场输出"},
      {"Field Variables", "场输出变量"},
      {"History Output", "历史输出"},
      {"History Preset", "历史输出预设"},
      {"Reaction Force", "边界反力"},
      {"Displacement Avg", "边界平均位移"},
      {"Extremum", "场量极值"},
      {"History Boundary", "历史输出面组"},
      {"Disp Variable", "位移变量"},
      {"Extremum Variables", "极值变量"},
      {"Extremum Types", "极值类型"},
      {"Times", "输出时间"},
      {"Enable Times", "启用 Times"},
      {"Times Name", "Times 名称"},
      {"Output Files", "输出文件"},
      // ===== GmshPanel =====
      {"Summary", "摘要"},
      {"Stats", "统计"},
      {"Fields", "场"},
      {"IDs", "ID 列表"},
      {"Obj", "对象"},
      {"Tool", "工具"},
      {"Size", "尺寸"},
      {"Size X", "尺寸 X"},
      {"Size Y", "尺寸 Y"},
      {"Size Z", "尺寸 Z"},
      {"Radius", "半径"},
      {"Origin X", "原点 X"},
      {"Origin Y", "原点 Y"},
      {"Origin Z", "原点 Z"},
      {"Size/Axis X", "尺寸/轴 X"},
      {"Size/Axis Y", "尺寸/轴 Y"},
      {"Size/Axis Z", "尺寸/轴 Z"},
      {"Translate X", "平移 X"},
      {"Translate Y", "平移 Y"},
      {"Translate Z", "平移 Z"},
      {"Pivot X", "旋转原点 X"},
      {"Pivot Y", "旋转原点 Y"},
      {"Pivot Z", "旋转原点 Z"},
      {"Axis X", "旋转轴 X"},
      {"Axis Y", "旋转轴 Y"},
      {"Axis Z", "旋转轴 Z"},
      {"Center X", "缩放中心 X"},
      {"Center Y", "缩放中心 Y"},
      {"Center Z", "缩放中心 Z"},
      {"Factor X", "缩放系数 X"},
      {"Factor Y", "缩放系数 Y"},
      {"Factor Z", "缩放系数 Z"},
      {"DistMin", "最小距离"},
      {"DistMax", "最大距离"},
      {"SizeMin", "最小尺寸"},
      {"SizeMax", "最大尺寸"},
      {"Element Topology", "单元拓扑策略"},
      {"Automatic (structured when eligible)",
       "自动（条件满足时结构化）"},
      {"Triangles / Tetrahedra (general)",
       "三角形/四面体（通用）"},
      {"Structured Quads / Hexahedra (strict)",
       "结构化四边形/六面体（严格）"},
      {"Automatic may fall back to triangles/tetrahedra. Strict never falls "
       "back and requires four-sided surfaces or six-faced mapped blocks with "
       "compatible edge divisions. Extruded profiles with holes require "
       "geometry partitioning or a dedicated swept all-quad source mesh.",
       "自动模式可能回退为三角形/四面体。严格模式绝不回退，要求四边面或"
       "对边分段兼容的六面映射块体。带孔拉伸轮廓需要先做几何分区，或使用"
       "专用的全四边形源面扫掠网格。"},
      {"Ignored in strict structured mode; mapped surface constraints select "
       "the algorithm.",
       "严格结构化模式下忽略；算法由映射面约束决定。"},
      {"Ignored in strict structured mode; mapped volume constraints select "
       "the algorithm.",
       "严格结构化模式下忽略；算法由映射体约束决定。"},
      {"No geometry loaded", "未加载几何"},
      {"No model yet. Click 'Use Sample Box' or 'Open Geometry' to load one.",
       "暂无模型，点击「使用示例盒」或「打开几何」加载。"},
      {"No fields yet. Fields added for mesh sizing will be listed here.",
       "暂无场，添加场后在此列出。"},
      {"No physical groups yet. Use 'Use Sample Box' or 'Open Geometry' to "
       "load a model.",
       "暂无物理组，点击「使用示例盒」或「打开几何」加载模型。"},
      {"IDs or dim:tag (e.g. 1,2 or 2:5). Empty = all.",
       "ID 或 dim:tag (如 1,2 或 2:5)。留空 = 全部。"},
      {"Object IDs or dim:tag (e.g. 1,2 or 3:4)",
       "对象 ID 或 dim:tag (如 1,2 或 3:4)"},
      {"Tool IDs or dim:tag (e.g. 3 or 3:5)", "工具 ID 或 dim:tag (如 3 或 3:5)"},
      {"Entity IDs or dim:tag list", "实体 ID 或 dim:tag 列表"},
      {"Use dimension:tag, e.g. 3:1 or 2:1, 2:7",
       "使用“维度:编号”，例如 3:1 或 2:1、2:7"},
      {"0 — Point", "0 — 点"},
      {"1 — Curve", "1 — 线"},
      {"2 — Surface", "2 — 面"},
      {"3 — Volume", "3 — 体"},
      {"Point selection: values use 0:tag, e.g. 0:1.",
       "当前选择点：使用 0:编号，例如 0:1。"},
      {"Curve selection: values use 1:tag, e.g. 1:1.",
       "当前选择边：使用 1:编号，例如 1:1。"},
      {"Surface selection: values use 2:tag, e.g. 2:1, 2:7.",
       "当前选择面：使用 2:编号，例如 2:1、2:7。"},
      {"Volume selection: values use 3:tag, e.g. 3:1.",
       "当前选择体：使用 3:编号，例如 3:1。"},
      {"Entity Count", "实体数"},
      {"Member Entities", "成员实体"},
      {"Group Tag", "组标识"},
      {"Group tag stays unchanged when its member entities are updated.",
       "更新成员实体时，物理组标识保持不变。"},
      {"Imported Exodus set (read-only)", "导入的 Exodus 集合（只读）"},
      {"Physical groups imported from Exodus are read-only.",
       "从 Exodus 导入的物理组为只读。"},
      {"IDs or dim:tag list", "ID 或 dim:tag 列表"},
      {"Output mesh path (*.msh)", "输出网格路径 (*.msh)"},
      // ===== MoosePanel =====
      {"Auto-detect MOOSE executable", "自动检测 MOOSE 可执行文件"},
      {"Path to moose executable", "MOOSE 可执行文件路径"},
      {"Input file path (*.i)", "输入文件路径 (*.i)"},
      {"Working directory (optional)", "工作目录 (可选)"},
      {"Path to mesh file (.msh)", "网格文件路径 (.msh)"},
      {"No generated input. Configure and sync the Model Tree, or apply a template.",
       "尚未生成输入。请配置并同步模型树，或应用模板。"},
      {"No boundary groups yet. Generate or sync a mesh first.",
       "尚未检测到边界分组，请先生成或同步网格。"},
      {"Extra args (e.g. --n-threads=4)", "额外参数 (如 --n-threads=4)"},
      {"GeneratedMesh (Transient Diffusion)", "GeneratedMesh (瞬态扩散)"},
      {"FileMesh (Transient Diffusion)", "FileMesh (瞬态扩散)"},
      {"GeneratedMesh (Nonlinear Heat)", "GeneratedMesh (非线性热传导)"},
      {"GeneratedMesh (Thermo-Mechanics)", "GeneratedMesh (热-力耦合)"},
      {"FileMesh (Thermo-Mechanics)", "FileMesh (热-力耦合)"},
      // ===== VtkViewer =====
      {"No file loaded", "未加载文件"},
      {"Failed to load mesh", "加载网格失败"},
      {"Mesh preview requires libgmsh", "网格预览需要 libgmsh"},
      {"No data", "无数据"},
      {"No array selected", "未选择数组"},
      {"Invalid array", "无效数组"},
      {"vtk disabled", "VTK 已禁用"},
      {"No stats", "无统计"},
      {"No plot widget", "无曲线控件"},
      {"No table widget", "无表格控件"},
      {"No vector data loaded", "未加载向量数据"},
      {"No vector arrays (>=2 components)", "无向量数组 (>=2 个分量)"},
      {"No selectable vector array", "无可选向量数组"},
      {"Array must have 2+ components", "数组必须至少有 2 个分量"},
      {"No compatible vector data", "无兼容向量数据"},
      {"Pick: disabled", "拾取: 已禁用"},
      {"Pick: cleared", "拾取: 已清除"},
      {"Pick: none", "拾取: 无"},
      {"Pick: click to inspect", "拾取: 点击图元查看信息"},
      {"Probe: disabled", "探针: 已禁用"},
      {"Probe: cleared", "探针: 已清除"},
      {"Probe: none", "探针: 无"},
      {"Groups: none", "分组: 无"},
      {"Apply to Deform", "应用到变形"},
      {"Auto-sync deformation vector", "自动同步变形向量"},
      {"Applies warping using the selected vector array.",
       "使用所选向量数组施加变形。"},
      {"Rows", "行数"},
      {"rows", "行"},
      {"Opacity", "不透明度"},
      {"Shrink", "收缩"},
      {"VTK Viewer Disabled\n(Rebuild with GMP_ENABLE_VTK_VIEWER=ON)",
       "VTK 查看器已禁用\n(使用 GMP_ENABLE_VTK_VIEWER=ON 重新构建)"},
      // ===== 模块标题 (页签名 + " Module") =====
      {"Part Module", "部件模块"},
      {"Property Module", "属性模块"},
      {"Material Module", "材料模块"},
      {"Section Module", "截面模块"},
      {"Assembly Module", "装配模块"},
      {"Step Module", "分析步模块"},
      {"Interaction Module", "相互作用模块"},
      {"Load Module", "载荷模块"},
      {"Sketch Module", "草图模块"},
      {"Visualization Module", "可视化模块"},
      {"Results Module", "结果模块"},
      // ===== I-04 工作窗 / 对比窗 =====
      {"Mesh Workspace", "网格工作区"},
      {"New Comparison Window", "新建对比窗口"},
      {"Open an additional results window for side-by-side comparison.",
       "打开一个额外的结果窗口用于并排对比。"},
      {"Result comparison — select an item to preview it, or load it on "
       "stage with Focus Viewport. Closing this window does not unload "
       "stage results or affect other results windows.",
       "结果对比——选择条目以预览，或用“聚焦视口”载入视口。关闭本窗口不会"
       "卸载视口结果，也不影响其他结果窗口。"},
      {"Mesh generation runs in an independent non-modal window. Closing "
       "the window does not interrupt an active generation task.",
       "网格生成在独立非模态窗口中运行。关闭窗口不会中断正在进行的生成任务。"},
      // ===== 作业监控 =====
      {"State:", "状态:"},
      {"Queued", "排队中"},
      {"Running", "运行中"},
      {"Completed", "已完成"},
      {"Failed", "失败"},
      {"Canceled", "已取消"},
      {"Auto (5s)", "自动 (5s)"},
      {"Case", "算例"},
      {"Progress", "进度"},
      {"Execution Details", "运行状态详情"},
      {"Artifacts", "制品"},
      {"Local Job", "本地作业"},
      {"Local job details.", "本地作业详情。"},
      {"Refresh Files", "刷新文件"},
      {"Download Selected", "下载选中"},
      {"Snapshot", "快照"},
      {"PID", "进程 PID"},
      {"CPU", "CPU 占用"},
      {"Memory", "内存占用"},
      {"dt", "时间步长 dt"},
      {"Start Time (s)", "开始时间 (s)"},
      {"End Time (s)", "结束时间 (s)"},
      {"dt (s)", "时间步长 dt (s)"},
      {"dtmin (s)", "最小时间步长 dtmin (s)"},
      {"dtmax (s)", "最大时间步长 dtmax (s)"},
      {"Phy. Time", "物理时间"},
      {"Converged", "已收敛步数"},
      {"Avg Step", "平均步耗时"},
      {"Elapsed", "整体时间"},
      {"ETA", "预计剩余"},
      {"Heartbeat", "心跳时间"},
      {"Health", "健康状态"},
      {"Cancel", "取消"},
      // ===== 结果导入 / 导航菜单 / 其他 =====
      {"Import Result File...", "导入结果文件..."},
      {"Import Task Directory...", "导入任务目录..."},
      {"Verify Package", "验证结果包"},
      {"Rescan...", "重新扫描..."},
      {"Relocate...", "重新定位..."},
      {"Trash Project Copy...", "移到废纸篓..."},
      {"Results Workspace", "结果工作区"},
      {"Import an external result file (.e/.exo/.msh/.csv/.txt/.log) into the results list.",
       "将外部结果文件（.e/.exo/.msh/.csv/.txt/.log）导入结果列表。"},
      {"Import a task root or its results directory and classify all artifacts.",
       "导入任务根目录或 results 目录，并自动归类全部制品。"},
      {"Show or hide the result preview pane.", "显示或隐藏结果预览区。"},
      {"Pin preview", "固定预览曲线"},
      {"Import CSV...", "导入 CSV..."},
      {"Remove selected", "移除所选曲线"},
      {"Edit selected", "编辑所选曲线"},
      {"Compare 2 curves", "比较两条曲线"},
      {"Copy image", "复制图像"},
      {"Follow viewport: no field selected", "跟随视口：未选择场"},
      {"Follow viewport", "跟随视口"},
      {"Pinned", "固定"},
      {"Curve", "曲线"},
      {"Curve ▾", "曲线 ▾"},
      {"Export ▾", "导出 ▾"},
      {"Source", "来源"},
      {"Column", "列"},
      {"Entity min", "实体编号最小值"},
      {"Entity max", "实体编号最大值"},
      {"Value min", "数值最小值"},
      {"Value max", "数值最大值"},
      {"All values", "全部数值"},
      {"Finite", "有限值"},
      {"Clear filters", "清除筛选"},
      {"Previous", "上一页"},
      {"Next", "下一页"},
      {"Page", "页码"},
      {"Digits", "有效位数"},
      {"Scientific", "科学计数"},
      {"Fixed", "定点格式"},
      {"Latest", "末帧"},
      {"Time step", "时间步"},
      {"The table shows entity values at this viewport time step.",
       "表格显示视口当前时间步的实体值。"},
      {"Show the last available result time step.", "显示最后一个结果时间步。"},
      {"Index", "索引"},
      {"Magnitude", "模"},
      {"Point", "节点"},
      {"Cell", "单元"},
      {"Point path", "节点路径"},
      {"Sample", "样本"},
      {"Path distance", "路径距离"},
      {"unit unspecified", "单位未指定"},
      {"No curve selected", "未选择曲线"},
      {"field min/mean/max envelope", "场最小值/平均值/最大值包络"},
      {"selected-entity history", "所选实体时程"},
      {"spatial path (picked points)", "空间路径（拾取节点）"},
      {"history deferred until Plot is opened", "打开曲线页后构建时程"},
      {"Tuples", "元组"},
      {"Range", "范围"},
      {"Nonzero", "非零数"},
      {"Components", "分量数"},
      {"Shown", "显示数"},
      {"Minimum", "最小值"},
      {"Maximum", "最大值"},
      {"Mean", "平均值"},
      {"all values are zero at this time step", "当前时间步全部数值为零"},
      {"Building field history", "正在构建场时程"},
      {"history ready", "时程已就绪"},
      // "Steps" 一词多义：模型树根节点译“分析步”，结果时程状态栏的
      // 时间步计数改用 "Time Steps" 键（MainWindow 同步修改）。
      {"Steps", "分析步"},
      {"Time Steps", "时间步数"},
      {"Field Results", "场结果"},
      {"History Data", "历史数据"},
      {"Auxiliary Outputs", "辅助输出"},
      {"Input Snapshot", "输入快照"},
      {"Logs and Reports", "日志与报告"},
      {"managed", "托管"},
      {"unmanaged", "非托管"},
      {"project copy", "项目副本"},
      {"reference", "外部引用"},
      {"verified", "已验证"},
      {"unverified", "未验证"},
      {"available", "可用"},
      {"missing", "失联"},
      {"content changed — re-import to rescan", "内容已变化—重新导入以扫描"},
      {"Times CSV files (collapsed)", "个 Times CSV 文件（已折叠）"},
      {"Min", "最小值"},
      {"Max", "最大值"},
      {"Detected", "检测结果"},
      {"X unit", "X 单位"},
      {"Y unit", "Y 单位"},
      {"X multiplier", "X 换算系数"},
      {"Y multiplier / sign", "Y 换算系数/符号"},
      {"Reference", "参考曲线"},
      {"Candidate", "待比较曲线"},
      {"Difference", "差值"},
      {"Solid", "实线"},
      {"Dash", "虚线"},
      {"Dot", "点线"},
      {"Dash-dot", "点划线"},
      {"None", "无"},
      {"Square", "方形"},
      {"Color", "颜色"},
      {"Line style", "线型"},
      {"Width", "线宽"},
      {"Marker", "标记"},
      {"Select CSV curve columns", "选择 CSV 曲线列"},
      {"Optional curve name or prefix", "可选的曲线名称或前缀"},
      {"Unit unspecified — enter one if known", "单位未指定—如已知请填写"},
      {"Import curve CSV", "导入曲线 CSV"},
      {"CSV data errors", "CSV 数据错误"},
      {"Ignore bad rows and continue?", "忽略错误行并继续吗？"},
      {"Confirm axis mapping", "确认坐标轴映射"},
      {"The selected X/Y field names differ from existing curves. Add this curve using the explicit mapping shown in the dialog?",
       "所选 X/Y 字段名与已有曲线不同。是否按对话框中显示的明确映射添加此曲线？"},
      {"Edit curve appearance", "编辑曲线外观"},
      {"Curve color", "曲线颜色"},
      {"Export chart PNG", "导出图表 PNG"},
      {"PNG resolution", "PNG 分辨率"},
      {"Export chart SVG", "导出图表 SVG"},
      {"Export visible curves", "导出可见曲线"},
      {"Compare curves", "比较曲线"},
      {"Select at least two visible curves.", "请至少选择两条可见曲线。"},
      {"Reference and candidate must be different curves.", "参考曲线和待比较曲线必须不同。"},
      {"Incompatible curves", "曲线不兼容"},
      {"Cannot compare curves with incompatible X or Y units.", "无法比较 X 或 Y 单位不兼容的曲线。"},
      {"No overlap", "无重叠区间"},
      {"Curves have no usable overlapping monotonic X interval.", "曲线没有可用的单调 X 轴重叠区间。"},
      {"Comparison metrics", "比较指标"},
      {"Open Operation Log Folder", "打开操作日志目录"},
      {"Refresh Remote Jobs", "刷新远程作业"},
      {"Copy Path", "复制路径"},
  };
  return dict;
}

// 中 -> 英 反向字典 (用于切回 English)
const QHash<QString, QString>& en_dict() {
  static const QHash<QString, QString> reverse = [] {
    QHash<QString, QString> rev;
    const auto& dict = zh_dict();
    for (auto it = dict.begin(); it != dict.end(); ++it) {
      rev.insert(it.value(), it.key());
    }
    return rev;
  }();
  return reverse;
}

// 动态拼接串的前缀翻译: 整串匹配失败时, 若文本以表中英文前缀开头,
// 则仅替换前缀部分 (如 "Missing required fields: dt, end_time")
const QVector<QPair<QString, QString>>& zh_prefixes() {
  static const QVector<QPair<QString, QString>> prefixes = {
      {"Missing required fields: ", "缺失必填字段: "},
      {"Workflow status: ", "流程状态: "},
      {"Invalid entities: ", "无效实体: "},
      {"No file attached for: ", "无关联文件: "},
      {"Entities: ", "实体: "},
      {"Project: ", "项目: "},
      {"Preview: ", "预览: "},
      {"Groups: ", "分组: "},
      {"Pick: ", "拾取: "},
      {"Probe: ", "探针: "},
      {"status: ", "状态: "},
      {"Add ", "添加 "},
  };
  return prefixes;
}

QString translate_text(const QString& text, Language lang) {
  if (text.isEmpty()) {
    return text;
  }
  // 菜单标题可能带快捷键标记 (如 "&File"), 去掉 & 翻译后还原
  if (text.startsWith('&')) {
    const QString rest = text.mid(1);
    const QString translated = translate_text(rest, lang);
    return translated == rest ? text : "&" + translated;
  }
  if (lang == Language::Chinese) {
    const auto it = zh_dict().constFind(text);
    if (it != zh_dict().constEnd()) {
      return it.value();
    }
    for (const auto& p : zh_prefixes()) {
      if (text.startsWith(p.first)) {
        return p.second + text.mid(p.first.size());
      }
    }
    return text;
  }
  const auto it = en_dict().constFind(text);
  if (it != en_dict().constEnd()) {
    return it.value();
  }
  for (const auto& p : zh_prefixes()) {
    if (text.startsWith(p.second)) {
      return p.first + text.mid(p.second.size());
    }
  }
  return text;
}

void translate_widget(QWidget* w, Language lang) {
  if (!w) {
    return;
  }
  // These controls contain user identifiers. "Top" can be a model name.
  if (w->objectName() == "workContextModel" || w->objectName() == "instanceParts")
    return;
  if (auto* btn = qobject_cast<QAbstractButton*>(w)) {
    btn->setText(translate_text(btn->text(), lang));
    btn->setToolTip(translate_text(btn->toolTip(), lang));
  } else if (auto* box = qobject_cast<QGroupBox*>(w)) {
    box->setTitle(translate_text(box->title(), lang));
  } else if (auto* label = qobject_cast<QLabel*>(w)) {
    label->setText(translate_text(label->text(), lang));
  } else if (auto* list = qobject_cast<QListWidget*>(w)) {
    for (int i = 0; i < list->count(); ++i) {
      if (auto* item = list->item(i)) {
        item->setText(translate_text(item->text(), lang));
        item->setToolTip(translate_text(item->toolTip(), lang));
      }
    }
    list->setToolTip(translate_text(list->toolTip(), lang));
  } else if (auto* table = qobject_cast<QTableWidget*>(w)) {
    for (int i = 0; i < table->columnCount(); ++i) {
      if (auto* header = table->horizontalHeaderItem(i)) {
        header->setText(translate_text(header->text(), lang));
      }
    }
  } else if (auto* edit = qobject_cast<QLineEdit*>(w)) {
    // 只翻占位符; 编辑框内容是用户数据/路径, 不动
    edit->setPlaceholderText(translate_text(edit->placeholderText(), lang));
  } else if (auto* plain = qobject_cast<QPlainTextEdit*>(w)) {
    plain->setPlaceholderText(translate_text(plain->placeholderText(), lang));
    // 只读 plain text 的内容是程序生成的固定提示 (如 "No data"),
    // 整串在字典中命中才替换, 日志/数据内容不受影响
    if (plain->isReadOnly()) {
      plain->setPlainText(translate_text(plain->toPlainText(), lang));
    }
  }
  if (auto* tree = qobject_cast<QTreeWidget*>(w)) {
    if (auto* header = tree->headerItem()) {
      for (int i = 0; i < header->columnCount(); ++i) {
        header->setText(i, translate_text(header->text(i), lang));
      }
    }
    // 只翻译顶层条目（模型树/导航树的固定根节点）；子节点是用户数据名，
    // 整串字典命中才替换，数据语义不受影响。
    // [bisect-temp] 顶层树节点翻译暂时禁用
    for (int i = 0; i < 0 && tree->topLevelItemCount(); ++i) {
      if (auto* item = tree->topLevelItem(i)) {
        item->setText(0, translate_text(item->text(0), lang));
      }
    }
  }
  if (auto* dock = qobject_cast<QDockWidget*>(w)) {
    dock->setWindowTitle(translate_text(dock->windowTitle(), lang));
  }
  if (auto* toolbar = qobject_cast<QToolBar*>(w)) {
    toolbar->setWindowTitle(translate_text(toolbar->windowTitle(), lang));
  }
  if (auto* tabs = qobject_cast<QTabWidget*>(w)) {
    for (int i = 0; i < tabs->count(); ++i) {
      tabs->setTabText(i, translate_text(tabs->tabText(i), lang));
    }
  }
  if (auto* bar = qobject_cast<QTabBar*>(w)) {
    for (int i = 0; i < bar->count(); ++i) {
      bar->setTabText(i, translate_text(bar->tabText(i), lang));
    }
  }
  if (auto* combo = qobject_cast<QComboBox*>(w)) {
    for (int i = 0; i < combo->count(); ++i) {
      combo->setItemText(i, translate_text(combo->itemText(i), lang));
    }
    combo->setToolTip(translate_text(combo->toolTip(), lang));
  }
}

}  // namespace

Language current_language() {
  QSettings s("gmp-ise", "gmp_ise");
  return s.value("ui_language", "zh").toString() == "zh" ? Language::Chinese
                                                         : Language::English;
}

void set_language(Language lang) {
  QSettings s("gmp-ise", "gmp_ise");
  s.setValue("ui_language", lang == Language::Chinese ? "zh" : "en");
}

void apply(QWidget* root) {
  if (!root) {
    return;
  }
  const Language lang = current_language();
  const auto widgets = root->findChildren<QWidget*>();
  for (auto* w : widgets) {
    translate_widget(w, lang);
  }
  // QAction (菜单项/工具栏动作) 不属于控件树, 单独处理；
  // tooltip 也要翻译：QToolButton 无自身 tooltip 时直接展示 action 的。
  const auto actions = root->findChildren<QAction*>();
  for (auto* a : actions) {
    a->setText(translate_text(a->text(), lang));
    a->setToolTip(translate_text(a->toolTip(), lang));
  }
  // 顶层菜单标题
  if (auto* window = root->window()) {
    const auto menus = window->findChildren<QMenu*>();
    for (auto* m : menus) {
      m->setTitle(translate_text(m->title(), lang));
    }
  }
}

QString tr(const QString& text) {
  return translate_text(text, current_language());
}

QString translate_moose_type(const QString& type) {
  if (type.isEmpty() || current_language() != Language::Chinese) {
    return type;
  }
  // 第三批 3-3: 常见 MOOSE 类名的显示层中文化；仅显示用，数据层 type
  // 仍保持英文。未知类型原样返回。
  static const QHash<QString, QString> moose_type_zh = {
      {"GenericConstantMaterial", "常值材料"},
      {"AbaqusCDP", "CDP 损伤塑性材料"},
      {"ParsedFunction", "解析函数"},
      {"PiecewiseLinear", "分段线性函数"},
      {"ConstantFunction", "常值函数"},
      {"NeumannBC", "诺依曼边界条件"},
      {"DirichletBC", "狄利克雷边界条件"},
      {"FunctionDirichletBC", "函数狄利克雷边界条件"},
      {"BodyForce", "体力"},
      {"MatDiffusion", "材料扩散"},
      {"TimeDerivative", "时间导数"},
      {"Diffusion", "扩散"},
      {"Pressure", "面压力"},
      {"SolidSection", "实体截面"},
      {"Transient", "瞬态"},
      {"Steady", "稳态"},
      {"QuasiStatic", "准静态"},
      {"SMP", "对称逐次超松弛"},
      {"IterationAdaptiveDT", "自适应迭代时间步"},
      {"ConstantDT", "恒定时间步"},
      {"ElementAverageValue", "单元平均值"},
      {"SideAverageValue", "侧面平均值"},
      {"PointValue", "点值"},
      {"NodalValue", "节点值"},
  };
  const auto it = moose_type_zh.constFind(type);
  return it != moose_type_zh.constEnd() ? it.value() : type;
}

}  // namespace l10n
}  // namespace gmp

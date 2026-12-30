"""Build the offline review portal and a portable archive. Run after recording all review films."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZIP_STORED, ZipFile

from render_cae_review import markdown

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
PORTAL = DOCS / "CAE交互与MCP验收.html"
VOLUMES = [
    ("p0-r14-r24", "R14 – R24", "工作区到作业调度",
     "11 批历史实录，含特征、加工、属性补充。画面对应当时版本，最新的宏与视口操作请看第二卷。"),
    ("p0-r26", "R25 – R26", "宏、视口与队列",
     "从新建宏、撤销、保存视图到两份计算结果同步切换。两张清单的本机判据已验证，仍需双端实机验收。"),
    ("p0-mcp", "MCP / 45", "接口与人工交接",
     "48 个用例与 5 段交接检查。桌面实录后展示请求和实测回执。第七章使用隔离测试端与参考程序。"),
    ("p0-e02", "E02", "草图与截面", "样条通过点、撤销及非平行终截面放样。"),
    ("p0-e02b", "E02B", "特征修复与空间扫掠", "分支暂存、支承面重选、空间折线与切削体积。"),
    ("p0-e02c", "E02C", "两圆相切", "最近位置、内切与外切选择、退化拒绝及回退。"),
    ("p0-e02d", "E02D", "直线与圆相切", "切点与线段范围、上下两侧、重复约束和退化回退。"),
    ("p0-e02e", "E02E", "圆弧相切与恢复", "线弧、弧弧、圆弧组合，核对有限切点、内外切、撤销与失败恢复。"),
    ("p0-e02f", "E02F", "绘制时自动相切", "从弧上起笔，画线、圆与圆弧时捕捉切点，关闭、取消与 MCP 回读。"),
    ("p0-e02g", "E02G", "批量自动约束", "设置公差和六类筛选，选取已有图元、应用、取消和复查重复关系。"),
    ("p0-e02h", "E02H", "样条端点相切", "连接线段、圆、圆弧和另一条样条，复核切点、撤销、失败恢复与重开。"),
    ("p0-e02i", "E02I", "样条内部相切", "复核线、圆、弧和双样条的内部切点，拖动后检查切点移动、冲突回退与重开。"),
    ("p0-e02j", "E02J", "回折样条的等距切点", "点选左右波峰，交换选择顺序，核对 Esc、Shift、框选、撤销重做和重开后的参数。"),
    ("p0-e02k", "E02K", "大批量草图自动约束", "框选 240 个图元，检查 358 条约束、重复执行、符号显示、撤销重做、重开与 MCP 读回。"),
    ("p0-e03", "E03", "装配与实例", "点法向镜像、三级装配局部集和源件变更。"),
    ("p0-e03b", "E03B", "切分与局部集", "独立实例、切分前后选区、撤销与子体归属。"),
    ("p0-e03c", "E03C", "连续切分与体选择", "视口单选子体，重开复核集合继承、网格节点范围和 MCP 引用。"),
    ("p0-e03d", "E03D", "混合几何集与嵌套选体", "体、面筛选和截面复用，三级装配中点选连续切分后的子体。"),
    ("p0-e03e", "E03E", "装配几何混选", "在工字梁上混选体、面、边和顶点，重开后核对物理组、节点和截面范围。"),
    ("p0-e03f", "E03F", "镜像几何集与装配坐标", "斜面镜像后混选面、边与顶点，切换局部和装配坐标。再次镜像，核对撤销、重开、网格与 MCP。"),
    ("p0-e03g", "E03G", "三级装配的重合边界", "按子实例路径选择镜像件一侧，在源模型移动副本，重开顶层后核对面、边、顶点与 MCP。"),
    ("p0-e03h", "E03H", "复用源模型的装配集", "在顶层模型树展开两层只读集，双击回源模型，移动镜像件并复核四组几何、网格与 MCP。"),
    ("p0-e03i", "E03I", "区分贴合的实体接触表面", "创建和编辑两件的贴合面，在上层装配复核两组独立节点，交换主从面，重开后检查接触输入与 MCP。"),
    ("p0-e04", "E04", "播种与扫掠", "直边多点、按弧长定位和四分区共享网格。"),
    ("p0-e04b", "E04B", "高曲率边播种", "椭圆弧长反求、四点坐标复测、扫掠接合面复查。"),
    ("p0-e04c", "E04C", "非光滑边播种", "同一条样条的折角与斜段定位、九点实测、椭圆与扫掠复验。"),
    ("p0-e04d", "E04D", "双折点边播种", "短参数区间的预览修正、两个折角和 24 个内部节点的坐标实测。"),
    ("p0-e04e", "E04E", "窄回折边播种", "四个折角和 0.2 mm 窄槽，沿网格连通顺序复核 124 个节点。"),
    ("p0-e05", "E05", "载荷与相互作用", "兼容时段连续求解、恒力与力偶输入、共享从节点。"),
    ("p0-e05b", "E05B", "跨步载荷与幅值", "载荷与边界切换、连续输入预览、三步杆件实算与六帧场值核对。"),
    ("p0-e05c", "E05C", "节点集中力与力矩", "视口点选、三分量编辑、支座反力与力矩平衡。"),
    ("p0-e05d", "E05D", "节点集集中力", "重叠节点集选择、逐节点分量、编辑重开和 MCP 对照。"),
    ("p0-e05e", "E05E", "共享节点集中力叠加", "同一步重合载荷分量相加，修改其中一组后检查抵消、重开与 MCP。"),
    ("p0-e05f", "E05F", "跨步集中力", "五个静力步的分量修改、传递、清空和重新施加，逐步核对连续输入。"),
    ("p0-e05g", "E05G", "载荷历史操作", "移动创建步和修改步，核对停用范围、重新激活后的继承值与求解时间窗。"),
    ("p0-e05h", "E05H", "集中力与相对幅值", "同集不同方向，按步加载、保持、按总时间变化、卸载与恒定切换。"),
    ("p0-e05i", "E05I", "静力步集中力斜坡", "从总时间曲线的实际值反向加载，激活、停用与整批线性卸载。"),
    ("p0-e05j", "E05J", "力矩幅值与等效力偶", "创建力矩、检查力臂、选择幅值、反向和卸载，复核成对点源。"),
    ("p0-e05k", "E05K", "同方向多幅值", "两个节点的分量逐时相加、单行编辑、卸载和歧义修改拦截。"),
    ("p0-e05l", "E05L", "视口选择受力节点", "点选、拖框、追加和移除，在临时选区与已有集合之间切换，重开核对每节点的力。"),
    ("p0-e05m", "E05M", "节点拖选形状与范围", "圆形追加、矩形五种范围、多边形续点与闭合，检查放弃、清空、重开和 MCP。"),
    ("p0-e05n", "E05N", "内外节点与重叠候选", "单击最近节点、筛选内外、切换视角、逐个预览、右键菜单与确认，复查重开和 MCP。"),
    ("p0-e05o", "E05O", "二阶实体边中点集中力", "对照四面体和六面体的内外节点，选择中点，核对点源坐标、重开及 MCP。"),
    ("p0-e06", "E06", "结果与恢复核对", "大场取消、混合单位、真实历史结果的双视口联动。"),
    ("p0-e06b", "E06B", "时程对齐", "用 138 两份实算结果复核总时间、分析步时间和毫秒换算。"),
    ("p0-e06c", "E06C", "步与场结果帧", "选择分析步和帧，核对步初、步末、总时间和三步位移场。"),
    ("p0-e07", "E07", "文件与调度", "实例变换、INP 原件、队列隔离及 MCP 桥接。"),
    ("p0-e07b", "E07B", "可编辑 INP 属性", "钢材模量单位、实体截面定义、重开和同名冲突回滚。"),
    ("p0-e07c", "E07C", "导入模型与截面指派", "新建模型、双实例物理组、抑制与恢复、视口重选和会话隔离。"),
    ("p0-e07d", "E07D", "静力步、节点集与集中力", "导入、编辑、重开，核对双支座算例的位移和反力。"),
    ("p0-e07e", "E07E", "给定位移与表格幅值", "核对默认斜坡、总时间曲线、负位移、重开与 MCP 只读自测。"),
    ("p0-e07f", "E07F", "重叠截面指派", "导入两个有共同单元的截面集，核对生效顺序、抑制恢复、预检和重开。"),
    ("p0-e07g", "E07G", "三步位移与幅值", "同集位移按方向修改，局部卸载与总时间幅值、重开和集合冲突。"),
    ("p0-e07h", "E07H", "同集重复指派", "同一个单元集先钢后铜，逐行检查覆盖、抑制、恢复与预检。"),
    ("p0-e07i", "E07I", "多步位移默认斜坡", "加载、保持、反向和回零，修改目标、按步预览、连续输入与重开。"),
    ("p0-e07j", "E07J", "按固定间隔定义幅值", "导入四步静力算例，修改首个时间与固定间隔，核对步时间、总时间、载荷输入与 MCP。"),
    ("p0-e07k", "E07K", "平滑阶跃幅值", "编辑四步模型的时间与幅值，核对五次插值、跨步保持与连续变化、重开和 MCP。"),
    ("p0-e07l", "E07L", "周期、调制和指数衰减", "从工具菜单创建周期幅值，编辑三类参数，切换集中力指派，核对传递、时间偏移、重开和 MCP。"),
    ("p0-e07m", "E07M", "金属塑性与各向同性硬化", "导入双实例钢材，切换温度与应变率列，修改硬化表，检查错误定位、分卡预览、重开与 MCP。"),
    ("p0-e07n", "E07N", "随动硬化与组合硬化", "切换硬化模型，核对背应力和温度，编辑循环硬化子选项，检查两层取消、关键字和 MCP 回读。"),
    ("p0-e07o", "E07O", "Johnson-Cook 硬化与应变率", "编辑六项硬化参数与应变率子选项，检查温度、参考应变率、嵌套取消、重开与 MCP 回读。"),
    ("p0-e07p", "E07P", "幂律与屈服比", "编辑应变率子选项，核对幂律、屈服比、温度和场变量，检查草稿、重复速率、关键字及 MCP。"),
    ("p0-e07q", "E07Q", "材料关键字编辑", "从模型菜单编辑静态回复和 Chaboche 速率，核对生成块、新增块、放弃编辑、重开与 MCP。"),
    ("p0-e07r", "E07R", "关键字缓冲区与冲突处理", "25 条速率曲线跨页修改，核对错误定位、自动合并、冲突标记、保存重开及 MCP。"),
    ("p0-e07s", "E07S", "多场变量与材料表格录入", "塑性与幂律分别录入 15 和 14 个场变量，核对右键读取、回车增行、续行、重开与 MCP。"),
    ("p0-e07t", "E07T", "材料表生成 XY 曲线", "从应力应变表创建会话数据，在可视化模块复制、编辑、叠图，核对结果树、保存边界及 MCP。"),
    ("p0-e07u", "E07U", "双视口独立绘图", "创建第二视口，分别绘制、叠图并切换模型显示，检查最大化还原、共享改名与删除及 MCP。"),
    ("p0-e07v", "E07V", "独立设置 XY 坐标轴", "从菜单、双击、图面工具和结果树设置刻度、标题与标签，比较两个视口的范围并用 MCP 核对六个原始点。"),
    ("p0-e07w", "E07W", "XY 网格与图例", "设置主次网格线、正方形网格、内嵌图例和极值，拖动后平铺两图，复核单侧隐藏、还原及 MCP。"),
    ("p0-e07x", "E07X", "XY 曲线样式与自动配色", "双击线段，修改线型、符号频率与图例。多选只改线宽，编辑自动配色，改名后比较两视口与 MCP 回读。"),
    ("p0-e03j", "E03J", "壳面与内部面选侧", "在切面上选择一侧，翻转壳面并创建双侧表面。重开后检查两层装配的面、网格节点、MCP 回读和输入同步拦截。"),
    ("p0-e03k", "E03K", "镜像圆柱壳与平端面选侧", "翻转镜像圆柱侧面，在顶层反选本地表面，复核两层引用后的颜色、网格节点、面单元和 MCP。"),
    ("p0-e03l", "E03L", "椭圆柱壳与实体顶面的组合选侧", "区分待选侧壳面和方向固定的实体外表面，切换双侧与单侧，重开后核对顶层混合网格及 MCP。"),
    ("p0-e03m", "E03M", "穿透轮选壳面与实体内部面", "位置筛选、候选预选及轮选、右键与中键确认，核对共选翻转、共享切面、嵌套装配与 MCP。"),
    ("p0-e05p", "E05P", "三维实体表面压力与总力", "按初始面积把总力换算为均布压力，改选受力面，核对负值、取消、保存重开、输入预览及 MCP。"),
    ("p0-e07y", "E07Y", "视口级联、最小化与还原", "级联两张 XY 图，拖动短标题，排除最小化视口。用列表和快捷键找回被遮挡的图并核对 MCP。"),
    ("p0-e07z", "E07Z", "四视口绘图与模型联动", "创建四个视口，分别绘图、平铺和级联，删除中间视口并重开工程，核对三份网格、选择性联动和 MCP。"),
    ("p0-e06d", "E06D", "跨模型场结果联动", "平铺两个模型的三个作业，分别切换场变量、步内帧和首末帧，重开工程核对作业与节点值。"),
    ("p0-e06e", "E06E", "多视口时间历程动画", "按帧或时间同步三份场结果，改变帧率和播放方式，排除指定视口并核对 39 组帧与位移。"),
    ("p0-e06f", "E06F", "活动步、帧筛选与周期", "用归档场数据筛出四帧，调整显示周期，核对两个视口、X–Y 时程和 MCP 的原始帧号。"),
    ("p0-e06g", "E06G", "比例因子动画", "从单个实数场生成半周期和全周期，检查逐点变形、标量、两视口独立播放和求解帧切换。"),
    ("p0-e06h", "E06H", "时变 XY 曲线与场结果联动", "对照两套真实位移样本、当前时间线与原始求解帧。核对不同采样频率、步时间和多视口播放。"),
    ("p0-e06i", "E06I", "历史运算与 XY 组合曲线", "根据两种采样间隔生成位移与应力组合曲线，检查回折、单图与双曲线时间标记，并区分插值和原始应力。"),
    ("p0-e06j", "E06J", "XY 曲线拟合、采样与平滑", "从七个原始位移点生成拟合、线性化、插值、截段、平滑曲线，演示不等间距错误和嵌套恢复，核对峰值。"),
    ("p0-e06k", "E06K", "XY 低通滤波与降采样", "叠加主信号与高频干扰，比较正反两程、切比雪夫和 SAE 曲线，以第 2.5 秒的读数判断降采样前是否滤除混叠。"),
    ("p0-e06l", "E06L", "频率扫描与复数历史输出", "从配对实部与虚部读取 U1，逐项切换八种数值形式，查看角度、包络和已保存曲线。"),
    ("p0-e06m", "E06M", "复数场与谐波动画", "在合成梁上固定求解帧，逐帧检查节点、单元、位移、探针及半周期和全周期的相位。"),
    ("p0-e06n", "E06N", "模态、频率与弧长帧", "取消基态，按 20 Hz 保留两个模态和一个扫频帧，用 MCP 逐帧定位，修改 Riks 总弧长并检查载荷比例因子。"),
    ("p0-e06o", "E06O", "只读打开 ODB · 模拟接口", "文件菜单打开双实例样例，区分同一总时间的两帧，取消、失败恢复和 MCP 只读定位。真实 Abaqus 待验。"),
    ("p0-e06p", "E06P", "双视口矢量符号图与动画", "分开选择 Flux 符号与 disp 变形，比较 90° 合量和分量，关闭联动后逐图检查，再恢复同步缩放。"),
    ("p0-e06q", "E06Q", "场输出工具栏与矢量符号样式", "选择主变量、变形与符号，比较两种缩放基准、统一色和色谱，检查两个视口的独立与联动样式。"),
    ("p0-e06r", "E06R", "变形、原形与多绘图状态", "叠加原形和变形，设置半透明与偏移，在两种形状上切帧，比较云图、符号和多视口联动。"),
    ("p0-e06s", "E06S", "张量符号与主应力方向", "按节点和单元形心筛选应力，核对成对拉压箭头和主方向，切帧并比较两幅图。"),
    ("p0-e06t", "E06T", "复数应力与谐波主方向", "选择复应力和位移，切换八种复数形式，核对主轴旋转、固定比例和静态恢复。"),
    ("p0-e06u", "E06U", "局部坐标与工程剪切应变", "双实例模拟 ODB。按局部、全局和指定直角轴查看张量，复核主方向、复应力和失败恢复。"),
    ("p0-e06v", "E06V", "固定坐标系与节点矢量变换", "键入坐标或拾取变形节点建立固定直角轴。用模拟 ODB 核对位移、复反力、符号方向和动画。"),
    ("p0-e06w", "E06W", "三节点、圆心与单节点随动轴", "按三节点、圆弧或单节点创建随动直角轴。检查真实变形与显示放大、反力分量、跨步和退化恢复。"),
    ("p0-e06x", "E06X", "坐标系管理器与结果树", "两份模拟 ODB。管理会话轴，核对数据库轴原点、高亮及布尔显示、跨库隔离和删除后的方向。"),
    ("p0-e06y", "E06Y", "关闭输出数据库", "三个视口与两份模拟 ODB。核对引用列表、选择性关闭、缓存释放、重开与 MCP 回读。"),
    ("p0-e06z", "E06Z", "圆柱与球坐标系", "按节点与单元形心投影，核对真实变形、单节点随动、复反力、工程应变和复应力。"),
    ("p0-e06aa", "E06AA", "节点角度变换", "比较切向投影和角度差，逐点核对 U、COORD、反力、跨界与四倍变形显示。"),
    ("p0-e06ab", "E06AB", "刚体相对运动", "对照主变量和变形变量，检查反向旋转、共同平移、局部伸长、退化恢复及形心符号。"),
    ("p0-e06ac", "E06AC", "视口拾取坐标系", "点选轴线或原点，在重叠坐标系之间切换，核对取消、应用与跨库清理。"),
    ("p0-e06ad", "E06AD", "节点局部方向", "核对同名 INP 的预定义节点方向、三种坐标变换、复数、张量和异常回退。"),
    ("p0-e06ae", "E06AE", "分文件节点变换", "核对嵌套引用、角度参数、重开刷新、异常回退与 MCP 恢复。"),
    ("p0-e06af", "E06AF", "符号限值与标签", "按矢量和张量独立筛选箭头，核对标签、图例、换帧、视口继承与取消。"),
    ("p0-e06ag", "E06AG", "结果显示组与会话保存", "按实例筛选场结果，核对布尔运算、视口独立显示、XML 与工程重开。"),
    ("p0-e06ah", "E06AH", "结果单元筛选与显示组", "按单元标签、类型、材料、截面或集合显示结果，核对共享面和重排加载。"),
    ("p0-e06ai", "E06AI", "节点与单元混合显示", "按标签和集合筛选节点，核对独立节点、移除单元、换帧和重排后的显示组。"),
    ("p0-e06aj", "E06AJ", "按结果值筛选节点和单元", "核对隐藏实例、区间端点、切帧、共享面外推与节点平均、空组及 XML 重载。"),
    ("p0-e06ak", "E06AK", "显示组运算与撤销重做", "组合结果条件，观察切帧、来源删除、平均和反转后的节点，再核对 XML 与双视口历史。"),
    ("p0-e06al", "E06AL", "从视口拾取显示组", "点选、穿透框选与列表编辑，对照同号对象、正背面、裁剪后单元与独立节点。"),
    ("p0-e06am", "E06AM", "跨库联动显示组", "对比两份库中的同名集合和缺失标签，核对公共项、高亮、拾取、独立撤销和取消编辑。"),
    ("p0-e07aa", "E07AA", "联动视口的公共变量", "按三份归档筛选历史和场变量，检查交集、排除、重新应用、异常恢复和多选曲线。"),
    ("p0-e07ab", "E07AB", "跨单位时间历程动画", "用秒制与毫秒制结果对照按帧和按时间播放，检查视口排除、单图与叠图的时间线和采样标记。"),
    ("p0-e06an", "E06AN", "张量不变量与平均顺序", "在两个模拟实例中核对局部方向、七个不变量、工程剪切、截面边界、阈值、切帧及 XML。"),
    ("p0-e06ao", "E06AO", "复数结果值筛选", "按幅值、相位角、实部、虚部、指定角度和三种包络核对显示组，检查共享面与 XML 重载。"),
    ("p0-e06ap", "E06AP", "谐波动画中的显示组", "双视口独立筛选，逐角核对 Mises 区间、节点异或、解除联动、空组重现及静态恢复。"),
    ("p0-e06aq", "E06AQ", "按结果坐标系筛选显示组", "从空组找回节点，核对斜轴复数分量、共享面平均、圆柱与球坐标位移和角度差。"),
    ("p0-e06ar", "E06AR", "隐藏参考节点后的随动坐标系", "跨实例筛选反力与角位移，核对三点轴、圆心、单节点转角、空组及共线恢复。"),
    ("p0-e06as", "E06AS", "单元形心矢量符号", "按形心绘制实数热流与复数矢量，核对局部轴变换、谐波、形状叠加和实例筛选。"),
    ("p0-e06at", "E06AT", "积分点材料方向", "切换未变形、变形和叠加形状，核对三轴样式、积分点位置、实例隔离与缺帧恢复。"),
    ("p0-e06au", "E06AU", "常规壳截面点", "按类别选择底部、顶部或两面，核对共用位置、芯层、两面云图、材料轴和缺帧恢复。"),
    ("p0-e06av", "E06AV", "壳截面点包络", "按三个位置和三个判据核对临界值，切换应力分量、材料方向、铺层标签与着色，复验缺帧恢复。"),
    ("p0-e06aw", "E06AW", "按铺层选择截面点", "筛选铺层名称，核对最底部、中间、最顶部和双面取值，对比两个结果库的共有层与独立选择。"),
    ("p0-e06ax", "E06AX", "壳单元探查与报告", "悬停预览、按实例键入或从显示组探查。核对底部和顶部、三种取值位置、直接分量与主值，标注并输出报告。"),
    ("p0-e06ay", "E06AY", "节点探查与结果平均", "按实例探查同号节点，核对原始与变形后坐标、共享单元、截面边界、平均顺序和主值，追加节点报告。"),
    ("p0-e06az", "E06AZ", "壳节点探查与特征角", "比较折角与共面壳的节点外推值，核对上下表面、材料轴、直接分量、主值及缺帧恢复。"),
    ("p0-e06ba", "E06BA", "作业类型与恢复分析", "在作业编辑器选择恢复，验证取消、检查点为空和输入变动，比较参考算例正常与续算的九帧结果。"),
    ("p0-e04f", "E04F", "几何偏差因子", "从圆孔边界复算偏差。核对阈值、超限编号、保存集及失去几何关联时的禁用状态。"),
    ("p0-e04g", "E04G", "工程搬迁与验证集复核", "另存、搬迁并重新打开带孔件，回选验证集，复算偏差，检查原几何缺失、改变和还原。"),
    ("p0-e04h", "E04H", "二次网格的曲边偏差", "TET10 的中间节点、三档阈值和孔壁高亮。对照原始网格逐个复算超限编号。"),
    ("p0-e04i", "E04I", "带孔件的二次扫掠与孔壁检查", "六面体主导和楔形扫掠。核对共享面、曲边偏差、超限编号和集合回选。"),
    ("p0-e04j", "E04J", "独立区域混阶划分与几何偏差", "分区指派线性和二次单元，取消统一设置。按整件和区域核对孔壁偏差，回选两区单元集。"),
    ("p0-e04k", "E04K", "工字梁切分后的单元类型继承", "两次切分整梁，只修改上翼缘的分析族。重开并重新生成，逐区核对单元类型和二次网格。"),
    ("p0-e04l", "E04L", "相邻区域的六面体主导与楔形扫掠", "为两区指定不同形状，取消统一设置，检查单侧升阶限制。两区一起升阶后逐区检查网格。"),
    ("p0-e04m", "E04M", "逐区指定扫掠方向和层数", "按序接受、反向或另选路径。修正共边冲突，保留独立体的另一方向和层数，分区复核网格。"),
    ("p0-e04n", "E04N", "共用界面的反向扫掠", "两区沿相反方向扫掠，预览层数冲突并修正。核对线性和二次网格的单元方向、体积及共享面。"),
    ("p0-e04o", "E04O", "反向扫掠的局部种子与偏置层位", "沿上边向右加密，厚度向上加密。修正固定段数和方向冲突，复核共享节点与分区体积。"),
    ("p0-e04p", "E04P", "双向偏置与按尺寸播种", "在视口选择反向边，分别按数量与尺寸控制两端和中心加密，核对相邻区域的实际分层。"),
    ("p0-e04q", "E04Q", "圆孔与椭圆孔的偏置扫掠", "沿孔边显示加密方向，两条曲边保留各自的段数。按实际弧长复算加密比例，核对贯通孔壁和共享面。"),
    ("p0-e07ac", "E07AC", "模块图标与 MCP 空白工程", "从四个模块查看命令图标，用 MCP 另存未命名工程、核对同名保护，再新建空白工程并读回对象。"),
    ("p0-e04r", "E04R", "播种时创建几何集", "分别保留边、面和体，搬迁后按集重播种。验证孔壁和共享节点，拦截同名但几何已变的部件。"),
    ("p0-e04s", "E04S", "多边混合播种", "同时选中按数量与按尺寸播种的边，分别修改段数、偏置和约束。保存重开后核对加密方向与共享节点。"),
    ("p0-e04t", "E04T", "多边指定节点", "按各边弧长保留或统一指定位置。检查冲突和取消，再从四边形网格复算位置、过渡与偏置。"),
    ("p0-e04u", "E04U", "孔边定位与分层扫掠", "双孔按弧长指定位置，左右反向扫掠。检查非等距层高、冲突和共享面。"),
    ("p0-e04v", "E04V", "按角度选择分段孔边", "沿相切孔边或孔壁扩选，检查八条弧的定位、六面体主导扫掠及共享面。"),
    ("p0-e04w", "E04W", "按特征边选择", "从单元面和边到受力节点，检查角度阈值、边中点、重叠候选和五个点源。"),
    ("p0-e04x", "E04X", "曲面与重合边", "比较 14.0° 和 14.1°，区分四面共边、重合实例与七个受力节点。"),
    ("p0-e04y", "E04Y", "曲面峰值与局部重合", "对照 26.4° 与 26.6° 的选区，从长短边两侧点选，核对右侧五个受力节点。"),
    ("p0-e04z", "E04Z", "混阶特征边轮选", "关闭最近优先，切换前后两层候选，核对三点载荷和节点编号。"),
    ("p0-e04aa", "E04AA", "透视曲边与交叉", "前后两条弧边沿视线重合，另有两条斜边穿过下方交点。核对深度顺序和真实受力节点。"),
    ("p0-e04ab", "E04AB", "裁剪弧段与十二层轮选", "点击穿过相机平面的可见弧段，改变裁剪范围，核对十二层与四层候选、原边节点和集中力。"),
    ("p0-e04ac", "E04AC", "百万网格验证", "三列细长单元，联合条件高亮百万项，翻至末页定位七位编号，再回选三千项。"),
    ("p0-e04ad", "E04AD", "百万体单元验证", "核对变形处最短边，定位内部单元，保存三万个细长单元并再次回选。"),
    ("p0-e04ae", "E04AE", "百万变形单元验证", "三向扰动节点，核对最短边与长宽比，检查内部变形及末行，再回选细长集。"),
    ("p0-e07ad", "E07AD", "MCP 草图与拉伸", "在当前工程中分两次画狗骨头，检查闭环、生成实体，保存重开后交给人工编辑。"),
    ("p0-e04af", "E04AF", "分析检查与高亮筛选", "切换错误和警告，检查总数、短边超限和集合内容。修复反转单元，核对提交前检查。"),
    ("p0-e07ae", "E07AE", "MCP 草图约束与桌面尺寸编辑", "绘制双孔板，联动两孔半径。核对预演、冲突、人工改尺寸、撤销和拉伸体积。"),
    ("p0-e07af", "E07AF", "共享草图与特征重建", "两块板共用一张草图。预演尺寸变化，检查下板切分失败后的撤销和修正。"),
    ("p0-e07ag", "E07AG", "保留更改与自动恢复", "三级切分中手工抑制最后一项。前两项失败时核对影响范围，保留更改并在修复后恢复。"),
    ("p0-e07ah", "E07AH", "面上切削与实体加料", "在安装板顶面切孔、侧面开槽、加凸台并钻孔。扩大首孔，重建五项特征后保存重开。"),
    ("p0-e07ai", "E07AI", "多体加工与体域重建", "按组名分别切通孔和双盲孔。改外径后核对两个实体，拒绝内孔移入另一个体域。"),
    ("p0-e07aj", "E07AJ", "旋转与弯曲路径扫掠", "共用双圆截面，创建两个半环与两根弯杆。改截面同步重建，改路径只更新弯杆。"),
    ("p0-e07ak", "E07AK", "共享截面的桌面编辑", "AI 创建半环和弯杆，人工接手改尺寸。验证失败回滚、取消、重新生成和重开后交回 AI。"),
    ("p0-e07al", "E07AL", "共享截面与两处切削失败恢复", "一次列出两个失效的偏心盲孔，核对撤销和保留更改，保存重开后修正半径并自动恢复。"),
    ("p0-e07am", "E07AM", "独立切削与装配恢复", "同一部件三个盘分别钻孔，核对续钻与联合切削的父项。分两次恢复并复核装配外形。"),
    ("p0-e07an", "E07AN", "构造线与旋转方向", "两点绘制斜轴，正反旋转双圆截面，检查跨轴回滚和水平、竖直改轴后的四个半环。"),
    ("p0-e07ao", "E07AO", "构造线组与旋转轴选择", "水平线与指定角度构造线、完成后点选旋转轴、三件共用一张草图、跨轴失败回滚与重开。"),
    ("p0-e07ap", "E07AP", "螺距与截面方向", "反转旋转或平移、法向截面、共享草图重建、跨轴回滚与延后生成。"),
    ("p0-e07aq", "E07AQ", "视口旋转与平移箭头", "独立反转两个方向、取消恢复草图与相机、桌面接手 MCP 创建的旋转特征。"),
    ("p0-e07ar", "E07AR", "斜轴、法向截面与联动视口", "MCP 双圆绕斜轴旋转，两个轮廓独立倾转，临时预览不干扰另一视口，核对实体端面。"),
    ("p0-e07as", "E07AS", "三视口异向联动与独立观察", "MCP 创建双体部件，三个不同方向同步旋转、缩放和向左平移，排除与重新加入视口。"),
    ("p0-e07at", "E07AT", "嵌套截面与螺旋孔道", "同向四层轮廓、矩形孔和偏心圆孔，反转平移，检查孔中岛、扩孔失败保护及保存重开。"),
    ("p0-e07au", "E07AU", "开放截面与螺旋壳", "画开放槽形截面，创建旋转壳，反转旋转和平移方向，延长翼缘并重开核对面组。"),
    ("p0-e07av", "E07AV", "面上旋转加料、切削与壳", "选择支承面和定向边，操作旋转与螺距箭头，改角度后重开。用 MCP 预演加料、切削并保留壳体交线。"),
    ("p0-e07aw", "E07AW", "带壳面实体的连续加工", "保留共享边，旋转加料和切削。用 MCP 修剪壳面，修改源线段并重建。"),
    ("p0-e07ax", "E07AX", "壳面连续开槽与面组继承", "同一片壳连切两槽，检查原面组和网格。用 MCP 延长源线段后重建六个特征。"),
    ("p0-e03n", "E03N", "装配局部集与分片壳面", "点选壳面组，检查完整的三片面、总面积及重开后的 MCP 引用。"),
    ("p0-e03o", "E03O", "嵌套装配中的单片壳面集", "切换源区域与几何范围，按子实例点选同形壳面，重开核对三组成员及网格。"),
    ("p0-e07ay", "E07AY", "同组壳片截面指派与装配继承", "先整组给薄截面，再单选上片覆盖。抑制、恢复并重开，检查两个实例中两厚四薄的分布。"),
    ("p0-e07az", "E07AZ", "带截面壳片再切分与撤销", "抑制厚截面后切槽，撤销并恢复。用 MCP 预演再提交，核对两片继承、重开与装配网格。"),
    ("p0-e07ba", "E07BA", "编辑中间槽后重建壳片指派与材料方向", "移动第二条槽，验证冲突时回滚。核对两片更名、两片不变、六条指派、正 Y 方向和装配网格。"),
    ("p0-e07bb", "E07BB", "抑制与恢复切槽时的壳片合并和再分割", "核对指派和角度冲突、四片合为三片、恢复四片及原指派。独立 MCP 进程另验缺口和贯通槽之间的转换。"),
    ("p0-e07bc", "E07BC", "连续重选旋转壳与三道槽的支承面", "先改到升高后的顶面，再转到右侧面。核对取消、逐步修复、一次提交及跨平面截面迁移。"),
    ("p0-e07bd", "E07BD", "旋转壳的全局方向与草图方向", "同一斜向量分别按部件和草图坐标输入，转到侧面后检查三个材料方向、附加角度和 MCP 回读。"),
    ("p0-e07be", "E07BE", "壳面法向轴与材料方向投影", "水平壳排除切向轴。斜壳轮换三条轴，逐次核对正负角度、投影方向、关键字和纯壳 MCP 回读。"),
    ("p0-e07bf", "E07BF", "旋转壳三轴与属性查询", "查询截面指派和曲面材料方向。核对锥壳三轴，检查切槽和换面后的采样点、消息与局部方向。"),
    ("p0-e07bg", "E07BG", "实体材料三轴与基准坐标系", "创建三点直角坐标系，分别绕三个轴旋转，核对实体三轴、查询、属性关键字和 MCP 回读。"),
    ("p0-e07bh", "E07BH", "三点基准坐标系与拾取", "在部件上选择顶点、边中点和基准原点。逐点输入，核对预览、纠错、三类坐标系和实体材料方向。"),
    ("p0-e07bi", "E07BI", "柱面和球面材料方向", "对倾斜柱面和球面各旋转三次，查看局部三轴、极轴诊断、属性关键字和独立 MCP 定点查询。"),
    ("p0-e07bj", "E07BJ", "壳面基准与材料方向", "在锥壳上切换三种基准，查询四个切分壳片的材料方向，再单独改绑上片。"),
    ("p0-e07bk", "E07BK", "壳面极轴奇点与重合段", "核对锥壳穿面、球心、切槽排除及沿母线的四段重合，比较属性查询和 MCP 交点。"),
    ("p0-e07bl", "E07BL", "梁方向查询与轴号避让", "核对直梁和曲梁的局部方向、桁架覆盖、四片壳在缩放和旋转后的轴号与极轴标记。"),
    ("p0-e07bm", "E07BM", "缺失截面的区域", "检查线、体、切分壳片和独立网格。保存集合，按维度补齐截面并重开复查。"),
    ("p0-e07bn", "E07BN", "壳单元法向与梁单元切向", "棕紫两面、直梁和曲梁的青色箭头。视口和集合反向，保存重开并复核材料轴与轴对称法向。"),
    ("p0-e07bo", "E07BO", "独立壳网格法向与 INP 导出", "按角度选择、参考单元对齐和连续选集反转。重开后核对单元节点顺序、集合和原始文件。"),
    ("p0-e07bp", "E07BP", "二次壳与膜单元的方向", "点选外凸弧边，按共边夹角扩选。连续反向后检查六、八、九节点单元的边中点和中心节点。"),
    ("p0-e07bq", "E07BQ", "实体与壳膜混合网格", "在带实体的网格上指派法向。用混合集反向膜单元，检查实体连接和共享节点。"),
    ("p0-e07br", "E07BR", "遮挡候选与分层拖选", "在三层重叠壳膜之间切换，选择实体背后的单元。对照矩形、圆形、多边形与五种范围。"),
    ("p0-e07bs", "E07BS", "近邻拾取和等深确认", "比较两档缩放下的窄膜拾取，检查共面候选、视角切换、透视下的实体遮挡和参考法向。"),
    ("p0-e07bt", "E07BT", "混合网格均质截面", "编辑壳厚和积分点、反转法向，导出当前指派，再导入核对实体、壳、膜及两种材料。"),
    ("p0-e07bu", "E07BU", "复合壳与对称铺层", "按底面起始顺序插入铺层，切换辛普森与高斯积分，核对对称层顺序、总厚度及法向反转后的导入导出。"),
    ("p0-e07bv", "E07BV", "均质壳与复合壳分析前积分", "分别设置铺层均化和仅弯曲，检查切换、对称、反转、导出与重导。"),
    ("p0-e07bw", "E07BW", "壳与膜的节点厚度", "按节点和节点集输入厚度，核对插值、局部堆叠、负值改正、创建离散场及反转后的节点值。"),
    ("p0-e07bx", "E07BX", "壳与膜的单元厚度分布", "复用具名离散场，核对默认值与单元覆盖顺序、复合壳局部堆叠、膜独立分布和重导。"),
    ("p0-e07by", "E07BY", "复合壳逐层厚度分布", "右键编辑铺层厚度，以单元的局部比例分配总厚度，核对层间位置与重导。"),
    ("p0-e07bz", "E07BZ", "复合壳逐层旋转角分布", "右键编辑旋转角，选择预设、均匀值和离散场，复核与厚度场并用时的局部角度和重导。"),
    ("p0-e07ca", "E07CA", "复合壳铺层方向与局部坐标系", "区分铺层基准、单层命名方向和相对角度，核对法向轴、共线检查、对称与重导。"),
    ("p0-e07cb", "E07CB", "复合壳柱面、球面与材料方向", "在单元中心检查极轴奇点、投影方向和相对转角，反转壳法向后重导对照。"),
    ("p0-e07cc", "E07CC", "复合壳视口拾取和基准坐标系列表", "拾取铺层方向、区分重合坐标系，核对返回草稿、独立改角、保存和导出。"),
    ("p0-e06bb", "E06BB", "MOOSE 检查点与恢复分析", "热膨胀瞬态作业在第四步受控停止。拦截缺失和等长改写，从第五步续算，比较九帧结果。"),
    ("p0-e06bc", "E06BC", "双进程故障与恢复分析", "设置两个处理器，检查进程状态和分片。第五步中断后恢复，比较九帧场值和时程。"),
    ("p0-e06bd", "E06BD", "检查点写入中断与时程恢复", "写入第五步时中断，复核第四步后恢复，保留原始时程并处理重复边界。"),
    ("p0-e06be", "E06BE", "压缩网格恢复与多份历史输出", "验证压缩流截断、校验值和重算衔接，按请求选择同名变量，绘制不同采样间隔的曲线。"),
    ("p0-e05q", "E05Q", "按步切换压力与变幅力偶", "停用和激活面压力，切换到变幅集中力及力偶，对照七帧反力、力矩和节点力。"),
    ("p0-e05r", "E05R", "曲面总力与混阶外表面", "混合表面换算、错配与内表面拦截、曲面换向及独立 HEX20 支座反力实算。"),
    ("p0-e05s", "E05S", "混阶实体压力与支座反力", "独立 HEX20 和 HEX8 同步加载，分区位移、反力、三帧力矩及 MCP 回读。"),
    ("p0-e05t", "E05T", "混阶非共节点面到面绑定", "交换主从面，核对离散化方法、三向位移、传力、反力矩及 MCP 回读。"),
    ("p0-e05u", "E05U", "绑定面初始间隙与位置容差", "比较调整与保留间隙，复核从面节点、超限提示、重开、传力与 MCP。"),
    ("p0-e05v", "E05V", "部分覆盖绑定与未绑定节点检查", "检查覆盖范围和边缘容差，定位两组节点，核对自由变形、传力及 MCP。"),
    ("p0-e05w", "E05W", "结果显示组与绑定内部节点集", "结果节点集分组高亮、替换与合并，保存未绑定组，跨帧核对节点位移。"),
    ("p0-e05x", "E05X", "结果树与显示组", "从结果树创建和编辑组，右键布尔运算，跨帧绘制两组并在管理器中改名。"),
    ("p0-e05y", "E05Y", "节点到面绑定与跨单元投影", "选节点到面并核对默认容差和两组节点，保存重开后实算，复核逐点插值和界面力。"),
    ("p0-e05z", "E05Z", "节点到面边缘投影与初始调整", "比较临界容差两侧的绑定节点，分别按原位和初始调整实算，核对传力与偏移力矩。"),
    ("p0-e05aa", "E05AA", "混阶共享角点与节点到面绑定", "检查共享角点与投影节点，实算复核位移和传力，在结果显示组中合并、保存和跨帧复用。"),
    ("p0-e05ab", "E05AB", "交叉切分界面与共享边中点", "区分共享节点、共享边中点和投影点，核验界面传力、显示组合并和跨帧复用。"),
    ("p0-e05ac", "E05AC", "全共享界面与混阶传力", "核对十三个共享节点、三帧支座反力和四面体节点力，半载复用显示组。"),
    ("p0-e05ad", "E05AD", "L 形主面共边投影与升阶编号", "区分共享、投影和未绑定节点，核对共边权重、三帧传力、显示组合并与半载复用。"),
    ("p0-e05ae", "E05AE", "非共面折边绑定与界面传力", "四片主面与两片从面吻合，检查折线投影、传力、竖向位移和显示组。"),
    ("p0-e05af", "E05AF", "双线性曲面绑定与中心传力", "主从网格分区错开，核对面内四点插值、三帧传力、竖向位移与共享组复用。"),
    ("p0-e05ag", "E05AG", "曲面缺口与三维位置容差", "核对马鞍面边缘距离、容差切换、共享与未绑定节点、三帧传力和显示组。"),
    ("p0-e05ah", "E05AH", "折面部分覆盖与斜边投影传力", "核对斜边投影距离、容差切换、共享与未绑定节点、三帧传力和显示组。"),
    ("p0-e05ai", "E05AI", "带间隙折面绑定与初始调整", "核对坡面与折线的最近距离、初始调整、保留间隙、三帧传力和显示组。"),
    ("p0-e05aj", "E05AJ", "带间隙马鞍面的最近点与传力", "核对面内、边、角点投影及相同容差下的初始调整、三帧传力和显示组。"),
    ("p0-e05ak", "E05AK", "斜向分区曲面的间隙检查与传力", "核对斜向分区的最近点、容差和初始调整、三帧传力和显示组。"),
    ("p0-e05al", "E05AL", "零间隙斜分区曲面的共边绑定与传力", "四片主面与两片从面吻合，检查斜共边投影、传力、竖向位移和显示组。"),
    ("p0-e05am", "E05AM", "两对接触的压缩、卸载和分离", "按顺序创建两对主从面，核对罚刚度、五帧接触压力和两条支座反力曲线。"),
    ("p0-e05an", "E05AN", "库仑摩擦、滑移与切向反力反向", "编辑两组切向行为，核对十帧位移、支座反力、摩擦极限和回程分离。"),
    ("p0-e05ao", "E05AO", "共享接触属性与往复滑移", "在接触对中新建属性，复用、改名和修改，核对两对反向滑移的时刻。"),
    ("p0-e05ap", "E05AP", "压力相关摩擦与往复滑移", "给共用属性输入三行摩擦系数和接触压力，核对两对接触的插值与反向滑移。"),
    ("p0-e05aq", "E05AQ", "两对接触共用主面", "保留底座主面，改选第二个从面。交换后恢复主从面，再对比两对接触的压力和反向滑移。"),
    ("p0-e05ar", "E05AR", "查找接触对与连续底座传力", "按分离容差查找候选，逐行核对主从面和属性，批量创建后检查连续底座的传力与摩擦极限。"),
    ("p0-e05as", "E05AS", "编辑已有接触和绑定", "直接显示已有记录，筛选和排序后批量修改两对接触与一条绑定，检查取消、保存、求解和对象引用。"),
    ("p0-e05at", "E05AT", "批量编辑单元格与转换接触类型", "同列多选并修改，检查筛选和取消。两对接触转成绑定再转回，复核标识、压力表和十帧反力。"),
    ("p0-e05au", "E05AU", "按网格与原始几何重新计算间隙", "比较圆弧和网格的最近距离，验证交换、取消、文件校验、已有记录和重开工程。附示例与十帧计算结果。"),
    ("p0-e05av", "E05AV", "合并接触对与复核传力", "多选后右键或用工具栏合并，按排序保留首行参数。用一个接触定义求解两处往复滑移，核对十帧场值和支座反力。"),
    ("p0-e05aw", "E05AW", "按角度延伸表面与自动合并接触对", "比较折角和容差，识别过闭合与错位。三段底座延伸为共用主面，复算两处分离接触的十帧传力。"),
    ("p0-e05ax", "E05AX", "在视口补选和删除接触候选", "用视口点选主从面补齐漏检，删除多余候选，重算间隙后重新搜索。复核两对接触的十帧传力。"),
    ("p0-e05ay", "E05AY", "设置接触创建步并合并跨步记录", "批量设置创建步，处理不同步停用和属性修改。检查合并后的逐步输入，恢复传递后连续计算九秒。"),
    ("p0-e05az", "E05AZ", "跨步切换接触摩擦并核对连续传力", "反向步将压力相关摩擦换成常数 0.08。核对切换时刻和支座反力，最后卸载。"),
    ("p0-e05ba", "E05BA", "在分析步内线性改变接触摩擦", "在分析步的其他页选线性变化，核对摩擦系数从 0.2 降至 0.08 的四个增量及支座反力。"),
    ("p0-e05bb", "E05BB", "导入摩擦压力表并核对跨步滑移", "右键导入三行接触压力表，检查越界、插删行、回车追加与取消。从 0.2 过渡到压力表，卸载步检查继续查表。"),
    ("p0-e05bc", "E05BC", "从上一步的接触压力开始线性改变摩擦", "从压力表切换到常数，在预览和作业摘要中核对扩展要求。按第四秒各点的压力计算摩擦极限，查看反向滑移、卸载及 MCP 回读。"),
    ("p0-e05bd", "E05BD", "连续切换摩擦压力表并从双进程检查点恢复", "两次切换接触属性。双进程在第七个增量中断，从第六秒检查点恢复。逐帧查看缩步、反向滑移和卸载，再由 MCP 回读。"),
    ("p0-e05be", "E05BE", "连续两次中断后恢复接触作业并回看日志", "双进程在两个摩擦变化步分别中断。从第六秒和第九秒续算，回看两次中断日志，核对十四帧结果与 MCP 恢复计数。"),
    ("p0-e06bf", "E06BF", "连续两次中断检查点写入后恢复三份时程", "双进程作业在第五和第六步写入网格时中断。依次恢复，核对两次重算、九帧场结果和不同采样间隔的三条曲线。"),
    ("p0-c1228", "C1228", "构造线、约束、三点圆弧、材料单位和装配视图", "通过简单草图、钢材和长方体实例演示七项操作。查看分项属性、单位换算、框选和相机切换，在信息栏完成平移与旋转。"),
    ("p0-e06bg", "E06BG", "连续恢复后按分析步对齐不同采样范围的时程", "双进程作业两次恢复后，比较左右支座不同时间段的反力，切换总时间与步时间、设置帧增量，检查空区间对已有曲线的影响。"),
    ("p0-e06bh", "E06BH", "检查点写入两次中断后核对分段时程的重算值", "写入第七号和第十一号检查点时中断。查看监控数据页，核对主输出和早晚段的重算时刻，验证原始数据、绘图和 MCP 读回。"),
    ("p0-e06bi", "E06BI", "作业监控中的多步时间、缩步重试与续算增量", "回放四步接触实算日志。核对失败重试、时间增量和两次恢复后的步内编号，切换历次日志并用 MCP 检查提交快照。"),
    ("p0-e06bj", "E06BJ", "长日志查找与远端作业实时监控", "跨页搜索日志、检查警告和失败原因，随后提交三步作业，比较运行中可见的进度与下载后的完整记录。"),
    ("p0-e06bk", "E06BK", "远端日志滚动与监控重连", "在三步求解中观察日志超过两千行后的进度。断开后按原编号恢复监控，核对十二个增量、支座反力与 MCP 读回的作业编号。"),
    ("p0-e06bl", "E06BL", "断网期间保留作业进度与恢复下载", "运行中断网，离线保存重开工程，并按原编号补齐监控。最终日志下载中断后再取结果，核对二十四个增量、支座反力与 MCP 读回。"),
    ("p0-e06bm", "E06BM", "客户端异常退出后找回未保存的作业", "取得作业编号后强制结束测试客户端，新进程离线恢复记录，按原编号重连，核对增量、提交次数、结果与 MCP。"),
    ("p0-e06bn", "E06BN", "并排监控两份队列作业", "保留第一份监控，修改增量后再提交。单独断开、重连和关闭一个窗口，核对两份作业的编号、进度、结果与 MCP。"),
    ("p0-e06bo", "E06BO", "多份作业排期与独立终止", "分别按等待时长和指定时刻提交。取消一份等待，再终止一份正在计算的作业，复查第三份结果与 MCP 记录。"),
    ("p0-e06bp", "E06BP", "超长单行日志查找与诊断", "在十六兆以上的单行中查找中文、跨页匹配和时间戳，核对警告、失败提示及续算记录。"),
    ("p0-c1230", "C1230", "草图内外角、装配视角、平移起点和实例删除",
     "交换选线顺序验证内外角。演示两种视图旋转、平移顶点捕捉、从视口及模型树删除实例，并通过 MCP 复核恢复后的对象。"),
]
STYLE = """
*{box-sizing:border-box}body{margin:0;background:#f4f6f7;color:#132c41;font:16px/1.65 system-ui,sans-serif}
header{background:#102d44;color:white;padding:32px 0 30px}main,header>div{width:min(1160px,92%);margin:auto}
header small{letter-spacing:3px;color:#88dbd4;font-weight:650}h1{font-size:clamp(28px,4vw,46px);margin:6px 0}
section{margin:28px 0;display:grid;grid-template-columns:repeat(3,1fr);gap:18px}
article,details{background:#fff;border:1px solid #dbe2e7;border-radius:12px;padding:20px}
article{border-top:4px solid #087369;display:flex;flex-direction:column}
article>span{color:#066960;font:600 15px monospace}h2{margin:10px 0 2px;font-size:23px}
p{color:#42586a}article p{flex:1}a{color:#006562;text-underline-offset:3px}
article>a{font-weight:650;margin:4px 0 10px}ol{padding-left:26px}li{margin-bottom:6px}
nav{margin:20px 0;display:flex;flex-wrap:wrap;gap:8px 28px;align-items:center}
nav a:first-child{font-weight:650}nav small{margin-left:10px}
details{margin:14px 0;overflow:auto}summary{cursor:pointer;font-size:18px;font-weight:650}
table{width:100%;min-width:640px;border-collapse:collapse}td,th{padding:10px;border:1px solid #dbe2e7;text-align:left}
th{background:#eef4f6}td:first-child{white-space:nowrap}footer{padding:18px 0 36px;color:#42586a}
@media(max-width:850px){section{grid-template-columns:1fr}article,details{padding:14px}pre{overflow:auto}}
"""


def progress_summary():
    """Count separate evidence sets; a local pass does not close a customer task."""
    def rows(name, pattern):
        return re.findall(pattern, (DOCS / name).read_text(encoding="utf-8"), re.M)

    batches = rows("CAE现有交互补齐清单.md",
                   r"^\| (E0[2-7]) \| \[[^\]]+\]\((p0-e0[^/]+/index\.html)\)")
    recorded = {f"{folder}/index.html" for folder, code, *_ in VOLUMES
                if re.fullmatch(r"E0[2-7][A-Z]*", code)}
    if len(batches) != len(recorded) or {link for _, link in batches} != recorded:
        raise ValueError("E02～E07 记录与实录目录不一致")
    checks = rows("CAE下一阶段Abaqus交互优化清单.md", r"^\| .*\| 通过 \| 待核 \| 待签 \|$")
    manual = rows("E01-Windows与Abaqus双端验收.md", r"^\| \d+ \|")
    tasks = rows("CAE交互改造剩余任务清单.md", r"^\| \[([ xX])\] TASK-\d+ \|")
    if not (tasks and manual and batches):
        raise ValueError("未读到验收清单，请检查表格格式")
    labels = ("草图与特征", "属性与装配", "网格", "分析与载荷", "作业与结果", "工程与自动化")
    links = []
    for i, label in enumerate(labels, 2):
        group = [link for code, link in batches if code == f"E0{i}"]
        links.append(f'<a href="{group[-1]}">E0{i} {label} · {len(group)} 批</a>')
    return f"""<div id="progress"><h2>开发与验收进度</h2>
<p>客户需求共 {len(tasks)} 项，<strong>{tasks.count(' ')} 项待完整验收</strong>。
E02～E07 共 {len(batches)} 批实录。下列链接直达各模块最近一批。</p>
<nav aria-label="分模块最新实录">{''.join(links)}</nav>
<p>对照表中有 {len(checks)} 行本机通过、待双端复核和签收。E01 手册按操作整理了 {len(manual)} 项复测。
一次操作可能覆盖多行，不能据此推算整体完成率。</p>
<h2>下一步优先验证</h2>
<ol><li>使用本次 Windows 打包的两个程序，在中文路径和不同显示缩放下打开客户旧工程，核对 MCP 与手工编辑交接。</li>
<li>用客户多实例工程修改几何并重新划分网格，检查集合、截面和载荷引用。复算摩擦接触和非线性连续步，比较反力与时程。</li>
<li>对照真实 ODB 文件逐帧复核场值。对同一作业执行完整求解和中断续算，再在独立队列验证断网、重连与结果回传。</li></ol>
<nav><a href="CAE交互改造剩余任务清单.md">客户需求与剩余项</a>
<a href="CAE下一阶段Abaqus交互优化清单.md">逐项对照表</a></nav></div>"""


def verify_contact_example(saved, folder):
    """Validate the relocatable examples, including the hidden solver input."""
    base = f"docs/{folder}/"
    project = saved.read(base + "Balance.gmp.yaml").decode()
    case = ".work/case/Balance/Balance.i"
    deck = saved.read(base + case)
    expected = saved.read(base + "model.i").replace(b"file = bar.msh", b"file = ../../../bar.msh")
    if deck != expected or b"file = ../../../bar.msh" not in deck:
        raise ValueError(f"{folder} input does not reference the packaged mesh")
    paths = [(case, "input_sha256"), ("bar.msh", "sha256")]
    if folder == "p0-e05au":
        paths.append((".work/case/Balance/support.brep", "parent_brep_sha256"))
    for name, field in paths:
        digest = hashlib.sha256(saved.read(base + name)).hexdigest()
        if f": {name}\n" not in project or not re.search(
                rf"(?m)^ +{field}: {digest}$", project):
            raise ValueError(f"{folder} project path or hash mismatch for {name}")
    if folder in ("p0-e05ay", "p0-e05az", "p0-e05ba", "p0-e05bb", "p0-e05bc", "p0-e05bd", "p0-e05be", "p0-e06bg", "p0-e06bh"):
        history = saved.read(base + "History.gmp.yaml").decode()
        mesh_hash = hashlib.sha256(saved.read(base + "bar.msh")).hexdigest()
        if "path: bar.msh\n" not in history or f"sha256: {mesh_hash}\n" not in history:
            raise ValueError("Contact history snapshot cannot locate the packaged mesh")


def build():
    from narrate_cae_review import ensure_sources
    ensure_sources()
    files = set()
    cards = ""
    recent = []
    links = set()
    for folder, code, title, summary in VOLUMES:
        base = DOCS / folder
        data = json.loads((base / "timeline.json").read_text(encoding="utf-8"))
        assert hashlib.sha256((base / data["movie"]).read_bytes()).hexdigest() == data["sha256"]
        m, s = divmod(round(data["rows"][-1]["end"]), 60)
        recent.append(f'<span><a href="{folder}/{data["movie"]}">{code}　{title}</a>'
                      f'<small><a href="{folder}/index.html" aria-label="{code} 分章播放">分章播放</a></small></span>')
        cards += f"""<article><span>{code}</span><h2>{title}</h2>
        <small>{len(data['groups'])} 章　·　{len(data['rows'])} 段　·　约 {m:02d}:{s:02d}</small>
        <p>{summary}</p><a href="{folder}/index.html">打开逐项手册 →</a>
        <small><a href="{folder}/{data['movie']}">整片播放</a>　<a href="{folder}/timeline.json">时间索引</a></small></article>"""
        files.update(f for f in base.iterdir() if f.suffix in {".jpg",".txt",".json",".md",".html",".mp4",".i",".csv",".e",".msh"})
        html = (base / "index.html").read_text(encoding="utf-8")
        embedded = json.JSONDecoder().raw_decode(html.split(", docs=", 1)[1])[0]
        for content in embedded.values():
            for url in re.findall(r'(?:href|src)="([^"]+)"', content):
                if not url.startswith(("http", "#")):
                    links.add((base / url.split("#")[0]).resolve())

    page = f"""<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>CAE 交互与 MCP 验收</title><style>{STYLE}</style>
<header><div><small>GMP-ISE　 /　用户验收</small><h1>CAE 交互与 MCP 实测</h1>
解压后按操作编号定位视频。全部录像配有微软晓晓中文讲解和可开关的中文字幕。语速为 1.2 倍，画面保持原速。</div></header>
<main><nav aria-label="最近三期实录"><strong>最近实录</strong>{''.join(recent[-3:][::-1])}</nav>
{progress_summary()}
<p><a href="CAE对标Abaqus操作进度汇报.html">按模块查看对标进度与遗留项（E06BP 快照）</a></p>
<h2>先核对交付环境</h2>
<p>E01 留给 Windows 与同版 Abaqus 实机验证。展开下方说明，使用副本，保留失败记录。E02 至 E07 各卷按手册区分本机用例和节点实算，真实客户数据、完整生产工况及授权云端仍需单独验收。</p>
<details><summary>E01　Windows 与 Abaqus 操作说明</summary>{markdown((DOCS / "E01-Windows与Abaqus双端验收.md").read_text(encoding="utf-8"))}
<a href="../tools/e01_package_check.py">下载只读检查脚本</a></details>
<section>{cards}</section>
<h2>建议复验顺序</h2>
<ol><li>第一卷搜索客户场景，例如 <a href="p0-r14-r24/index.html#R21-01">网格播种</a>。展开“记录双端差异”，填写版本、默认值、初始焦点、按键和取消落点。保留未核空项。</li>
<li>第二卷检查 <a href="p0-r26/index.html#MAC-12">宏管理器</a>、
<a href="p0-r26/index.html#MAC-20">混合撤销</a>、
<a href="p0-r26/index.html#VUE-30">联动设置</a>、
<a href="p0-r26/index.html#VUE-32">保存视图</a>、
<a href="p0-r26/index.html#JOB-58">队列切换</a>和
<a href="p0-r26/index.html#RES-17">双结果联动</a>。对照下方两张清单。</li>
<li>第三卷从 <a href="p0-mcp/index.html#TEST-003">热膨胀棱柱</a> 到
<a href="p0-mcp/index.html#TEST-006">人工接手</a>。再看
<a href="p0-mcp/index.html#TEST-016">拒绝未确认提交</a> 与
<a href="p0-mcp/index.html#TEST-046">隔离成功用例</a>。自然语言为提示示例，回执由 JSON-RPC 客户端实测。</li></ol>"""
    for name in ["CAE现有交互补齐清单.md","CAE手册交互实施清单.md"]:
        source = DOCS / name
        title, rest = source.read_text(encoding="utf-8").split("\n", 1)
        page += f"<details><summary>{title[2:]}</summary>{markdown(rest)}</details>"
        files.add(source)
    page += f"""<details><summary>中文配音、字幕开关与复核方法</summary>
{markdown((DOCS / "CAE验收视频字幕与配音.md").read_text(encoding="utf-8"))}</details>
"""
    page += """<footer>复核记录保存在当前浏览器。迁移前请导出 JSON。历史附件中指向其他批次的原片与开发环境路径需回仓库查阅。手册链接需联网。<br>
<a href="p0-mcp/README.md">MCP 用例原文</a>　<a href="MCP跨AI会话使用手册.md">跨会话配置</a>　
<a href="p0-r26/checks.txt">交互测试记录</a>　<a href="p0-mcp/checks.txt">接口测试记录</a></footer></main></html>"""
    PORTAL.write_text(page + "\n", encoding="utf-8")
    files.update(links)
    files.add(DOCS / "CAE下一阶段Abaqus交互优化清单.md")
    # The module report links back to the original R14–R24 task evidence.
    files.add(DOCS / "CAE对标Abaqus操作进度汇报.html")
    files.update(DOCS / f"p0-r{batch}/verification.md"
                 for batch in ("14", "15", "16", "16b", "17", "18", "18b",
                               "19", "19b", "20", "21", "22", "23", "24"))
    files.update([PORTAL, DOCS / "MCP跨AI会话使用手册.md", DOCS / "CAE交互改造剩余任务清单.md", DOCS / "CAE验收视频字幕与配音.md",
                  ROOT / "tools/narrate_cae_review.py", ROOT / "tools/verify_cae_narration.py"])
    files.update([DOCS / "E01-Windows与Abaqus双端验收.md", DOCS / "p0-e06c/field-review.gmp.yaml",
                  ROOT / "tools/e01_package_check.py", ROOT / "tools/e01_verify_runs.py", ROOT / "tools/verify_cae_results.py",
                  ROOT / "tests/fixtures/cae/e04-kink.brep", ROOT / "tests/fixtures/cae/e04-ellipse.geo", ROOT / "tests/e04_million.py", ROOT / "tests/e06_results.py",
                  ROOT / "tests/r11_prism_solver.py",
                  ROOT / "tests/e06_transient_solver.py",
                  ROOT / "tests/e06_mpi_solver.py",
                  ROOT / "tests/fixtures/cae/e04-short-span.brep",
                  ROOT / "tests/fixtures/cae/e04-fold.brep", ROOT / "tools/verify_e04_fold.py",
                  ROOT / "tools/verify_e04_deviation.py", DOCS / "p0-e04f/deviation.geo",
                  ROOT / "tools/verify_e04_reopen.py", DOCS / "p0-e04g/projects.zip",
                  ROOT / "tools/verify_e04_quadratic.py", DOCS / "p0-e04h/deviation.geo",
                  ROOT / "tools/verify_e04_sweep.py", DOCS / "p0-e04i/hex27.geo", DOCS / "p0-e04i/wedge18.geo",
                  ROOT / "tools/verify_e04_mixed.py", DOCS / "p0-e04j/joined.geo",
                  DOCS / "p0-e04j/mixed_tet.geo", DOCS / "p0-e04j/mixed_sweep.geo",
                  ROOT / "tools/verify_e04_partition.py", DOCS / "p0-e04k/project.zip",
                  ROOT / "tools/verify_e04_shapes.py", DOCS / "p0-e04l/shape_sweep.geo",
                  DOCS / "p0-e04m/path_sweep.geo",
                  ROOT / "tools/verify_e04_opposite.py", DOCS / "p0-e04n/opposite_sweep.geo",
                  ROOT / "tools/verify_e04_bias.py", DOCS / "p0-e04o/bias_sweep.geo",
                  DOCS / "p0-e04p/double_sweep.geo",
                  ROOT / "tools/verify_e04_bores.py", DOCS / "p0-e04q/bore_sweep.geo",
                  DOCS / "p0-e04r/seed_sets.geo", DOCS / "p0-e04r/SeedSets.gmp.yaml", DOCS / "p0-e04r/seed_sets_project.zip",
                  DOCS / "p0-e04s/mixed_seeds.geo", DOCS / "p0-e04s/MixedSeeds.gmp.yaml", DOCS / "p0-e04s/mixed_seeds_project.zip",
                  ROOT / "tools/verify_e04_pins.py", DOCS / "p0-e04t/pinned_seeds.geo", DOCS / "p0-e04t/PinnedSeeds.gmp.yaml", DOCS / "p0-e04t/pinned_seeds_project.zip",
                  DOCS / "p0-e04u/pinned_sweep.geo", DOCS / "p0-e04u/PinnedSweep.gmp.yaml", DOCS / "p0-e04u/pinned_sweep_project.zip",
                  DOCS / "p0-e04v/split_rims.geo", DOCS / "p0-e04v/SplitRims.gmp.yaml", DOCS / "p0-e04v/split_rims_project.zip",
                  ROOT / "tools/verify_e04_features.py",
                  ROOT / "tools/verify_e04_curved_fan.py", ROOT / "tests/fixtures/cae/e04-curved-fan.inp",
                  ROOT / "tools/verify_e04_partial_rims.py", ROOT / "tests/fixtures/cae/e04-partial-rims.inp",
                  ROOT / "tools/verify_e04_mixed_rims.py", ROOT / "tests/fixtures/cae/e04-mixed-rims.inp",
                  ROOT / "tools/verify_e04_perspective.py", ROOT / "tests/fixtures/cae/e04-perspective.inp",
                  ROOT / "tools/verify_e04_clipping.py", ROOT / "tests/fixtures/cae/e04-clipping.inp",
                  ROOT / "tools/verify_e04_million.py",
                  ROOT / "tools/verify_e04_bulk_hex.py",
                  ROOT / "tools/verify_e04_warped_hex.py",
                  ROOT / "tools/verify_nested_revolution.py",
                  ROOT / "tests/e05_point_balance.py", ROOT / "tests/e05_step_response.py", ROOT / "tests/fixtures/cae/bar.msh",
                  ROOT / "tests/e07_support.py", ROOT / "tests/fixtures/cae/e07-supported.inp", ROOT / "tests/fixtures/cae/e07-motion.inp",
                  ROOT / "tests/fixtures/cae/e05-node-set.inp",
                  ROOT / "tests/fixtures/cae/e05-add.inp",
                  ROOT / "tests/fixtures/cae/e05-history.inp",
                  ROOT / "tests/fixtures/cae/e05-amplitude.inp",
                  ROOT / "tests/fixtures/cae/e05-force-ramp.inp",
                  ROOT / "tests/fixtures/cae/e05-moment.inp",
                  ROOT / "tests/fixtures/cae/e05-add-curves.inp",
                  ROOT / "tests/fixtures/cae/e05-depth.inp",
                  ROOT / "tests/fixtures/cae/e05-c3d10.inp",
                  ROOT / "tests/fixtures/cae/e05-c3d20.inp",
                  ROOT / "tests/fixtures/cae/e07-overlap.inp",
                  ROOT / "tests/fixtures/cae/e07-displacement.inp",
                  ROOT / "tests/fixtures/cae/e07-repeat.inp",
                  ROOT / "tests/fixtures/cae/e07-ramp.inp",
                  ROOT / "tests/fixtures/cae/e07-interval.inp",
                  ROOT / "tests/fixtures/cae/e07-smooth.inp",
                  ROOT / "tests/fixtures/cae/e07-analytic.inp", ROOT / "tests/verify_analytic_amplitude.py",
                  ROOT / "tests/fixtures/cae/e07-plastic.inp", DOCS / "p0-e07m/plastic-preview.inp",
                  ROOT / "tests/fixtures/cae/e07-cyclic.inp", DOCS / "p0-e07n/cyclic-preview.inp",
                  ROOT / "tests/fixtures/cae/e07-johnson-cook.inp", DOCS / "p0-e07o/johnson-preview.inp",
                  ROOT / "tests/fixtures/cae/e07-rate.inp", DOCS / "p0-e07p/rate-preview.inp",
                  ROOT / "tests/fixtures/cae/e07-recovery.inp", DOCS / "p0-e07q/keyword-preview.inp",
                  ROOT / "tests/fixtures/cae/e07-buffers.inp", DOCS / "p0-e07r/buffer-preview.inp",
                  ROOT / "tests/fixtures/cae/e07-fields.inp", ROOT / "tests/fixtures/cae/e07-fields.txt",
                  DOCS / "p0-e07s/fields-preview.inp",
                  ROOT / "tests/fixtures/cae/e07-xy.inp", DOCS / "p0-e07t/xy-pairs.csv",
                  ROOT / "tests/verify_material_xy.py",
                  DOCS / "p0-e07u/xy-views.csv",
                  DOCS / "p0-e07v/xy-axes.csv", ROOT / "tests/verify_xy_axes.py",
                  DOCS / "p0-e07w/xy-legend.txt", ROOT / "tests/verify_xy_legend.py",
                  DOCS / "p0-e07x/xy-curves.csv", ROOT / "tests/verify_xy_curves.py",
                  ROOT / "tests/verify_shell_sections.py",
                  ROOT / "tests/verify_shell_normals.py",
                  ROOT / "tests/verify_shell_curved.py",
                  ROOT / "tests/verify_solid_axes.py",
                  ROOT / "tests/verify_datum_pick.py",
                  ROOT / "tests/verify_polar_axes.py",
                  ROOT / "tests/verify_shell_datum.py",
                  ROOT / "tests/verify_shell_poles.py",
                  ROOT / "tests/verify_orientation_labels.py",
                  ROOT / "tests/verify_surface_sides.py",
                  ROOT / "tests/verify_mirror_sides.py",
                  ROOT / "tests/verify_mixed_sides.py",
                  ROOT / "tests/verify_interior_cycle.py",
                  ROOT / "tests/verify_pressure_total.py",
                  ROOT / "tests/verify_curved_pressure.py", ROOT / "tests/fixtures/cae/curved-pressure.msh", ROOT / "tests/fixtures/cae/curved-hex20.msh",
                  ROOT / "tests/verify_mixed_pressure.py", ROOT / "tests/fixtures/cae/mixed-pressure.msh",
                  ROOT / "tests/verify_tie_sets.py",
                  ROOT / "tests/verify_nodal_tie.py",
                  ROOT / "tests/verify_partial_pressure.py", ROOT / "tests/fixtures/cae/partial-pressure.msh",
                  ROOT / "tests/verify_gap_pressure.py", ROOT / "tests/fixtures/cae/gap-pressure.msh",
                  *(DOCS / "p0-e05u/keep" / name for name in ("model.i", "bar.msh", "history.csv", "field.e", "solver.txt")),
                  ROOT / "tests/verify_edge_tie.py",
                  ROOT / "tests/verify_shared_tie.py", ROOT / "tests/fixtures/cae/shared-pressure.msh",
                  ROOT / "tests/verify_midside_tie.py", ROOT / "tests/fixtures/cae/midside-pressure.msh", ROOT / "tests/fixtures/cae/midside-all-shared.msh",
                  ROOT / "tests/verify_full_tie.py", ROOT / "tests/fixtures/cae/full-shared-pressure.msh",
                  ROOT / "tests/verify_notched_tie.py", ROOT / "tests/fixtures/cae/notched-pressure.msh",
                  ROOT / "tests/verify_folded_tie.py", ROOT / "tests/fixtures/cae/folded-pressure.msh",
                  ROOT / "tests/verify_saddle_tie.py", ROOT / "tests/fixtures/cae/saddle-pressure.msh",
                  ROOT / "tests/verify_trimmed_tie.py", ROOT / "tests/fixtures/cae/trimmed-pressure.msh",
                  ROOT / "tests/verify_bevel_tie.py", ROOT / "tests/fixtures/cae/bevel-pressure.msh",
                  ROOT / "tests/verify_ridge_gap_tie.py", ROOT / "tests/fixtures/cae/ridge-gap-pressure.msh",
                  ROOT / "tests/verify_saddle_gap_tie.py", ROOT / "tests/fixtures/cae/saddle-gap-pressure.msh",
                  ROOT / "tests/verify_skew_gap_tie.py", ROOT / "tests/fixtures/cae/skew-gap-pressure.msh",
                  ROOT / "tests/verify_diagonal_tie.py", ROOT / "tests/fixtures/cae/diagonal-pressure.msh",
                  ROOT / "tests/verify_contact_pairs.py", ROOT / "tests/fixtures/cae/contact-pairs.msh",
                  ROOT / "tests/verify_friction_slide.py",
                  ROOT / "tests/verify_shared_contact.py",
                  ROOT / "tests/verify_pressure_friction.py",
                  ROOT / "tests/verify_shared_main.py", ROOT / "tests/fixtures/cae/shared-main.msh",
                  ROOT / "tests/verify_continuous_main.py", ROOT / "tests/fixtures/cae/continuous-main.msh",
                  *(DOCS / "p0-e05ag/offset" / name for name in ("model.i", "bar.msh", "history.csv", "field.e", "solver.txt")),
                  *(DOCS / "p0-e05ah/offset" / name for name in ("model.i", "bar.msh", "history.csv", "field.e", "solver.txt")),
                  *(DOCS / "p0-e05ai/offset" / name for name in ("model.i", "bar.msh", "history.csv", "field.e", "solver.txt")),
                  *(DOCS / "p0-e05aj/offset" / name for name in ("model.i", "bar.msh", "history.csv", "field.e", "solver.txt")),
                  *(DOCS / "p0-e05ak/offset" / name for name in ("model.i", "bar.msh", "history.csv", "field.e", "solver.txt")),
                  *(DOCS / "p0-e05z/keep" / name for name in ("model.i", "bar.msh", "history.csv", "field.e", "solver.txt")),
                  ROOT / "tests/verify_tied_pressure.py", ROOT / "tests/fixtures/cae/tied-pressure.msh",
                  ROOT / "tests/verify_linked_fields.py", DOCS / "p0-e06d/linked.gmp.yaml",
                  ROOT / "tests/verify_animation.py",
                  ROOT / "tests/verify_active_frames.py",
                  ROOT / "tests/verify_scale_animation.py",
                  ROOT / "tests/verify_xy_tracker.py",
                  ROOT / "tests/verify_xy_combine.py",
                  ROOT / "tests/verify_xy_process.py",
                  ROOT / "tests/verify_xy_filter.py",
                  ROOT / "tests/verify_xy_numeric.py", DOCS / "p0-e06l/sweep.gmp.yaml",
                  ROOT / "tests/verify_harmonic.py", DOCS / "p0-e06m/harmonic.gmp.yaml",
                  ROOT / "tests/verify_frame_domains.py", DOCS / "p0-e06n/domains.gmp.yaml",
                  ROOT / "tests/verify_odb.py", ROOT / "tools/cae_odb_reader.py", ROOT / "tests/odb_fixture_launcher.py",
                  ROOT / "tests/verify_symbols.py", DOCS / "p0-e06p/symbols.gmp.yaml",
                  ROOT / "tests/verify_arrow_style.py",
                  ROOT / "tests/verify_shape_plots.py",
                  ROOT / "tests/verify_tensor_symbols.py", DOCS / "p0-e06s/tensors.gmp.yaml",
                  ROOT / "tests/verify_complex_tensors.py", DOCS / "p0-e06t/phasors.gmp.yaml",
                  ROOT / "tests/verify_tensor_frames.py",
                  ROOT / "tests/verify_vector_frames.py",
                  ROOT / "tests/verify_moving_frames.py",
                  ROOT / "tests/verify_axes_manager.py",
                  ROOT / "tests/verify_odb_close.py",
                  ROOT / "tests/verify_curved.py",
                  ROOT / "tests/verify_angular.py",
                  ROOT / "tests/verify_rigid.py",
                  ROOT / "tests/verify_pick_axes.py",
                  ROOT / "tests/verify_nodal.py", DOCS / "p0-e06ad/nodal.inp",
                  ROOT / "tests/verify_deck.py", *sorted((DOCS / "p0-e06ae").rglob("*.inp")),
                  ROOT / "tests/verify_symbol_limits.py",
                  ROOT / "tests/verify_result_groups.py", DOCS / "p0-e06ag/groups.xml",
                  ROOT / "tests/verify_element_groups.py", DOCS / "p0-e06ah/groups.xml",
                  ROOT / "tests/verify_node_groups.py", DOCS / "p0-e06ai/groups.xml",
                  ROOT / "tests/verify_value_groups.py", DOCS / "p0-e06aj/groups.xml", DOCS / "p0-e06aj/contributions.bin",
                  ROOT / "tests/verify_boolean_groups.py", DOCS / "p0-e06ak/groups.xml", DOCS / "p0-e06ak/contributions.bin",
                  ROOT / "tests/verify_picked_groups.py", DOCS / "p0-e06al/groups.xml",
                  ROOT / "tests/verify_linked_groups.py", DOCS / "p0-e06am/groups.xml",
                  ROOT / "tests/verify_common_outputs.py",
                  ROOT / "tests/verify_time_units.py", DOCS / "p0-e07ab/clocks.gmp.yaml",
                  ROOT / "tests/verify_tensor_groups.py", DOCS / "p0-e06an/groups.xml", DOCS / "p0-e06an/contributions.bin",
                  ROOT / "tests/verify_complex_groups.py", DOCS / "p0-e06ao/groups.xml", DOCS / "p0-e06ao/contributions.bin",
                  ROOT / "tests/verify_harmonic_groups.py", DOCS / "p0-e06ap/groups.xml", DOCS / "p0-e06ap/contributions.bin",
                  ROOT / "tests/verify_projected_groups.py", DOCS / "p0-e06aq/groups.xml", DOCS / "p0-e06aq/contributions.bin",
                  DOCS / "p0-e06aq/projection.inp",
                  DOCS / "p0-e07bo/Fold.inp", DOCS / "p0-e07bo/aligned.inp", DOCS / "p0-e07bo/flipped.inp",
                  DOCS / "p0-e07bp/Quadratic.inp", DOCS / "p0-e07bp/Membrane.inp", DOCS / "p0-e07bp/aligned.inp", DOCS / "p0-e07bp/flipped.inp",
                  DOCS / "p0-e07bq/Hybrid.inp", DOCS / "p0-e07bq/Skin.inp", DOCS / "p0-e07bq/aligned.inp", DOCS / "p0-e07bq/flipped.inp",
                  DOCS / "p0-e07br/Layers.inp", DOCS / "p0-e07br/aligned.inp", DOCS / "p0-e07br/flipped.inp",
                  DOCS / "p0-e07bs/Proximity.inp", DOCS / "p0-e07bs/narrow.inp", DOCS / "p0-e07bs/reference.inp",
                  DOCS / "p0-e07bt/LaminateTest.inp", DOCS / "p0-e07bt/changed.inp",
                  DOCS / "p0-e07bu/StackTest.inp", DOCS / "p0-e07bu/changed.inp",
                  DOCS / "p0-e07bv/Before.inp", DOCS / "p0-e07bv/changed.inp",
                  DOCS / "p0-e07bw/Taper.inp", DOCS / "p0-e07bw/changed.inp",
                  DOCS / "p0-e07bx/Gauge.inp", DOCS / "p0-e07bx/changed.inp",
                  DOCS / "p0-e07by/LayersField.inp", DOCS / "p0-e07by/changed.inp",
                  DOCS / "p0-e07bz/Rotations.inp", DOCS / "p0-e07bz/changed.inp",
                  DOCS / "p0-e07ca/PlyAxes.inp", DOCS / "p0-e07ca/changed.inp",
                  DOCS / "p0-e07cb/PolarPly.inp", DOCS / "p0-e07cb/changed.inp",
                  DOCS / "p0-e07cc/PickPly.inp", DOCS / "p0-e07cc/changed.inp",
                  ROOT / "tests/verify_moving_groups.py", DOCS / "p0-e06ar/groups.xml",
                  ROOT / "tests/verify_cell_vectors.py",
                  ROOT / "tests/verify_material_axes.py", DOCS / "p0-e06at/odb.orient",
                  ROOT / "tests/verify_section_points.py", DOCS / "p0-e06au/odb.orient", DOCS / "p0-e06au/odb.sections",
                  ROOT / "tests/verify_section_envelope.py", DOCS / "p0-e06av/odb.envelope", DOCS / "p0-e06av/odb.sections",
                  ROOT / "tests/verify_section_plies.py", DOCS / "p0-e06aw/odb.sections", DOCS / "p0-e06aw/linked.sections",
                  ROOT / "tests/verify_element_probe.py", DOCS / "p0-e06ax/probe.rpt",
                  DOCS / "p0-e06ax/odb.sections", DOCS / "p0-e06ax/odb.envelope",
                  ROOT / "tests/verify_node_probe.py", DOCS / "p0-e06ay/nodes.rpt", DOCS / "p0-e06ay/odb.contributions",
                  ROOT / "tests/verify_shell_probe.py", DOCS / "p0-e06az/shell-nodes.rpt", DOCS / "p0-e06az/odb.contributions",
                  DOCS / "p0-e06az/odb.sections", DOCS / "p0-e06az/odb.envelope",
                  ROOT / "tests/e07_queues.py", ROOT / "tests/fixtures/cae/e07-instances.inp"])
    files.update([ROOT / "tests/test_contact_gap.cpp", DOCS / "p0-e05au/Balance.gmp.yaml",
                  DOCS / "p0-e05au/.work/case/Balance/Balance.i",
                  DOCS / "p0-e05au/.work/case/Balance/support.brep"])
    files.update([ROOT / "tests/test_native_input.cpp", DOCS / "p0-e05av/Balance.gmp.yaml",
                  DOCS / "p0-e05av/.work/case/Balance/Balance.i"])
    files.update([ROOT / "tests/fixtures/cae/contact-ramp.msh", ROOT / "tests/fixtures/cae/segmented-base.msh",
                  DOCS / "p0-e05aw/Balance.gmp.yaml", DOCS / "p0-e05aw/.work/case/Balance/Balance.i"])
    files.update([ROOT / "tests/fixtures/cae/continuous-main.msh",
                  DOCS / "p0-e05ax/Balance.gmp.yaml", DOCS / "p0-e05ax/.work/case/Balance/Balance.i"])
    files.update([DOCS / "p0-e05ay/Balance.gmp.yaml", DOCS / "p0-e05ay/History.gmp.yaml",
                  DOCS / "p0-e05ay/.work/case/Balance/Balance.i"])
    files.update([DOCS / "p0-e05az/Balance.gmp.yaml", DOCS / "p0-e05az/History.gmp.yaml",
                  DOCS / "p0-e05az/.work/case/Balance/Balance.i"])
    files.update([DOCS / "p0-e05ba/Balance.gmp.yaml", DOCS / "p0-e05ba/History.gmp.yaml",
                  DOCS / "p0-e05ba/.work/case/Balance/Balance.i"])
    files.update([ROOT / "tests/fixtures/cae/pressure-ramp.csv", DOCS / "p0-e05bb/Balance.gmp.yaml",
                  DOCS / "p0-e05bb/History.gmp.yaml", DOCS / "p0-e05bb/.work/case/Balance/Balance.i"])
    files.update([ROOT / "solver/contact/GmpContact.C", ROOT / "solver/contact/build.sh",
                  DOCS / "p0-e05bc/Balance.gmp.yaml", DOCS / "p0-e05bc/History.gmp.yaml",
                  DOCS / "p0-e05bc/.work/case/Balance/Balance.i"])
    files.update([ROOT / "tests/verify_replay_histories.py", ROOT / "tests/verify_contact_recovery.py", ROOT / "tests/e06_mpi_solver.py",
                  DOCS / "p0-e05bd/Balance.gmp.yaml", DOCS / "p0-e05bd/History.gmp.yaml",
                  DOCS / "p0-e05bd/.work/case/Balance/Balance.i",
                  ROOT / "src/CaeHistoryReplay.h", ROOT / "src/CaeJobProgress.h",
                  ROOT / "src/CaeJobLog.h", ROOT / "src/CaeRemoteJob.h",
                  ROOT / "src/CaeJobLogStream.h",
                  ROOT / "src/CaeJobJournal.h", ROOT / "tests/e06_crash_monitor.py",
                  ROOT / "tests/e06_multi_schedule.py",
                  ROOT / "tests/e06_offline_monitor.py", ROOT / "tests/r23_recovery_tour.py",
                  *(ROOT / "tests/fixtures/cae/monitor" / f"{name}.txt"
                    for name in ("full", "initial", "middle", "final")),
                  DOCS / "p0-e06bh/Balance.gmp.yaml", DOCS / "p0-e06bh/History.gmp.yaml",
                  DOCS / "p0-e06bh/.work/case/Balance/Balance.i",
                  DOCS / "p0-e06bg/Balance.gmp.yaml", DOCS / "p0-e06bg/History.gmp.yaml",
                  DOCS / "p0-e06bg/.work/case/Balance/Balance.i",
                  DOCS / "p0-e05be/Balance.gmp.yaml", DOCS / "p0-e05be/History.gmp.yaml",
                  DOCS / "p0-e05be/.work/case/Balance/Balance.i"])
    archive = DOCS / "GMP-ISE-Review.zip"
    # A failed build must leave the previous verified archive available.
    with tempfile.TemporaryDirectory(dir=DOCS) as work:
        staged = Path(work) / archive.name
        with ZipFile(staged, "w") as out:
            out.writestr("index.html", page.replace("<title>", '<base href="docs/"><title>', 1))
            for f in sorted(files):
                key = f.relative_to(ROOT).as_posix()
                if key == "docs/p0-week-20261225/README.md":
                    out.writestr(key, subprocess.check_output(["git","show","HEAD:"+key],cwd=ROOT))
                else:
                    out.write(f, key, ZIP_STORED if f.suffix == ".mp4" else ZIP_DEFLATED)
        with ZipFile(staged) as saved:
            for folder in ("p0-e05au", "p0-e05av", "p0-e05aw", "p0-e05ax", "p0-e05ay", "p0-e05az", "p0-e05ba", "p0-e05bb", "p0-e05bc", "p0-e05bd", "p0-e05be", "p0-e06bg", "p0-e06bh"):
                verify_contact_example(saved, folder)
            bad = saved.testzip()
            if bad:
                raise ValueError(f"Invalid archive entry: {bad}")
            print(archive, len(saved.namelist()), "files")
        staged.replace(archive)


if __name__ == "__main__":
    build()

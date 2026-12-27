# Abaqus/CAE 手册交互实施清单

按 2025 英文版操作手册核对[已有实现](CAE现有交互补齐清单.md)。先补两处已有工具的操作差异，再加联动和自定义视图。手册路径用于确定控件和操作，双端视觉及按键一致性另行验收。

| 编号 | 排期与依据 | 实施与验收 | 状态 |
|---|---|---|---|
| A01 | P0 [宏管理器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dbsmanagemacros.htm) | 文件 → 宏管理器 → 创建 → 新名称 → 继续。出现非模态录制提示，停止录制返回列表。 | R25 本机通过 · cae_ui_r13_transfer |
| A02 | P0 同上 | 多选时禁用运行，批量删除需确认，取消保留，重新加载不关闭管理器。 | R25 本机通过 · cae_ui_r13_transfer |
| A03 | P0 [联动视口](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-cnvlinkoptions.htm) | 视口菜单直接开关或管理器设置。选择参与视口、视图操作、变量和帧，测试全选、清空、确定与取消。 | [相机、场变量和帧](p0-r26/verification.md) · [三视口帧导航与帧选择](p0-e06d/verification.md) · [时间历程动画](p0-e06e/verification.md) · [活动步和帧](p0-e06f/verification.md) · [比例因子动画](p0-e06g/verification.md) · [时变 XY 联动](p0-e06h/verification.md) · [历史运算与 XY 组合曲线](p0-e06i/verification.md) · [拟合、采样与平滑](p0-e06j/verification.md) · [低通滤波和降采样](p0-e06k/verification.md) · [复数历史输出](p0-e06l/verification.md) · [复数场与谐波动画](p0-e06m/verification.md) · [模态、频率与弧长帧](p0-e06n/verification.md) · [只读打开 ODB（模拟接口）](p0-e06o/verification.md) |
| A04 | P1 [保存视图](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-viwuserviewsavebtn.htm) | 视图 → 保存，指定目标视口，自动适配与保留当前位置，四个会话级用户视图。 | [保存与恢复通过](p0-r26/verification.md) |
| A05 | P1 [应用视图](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-viwcustombtn.htm) | 视图 → 工具栏 → 视图。六面与等轴、用户视图、双窗点选和联动应用。 | [保存与恢复通过](p0-r26/verification.md) |
| A06 | P1 [符号变量](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ressymboltabbtn.htm) · [联动管理器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-cnvlinkoptions.htm) | 绘图 → 符号，结果 → 场输出 → 符号变量。选择合量和分量，分开联动变形形状、变量和动画。 | [E06P 双视口节点矢量](p0-e06p/verification.md) · 张量及真实 ODB 待验 |
| A07 | P1 [场输出工具栏](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-resfoutputtoolbar.htm) · [矢量样式](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-symvectorcolor.htm) | 选择变量和分量，开关同步绘图状态。选项 → 符号 → 颜色与样式 → 矢量，比较模型与屏幕尺寸。 | [E06Q 复测](p0-e06q/verification.md) · 缩放公式和采样分布待双端对照 |
| A08 | P1 [叠加原形和变形](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-defshowundefbtn.htm) · [多绘图状态](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-custommultistate.htm) | 绘图 → 变形形状，允许多个绘图状态，添加原形。选项 → 叠加，调整偏移。云图和符号可在两种形状上显示。 | [E06R 复测](p0-e06r/verification.md) · 材料方向、跨库叠图和实机对照待办 |
| A09 | P1 [符号变量](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-ressymboltabbtn.htm) · [拉压箭头](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-symconcept.htm) | 结果 → 场输出 → 符号变量，筛选形心或节点。选择全部或单个主分量及直接分量，通用选项中调整透明度。 | [E06S 复测](p0-e06s/verification.md) · 积分点和真实 ODB 双端待验 |
| A10 | P1 [复数结果](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-resconceptcomplex.htm) · [复数形式](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-rescomplexform.htm) | 场输出 → 符号变量，选择带星号的张量。在结果选项中切换复数形式，播放谐波动画后恢复。 | [E06T 复测](p0-e06t/verification.md) · 幅值方向与包络双端待验 |
| A11 | P1 [结果坐标变换](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm) | 结果 → 选项 → 变换，按名称筛选直角坐标系，应用后检查张量分量与主轴。 | [E06U 复测](p0-e06u/verification.md) · 模拟接口，真实 ODB 待验，节点与随动见 A12、A13 |
| A12 | P1 [创建固定坐标系](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescsysfixed.htm) | 工具 → 坐标系 → 创建，输入三点或拾取节点，在结果选项切换坐标系。放大后拾取仍按真实位移。 | [E06V 复测](p0-e06v/verification.md) · 模拟接口，真实 ODB、节点局部方向待验，随动见 A13 |
| A13 | P1 [创建随动坐标系](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-m-ResCsys-sb.htm) | 选择跟随三个节点、圆弧上的三个节点或单个节点。结果选项切换变形影响，核对显示和运算的比例。 | [E06W 复测](p0-e06w/verification.md) · 模拟实数场，真实 ODB 待验，曲线坐标见 A16，相对运动见 A18 |
| A14 | P1 [单个坐标系的显示](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dspdynamiccsys.htm) | 管理器区分当前会话和 ODB，结果树控制显示与高亮，检查重命名、多选删除和跨库隔离。 | [E06X 复测](p0-e06x/verification.md) · 只读模拟接口，写入与真实 ODB 待核，显式关闭见 A15 |
| A15 | P1 [关闭输出数据库](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dbsviwcloseodb.htm) | 从文件菜单查看各库更新时间和引用视口，选择一个关闭，清空关联视口，核对其他库不受影响。 | [E06Y 复测](p0-e06y/verification.md) · 双库模拟、三视口通过，真实文件和双端待核 |
| A16 | P1 [变换场结果](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm) | 创建圆柱与球坐标系，按原位置或真实位移后的位置逐点计算方向，核对矢量、张量和符号图。 | [E06Z 复测](p0-e06z/verification.md) · 模拟双实例通过，极点和真实 ODB 双端待核，角度变换见 A17 |
| A17 | P1 [角度变换](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm) | 结果 → 选项 → 变换 → 角度。圆柱与球坐标仅对适用的节点场分量显示 AT，核对弧度、角差、坐标和模长。 | [E06AA 复测](p0-e06aa/verification.md) · 模拟 U、COORD 通过，随动、奇点及真实 ODB 双端待核 |
| A18 | P1 [刚体变换](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm) · [计算方式](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-resconceptcompute.htm) | 变换 → 用户指定，选择随动坐标系后分别启用主变量、主变量和变形变量，核对 RT 图例、读数、形状和恢复。 | [E06AB 复测](p0-e06ab/verification.md) · 模拟实数 U 与 COORD 通过，复数、曲线轴及真实 ODB 双端待核 |

## 后续核验范围

积分点、张量符号标签与限值、材料方向、跨库叠图及完整色谱库、真实 ODB 双端复测、频率、模态、Riks 及基态的实算归档、剖切、截面点、复数张量的随动变换与路径、滤波边界与采样参数的双端核对、绘图状态和标注还需相应结果数据、渲染和对照用例。宏使用 GMP-ISE 的 JSON 操作协议，保留写入授权和预检，不能执行 Abaqus Python。[四视口布局](p0-e07z/verification.md)覆盖水平、垂直平铺及级联，参见[平铺操作](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-cnvtileview.htm)。本清单针对当前 CAE 工作流，未把手册中其他求解器与插件功能列为已支持。

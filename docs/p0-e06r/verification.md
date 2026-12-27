# E06R　原形、变形与多绘图状态

[分段实录](index.html) · [合成工程](../p0-e06p/symbols.gmp.yaml) · [场文件](../p0-e06p/symbols.e) · [节点读数](shapes.csv) · [测试与 MCP 回执](checks.txt)

## 操作与验收

1. 把工程与场文件放在同一目录，打开工程，作业管理器选 Response → 结果。选节点场 S、总帧 1、变形变量 disp，系数设为 1，关闭结果面板。星号表示复数场，本例显示实部。
2. 选择绘图 → [未变形形状](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-undproduce.htm)。确认云图、图例和矢量符号消失，梁端回到原位。开启场输出工具栏的「同步绘图状态」，切到变形变量，或选择绘图 → [变形形状](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-defproduce.htm)。梁端沿 Y 移动 0.6，无主变量着色。
3. 打开「允许多个绘图状态」，再选未变形形状。原形半透明，变形梁保持可见。参见[叠加示例](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEGSARefMap/simagsa-t-vismoddefcustom.htm)。
4. 选项 → 叠加 → 其他 → 半透明，取消「应用半透明」。转到偏移页，选均匀，输入 0.001，点应用。试改为 0.2 后取消，确认已应用的 0.001 保留。单独显示形状时不应用叠加选项。可另试非均匀偏移，并分别设置 X、Y、Z。
5. 关闭「允许多个绘图状态」，原形优先保留。关闭[同步绘图状态](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-resfoutputtoolbar.htm)，切回主变量，原形保持。再次开启同步并选择 S，恢复变形云图。
6. 选择绘图 → 云图 → 在两种形状上。切到总帧 0，再返回总帧 1。两层应使用同一帧和同一色标。切到绘图 → 符号 → 在两种形状上，核对两组箭头的起点。参见[两种形状叠加](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-defshowundefbtn.htm)。
7. 在变形形状上显示符号，开启多绘图状态，再选择变形形状上的云图，箭头和云图同时可见。关掉多选后保留云图。依据[多绘图状态手册](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-custommultistate.htm)，已实现类型的优先顺序为未变形形状、变形形状、云图、符号。
8. 创建第二视口。联动视口管理器中启用联动、全选，再取消「绘图状态」。右图选择原形，左图保留变形云图。切回上一视口，重新勾选「绘图状态」，选择变形形状。两图都撤去图例。在两种形状上恢复云图，核对偏移仍为 0.001。
9. 在两个视口叠加变形形状和未变形形状。选项 → 叠加 → 基本，选线框。在颜色与样式页设置红色边线，其他 → 偏移选非均匀，按 X、Y、Z 输入 0.1、−0.2、0.05。点确定。两图原形都应以红色线框显示，变形梁未被平移。
10. 交换 → MCP 只读自测，核对握手、工具清单、会话和归档作业。测试还会比较模型版本及前后作业列表。未提交新作业。

## 数值检查

从总包根目录运行 `python3 tests/verify_shape_plots.py`，无需安装 GUI。脚本复算 31 组视口及图层读数，每组 36 个表面节点，共 1116 条。CSV 的 layer 为 0 时表示主图，1 表示叠加的原形。arrows 记录输入位置数，零矢量在绘制时隐藏。

| 检查项 | 预期结果 |
|---|---|
| 变形梁 | F1 节点的 Y 位移为 0.6 × X / 8，F0 减半。X、Z 不变。 |
| 原形 | 默认零位移，初始叠加不透明度为 0.3。应用后仅显示坐标各加 0.001，不透明度为 1。 |
| 往返切帧 | F1 → F0 → F1，两层场 S 上限为 3 → 1.5 → 3。巡览直接检查映射器和场数组。 |
| 符号图 | 双形状输入 72 个位置，单形状输入 36 个位置。巡览逐点检查箭头与显示节点重合。 |

## 实机待验

按[Windows 与 Abaqus 双端验收第 83 项](../E01-Windows与Abaqus双端验收.md)在 Windows 重做上述操作。Abaqus 端选一份有两个不同位移帧、一个标量场和一个矢量场的 ODB，记录工具位置、形状优先级、透明度、偏移方向、切帧和视口联动差异。

本轮是 macOS 合成 Exodus 验证。均匀偏移按原形显示坐标的三个轴等量平移实现，默认采用白色半透明叠加。与 Abaqus 的偏移基准、默认样式和遮挡效果仍需双端对照。自动测试覆盖均匀和分轴偏移、线框及红色边线，面颜色与所有透明度组合未逐项测试。当前可组合原形、变形、云图与节点矢量，材料方向、张量符号、完整边线分类、标签法向和跨数据库叠图仍未覆盖。

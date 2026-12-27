# E06Q　场输出工具栏与矢量符号样式

[分段实录](index.html) · [工程](../p0-e06p/symbols.gmp.yaml) · [场文件](../p0-e06p/symbols.e) · [12 组读数](arrows.csv) · [测试与 MCP 回执](checks.txt)

## 操作和预期

1. 把工程与场文件放在同一目录。打开工程，在作业管理器选择 Response → 结果，选总帧 1。打开变形，系数设为 1，关闭结果面板。合成梁有两帧复数数据，本例显示实部，无需提交作业。
2. 在[场输出工具栏](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-resfoutputtoolbar.htm)选择主变量 Flux → Flux2，云图上限应为 0.8。变形变量选 disp。关掉「同步绘图状态」，选择符号变量 Flux，原云图仍在。打开同步，再选 RESULTANT，显示箭头。点左侧「场输出…」检查符号变量页，取消。
3. 打开[选项 → 符号 → 颜色与样式 → 矢量](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-symvectorcolor.htm)。核对模型尺寸、默认 6、线框箭头和 12 个色谱区间。把尺寸改为 12，选填充、中等粗细，应用。试改为 0 再取消，已应用的 12 应保留。把变形系数调到 3，放大相机。
4. 基准改为屏幕尺寸，缩小相机。按[手册示例](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEGSARefMap/simagsa-t-vismodvectorcustom.htm)选择统一色，设为青色（RGB 0、255、255）。勾选等长，密度设为 50%，检查图例消失，箭头方向保留。
5. 恢复色谱，设为 8 个区间，密度恢复 100%，取消等长，基准恢复模型尺寸。选 Flux2，创建第二视口。联动管理器中开启联动并全选，取消「绘图选项」，只把右图尺寸改成 6。重新勾选「绘图选项」，设为 9，选择合量。切回主变量，两个视口均应保留 Flux2 云图。
6. 在交换面板运行 MCP 只读自测。核对握手、工具清单、当前会话和归档作业。巡览同时检查模型版本和作业列表未变。MCP 本次未写入模型或提交计算，渲染读数由 GUI 测试采集。

## 数值复核

从总包根目录运行 `python3 tests/verify_arrow_style.py`。脚本读取 CSV，分别复算箭头长度、相机投影、分量、密度和联动范围，不要求安装 Qt。

| 状态 | 判据 |
|---|---|
| 模型尺寸 | 未变形梁长 8，尺寸 6、12 对应最大长度 0.48、0.96。变形系数 1 → 3 后仍为 0.96，放大相机后投影变长。 |
| 屏幕尺寸 | 在相机焦平面沿屏幕纵向投影同长度线段，缩放前后都占视口高度的 12%。CSV 的 pixels 是这一比值。 |
| 统一色与分量 | 等长模式保留非零方向，密度 50% 时按固定索引采样，本例 32 支中显示 15 支。恢复全密度后梁端合量为 (0.4, 0.8, 0)，Flux2 为 (0, 0.8, 0)。 |
| 联动 | 独立样式时左图 0.96、右图 0.48。恢复联动并设为 9 时，均为 0.72。 |

## 双端复测与边界

在 Windows 上重做上述操作。在 Abaqus 中找一份同帧包含两个节点矢量的 ODB，按相同操作记录对话框、默认值、图例、变形和缩放前后长度，填入[双端验收第 82 项](../E01-Windows与Abaqus双端验收.md)。默认值参考 [SymbolOptions](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKERRefMap/simaker-c-symboloptionspyc.htm)。

本轮用 macOS 与合成 Exodus 验证节点矢量。模型基准采用未变形包围盒最长边，屏幕基准采用焦平面高度，尺寸按百分比计算。倾斜箭头、透视深度和采样点分布会影响实际画面。上述公式和采样方式属于本地实现，尚无实机数据证明与 Abaqus 逐像素相同。变形变量目前控制现有形状的变形，独立纯变形图、张量符号、场位置筛选、完整色谱库、真实 ODB 和双端对照仍待验证或补齐。

# E06AZ　壳节点探查、截面点与特征边界

[分段实录](index.html) · [折角样件](fold.odb.mock.json) · [探查报告](shell-nodes.rpt) · [网格及位移](odb.e) · [形心](odb.sections) · [积分点与节点外推](odb.envelope) · [节点材料方向及其他单元场](odb.contributions) · [自测回执](checks.txt)

在可视化模块中，从「工具 → 查询 → 探查值」选择「节点」。对照 Abaqus/CAE 2026 的[探查取值规则](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-probeunderstand.htm)、[节点探查](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-probenodes.htm)、[结果平均](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-resaverage.htm)和[特征角](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-genfeatureframe.htm)。

## 逐段核验

| 片段 | 操作 | 读数与判据 |
|---|---|---|
| [01～04](index.html#E06AZ-01) | 只读打开模拟库，选 Load 步时间 0.5 的 S11。显示顶部和底部，分别键入 West-1 和 East-1 的 102。 | 两个节点都连接 31 和 41。双面显示时探查取底部，截面点分别为 1、2，铺层均为 Skin-A。西侧折角 40°，列出 11 与 13。东侧共面，合并得 4。 |
| [05～07](index.html#E06AZ-05) | 结果 → 选项 → 计算。关闭节点平均，再开启平均并分别关闭和启用特征边界。 | 关闭平均时东侧分列为 3 和 5。关闭特征边界时西侧合并为 12，重新计入特征边界后分列。 |
| [08～10](index.html#E06AZ-08) | 视图 → ODB 显示选项 → 常规。将特征角从 20° 改为 40°，应用。调至 10° 后取消。再关闭区域边界，比较平均阈值 0 和 100。 | 用未变形几何计算夹角。等于 40° 时可合并，取消后仍为 40°。不分区域时阈值 0 保留两项，100 合并。 |
| [11～13](index.html#E06AZ-11) | 选择顶部，依次读取已选分量、全部直接分量及全部主值。 | 截面点 5 和 8 对应 Skin-B。先提取 S11 再平均得 22 和 8。全部直接分量及主值先统一材料方向再平均。东侧材料轴相差 90°，平均方向下直接分量为 −1、1、0，主值为 √5、0、−√5。 |
| [14～16](index.html#E06AZ-14) | 按铺层选 Web。切至 Release 末帧，返回 Load，再按类别选底部。 | Web 仅西侧有值，3 号点为 −8。缺少节点外推输出时两行场值均为「—」，保留坐标及邻接单元。返回后恢复，底部读数为 12、4。 |
| [17](index.html#E06AZ-17) | 退出探查并从交换面板执行 MCP 只读自测。 | 核对原始文件、当前帧、模型版本及归档作业，确认未写模型或发起新求解。 |

## 复算与实机验证

在仓库或总包解压根目录运行 `python3 tests/verify_shell_probe.py`。脚本从模拟输入的折角、材料轴旋转、单元偏移及应力系数重建两侧应力张量。直接分量在平均方向上投影，主值按大小顺序和特征多项式的三个系数核对。检查 10 段追加报告共 23 行，其中 3 行缺值，计 28 个数值。回归用例 `cae_ui_e06_node_probe` 复核实体节点报告，主用例为 `cae_ui_e06_shell_probe`。

本轮在 macOS 用模拟 odbAccess 和 S4 实数面内应力验证。JSON 仅供测试启动器使用。特征角在当前会话中控制壳节点平均，尚未将这个设置同步到所有绘图状态的特征边显示。膜、翘曲和非流形壳网格、截面点包络探查、复数、用户坐标系、真实库和超大模型另验。按 E01 第 119 项准备真实壳库，在 Windows 和 Abaqus 各导出报告，并保存截面选择和计算选项截图。

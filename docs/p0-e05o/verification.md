# E05O　给二阶实体的边中点施加集中力

[分段实录](index.html) · [四面体算例](../../tests/fixtures/cae/e05-c3d10.inp) · [六面体算例](../../tests/fixtures/cae/e05-c3d20.inp) · [巡览与 MCP 回执](checks.txt) · [剩余工作](../CAE现有交互补齐清单.md)

对照 Abaqus/CAE 的[位置筛选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picconcfiltersposition.htm)、[逐个确认候选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-piccycle.htm)及[拖选形状](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picconcfiltersdragshape.htm)。两段各从空项目开始。外部指实体自由表面，背面被遮挡的节点也算外部。

## 跟片复核

1. 文件 → 导入模型，选择上方一个算例。源弹性模量选 MPa，确认。切到顶视图并适配窗口。
2. 载荷管理器 → 创建，输入 TipPair，选择 Push、力学、集中力，继续。空选时按中键应停在选区步骤。
3. 切换仅外部、仅内部、内外全部，每次用矩形包围整个模型。核对下表的数量和编号。缩小矩形，只框住投影中心。
4. 保持内外全部，关闭最近优先，悬停并单击中心。从顶面节点 23 开始，点一次“下一个”，中键确认。此时只选中一个内部边中点。
5. 恢复仅外部、最近优先。四面体用 Shift 单击顶面中心。六面体用 Shift 单击顶面上从中心向左相邻一条边的中点。中键完成选择。
6. 选择恒定，CF3 输入 −8 N 并保存。重开项目，编辑 TipPair，复查编号后取消。执行交换 → MCP 只读自测，按[手册用例 U](../MCP跨AI会话使用手册.md)比对对象。

| 检查项 | 六个 C3D10 | 八个 C3D20 |
|---|---|---|
| 外部 / 内部 / 全部 | 26 / 1 / 27 | 74 / 7 / 81 |
| 全部内部节点 | 14 | 14、28、29、36、37、47、53 |
| 中心候选由近到远 | 23、14、5 | 23、29、14、28、5 |
| 内部受力节点与坐标（m） | 14 (1, 1, 1) | 29 (1, 1, 1.5) |
| 外部受力节点与坐标（m） | 23 (1, 1, 2) | 30 (0.5, 1, 2) |

## 确认范围

定向巡览 `cae_ui_e05_tet10_nodes` 和 `cae_ui_e05_hex20_nodes` 以 Qt 事件及控件设值驱动。逐边检查中点与两个端点的关系，检查实体质量字段为有限数，再用立方体各坐标是否等于 0 或 2 独立计算外部节点，逐个比对三种框选结果。中心候选核对总数、框选成员与首次向后切换。每例生成两个点源，Z 向合计 −16 N。保存重开前后输入一致。

本次使用直边二阶实体，视口 Quality 仍按角点近似。未向队列提交作业。曲边、混阶界面、非流形、其他高阶单元和双端显示容差待验。Windows 和 Abaqus 请按 [E01 第 44 项](../E01-Windows与Abaqus双端验收.md)分别记录。

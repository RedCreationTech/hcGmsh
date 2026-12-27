# E05L　从视口选择集中力节点

[逐段实录](index.html) · [双四面体试件](../../tests/fixtures/cae/e05-moment.inp) · [定向测试与 MCP 回执](checks.txt) · [剩余工作](../CAE现有交互补齐清单.md)

参照 Abaqus/CAE 的[载荷与区域的关联](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-sethelpselect.htm)、[组合选择](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-piccombination.htm)和[拖框选择](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-picmulti.htm)。本例直接选择网格节点，临时选区随载荷保存。网格中的命名节点集仍只有 BASE。

## 复测步骤

1. 文件 → 导入模型，选择 e05-moment.inp，源弹性模量选 MPa。该模型的节点 4、5 位于顶端，未定义顶端节点集。在分析步管理器中勾选连续求解。
2. 载荷 → 载荷管理器 → 创建，名称 TipPair，分析步 Push，力学 → 集中力。单击继续。在空选状态按中键，应留在选区页。
3. 单击节点 4，按住 Shift 单击节点 5 两次，编号应为 4 5。按住 Ctrl 单击节点 4 应只剩 5。普通单击节点 4 后应只剩 4。取消创建，确认管理器中未留下对象。
4. 再次创建，拖矩形框住顶端两个节点。核对高亮与编号。切到集合，选 BASE，返回视口后应恢复 4 5。按鼠标中键完成。也可单击完成。
5. 幅值选恒定，CF1 输入 12，CF2 留空，CF3 输入 −3。返回上一步核对两个节点，再按中键并确定。
6. 保存重开，编辑 Push 步中的 TipPair，返回上一步，按住 Ctrl 移除节点 5，完成后取消。再次查看应保留两个节点。交换 → MCP 只读自测，按[用例 O](../MCP跨AI会话使用手册.md)复核。

| 节点 | 坐标（m） | 输入力（N） | 非零点源 |
|---|---|---|---|
| 4 | (0, 0, 1) | (12, 0, −3) | X 和 Z 各一个 |
| 5 | (0, 0.5, 1) | (12, 0, −3) | X 和 Z 各一个 |
| 合计 | 两个节点 | (24, 0, −6) | 4 个 |

## 验收范围

框选按屏幕投影贯穿选择。跨实体的共享节点需先指定实体。网格指纹变化时必须重选。表中为求解输入，未提交远端作业。当前验证限实体网格集中力，遮挡筛选、套索、多实例重绑、大模型交互耗时和 Windows 与 Abaqus 双端差异仍需核验。

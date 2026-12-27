# E05I　静力步集中力的默认加载、反向与卸载

[逐段实录](index.html) · [四步试件](../../tests/fixtures/cae/e05-force-ramp.inp) · [定向检查和 MCP 回执](checks.txt) · [剩余工作](../CAE现有交互补齐清单.md)

对照 Abaqus/Standard 的 [*STEP 幅值规则](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-step.htm)、[跨步修改与移除载荷](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEPRCRefMap/simaprc-c-loading.htm)以及 Abaqus/CAE 的[集中力编辑器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorsconcforce.htm)。本算例使用常规静力步。未给集中力指定幅值时，从上一步的实际终值线性加载到本步目标。指定总时间表格的方向按原曲线进行。

## 操作与检查

1. 文件 → 导入 → 模型，选 e05-force-ramp.inp，源弹性模量选 MPa。报告中 JOINT 的 CF1 使用线性斜坡，CF3 引用总时间曲线 Drift。Reverse 两个方向均修改。Off 通过空的 *CLOAD, OP=NEW 移除全部集中力。
2. 载荷 → 载荷管理器。两个方向均在 Push 创建、Hold 传递、Reverse 修改、Off 停用。在 Reverse 编辑 CF3，目标为 50 N。试换为恒定后取消。
3. 打开 Push 的 CF1，把 120 改为 160 N，保留线性斜坡。选中该行 Off，点击激活。此格应恢复传递，反向后的 −30 N 持续到结束。再次停用，恢复卸载到零。
4. 分析步管理器 → 逐步输入预览，选 Reverse。CF1 起点应跟随上游修改。CF3 从 Drift 在总时间 2 秒的实际值 −20 N 开始。再选 Off，检查两个方向在 1 秒内均降至零。
5. 切换到连续求解输入，查 3～4 秒的卸载段。三个节点各有两个分量，0～2、2～3、3～4 秒各六个点源时间窗。保存重开，核对点源、曲线和控制段。运行交换 → MCP 只读自测，按[用例 L](../MCP跨AI会话使用手册.md)复算。

| 每个节点（N） | 初值 | Push 末 1 s | Hold 末 2 s | Reverse 末 3 s | Off 中点 3.5 s | Off 末 4 s |
|---|---:|---:|---:|---:|---:|---:|
| CF1 原始 | 0 | 120 | 120 | −30 | −15 | 0 |
| CF1 编辑后 | 0 | 160 | 160 | −30 | −15 | 0 |
| CF3 | 0 | −10 | −20 | 50 | 25 | 0 |

## 验收范围

管理器显示停用时，默认静力步内仍保留卸载段。显式 AMPLITUDE=STEP 的移除为即时切换。定向 CTest 另验同一矢量的三个方向、显式零目标、按步幅值保持和重复生成。数值均来自输入，未提交新作业。含局部坐标、随动、力矩幅值、非线性求解和双端实机对比的用例仍待验。

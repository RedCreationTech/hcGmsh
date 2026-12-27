# E05K　同一方向的两条集中力曲线

[逐段实录](index.html) · [双幅值试件](../../tests/fixtures/cae/e05-add-curves.inp) · [定向测试与 MCP 回执](checks.txt) · [剩余工作](../CAE现有交互补齐清单.md)

参照 Abaqus 的[同一步载荷叠加和后续重定义](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEPRCRefMap/simaprc-c-loading.htm)、[幅值的时间基准](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEPRCRefMap/simaprc-c-amplitude.htm)和[集中力编辑器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorsconcforce.htm)。本试件中两个节点均受两条全局 X 向集中力。两条参考分量相加为零，但曲线随时间变化的方式不同。

## 操作与检查

1. 文件 → 导入 → 模型，选 e05-add-curves.inp，源模量选 MPa。报告中 TIPS 的 CF1 应显示两条曲线逐时相加。核对前三步末每节点合力 75、50、25 N。报告记录源文件，后续编辑结果在输入预览中检查。
2. 载荷 → 载荷管理器。两行都在 Push 创建，在 Hold、Continue 传递，在 Off 停用。打开第一行 Push，幅值为 Drift，参考力 −100 N。试改 −35 N 后取消。再次核对原曲线。
3. 编辑第二行 Push，幅值 Short 的 CF1 由 100 改为 120 N。两行的区域都是 TIPS，包含节点 4 和 5。只修改这一条曲线的系数。
4. 分析步管理器 → 逐步输入预览。Hold 中 Short 已走到末值，Drift 继续按总时间变化。Off 中两条载荷分别由 120 和 −75 N 降到零。切到连续输入，确认 0～3 秒和 3～4 秒各有四个点源时间窗。
5. 保存重开。核对函数、点源及时间窗，运行交换 → MCP 只读自测。按[用例 N](../MCP跨AI会话使用手册.md)逐步复算。
6. 复制试件，将末步的 *Cload,op=NEW 改成 *Cload,op=MOD，下一行写 Tips,1,30。导入应提示使用 OP=NEW。确认原会话、版本和已编辑输入不变。在文件中重新定义同一方向的多条载荷时，应先整体移除该类载荷，再明确列出需保留和新增的载荷。

| 时刻 | Drift 每节点（N） | Short 编辑后每节点（N） | 合力原始每节点（N） | 合力编辑后每节点（N） | 编辑后两节点合计（N） |
|---|---:|---:|---:|---:|---:|
| 1 s | −25 | 120 | 75 | 95 | 190 |
| 2 s | −50 | 120 | 50 | 70 | 140 |
| 3 s | −75 | 120 | 25 | 45 | 90 |
| 3.5 s | −37.5 | 60 | 12.5 | 22.5 | 45 |
| 4 s | 0 | 0 | 0 | 0 | 0 |

## 验收范围

导入时按节点集、方向和幅值分组。同一幅值的系数可合并和抵消，不同幅值各保留一行。步末预检最多列出每组前 12 步，遇整批移除即止。定向 CTest 另验同幅值抵消、线性斜坡与曲线并存、重新施加、约束冲突和溢出。表中为载荷输入手算值，未提交求解。局部方向、随动载荷、非表格幅值与双端实算仍待核验。

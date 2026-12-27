# E07G　三步位移导入与幅值传递

[逐段实录](index.html) · [双实体试件](../../tests/fixtures/cae/e07-displacement.inp) · [定向检查和 MCP 回执](checks.txt) · [剩余工作](../CAE现有交互补齐清单.md)

对照 Abaqus/CAE 的[边界条件修改](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEPRCRefMap/simaprc-c-boundary.htm)、[分析步时间和总时间幅值](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEPRCRefMap/simaprc-c-amplitude.htm)和[状态格操作](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-intstepchange.htm)。试件的两个四面体分别由 BASE 和 JOINT 固定，右端 TOP 节点施加位移。长度以 m 计，源弹性模量以 MPa 计。

1. 文件 → 导入 → 模型，选 e07-displacement.inp，源模量选 MPa。报告应列出三个常规静力步、两条按步计时的幅值和一条按总时间计时的幅值。确认导入。
2. 载荷 → 边界条件管理器。按下表核对 TOP。三个节点集各三个方向，共九行。重定义同一自由度时，原行应显示修改。
3. 打开 U2 的 Hold 格，输入 0.008 后取消。再打开 Unload 格，核对 Release。取消后左移到 Hold，卸载曲线的三个时间应改为 1、1.5、2。右移回 Unload，应恢复为 2、2.5、3。
4. 编辑 Push 的 U3，将大小改为 −0.002。分析步管理器 → 逐步输入预览 → 连续求解输入。核对 U2 的两段控制时间 0～2 和 2～3。U3 沿用 Drift，三个总时间点 0、2、3 的值应为 0、−0.001、−0.002。
5. 保存重开。复核边界、函数与控制段，运行交换 → MCP 只读自测。自动巡览还会核对导入前后的会话版本。
6. 制作试件副本。在 *End Assembly 前另建节点集 Alias，和 TOP 一样指向 Right 的节点 40。只将 Unload 中的 TOP 改为 Alias。导入应提示重复约束，保留原会话、版本与输入。

| TOP 分量 | Initial | Push | Hold | Unload |
|---|---|---|---|---|
| U1 | 创建，零 | 传递 | 传递 | 传递 |
| U2 | 创建，零 | 修改，0.002 × LoadY | 传递，保持 0.002 | 修改，0.002 × Release，降至零 |
| U3 | 创建，零 | 修改，−0.001 × Drift | 传递，沿总时间继续 | 传递，沿总时间继续 |

## 验收范围

已覆盖常规静力步、显式相对表格幅值、同集同方向的默认修改和 OP=MOD。连续输入应有七条零位移、三条函数边界，其中两条分时启用。这里核对的是输入文件，尚未在求解器核对反力和场值。后续 [E07I](../p0-e07i/verification.md) 已补齐已知起点下的默认位移斜坡和无表格跨步重定义。OP=NEW 整批释放、转角和局部方向仍待补。若报告提示分析未恢复，不能把只导入网格和材料记作完整通过。

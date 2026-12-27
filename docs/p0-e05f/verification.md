# E05F · 跨步集中力修改、传递与清空

[实录](index.html) · [五步试件](../../tests/fixtures/cae/e05-history.inp) · [检查和 MCP 回执](checks.txt) · [剩余工作](../CAE现有交互补齐清单.md)

对照 Abaqus 的[载荷规则](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEPRCRefMap/simaprc-c-loading.htm)、[集中力关键字](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-cload.htm)和[状态格操作](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-intstepchange.htm)。本例使用五个常规静力步，每步 1 s，固定增量 0.25 s。每个向量均为单个节点上的全局分量，单位 N。

1. 文件 → 导入 → 模型，选择 e05-history.inp，源模量单位选择 MPa。核对报告中 Trim、Off、Return 三步的处理，确认导入。载荷管理器应有三行。前一段 JOINT 已停用，Return 的 JOINT 和 PAIRLOAD 均为新记录。
2. 在 Push 编辑 Force-1 的 CF3，由 −30 改为 −40。Trim 只替换 CF1，因此 CF3 应继承修改。编辑 Hold，检查 CF1 为 60、CF3 为 −40，临时输入 999 后取消。
3. 本卷为历史录像。当前按 [E05G](../p0-e05g/verification.md) 操作。在 Hold 停用 Force-1，区间缩短到 1～2 s。在 Hold 激活后重新在 Off 停用，恢复到 1～3 s。Off 原本已清空，不能直接编辑停用项。Return 编辑新建的 JOINT，确认 CF1 不会沿用 60。
4. 分析步管理器 → 逐步输入预览，先看 Off，再看 Return。切换连续求解输入，在分析过程页核对启停时间。保存重开，再运行 MCP 只读自测。

| 分析步 | 导入后的 JOINT | 编辑 Push 后的 JOINT | PAIRLOAD | 有效点源数 |
|---|---|---|---|---|
| Push | (120, 0, −30) | (120, 0, −40) | 未创建 | 6 |
| Trim | (60, 0, −30) | (60, 0, −40) | 未创建 | 6 |
| Hold | (60, 0, −30) | (60, 0, −40) | 未创建 | 6 |
| Off | 已停用 | 已停用 | 未创建 | 0 |
| Return | (0, 0, 45) | (0, 0, 45) | (0, 10, 0) | 5 |

连续输入包含 17 个点源和 17 条 TimePeriod 控制。Trim 和 Hold 的分量相同，共用一个加载区间。以上时间窗和生成输入是本端检查。该试件未提交求解，不用于平衡与收敛验证。

## 范围和复验

- 同一步内同集同向相加。已有多条同向定义时，后续直接修改会提示用 OP=NEW 重新指定。不同目标的交集按当前步有效值求和。同一步的所有 CLOAD 卡必须统一使用 MOD 或 NEW，省略 OP 视为 MOD。混用时报告不恢复分析定义，核对提示后再决定是否只导入几何属性。
- 集中力限节点集、全局平移方向和 AMPLITUDE=STEP 的恒定分量。空的 OP=NEW 清除全部集中力。其他载荷类别不受此选项影响。连续投影要求过程和增量控制一致，仍需检查物理过程与输出。
- 运行 `ctest --test-dir build -R '^gmp_native_input$' --output-on-failure` 及定向巡览 `GMP_TOUR_STEP_FILTER=cae_ui_e05_force_history`。视频由 Qt 事件、控件设值和自动回读驱动。两端的按钮布局、状态名称及窗口焦点仍需双端复核。

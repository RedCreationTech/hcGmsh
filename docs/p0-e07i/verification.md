# E07I　四步位移的加载、保持、反向和回零

[逐段实录](index.html) · [双实例四步算例](../../tests/fixtures/cae/e07-ramp.inp) · [定向检查和 MCP 回执](checks.txt) · [剩余工作](../CAE现有交互补齐清单.md)

按 Abaqus/Standard 的 [*BOUNDARY 默认位移斜坡](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-boundary.htm)和[幅值计时](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEPRCRefMap/simaprc-c-amplitude.htm)检查输入。对照 Abaqus/CAE 的[位移与转角编辑器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-lbibceditorsdisplacement.htm)与[状态格](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-intstepchange.htm)操作。

1. 文件 → 导入 → 模型，选 e07-ramp.inp，源弹性模量选 MPa。报告中 Push 虽设置了步级 AMPLITUDE=STEP，未指定幅值的位移 U2 仍应线性加载。U3 用总时间曲线 Drift。确认后应有四个静力步、九条边界和一条用户幅值。
2. 载荷 → 边界条件管理器。TOP 的 U2 从 Initial 到 Reset 应依次显示已创建、已修改、已传递、已修改、已修改。打开 Reset，确认线性斜坡的目标为零。临时改成 0.007 后取消，回零约束仍在。
3. 编辑 Push 的 U2，目标从 0.002 改为 0.003。核对 Hold 的终值与 Reverse 的起点一同变化。U3 在 Hold 期间仍沿 Drift 变化，反向步从 −0.002 回到零。
4. 分析步管理器 → 逐步输入预览，选择 Reverse。查两条局部曲线的首末值。切到连续求解输入，查 3～4 秒的回零段、七条常量边界、五条函数边界和五个启停时间窗。
5. 保存并重开，对照函数、边界和时间窗。运行交换 → MCP 只读自测，按[跨会话手册](../MCP跨AI会话使用手册.md)的四步用例独立复算。

| TOP 位移（m） | 初值 0 s | Push 末 1 s | Hold 末 2 s | Reverse 末 3 s | Reset 末 4 s |
|---|---:|---:|---:|---:|---:|
| U2 原始 | 0 | 0.002 | 0.002 | −0.001 | 0 |
| U2 编辑后 | 0 | 0.003 | 0.003 | −0.001 | 0 |
| U3 两次相同 | 0 | −0.001 | −0.002 | 0 | 0 |

## 验收范围

本次核对静力步中的平移指令和生成输入。回零后仍约束该方向。前一步为自由状态、缺少已知位移或使用无法求值的表达式时，应检查生成诊断，不可直接假定前一步位移为零。整批释放、局部方向、转角、求解后的场值和反力仍需另验。录像来自本机自动化，双端实机对照见 [E01 第 32 项](../E01-Windows与Abaqus双端验收.md)。

# E05G　移动载荷历史并核对重新激活的值

[当前实录](index.html) · [五步试件](../../tests/fixtures/cae/e05-history.inp) · [检查和 MCP 回执](checks.txt) · [剩余工作](../CAE现有交互补齐清单.md)

参照 Abaqus/CAE 2026 的[选择状态格](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-intstepchange.htm)和[更改历史](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-intstepchangestatus.htm)。请在副本上操作。**停用会清除当前步和后续步的修改，重新激活后沿用上一步的定义。** 旧录像中的合并按钮已撤下。

## 按顺序复测

1. 按 [E05F 的导入设置和分量表](../p0-e05f/verification.md)载入五步试件。切换到载荷模块，打开载荷管理器。选第一行 Push。右侧从上到下为编辑、左移、右移、激活和停用。载荷不能移到 Initial，不能覆盖 Trim 的修改，也不能在创建步停用。
2. 选 Trim 的“已修改”，右移至 Hold。Trim 显示“已传递”，六个原始点源的结束时间从 1 变为 2。右移应变灰，避免覆盖 Off。左移回 Trim。
3. 选 PAIRLOAD 的 Return，左移到 Off。这一行的两个点源应从第 3 秒开始，Return 为传递。右移还原至第 4 秒开始。
4. 编辑首行 Push 的 CF3 为 −40，打开 Hold，核对 CF1 为 60、CF3 为 −40。试填 999 并取消。停用 Hold，Off 与 Return 在这一行留空。点 Off，编辑和激活都不可用。选 Hold 激活，三个格应全部传递。再选 Off 停用，恢复原来的时间窗。
5. 检查 Return 新载荷的 CF3 为 45。逐步预览 Off、Return 应分别有 0、5 个点源。连续输入有 17 条时间窗。保存重开，核对载荷段和控制段。
6. 在首行 Trim 停用后激活。打开编辑器，CF1 应为 120，不能再出现 60。放弃这次变更，重开第 5 步保存的文件。运行 MCP 只读自测，核对会话、版本和对象数量。

底部“恢复传递”是本端快捷操作，仅删除选中步的修改。它不会激活停用格。另用体力回归检查重新激活后同时恢复数值 12 和幅值 Ramp，再修改成 24 并恢复传递。

## 范围

本卷核对通用静力步的载荷历史、生成输入、保存重开及 MCP。未提交新作业。边界条件、相互作用和输出请求共用状态表，仍需逐类型对照实机。线性扰动、异构过程与接触求解不在本卷验收范围内。

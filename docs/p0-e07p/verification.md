# E07P　幂律、屈服比与应变率选项

[分段实录](index.html) · [双实例试件](../../tests/fixtures/cae/e07-rate.inp) · [修改后的属性关键字](rate-preview.inp) · [自测记录](checks.txt) · [剩余任务](../CAE现有交互补齐清单.md)

## 操作与判据

对照 Abaqus/CAE [应变率子选项](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpmechanicalplasticplasticrate.htm)、[材料模型适用范围](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEMATRefMap/simamat-c-ratedependent.htm)和 [RATE DEPENDENT 输入字段](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-ratedependent.htm)。试件参数仅用于交互测试。

1. 文件 → 导入 → 模型，选择 e07-rate.inp。报告应列出 Steel 的幂律参数共两行。应力单位选择 MPa。
2. 属性 → 编辑 Steel。硬化方式为各向同性。打开子选项 → 应变率相关。幂律表按 D、n、温度、场变量 1 排列，初值见下表。此时主表中的应变率开关应禁用，避免重复定义。
3. 把第一行 D 改成 0，确定应提示 D 和 n 须为正。改为 45。切到 Johnson-Cook，表中只应有 C 和参考应变率。切回幂律，检查 D 仍为 45。取消子窗口，再次打开，D 应恢复为 40。
4. 选择表格（屈服比），打开温度依赖，场变量数设为 1。第一行输入 1、0、20、1。插入一行并重复输入，确定应提示同组速率须递增。第二行改成 1.25、10、20、1，依次确认子选项和材料。
5. 指派 → 属性关键字，应出现一张 TYPE=YIELD RATIO、DEPENDENCIES=1 的应变率卡。核对两行数据与两个实体截面。保存重开，子表应保留。移除子选项，主表的应变率开关应恢复可用。取消材料编辑，已保存的表格应保留。
6. 交换 → MCP 只读自测。在 [MCP 手册](../MCP跨AI会话使用手册.md) AD 节核对 Steel、LEFT.BODY 和 RIGHT.BODY。按 [E01 第 53 项](../E01-Windows与Abaqus双端验收.md)记录 Windows 与 Abaqus 实机差异。

| 状态 | 第一行 | 第二行 |
|---|---|---|
| 塑性主表（Pa，塑性应变） | 250000000，0 | 280000000，0.1 |
| 导入后幂律（D，n，温度，场变量） | 40，5，20，1 | 60，4，200，1 |
| 重开后屈服比（比值，应变率，温度，场变量） | 1，0，20，1 | 1.25，10，20，1 |

## 可用范围

各向同性硬化允许幂律、屈服比和 Johnson-Cook 速率。组合硬化支持幂律和屈服比。Johnson-Cook 硬化仅提供同名速率。幂律和屈服比支持温度及最多五个场变量。无温度而有场变量时，关键字中保留温度空列。零速率比值为 1 是本工具的输入检查，需在双端复测时核对提示差异。

定向单测另验组合硬化、[循环硬化的 RATE 数据](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-cyclichardening.htm)、跨模型类型限制、字段占位及回读。导入的循环硬化分速率表保留速率列。未提供在空白循环硬化中直接启用 RATE 的开关，须另验双端编辑流程。Chaboche、更多场变量及实际塑性求解待补。本批检查 MOOSE 输入生成拦截，未提交计算。

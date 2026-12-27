# E07Q　材料关键字编辑、静态回复与 Chaboche 速率

[操作实录](index.html) · [双实例试件](../../tests/fixtures/cae/e07-recovery.inp) · [修改后的关键字](keyword-preview.inp) · [定向测试和 MCP 记录](checks.txt) · [剩余任务](../CAE现有交互补齐清单.md)

Abaqus 2025 的[循环载荷材料说明](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEMATRefMap/simamat-c-hardening.htm)和[应变率说明](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEMATRefMap/simamat-c-ratedependent.htm)指出，材料表单不提供静态回复和 Chaboche 速率输入。按[关键字编辑器说明](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dbsaddkeywords.htm)从模型菜单操作。此试件仅用于检查输入、编辑与回读。

## 操作与判据

1. 文件 → 导入 → 模型，选择 e07-recovery.inp。报告中检查 Steel、组合硬化、参数方式、两组背应力与静态回复。源应力单位选 MPa。在属性模块编辑 Steel，核对塑性由关键字管理的提示，取消。
2. 模型 → 编辑关键字 → 当前模型名。查看 PLASTIC 块。模型生成的块不能直接移除。将第一组 R̄ 从 90000000 改为 0，确定时应拦截并标出第 1 块第 2～3 行的整组数据。点击放弃编辑，恢复该块。
3. 选中 PLASTIC 块，点击下方插入。在新增块内粘贴下方两行。新增块文字应为蓝色。点击移除，只删除新增块。

```text
*RATE DEPENDENT, TYPE=CHABOCHE
1, 120000000, 5, 300
```

4. 将第一组 R̄ 改成 95000000，生成块文字应为青色。重新插入上述速率卡，点击取消。重开应只有原始块，R̄ 仍为 90000000。
5. 重复第 4 步并点击确定。属性 → 指派 → 属性关键字，核对下表及 LEFT.BODY 和 RIGHT.BODY 的实体截面。保存、重开，核对青色和蓝色块。点击放弃全部编辑，原始块应恢复，窗口应保持打开。此时取消，工程应保留上次确认的修改。
6. 交换 → MCP 只读自测。按 [MCP 手册](../MCP跨AI会话使用手册.md) AE 节复核。按 [E01 第 54 项](../E01-Windows与Abaqus双端验收.md)记录 Windows 与 Abaqus 实机差异。

| 字段 | 修改后期望值 |
|---|---|
| 初始屈服应力、温度 | 250000000 Pa、300 |
| 背应力 1 的 C、γ、ξ、R̄、m | 15000000000、120、0.01、95000000、3 |
| 背应力 2 的 C、γ、ξ、R̄、m | 2500000000、2、0.02、60000000、4 |
| 参考速率、K、n、温度 | 1、120000000、5、300 |

[PLASTIC](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-plastic.htm) 中静态回复只适用于组合硬化参数方式，初始屈服应力、C 和 R̄ 使用 Pa。[RATE DEPENDENT](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-ratedependent.htm) 的 Chaboche 参数中 K 使用 Pa，参考速率留空时为 1。每行最多八项，试件的第二组 ξ 从续行开始。

## 本批范围

当前窗口展示有网格模型中已有塑性材料的 PLASTIC、CYCLIC HARDENING 及 RATE DEPENDENT 块，按材料校验后统一提交。导入文件中原有的块作为恢复基线。材料表单保留弹性及热参数编辑。关键字冲突时阻止提交，需重新打开。完整模型的其他关键字、分页及跨编辑冲突合并仍待补。

单测另验十组背应力、Chaboche 的温度占位及五个场变量。MOOSE 输入生成应拒绝此材料，本批未提交计算，未验证材料松弛曲线。双端对比应分别记录 Abaqus 导入器对不支持参数的处理，必要时按上述字段在其关键字编辑器补录。

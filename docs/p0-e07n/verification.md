# E07N　随动硬化、组合硬化与循环硬化子选项

[分段实录](index.html) · [双实例算例](../../tests/fixtures/cae/e07-cyclic.inp) · [修改后的属性关键字](cyclic-preview.inp) · [测试与 MCP 记录](checks.txt) · [剩余工作](../CAE现有交互补齐清单.md)

在属性模块打开编辑材料 → 机械 → 塑性 → 塑性。对照 Abaqus/CAE 的[线性随动硬化](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpmechanicalplasticplastickinematic.htm)、[多线性随动硬化](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEMATRefMap/simamat-c-hardening.htm)、[组合硬化](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpmechanicalplasticplasticcombined.htm)和[循环硬化子选项](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpmechanicalplasticplasticcyclic.htm)。原有[各向同性硬化](../p0-e07m/verification.md)仍作为默认方式。

## 操作与判据

1. 文件 → 导入 → 模型，打开 e07-cyclic.inp。报告显示 Steel 有两项背应力，组合硬化和循环硬化各两行。选 MPa 导入。进入属性模块，在树中选中 Steel 并编辑。
2. 把背应力数从 2 改为 3，检查新增 C3 和 γ3 两列。未填时应拒绝保存。恢复 2。将数据类型从参数切至半循环，再选稳定循环，勾选应变范围，检查塑性应变、应变范围、温度列。取消，重开应仍为参数方式。
3. 切到随动，检查只保留温度依赖。切到多线性随动，将场变量数改成 1，再改回 0。切回组合，检查原参数未丢失。
4. 子选项 → 循环硬化。关闭“使用参数”，检查等效应力与等效塑性应变两列。取消子窗口，重新打开应保持参数方式。将第一行 Q∞ 改成 −30000000，确定子窗口，再取消整个材料编辑。重新打开应仍为 −25000000。
5. 把第一行 C1 改为 16000000000。再次打开子选项，试填 b = −1，确定应提示参数无效。恢复为 8，修改第一行 Q∞ 为 −30000000。先确认子选项，再确认材料。
6. 指派 → 属性关键字，按下表核对。保存重开后再次检查材料及子选项，确认 LEFT.BODY 与 RIGHT.BODY 的实体截面都使用 Steel。交换 → MCP 只读自测。

## 关键字对照

按 [PLASTIC](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-plastic.htm) 和 [CYCLIC HARDENING](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-cyclichardening.htm) 核对。应力、C 和 Q∞ 在下表中用 MPa 表示，本端编辑器和预览使用 Pa。γ 和 b 不随应力单位换算。

| 温度 | 初始屈服应力 | C1 | γ1 | C2 | γ2 | 循环等效应力 | Q∞ | b |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 20 | 250 | 16000 | 120 | 2500 | 0 | 250 | −30 | 8 |
| 200 | 215 | 12000 | 105 | 1800 | 2 | 215 | −20 | 7 |

## 证据范围

定向 GUI 巡览 cae_ui_e07_cyclic_hardening 通过 Qt 触发菜单、点击和表格设值。录屏展示模式切换和组合参数保存。独立 MCP 进程检查会话与对象，另用 cae_model_read 核对主表和子选项。CTest 的 gmp_native_input 另测线性随动每个温度两点、多线性各组同点数和斜率、半循环、稳定循环、循环硬化表格、十个背应力跨行及关键字回读。

只支持常数各向同性弹性基底。场变量最多五个。静态回复、用户子程序、应变率相关循环硬化和塑性求解映射尚未接入。当前 MOOSE 输入生成会明确拒绝该材料，未提交作业。双端验收需记录两端实际列顺序、提示、单位及取消行为。

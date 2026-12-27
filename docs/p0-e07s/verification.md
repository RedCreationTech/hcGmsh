# E07S　多场变量与材料表格录入

[分章实录](index.html) · [双实例模型](../../tests/fixtures/cae/e07-fields.inp) · [补列文件](../../tests/fixtures/cae/e07-fields.txt) · [属性关键字](fields-preview.inp) · [定向与 MCP 记录](checks.txt) · [待办](../CAE现有交互补齐清单.md)

按 Abaqus/CAE 2025 的[指定场变量依赖](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpmaterialfieldvar.htm)及[表格录入](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-intdialogspreadsheet.htm)核对。续行分别参照 [PLASTIC](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-plastic.htm)、[CYCLIC HARDENING](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-cyclichardening.htm) 和 [RATE DEPENDENT](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-ratedependent.htm)。

## 按视频复测

1. 文件 → 导入 → 模型，选择 e07-fields.inp。源应力选 MPa。核对 Steel 的各向同性硬化和幂律各 2 行、各 14 个场变量。每个数据点在 INP 占 3 行，进入表格后只占 1 行。
2. 属性 → 编辑 Steel。塑性表不勾选温度，前两列是屈服应力与塑性应变。将场变量个数从 14 减至 5，键入 15 并回车。第 14 个场变量仍为 14，新列为空。回车只更新列数。
3. 右键第 1 行第 16 列 → 从文件读取，选择 e07-fields.txt。对话框起点应为 1、16。改为列 17 并确定，应提示越界且整表不变。改回列 16，两行末两格均为 14、15。文件中每个空格、制表符或逗号占一个分隔位置。列号按可见顺序从 1 起算。
4. 子选项 → 应变率相关，幂律保留独立的温度列及 14 个场变量。用箭头增加一列再减回。第 2 行最后一个场变量从 24 改为 25，按回车，应增加第 3 行，焦点落到新行首格。右键删除该行。依次确定子选项和材料。
5. 指派 → 属性关键字。每个物理行最多 8 项。核对下表，尤其检查塑性第 3 项为空，幂律第 3 项是温度。应力转为 Pa，场变量不随应力缩放。两个实体截面仍分别指向 LEFT.BODY 和 RIGHT.BODY。
6. 保存重开。核对第 6 和第 15 个场变量。改为 1 个后取消编辑，再用交换 → MCP 只读自测及 [MCP 手册 AG 节](../MCP跨AI会话使用手册.md)查值。双端记录见 [E01 第 56 项](../E01-Windows与Abaqus双端验收.md)。

| 卡片 | 两行主参数 | 温度 | 场变量 | 每个数据点的三行项数 |
|---|---|---|---|---|
| PLASTIC | 250000000、0 和 280000000、0.1 | 两行均空 | 两行均为 1～15 | 8、8、2 |
| RATE DEPENDENT | 40、5 和 60、4 | 20 和 200 | 首行为 11～24，次行为 11～23 后接 25 | 8、8、1 |

## 验证边界

- 定向单测覆盖 5、6、12、13、14、21、22、37、256 个场变量，核对塑性、稳定循环、循环硬化表格和参数、幂律、屈服比和 Chaboche 的关键字回读，以及缺行、无效数字和多余字段的拒绝。GUI 使用 14 和 15 个场变量，录屏由 Qt 定向巡览驱动。
- 本地表格允许 0～256 个场变量。ASCII 文件不超过 64 MiB，批量录入按表格物理列数和目标行号限制约 400 万格。这些是本地限制。线性随动硬化、Johnson-Cook 仍受各自的参数规则约束。
- 键盘与右键菜单用于可增行的塑性、循环硬化、幂律及屈服比表。剪切、复制、粘贴、清空及多行选择仍需双端复核。表格创建 XY 数据、排序适用范围和固定行矩阵操作另验。未实现该材料的 MOOSE 求解映射，未提交作业。

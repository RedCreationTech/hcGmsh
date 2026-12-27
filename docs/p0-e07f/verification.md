# E07F · 导入有重叠截面指派的实体网格

[分段实录](index.html) · [INP 试件](../../tests/fixtures/cae/e07-overlap.inp) · [MCP 与测试记录](checks.txt) · [剩余清单](../CAE现有交互补齐清单.md)

## 对照操作

按 Abaqus 的[截面指派说明](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignsection.htm)核对重叠时的指派顺序和颜色。试件含三个独立四面体。先给 BASE 指派钢，再给 CAP 指派铜。两者共有中间的单元 2。

1. 文件 → 导入 → 模型，打开 e07-overlap.inp。核对报告中的 3 个单元、0 个未指派、1 个重叠。选择 MPa，确认导入。原始单元集 BEAM.BASE 含 1 和 2，BEAM.CAP 含 2 和 3。
2. 属性 → 截面指派管理器。定位 GMP_SHARED_1 的两条记录。钢为“重叠 · 被覆盖”，铜为“重叠 · 生效”。状态列为黄色。点选时应定位中间的实体。此时本端提交预检应报一处主截面重叠。
3. 点重叠区铜记录的勾号，钢恢复为“已指派”，铜为“已抑制”。再点红叉恢复，复核重叠提示。再次抑制该行，关闭管理器，保存并重开工程。
4. 再进管理器检查抑制状态。按下表复核每个实体生效的材料，再运行 MCP 只读自测。只检查主截面重叠这一项，其他前置条件仍应独立检查。

| 物理组 | 单元 | 导入及恢复铜后 | 抑制重叠区铜后 |
|---|---|---|---|
| GMP_REGION_1 | 1 | Steel | Steel |
| GMP_SHARED_1 | 2 | Copper | Steel |
| GMP_REGION_2 | 3 | Copper | Copper |

## 复测和限制

定向运行 `ctest --test-dir build -R '^gmp_native_input$' --output-on-failure` 和 `GMP_TOUR_STEP_FILTER=cae_ui_e07_model_import`。CTest 额外检查两个实例、三条截面重叠和分区名冲突。录像由 Qt 事件与控件设值驱动，从该文件导入截取至独立 MCP 只读验证。原集合、材料范围和预检代码由测试程序回读。

本端用互不重叠的物理组表达实体网格分区，保留原始单元集，材料取最后一条有效指派。表中的分区名对应本试件，源模型有重名时会自动避让。黄色状态列、视口定位和 MOOSE 提交预检分别验收。未复核 Abaqus 原生视口着色、同名同集重复定义、壳或复合截面、客户大网格、真实提交及求解。

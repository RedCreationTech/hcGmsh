# E07J　按固定间隔定义和修改幅值

[分段实录](index.html) · [四步 INP 算例](../../tests/fixtures/cae/e07-interval.inp) · [巡览与 MCP 回执](checks.txt) · [剩余清单](../CAE现有交互补齐清单.md)

对照 Abaqus/CAE 的[选择幅值类型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-amphelp.htm)、[等间隔幅值编辑器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-ampequallyspaced.htm)与 [*AMPLITUDE 输入格式](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-amplitude.htm)。固定间隔和首行时间决定其余各行的时间。采样点间线性插值，范围外取最近端点的值。

## 跟片操作

1. 文件 → 导入模型，选择 e07-interval.inp，源弹性模量选 MPa。报告应显示三个等间隔幅值。确认后有四个静力步，JOINT 有三个受力节点。
2. 载荷 → 幅值管理器，编辑 Drift。时间跨度为总时间，间隔为 1 秒，时间从 0 到 4，幅值由 0 增至 1。取消后编辑 Rise。
3. Rise 采用分析步时间，首行时间为 0.25 秒，固定间隔为 0.5 秒，平滑系数为 0.05。间隔改为零不能保存。改为 0.25，时间列随之更新。平滑系数填 0.7 也应被拦截。取消后重新打开，应恢复原值。
4. 将 Rise 首行时间改为 0，间隔改为 0.25，幅值仍为 0、0.5、1。点确定。原曲线第 1 秒的插值是 0.75，修改后第 0.5 秒起保持为 1。
5. 创建 Check，类型选等间隔，继续。在“幅值数据”中填间隔 0.125，添加一行，首行时间改成 0.5，第三行幅值填 −1。时间应为 0.5、0.625、0.75。保存并再次编辑确认。Check 没有关联载荷。
6. 分析步管理器 → 逐步输入预览，选择 Hold。查 CF1 保持值与 CF3 的变化。切到连续求解输入，检查 Release 在 2、2.5、3 秒的值。四步共生成九个函数点源和三个恒定点源，跨步启停由十二个时间窗控制。
7. 保存重开，核对 Rise 的设置、曲线、点源和时间窗。运行交换 → MCP 只读自测，另请参照[跨会话用例 V](../MCP跨AI会话使用手册.md)。

| 每节点分量（N） | Push 末 | Hold 末 | Unload 中点 | Unload 末 | Reset 末 |
|---|---:|---:|---:|---:|---:|
| CF1 修改前 | 90 | 90 | 15 | 0 | 0 |
| CF1 修改后 | 120 | 120 | 15 | 0 | 0 |
| CF3 两次相同 | −10 | −20 | −25 | −30 | 10 |

## 复验边界

定向巡览为 `cae_ui_e07_equal_interval`，通过 Qt 动作、控件设值与点击检查输入。表中数值为按幅值推算的指令。运行 `ctest --test-dir build -R '^gmp_native_input$' --output-on-failure` 检查每行单值与八值续行、默认起点、非零起点、位移缩放及无效定义。非法数据应给出诊断，避免部分恢复分析定义。

本次支持静力过程中的相对幅值，至少两个有限样本，非负首时刻及正间隔。平滑系数在项目中保留，静力步不计算时间导数。未覆盖地震记录基线校正、动力学、实际求解与双端实机比对。请按 [E01 第 45 项](../E01-Windows与Abaqus双端验收.md)记录实机差异。

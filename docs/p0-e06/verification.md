# E06 · 取消读取、混合单位和恢复结果复核

[逐步实录](index.html) · [定向检查与 MCP](checks.txt) · [工程清单](../CAE现有交互补齐清单.md)

1. 用已完成的 Heat-20 和 Heat-40 工程重新打开结果。实录沿用 R23 的计算文件和作业编号，无新增远端求解。用 `python tests/e06_results.py --fixture large.e` 创建 40 万四面体、160 万节点场文件。将 GMP_E06_FIELD 指向该绝对路径，在 cae_ui_r11_post 巡览中取消加载，原文件、帧和变量应保持一致。
2. 工况对比选择合成时程 Fixture-1 和 Fixture-2，选 CPRESS。A 声明 Pa，B 声明 kPa。将 B 误填为 Pa 要求拒绝，改回后统一换算至 MPa。100001 个时间点，第 201 页只剩一个时间点，差值 1 MPa。另验温度偏移、位移、能量和末行重复时间。大时程在后台扫描，未完成的页不发布。
3. 本机对 R23 参考求解器的正常结果与中断恢复结果执行 `python tests/e06_results.py normal.e resumed.e`，需 NumPy 和 netCDF4。九帧通过，篡改末帧应失败。该测试另以模拟对象验证 ODB 节点分量与异常清理。
4. 生产复验请使用相同版本、输入与网格的两个独立目录。在第二份分析有完整检查点后中断，监控中选“恢复分析”，核对恢复日志、原目录和输入摘要。用 `python tools/verify_cae_results.py compare normal.e resumed.e --rtol 1e-9 --atol 0` 检查同结构 Exodus 的时间、拓扑和逐帧数值。两套文件须节点及变量顺序一致。容差按工程规范调整。参照 [Abaqus 分析类型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anajobeditortype.htm)。
5. 在有许可的 Abaqus Python 3 环境运行 `abaqus python tools/verify_cae_results.py odb Job.odb Step-1 BEAM-1 5 U u2.csv --component U2`。用实际名称替换示例，输出必须为新文件。按 [ODB 场值读取](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECMDRefMap/simacmd-c-odbintroexafieldoppyc.htm) 逐帧核对该节点 U2。仅支持单步、实数、严格递增的节点时间序列。

尚需真实 ODB、生产恢复作业、混合时间基准与同版 UI 对照。命令行提取不等于原生 ODB 场显示。合成压力与能量不能作为生产接触结果。

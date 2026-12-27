# E06B · 时程的总时间与分析步时间

[实录](index.html) · [GUI 和 MCP 检查](checks.txt) · [工程清单](../CAE现有交互补齐清单.md)

## 测试来源

本批读取 138 已完成作业的 CSV，不再提交。以 [E05B 杆件](../p0-e05b/verification.md) 作为 A，使用秒。以 [E05C 集中力](../p0-e05c/verification.md) 作为 B，测试夹具将时间列乘以 1000 并明确声明 ms，其他数值不变。这是两个不同载荷算例，差值用于验证对齐和换算。

结构化作业写入输入快照时记录活动步顺序、名称和起止时间。测试夹具把这两个独立提交的算例按实际控制时间分为三个区间，标为 Load、Hold、Release。标签是本次验收用名。没有活动步记录的历史作业只能使用总时间。参照 [Abaqus 读取历史输出](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypreadhistory.htm) 和 [活动步与帧](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-m-ResActivestepsframesdb-sb.htm)。

## 界面验收

1. 在结果模块打开“工况对比”。有步记录时，每个工况右侧应有对应的分析步选择器。确认两个选择器和底部“比较相同时间点”“关闭”按钮都完整可见。选择 A 为 Beam-s，B 为 Point-ms，变量 ux_right，显示单位 mm。保留全部分析步，比较后应有 7 行，时间为 0 至 6 s。A 在 2 s 的位移为 0.4 mm。
2. 横坐标改为“分析步时间”。没有指定两边的分析步时应提示补选，旧表格清空。A 选 Hold，B 选 Load。从各自的步起点计时，共有 0、1、2 三行。第 2 s 时 A 为 0.1 mm，B 约为 0.0015977792 mm。
3. 保持所选区间，切回“总时间”。两段只在 2 s 相交，应只显示这一行。两边都选 Release 后有 4、5、6 三行，末行 B − A 约为 −0.2 mm。
4. 对照原有工况和 100001 点合成时程，切换变量和分页，检查重复尾行仍被拒绝。复核大场加载取消、双视口独立和联动切换及 MCP。

横坐标按 A 的声明单位显示。支持 s、ms、min、h 的时间换算。两端均包括步边界，边界帧表示文件中已存储的值。比较只匹配共同时间点，不插值。此功能不处理频域、复数、用户定义单位或原生 ODB 场显示。真实 ODB、生产检查点恢复及同版 Abaqus 窗口对照仍需外部验收。

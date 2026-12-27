# E06I　历史运算与组合曲线

[分段实录](index.html) · [读数与绘图区](combine.csv) · [定向测试与 MCP](checks.txt) · [双端第 74 项](../E01-Windows与Abaqus双端验收.md)

## 先区分插值和求解值

本例从 [Thermal / Run 历史输出](../p0-e05b/history.csv)读取位移 U 和平均应力 S。U 每秒一个点，S 特意只选偶数秒。因此下表奇数秒的应力为运算插值，不能作为该帧的实际求解应力。直接读取原始 CSV 可见第 1 秒和第 5 秒的平均应力都接近零。

| 总时间（秒） | U（米） | 组合曲线应力（MPa，约） | 来源 |
|---|---|---|---|
| 0 | 0 | 0 | 原样本 |
| 1 | 0.0002 | 3 | 插值 |
| 2 | 0.0004 | 6 | 原样本 |
| 3 | 0.0001 | 1.5 | 插值 |
| 4 | 0.0001 | −3 | 原样本 |
| 5 | 0.0002 | −1.5 | 插值 |
| 6 | 0.0002 | 0 | 原样本 |

图中纵轴使用 Pa。第 1 秒和第 5 秒位移相同。播放时竖线横坐标相同，圆点的高度随应力变化。图内包含多条非时间横轴的组合曲线时只画标记。

## 操作步骤

1. 保持验收包相对路径，打开 [E06D 归档](../p0-e06d/linked.gmp.yaml)。选择 Thermal，在作业管理器查看 Run 结果并选 disp。归档只保留作业和结果，工作流检查会提示缺少建模定义。新建视口，左图保留场结果。
2. 在“结果 → 历史输出”选择 ux_right，另存为 U。重新打开，选 sxx_mean，在“步 / 帧”把帧增量改为 2，三步全选，总时间不变。另存为 S。再次另存为 Area，保存运算选 integrate。前两点的梯形面积约为 6000000 Pa·s。
3. 在结果树双击 XYData，或点“工具 → XY 数据 → 创建”。选择“对 XY 数据进行运算”，点继续。点右侧 combine(X,X)，左侧先选 U，再加选 S。点添加到表达式，核对 `combine("U","S")`。点击绘制表达式得到临时图。列表仍只含已保存的三条曲线。
4. 点另存为。尝试使用 U，检查重名提示。改为 Loop，勾选确定时绘制曲线，点确定。清空表达式并试算 `"U"/0`，应提示除数为零，Loop 保持显示。再输入 `combine("U","S" * 0.5)`，另存为 Half，保留绘图复选框未勾选，关闭运算窗口。
5. 进入“选项 → 动画 → XY”，取消高亮方式，设置实线粗细 3、实心圆大小 15。选择“动画 → 时间历程”，按首帧暂停，逐帧前进。对照上表和场图标题。点完成。
6. XY 数据管理器中多选 Loop 和 Half 后绘制。播放时间历程，观察第 1 帧，再用帧选择器跳至第 5 帧。应看到两个圆点，纵坐标相差一倍。点完成。
7. 再打开历史输出，先选 ux_right，再加选 sxx_mean。帧增量保持 1，点另存为，保存运算选 combine，输入 Raw 并勾选确定时绘制曲线。与 Loop 对照，Raw 的第 1 秒与第 5 秒应力都接近零。激活左侧视口，核对 F5 和作业编号。进入交换运行 MCP 只读自测。

## 独立复测与范围

在解压目录执行 `python3 -B tests/verify_xy_combine.py`，需要 FFmpeg。脚本读取原始 CSV，按两种取样间隔重新计算每一行，再从成片检查八处暂停画面。表达式只读取会话中已保存的曲线，组合时使用横坐标并集，区间内线性插值，区间外保持端点值。不同横坐标网格中存在回折时会提示歧义。修改组合曲线坐标后解除时间关联。

对照 [Abaqus 运算窗口](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xyphowtooperate.htm)、[组合顺序](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypopcombine.htm)、[插值和外推](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-xypconceptinterp.htm)、[历史输出另存](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypcreatebtn.htm)及 [XY 时间标记](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anmxy.htm)。

本批覆盖实数曲线，未新增求解。拟合、滤波、平滑、线性化、跨单位换算、复数、原生 ODB、非采样时刻的竖线位置与双端交互差异仍需补齐。当前单条组合曲线在非采样时刻按最近时间点定位。

# E07V　独立设置 XY 坐标轴

[分章实录](index.html) · [实际刻度及标题](xy-axes.csv) · [定向记录](checks.txt) · [双端第 59 项](../E01-Windows与Abaqus双端验收.md) · [剩余清单](../CAE现有交互补齐清单.md)

本节接续 [E07U 双视口绘图](../p0-e07u/verification.md)。用同一份钢材曲线比较两个视口。手动坐标范围只改变显示，曲线末点和材料原表都应保留。

## 按视频操作

1. 导入 [e07-xy.inp](../../tests/fixtures/cae/e07-xy.inp)，源应力选 MPa。按 [E07T](../p0-e07t/verification.md) 从 Steel 表中创建 Steel-A 并单独绘制。横轴为塑性应变，六个点从 0 到 0.08。
2. 可视化模块 → 选项 → XY 选项 → 坐标轴。在比例页将 X 轴改为对数。首点为零，应提示需正数，原图保留。改回线性，在最大值输入 0 并回车，应提示最大值必须大于最小值。
3. 最大值输入 0.06 并回车，主刻度选按增量，增量填 0.02，每个间隔设 3 个次刻度。刻度线页选两侧、长度 7，在标题页输入 Plastic strain 并关闭。图中只应显示前五个点。
4. 双击纵轴，应直接选中 Y 轴。切换 20 dB，参考值先填 0，应提示参考值必须为正数。改为 2.5e8，首点应为 0 dB。自动上限应约为 2.670778 dB，长数值的完整精度可悬停查看。恢复线性。最小值和最大值分别输入 2e8、4e8，主刻度选按数量、5 个。坐标轴页选十进制、精度 0。关闭后纵轴应从 200000000 到 400000000，每格 50000000 Pa。
5. 视口 → 创建。新视口继承同样的坐标轴。在右图上方点坐标轴，最大值勾选自动计算，标题页勾选使用默认值。左侧仍为手动范围和自定义标题，右侧应恢复第六点和塑性应变标题。
6. 结果树 → Y 坐标轴 → Y1，右键选坐标轴选项。坐标轴页选工程格式、精度 1。核对右图首尾标签为 200.0e+6、400.0e+6，左图仍是十进制整数。点击左侧标题栏再逐项核对 [CSV](xy-axes.csv)。
7. 交换 → MCP 只读自测。按 [MCP 手册 AJ 节](../MCP跨AI会话使用手册.md)回读材料，确认 0.08 对应的应力仍为 340 MPa。

## 对照依据

Abaqus/CAE [坐标轴入口与选项卡](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-xypnavigate.htm)、[坐标比例](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypaxestype.htm)、[范围](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypaxisrange.htm)、[主次刻度](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypaxistickmode.htm)、[刻度线](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypaxisticks.htm)、[标题](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypaxistitle.htm)、[数字标签](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypaxislabels.htm)及[两个视口的示例](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEGSARefMap/simagsa-t-vismodxyplotcustom.htm)。

## 自测与边界

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e07_axes GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
```

- Qt 定向巡览通过菜单点击、双击、输入、设置控件和调用结果树菜单构造函数复测。CSV 记录绘制标签，顺序按视口 1、2 和 X、Y 排列。点值另从会话与材料接口检查。工具按钮位于图面上方，结果树用当前图的 X1、Y1。尚未做 Windows 与 Abaqus 双端实机对照。
- 本机按数量设置主刻度时包含首尾，按增量从下限开始。主刻度最多 500 个间隔，两个主刻度间最多 20 个次刻度。对数轴要求源值和上下限为正，按增量时按常用对数计算。分贝轴按 10 或 20 乘以数据与参考值之比的常用对数计算，上下限用 dB 表示。参考值默认 1。更换数据后若刻度不适用，受影响的轴回到自动线性比例。
- 当前每幅图各有一条 X 轴和 Y 轴。多轴同时设置、对数轴按每十倍区间定制、轴线位置、原生颜色和字体对话框的双端差异、图例和网格定制仍需复核。当前视口样式仅在会话内使用。未提交求解任务。

## 复核已录制的图像

在仓库或离线包的根目录运行 `python3 -B tests/verify_xy_axes.py --video`。不加 `--video` 可仅核对标题和刻度。加上后需 FFmpeg，[复核脚本](../../tests/verify_xy_axes.py)校验 MP4 摘要，使用原试件的六组应变、应力及两图范围计算预期点位，在倒数第二段结束前 0.6 秒检查左图五处、右图六处蓝线，并检查左图范围外没有延伸线。像素容差为横纵各 8 像素，只适用于本次 1368 × 804 录制。精确数值以 [CSV](xy-axes.csv) 与 [源材料点对](../p0-e07t/xy-pairs.csv)为准。

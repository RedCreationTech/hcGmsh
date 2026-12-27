# E07W　XY 网格与图例

[分章实录](index.html) · [绘制时的图例文本](xy-legend.txt) · [检查记录](checks.txt) · [双端第 60 项](../E01-Windows与Abaqus双端验收.md) · [剩余清单](../CAE现有交互补齐清单.md)

用两条相差 30 MPa 的硬化曲线验证显示设置。左右视口使用同一组数据，各自保留网格大小、位置、主次网格线、图例内容和位置。

## 跟随视频验证

1. 导入[双实例试件](../../tests/fixtures/cae/e07-xy.inp)，应力选 MPa。按 [E07T](../p0-e07t/verification.md)从钢材表生成 Steel-A，复制为 Steel-B，编辑后叠图。核对两条曲线对应蓝、红图例。
2. 点图面上方的坐标轴，将 X 轴每个间隔的次刻度设为 1。关闭，双击绘图空白处。在图表选项的网格显示页关闭 X 主要网格线，Y 网格线应保留。重新打开，分别把 X、Y 主线改为蓝色实线。打开 X 次要网格线，每对相邻主线间应有一条次线。
3. 在网格区域页选择正方形，边长 75%，自动对齐到右下角。绘图区宽高应相等，边长为可用区域短边的 75%。
4. 双击图例。在区域页选择内嵌、显示边框和填充。切换内容页，勾选显示最小值和最大值，输入标题 Steel (Pa)，关闭窗口。核对下表与[实录文本](xy-legend.txt)。
5. 拖动图例并创建第二个视口，检查两侧均保留内嵌位置、内容和正方形比例。右侧通过选项 → XY 选项 → 图表关闭主次网格线并恢复适应图表。通过图表图例按钮关闭右侧图例。左侧外观应不变。
6. 点左侧标题栏，最大化再还原。位置应随网格恢复。切换交换 → MCP 只读自测，按 [MCP 手册 AK 节](../MCP跨AI会话使用手册.md)核对原始数据。

| 曲线 | 最小应力，Pa | 对应塑性应变 | 最大应力，Pa | 对应塑性应变 |
|---|---:|---:|---:|---:|
| Steel-A | 250000000 | 0 | 340000000 | 0.08 |
| Steel-B | 220000000 | 0 | 310000000 | 0.08 |

## 参考与复测边界

Abaqus/CAE [双击绘图区域设置网格](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEGSARefMap/simagsa-t-vismodxyplotcustom.htm)、[正方形大小与对齐位置](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEGSARefMap/simagsa-t-determiningthepeakpulloutforce.htm)、[图例定位](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypchartlegendposition.htm)、[边框与填充](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypchartlegendborderfill.htm)和[极值与精度](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypchartlegendnumbers.htm)。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e07_chart GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
```

图例极值取整条曲线的原始 Y 值，并显示对应 X。并列时取输入顺序的第一点。Qt 巡览用鼠标事件、控件设值和颜色窗口自动确认。单测覆盖九种对齐、手动大小、拖动边界、调整窗口及重复极值。实录只覆盖两条曲线、一个图表和每图一对坐标轴。过长图例在有限空间内会截断，悬停可查看完整文字。外置图例的分区、字体、极值显示规则、颜色和双端实机差异仍需对照。未提交求解任务。

## 从原始数据和成片复核

仓库或离线包根目录可运行 `python3 -B tests/verify_xy_legend.py --video`。该[脚本](../../tests/verify_xy_legend.py)读取 INP 和 [E07T 点对](../p0-e07t/xy-pairs.csv)，逐项核对最大值、最小值和对应应变。加上 `--video` 时用 FFmpeg 解码本版 1368 × 804 成片，检查 MP4 摘要，在复制视口和还原后分别检查左右图的蓝色竖向主网格线。每段取结束前 0.35 秒。检测线条只能验证画面中的网格差异，图例内容以文本回读和画面人工复核为准。

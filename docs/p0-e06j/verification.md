# E06J　XY 曲线拟合、采样与平滑

[分章回看](index.html) · [72 个坐标](process.csv) · [定向测试与 MCP](checks.txt) · [双端第 75 项](../E01-Windows与Abaqus双端验收.md)

## 用同一段位移做对照

在归档 Thermal / Run 中打开历史输出，选择 ux_right，原样保存为 U。第 2 秒的位移为 0.0004 米。另存时可以直接选择常数线性化，命名 Mean。其余操作从工具 → XY 数据 → 创建 → 对 XY 数据进行运算进入。先点运算符，再选 U 并点添加到表达式。在括号内补上参数，点另存为。悬停运算符可查看参数提示。

| 曲线 | 表达式 | 验收读数 |
|---|---|---|
| Mean | `linearize("U", CONSTANT)` | 以两端半权计算平均值，首尾均约 0.00018333 米 |
| Fit | `fit("U")` | 最小二乘直线，默认两个点 |
| Linear | `linearize("U", LINEAR)` | 本组数据的一阶矩为零，与 Mean 重合。Fit 从约 0.00013929 上升至 0.00020357 米 |
| Spline | `fit("U", typeOfFit=SPLINE_INTERPOLATION, numFitPoints=25)` | 每 0.25 秒一个点，经过全部七个原始点 |
| Grid | `interpolate("U", xIncrement=0.5, interpolation=LINEAR)` | 13 点，第 1.5 秒为 0.0003 米 |
| Clip | `truncate("U", 4.5, startX=1.5)` | 5 点，末值为 0.00015 米 |
| Fixed | `linearize(interpolate("Clip"), LINEAR)` | 直接线性化 Clip 应提示间隔不等。先按半秒插值后输出两个端点 |
| Avg | `smooth("U", 1)` | 移动平均，第 2 秒约 0.00023333 米 |
| EMA | `smooth2("U")` | 指数平滑，第 2 秒为 0.0003375 米 |

退出运算窗口，依次在 XY 数据管理器内叠加 U、Fit、Mean、Linear，再叠加 Spline、Grid、Clip，最后叠加 U、Avg、EMA。比较峰值和截段边界。视频通过 Qt 巡览点击控件，长表达式和多选由测试程序填入。场图来自只含作业引用的归档，模型树可能显示建模项缺失。只读核对作业编号、七帧结果和版本，未重新提交计算。运算结果保存在当前会话中，求解数据仍以[原始历史文件](../p0-e05b/history.csv)为准。

## 依据与待核对项

- 按 Abaqus 2025 [拟合](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypopfit.htm)和[插值](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypopinterpolate.htm)区分输出点数与 X 增量。默认样条拟合 100 点。插值默认按最小间距做二次拉格朗日插值，三次样条插值可指定两端斜率。
- [线性化](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypoplinearize.htm)要求等距。按手册图示选用梯形面积及一阶矩，图例数据 5、3、1、3、5、7、9、7 的线性端点约为 1.36735 和 8.34694。
- [平滑](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypopsmooth.htm)默认每侧两点或指数系数 0.75。[截断](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypoptruncate.htm)支持保留原点、线性补点、样条补点，默认容差为平均间距的 0.005 倍。
- 本机约定为移动平均只取窗内可用点，指数递推以首值初始化，拟合和截断用自然样条，二次插值取区间和邻近第三点，两点时退回线性，非整倍间距不补尾点。新网格最多一百万点。以上边界处理、线性化公式、Windows 和 Abaqus 实机读数待双端验证。专用滤波器及复数运算另列。
- 定向复测用 `ctest --test-dir build -R '^gmp_native_input$' --output-on-failure` 和 `GMP_TOUR_STEP_FILTER=cae_ui_e06_process`。从含视频的验收包根目录运行 `python3 tests/verify_xy_process.py` 复算坐标并抽查画面，需 ffmpeg。

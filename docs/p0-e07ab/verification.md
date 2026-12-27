# E07AB　联动动画中的秒、毫秒与 XY 时间标记

[20 段实录](index.html) · [验收工程](clocks.gmp.yaml) · [场图记录](linked.csv) · [曲线记录](tracker.csv) · [测试回执](checks.txt)

## 先看两个时刻

在共同时间轴输入 **2.75 秒**，秒制场图应显示 F3。右侧 Millis 时间线在 2750 毫秒，位移标记落在 3000 毫秒。然后把 Millis 和 Seconds 叠加到同一图，输入 **3.25 秒**。此时时间线在 3.25 秒，两个标记都在第 3 秒，位移值来自各自的作业。竖线表示播放时间，标记只取已有样本。

## 复测准备

解压总包并保留相对路径。在文件菜单打开 [clocks.gmp.yaml](clocks.gmp.yaml)，从作业管理器查看 Thermal / Run 的位移场。该工程只保留作业归档，工作流会提示缺少建模定义。无需提交求解。

| 作业 | 数据来源 | 本轮处理 |
|---|---|---|
| Thermal / Run | [场图](../p0-e05b/field.e) · [历史](../p0-e05b/history.csv) | 原始时间为 0 至 6 秒 |
| Mechanical / Run | [毫秒场图](field.e) · [毫秒历史](history.csv) | 用[原始场图](../p0-e05c/field.e)和[历史](../p0-e05c/history.csv)派生。时间、步边界乘以 1000，归档时间单位改为 ms，位移值不变 |
| Mechanical / Push | [场图](../p0-e07d/field.e) · [历史](../p0-e07d/history.csv) | 在工程副本中移除作业时间单位。检查系统不会从当前模型猜测归档单位 |

## 逐段验收

| 片段 | 操作 | 检查结果 |
|---|---|---|
| [01～03](index.html#E07AB-01) | 垂直平铺中加入 Mechanical / Run 和 Push。动画 → 时间历程。点首帧、下一帧 | 三个视口均到 F1。两个 Run 分别为 1 秒、1000 毫秒。按帧模式保留各库的帧序 |
| [04～05](index.html#E07AB-04) | 提示区 → 动画选项 → 时间历程。检查提示并取消。视口 → 联动视口管理器，启用联动和动画，取消视口三 | 单位不兼容时按时间不可用，按帧仍可用。排除 Push 后它停在 F1 |
| [06～07](index.html#E07AB-06) | 选择按时间，保留自动计算，应用、确定、下一帧。打开帧选择器并定位到 6 | 自动增量为 1 秒。共同时间轴末尾是 6 秒，两库都到 F6 |
| [08～10](index.html#E07AB-08) | 关闭三项自动计算，输入增量 0.25、最小时间 1、最大时间 5。查看首尾，定位 2.5，再前进一步 | 首尾是 F1、F5。等距时项目选较早的 F2，2.75 时选 F3。没有对场值做插值 |
| [11](index.html#E07AB-11) | 从联动范围移除视口二，跳至末帧，再纳入视口二 | 毫秒库先停在 F3，再同步到 F5。点完成 |
| [12～14](index.html#E07AB-12) | 分别激活两份 Run。结果 → 历史输出，筛选 ux_right，另存为 Seconds 和 Millis。XY 数据管理器绘制 Millis。窄视口点返回模型视图，关闭 Push 视口，重绘 Millis | 两条曲线各有 7 点。启动时间历程，暂停在首帧。动画选项 → XY 关闭默认高亮，以便辨认时间线和符号 |
| [15～16](index.html#E07AB-15) | 右图驱动左图，依次查看 2.75 秒和末帧，点完成 | 右图横轴仍为毫秒。时间线依次为 2750、5000，左图为 F3、F5。完成后清除跟踪标记 |
| [17～18](index.html#E07AB-17) | 多选 Millis 和 Seconds 绘制，启动时间历程，定位 3.25 秒 | 叠图按秒显示，两个标记均取 F3，原始曲线仍分别保存 3000 毫秒、3 秒 |
| [19～20](index.html#E07AB-19) | 单独重绘 Millis，激活左侧场图，启动时间历程并选择 4.25 秒。完成后切回右图，返回模型视图，进入交换执行 MCP 自测 | 右图恢复毫秒横轴。时间线在 4250，符号在 4000。核对当前模型的两个作业与修订号，切换模型后旧会话失效 |

## 独立检查

仓库内执行前两项。解压总包后，装有 Python 3、NetCDF 的 ncdump 和 FFmpeg 即可运行最后一项。[复算脚本](../../tests/verify_time_units.py)使用[原始数组读取函数](../../tests/verify_linked_fields.py)，对照 30 组场图帧号、时间及 X 或 Z 位移极值，检查毫秒副本的前三组节点数组及历史数据、6 组 XY 时间记录、3 个暂停画面中的时间线和 4 个采样标记。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e07_time_units GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
python3 -B tests/verify_time_units.py
```

## 手册对照与边界

Abaqus/CAE 2025 的[多视口动画](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anmsynch.htm)、[时间历程设置](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anmtimehist.htm)和 [XY 时间标记](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anmxy.htm)用于核对操作路径、按帧和按时间的区别、最近样本规则。

本项目按已归档的 s、ms、min 和 h 计算秒制时间轴。相同但无法识别的单位沿用原始数值，不同且无法换算的单位不能共享时间轴。换算和缺失提示属于项目扩展，不推断 Abaqus 会自动换算。仅处理时间，未换算位移或其他纵轴单位。分钟和小时由 CTest 核对，实录使用秒与毫秒。真实 ODB、等距取点、Windows 与 Abaqus 同版双端仍待核验。

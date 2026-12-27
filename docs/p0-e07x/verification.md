# E07X　XY 曲线样式与自动配色

[按章节播放](index.html) · [双视口记录](xy-curves.csv) · [测试回执](checks.txt) · [双端第 61 项](../E01-Windows与Abaqus双端验收.md) · [剩余清单](../CAE现有交互补齐清单.md)

## 跟随视频验证

1. 导入 [e07-xy.inp](../../tests/fixtures/cae/e07-xy.inp)，源应力单位选 MPa。打开 Steel 的硬化表，按[建曲线步骤](../p0-e07t/verification.md)生成 Steel-A。复制为 Steel-B，把六个 Y 值分别减去 30000000 Pa。选中两组数据绘制。
2. 双击下方曲线两点间的线段。检查只选中 Steel-B。把线条改为绿色虚线，符号改为紫色实心方形，大小选 11。频率输入 0，检查正整数提示。改成 2 后第 1、3、5 点显示符号。
3. 取消使用默认图例，输入 Shifted。全选两条曲线，检查不同的属性留空或显示保持原样。只改线宽为 3，颜色与线型仍各自保留。单独关闭 Steel-B 的线条，再全选，检查复选框的混合状态，重新开启线条。
4. 右键结果树的 XY Plots，编辑 XY 自动颜色。下移第一项后取消，再打开应保持原顺序。在首项前插入橙色，删除再插入，确定后检查已绘图未变。重新绘制，两条线中只有自动配色的 Steel-A 变成橙色。
5. 创建第二个视口。在右侧通过结果树的 Curve · Steel-B 打开曲线选项，恢复默认图例并关闭符号。通过管理器把 Steel-B 改为 Steel-C。切回左侧，核对下表。打开选项 → XY 选项 → 曲线，全选后线宽仍为 3。

| 视口 | 数据名 | 图例 | 线色 | 符号数 |
|---|---|---|---|---:|
| 左 | Steel-A | Steel-A | #c06512 | 6 |
| 左 | Steel-C | Shifted | #167456 | 3 |
| 右 | Steel-A | Steel-A | #c06512 | 6 |
| 右 | Steel-C | Steel-C | #167456 | 0 |

最后打开交换 → MCP 只读自测。按 [MCP 手册 AL 节](../MCP跨AI会话使用手册.md)复核原始六行应力、两处指派及模型版本。样式修改不应写回材料。

## 复测与边界

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e07_curves GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
cmp "$out/xy-curves.csv" docs/p0-e07x/xy-curves.csv
python3 -B tests/verify_xy_curves.py --video
```

最后一条命令需要本地 MP4 和 FFmpeg。可从离线包根目录独立运行。巡览使用 Qt 鼠标事件、菜单动作、控件设值及颜色对话框自动确认。验证范围为本机会话内两个视口、每个视口一张图表、每张两条曲线。未提交求解任务。多图表、跨会话外观和 Windows 与 Abaqus 双端视觉及操作差异仍待复核。

对照 Abaqus/CAE 手册中的[多选曲线](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypxydataset.htm)、[线条](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypcurvelinestyle.htm)、[符号与频率](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypcurvesymbols.htm)、[图例文字](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypcurvelegend.htm)和[自动配色](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypcustomcolor.htm)。

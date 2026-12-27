# E02 · 样条通过点与非平行放样

[按操作播放](index.html) · [实测摘要](checks.txt) · [清单](../CAE现有交互补齐清单.md)

对照 Abaqus/CAE 2025 的[几何约束](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-skeconstraintech.htm)、[放样截面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtloftsection.htm)。本轮为定向实现，未经同语言实机对照。倾斜角是本软件在现有截面编辑器中定义终止平面的方式。

| 操作 | 核验 |
|---|---|
| 草图 → 样条，绘制五个通过点，中键完成。移动中央点，撤销。添加约束 → 固定，点击曲线。 | 内部点可捕捉、拖动和参与重合。相邻切向手柄随动。检查五点固定后拖动不生效，序列化读回保持内部索引，撤销恢复曲线。原有端点格式兼容。 |
| 继续裁剪、标注尺寸、拉伸并重开，再生深度。 | 保留闭合轮廓与 80 mm 弦长，原特征 ID 不变。 |
| 实体 → 放样，插入中间截面。重开，编辑高度为 12 mm，再将终止截面绕局部 X 轴旋转 15°。 | 三截面半径分别为 4、5、6 mm。重开后终面高度上界等于 80 + 6 sin(15°) mm，误差小于 0.0001 mm。 |
| 独立 MCP 进程回读，隔离工程预检、创建、重复提交、过期版本、删除并重读。 | 整个流程只写隔离副本。 |

复现使用 `part_ui_r04_reuse` 和 `part_ui_r18_profiles`，另执行 `ctest --test-dir build -R '^gmp_sketch_profile$' --output-on-failure`。每段录像设置 GMP_PART_RECORD=1、GMP_TOUR_REAL_CLICKS=1、GMP_TOUR_STEP_FILTER 和独立 GMP_SCREENSHOT_DIR。将日志保存为各自的 tour.log。执行 `python3 -B tools/record_cae_batch.py E02 part_ui_r04_reuse=样条与约束=目录1 part_ui_r18_profiles=放样与扫掠=目录2`。

任意多解网络、复合尺寸、自由曲面和客户大模型仍须逐项验证。第一段固定点操作核对草图序列化，之后主动撤销固定，再做裁剪和工程重开。

# E06AS　单元形心矢量符号

[分段实录](index.html) · [模拟输入](vectors.odb.mock.json) · [箭头读数](symbols.csv) · [表面场值](faces.csv) · [只读转换副本](odb.e) · [自测回执](checks.txt)

本例在 West-1 和 East-1 各放置 4 个六面体单元。选取复数矢量 V 和实数热流 HFL，在单元形心绘制箭头。节点位移 U 决定形状。每种形状每个单元最多显示一支箭头，零值不显示。先降低模型不透明度，便于观察模型内部的符号。

## 逐段验收

| 片段 | 操作与预期 |
|---|---|
| [01～03](index.html#E06AS-01) | 只读打开模拟数据库，选择 Load 步 0.5 帧。将主变量设为单元矢量 V。切到变形变量，确认仍为节点 U，列表不含单元 V 和 HFL。 |
| [04～05](index.html#E06AS-04) | 绘图 → 符号 → 变形形状。结果 → 场输出 → 符号变量。按单元形心筛选，选择带星号的 V，接受默认合量。应有 8 支箭头。 |
| [06](index.html#E06AS-06) | 打开「选项 → 符号」，选择填充、粗、尺寸 11 和等长箭头。颜色对应数值，箭头长度统一，便于观察数值较小的单元。 |
| [07～08](index.html#E06AS-07) | 应用 V1，再试选其他分量并取消，确认保留 V1。在「结果 → 选项 → 变换」选择 Plate-45，依次查看实部、幅值和指定角度 30°。 |
| [09～10](index.html#E06AS-09) | 选球坐标 Ball，比较勾选「包括变形影响」前后的径向分量。显示倍率由 1 调到 2 时，起点移动，分量不变。 |
| [11](index.html#E06AS-11) | 动画 → 谐波。首帧 0° 为实部，逐帧前进至 90°。完成后恢复原先的 30°。 |
| [12～13](index.html#E06AS-12) | 在工具栏改选热流 HFL 和 HFL2，按圆柱坐标 Ring 查看切向箭头。切到下一帧再返回，改用未变形形状，确认箭头起点回到原始形心。 |
| [14～15](index.html#E06AS-14) | 允许多个绘图状态，叠加变形形状。两套箭头共 16 支。显示组只保留 West-1 时共 8 支，恢复全部时回到 16 支。 |
| [16～17](index.html#E06AS-16) | 恢复单一绘图状态，切回节点位移，检查位置标签与箭头。通过 MCP 回读当前帧和归档作业，在交换面板执行只读自测。 |

## 如何独立复核

- West-1 首个单元在 Load 步 0.5 帧的 V 为 (3, 4i, 0)。Plate-45 第一轴为 (1, 1, 0)/√2。先投影再取实部、幅值和 30° 瞬时值，依次为 3/√2、5/√2 和 (3 cos 30° − 4 sin 30°)/√2。在箭头表中按 stage 查看 plate、magnitude 和 angle。
- 首个形心为 (0.25, 0.5, 0.5)，U 为 (0.1, −0.05, 0.08)。以 Ball 的原点 (1, −0.5, 0.25) 为起点，分别用原始形心和实际变形形心计算径向。对比 ball、moved、twice，后两项只改变显示位置。
- 箭头表包含 17 个状态的 152 条记录。表面场值表覆盖其中 15 个静态状态，每个可见单元核对沿 X 方向延伸的 4 个侧面，共 464 条。叠加形状共用同一份场值。解压总包后在根目录运行 `python3 tests/verify_cell_vectors.py`，可独立复算方向、数值、位置、可见性及侧面分量。
- 在已构建的源码目录运行以下两个定向用例。第二个核对复数张量的主方向、拉压箭头与动画恢复。

```bash
for test in cae_ui_e06_cell_vectors cae_ui_e06_phasors; do
  out=$(mktemp -d)
  GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER="$test" GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
done
```

操作依据为 Abaqus 的[符号变量](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ressymboltabbtn.htm)和[结果变换](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm)。本机使用模拟 odbAccess 和归档作业，未提交求解。输入矢量按全局分量解释。材料局部矢量、壳面、积分点与截面点直接绘图、复数合量相位约定、真实大库性能及 Windows 与 Abaqus 实机对照仍待核验。

# E06AT　积分点材料方向

[分段实录](index.html) · [模拟输入](orient.odb.mock.json) · [三轴读数](triads.csv) · [场副本](odb.e) · [积分点方向副本](odb.orient) · [自测回执](checks.txt)

在可视化模块打开含积分点局部坐标系的输出数据库，选择分析步和帧。通过「绘图 → 材料方向」或场输出工具栏的同名下拉菜单切换形状。轴的方向取自当前帧的积分点记录。显示倍率影响绘制位置，用户指定的结果分量坐标系不会替换材料方向。

## 视频验收

| 片段 | 操作 | 对照结果 |
|---|---|---|
| [01～03](index.html#E06AT-01) | 只读打开双实例模拟库，选择 Load 步 0.5 帧。「选项 → 通用」降低模型不透明度。 | West-1 与 East-1 各有 2 个 C3D8R 和 2 个 C3D8，合计 36 个积分点。 |
| [04](index.html#E06AT-04) | 绘图 → 材料方向 → 在未变形形状上。 | 每个积分点显示青、黄、红三轴，共 108 根。单点积分单元显示一组三轴，全积分单元显示八组。 |
| [05～06](index.html#E06AT-05) | 选项 → 材料方向。关闭 3 轴，选择粗、填充，尺寸 8。将 1 轴改为洋红色并应用，再改为 18 后取消。 | 保留 72 根轴，颜色和尺寸仍为上次应用的值。 |
| [07～08](index.html#E06AT-07) | 切到变形形状，显示倍率从 1 调到 2，再前进一帧。 | 前两次仅位置变化。进入新帧后，方向与位置均按新帧更新。 |
| [09](index.html#E06AT-09) | 进入 Release 首帧再返回。 | 东侧末单元 8 个积分点缺少最后一点，整个单元不绘制方向。其余 28 点共 56 根轴，返回时恢复 72 根。 |
| [10～11](index.html#E06AT-10) | 同时在两种形状上显示，再打开 3 轴，基准改为屏幕尺寸，密度调到 40%。 | 初始 144 根。抽样后本例保留 13 个位置，每处两组三轴，共 78 根。检查轴长占视口高度的 8%。 |
| [12～13](index.html#E06AT-12) | 密度恢复 100%，基准切回模型尺寸。先隔离 West-1，再用单元集 CENTRE 替换。 | 两次各有 108 根。前者均属西侧，后者每侧各保留第 2、3 个单元，位置与方向不同。 |
| [14](index.html#E06AT-14) | 恢复全部，切至无方向的首帧，再返回 0.5 帧。 | 216 → 0 → 216。无数据帧没有上一帧残留。 |
| [15～16](index.html#E06AT-15) | 允许多个绘图状态，叠加节点位移符号，再单独关闭材料方向。恢复云图，执行 MCP 只读自测。 | 位移箭头保留。核对会话、工具清单、当前帧、模型修订号和归档作业。 |

## 如何核对

表内 block 从 1 起，row 从 0 起，ip 从 1 起。warped 为 0 表示未变形形状，为 1 表示变形形状。读数直接取自视口绘图数据。无材料轴的三个状态由巡览断言检查，不在表内写入虚拟点。

在 Load 步 0.5 帧，西侧首个单元的积分点位于 (0.25, 0.5, 0.5)。局部 1 轴与 X 轴夹角为 30°，方向余弦为 (√3/2, 1/2, 0)。插值得到竖向位移 0.05625，两倍显示时高度为 0.6125。东侧同号单元转向相反。全积分单元的八个位置分别由三个方向上的 (1 ± 1/√3)/2 组合得到。

解压总包或本轮附件后，在根目录运行 `python3 tests/verify_material_axes.py`。脚本从模拟输入独立复核 15 个非空状态的 1,682 根轴。源码工作区可用以下命令复跑材料方向和单元矢量两个用例。

```bash
for test in cae_ui_e06_material_axes cae_ui_e06_cell_vectors; do
  out=$(mktemp -d)
  GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER="$test" GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
done
```

## 依据和范围

按 Abaqus 的[材料方向绘图](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-matorientproduce.htm)、[三轴选项](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-matorienttriadcolor.htm)和[实体单元积分点编号](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEELMRefMap/simaelm-r-3delem.htm)实现。尺寸初值按界面手册取 6。[FieldValue](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKERRefMap/simaker-c-fieldvaluepyc.htm) 对张量方向和连接器矢量矩阵的定义不同。这里读取张量积分点的局部方向，优先使用 S。没有显式方向、积分点不全或同点多条记录时跳过，未从形心或连接器推算。

本机在 macOS 上通过模拟 odbAccess 和归档作业验证 C3D8、C3D8R，未提交求解。场副本与方向副本供审计，单独打开场副本无法重建材料方向。其他单元规则、真实 ODB、材料局部矢量分量、壳和复合铺层、截面点、SORIENT、大库性能以及 Windows 与 Abaqus 实机逐项对照待验。

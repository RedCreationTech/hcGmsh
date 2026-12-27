# E03M　穿透轮选壳面与实体内部面

[分步实录](index.html) · [测试回执](checks.txt) · [三维网格](mixed.msh) · [双端第 65 项](../E01-Windows与Abaqus双端验收.md) · [剩余清单](../CAE现有交互补齐清单.md)

本例通过同一条视线选到方块内部的切面，把它和旁边的椭圆柱壳侧壁定义为一个几何表面。重点检查轮选中是否误改原选区，以及两侧实体是否使用同一张切面网格。

## 跟随实录

1. 按 [E03L 前两步](../p0-e03l/verification.md)准备独立椭圆柱壳和方块。选方块实例，在局部 XY 平面偏移 24 mm 处预览切分，确认两个体。
2. 工具 → 表面 → 创建，名称填 Mixed，选择几何并继续。选择工具栏初始为仅外部、最近优先。点椭圆柱侧壁。打开位置筛选，改成仅内部。Shift 加选方块切面。之前的壳面随筛选从列表隐藏，但仍计入已选。按 Ctrl 减去切面。
3. 切到内外全部，关闭最近优先。沿默认轴测视图观察通过 (70, 0, 24) 的视线。它穿过两条棱，前后各有两个面，加上内部面共五个候选。移到 (76, 0, 24) 的投影，检查三个候选。
4. 按住 Shift 单击。第一个候选是 x = 85 的前侧面。点上一个，循环到 y = 15 的后侧面。按 Esc 放弃这次轮选，壳面仍选中。再次 Shift 单击，右键选下一个，第二个候选应是内部面。按中键确认候选，再按一次中键结束选面。
5. 当前有一张壳面和一张内部面。检查棕色、紫色和翻转一个面，不应出现两侧。只翻转切面后点棕色保存。重开并双击 Mixed，中键进入选侧，棕色表示原选侧。点紫色反选两个面，再保存重开。按 [MCP 手册 AP 节](../MCP跨AI会话使用手册.md)复查。
6. 构建装配，核对壳面没有相邻实体，内部面有两个相邻实体。在 Top 中引用源模型，上移 12 mm 并绕 Z 轴旋转 90°，重开后生成三维网格。继承表面为 Model-1-1.Mixed。

## 独立复核

顶层共享切面在 z = 36 mm。应有 81 个节点和 64 个四边形。脚本从切面上、下两层六面体分别提取边界，按节点编号核对两组四边形与 Mixed 中的单元一致。侧壁应有 737 个节点和 1400 个三角形，不含平端盖。网格检查验证成员归属，方向由 MCP 和画面另行复核。

在验收包或仓库根目录运行以下命令。加上视频选项需要 FFmpeg。

```sh
python3 -B tests/verify_interior_cycle.py --video
```

在开发目录执行定向用例。

```sh
ctest --test-dir build -R '^gmp_project_store$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=part_ui_e03_interior_cycle GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
```

## 对标范围

对照 Abaqus/CAE 手册中的[位置筛选](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-picconcfiltersposition.htm)、[选择内部面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-picinterior.htm)、[候选轮选](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-piccycle.htm)和[选侧](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-picconcside.htm)。当前选择工具栏随装配表面选择窗口显示。关闭最近优先后按拾取射线的交点深度轮选，每个几何面仅列一次。

本例限当前视角与几何面。双端仍需比较工具栏位置、图标、光标邻域容差、混合选侧限制与颜色。尚未覆盖任意自由曲面、同面多处相交、孤立网格面或接触及压力求解。本轮未提交作业。

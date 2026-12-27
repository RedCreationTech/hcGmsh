# E03K　镜像圆柱壳与平端面的组合选侧

[分步实录](index.html) · [测试回执](checks.txt) · [二维网格](curves.msh) · [双端第 63 项](../E01-Windows与Abaqus双端验收.md) · [剩余清单](../CAE现有交互补齐清单.md)

对照 Abaqus/CAE 手册的[创建表面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-sethelpcreatesurf.htm)和[逐面翻转与重新选侧](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-picconcside.htm)。本例验证一张表面中的两个圆柱侧面和一个圆形平端面。棕色和紫色表示本次预览的两侧，编辑已有表面时此前保留的一侧显示为棕色。

## 跟随实录

1. 以原点为圆心画半径 20 mm 的圆，拉伸 48 mm。从实体生成壳，检查一张侧面和两个平端面。
2. 创建独立实例，种子设为 4 mm。沿 X=35 mm 的平面镜像，保留原件。两条轴线的 X 坐标分别为 0 和 70 mm。
3. 通过工具 → 表面 → 创建，输入 Pair，选择几何并继续，筛选壳面。点原件侧面，按 Shift 加选镜像件侧面和原件顶面。按中键结束选面。
4. 选择翻转一个面，点镜像件侧面，确认只有这张面变色。点棕色保存。重开后双击 Pair，按中键，核对上次选侧。再次选棕色后构建装配。按 [MCP 手册 AN 节](../MCP跨AI会话使用手册.md)核对源模型。
5. Middle 引用源模型并上移 11 mm。Top 引用 Middle，上移 13 mm 并绕 Z 轴旋转 90°。保存后重开。在顶层创建 LocalPair，按相同顺序选择三张面，只翻转镜像圆柱的侧面，选棕色保存。
6. 再次重开，检查模型树中本地表面和只读表面的提示。双击 LocalPair，按中键后选紫色。保存重开并再进选侧预览，检查下表。点取消，构建装配并生成二维网格。

| 当前视口可见的面 | 初次选面 | 翻转镜像侧面后 | 顶层本地表面反选后 |
|---|---|---|---|
| 原件圆柱外壁 | 棕色 | 棕色 | 紫色 |
| 镜像件圆柱外壁 | 棕色 | 紫色 | 棕色 |
| 原件顶面 | 棕色 | 棕色 | 紫色 |

树中提示按源面方向统计。继承的 Pair 始终为正侧 2、反侧 1。LocalPair 反选后为正侧 1、反侧 2。翻转方向不应更改面成员。

## 独立复核

在离线包根目录运行以下命令。第一条只使用 Python 标准库。第二条还需要本地视频和 FFmpeg。

```sh
python3 -B tests/verify_mirror_sides.py
python3 -B tests/verify_mirror_sides.py --video
```

两组节点编号和面单元连接关系应完全相同。分别检查到轴线 (0, 0) 与 (0, 70) 的半径是否为 20 mm，高度是否在 24～72 mm 之间。其余节点只能在原件顶面圆盘内部，Z=72 mm。圆周节点归入侧面。网格用于核对成员，方向由模型回读和画面另查。

在源码根目录运行定向测试。

```sh
ctest --test-dir build -R '^gmp_project_store$' --output-on-failure
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=part_ui_e03_mirror_sides GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
```

本机通过 Qt 鼠标事件、菜单动作及控件设值驱动界面。检查几何引用、实际视口颜色、源模型和顶层 MCP 会话、导出网格。当前覆盖圆柱、平端面、单次镜像和两层刚体变换。自由曲面、非等比缩放、壳与实体共选、Windows 与 Abaqus 双端操作及求解器中的有向接触和压力仍待验证。未提交远端作业。

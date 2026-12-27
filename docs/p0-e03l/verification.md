# E03L　椭圆柱壳与实体顶面的组合选侧

[分步实录](index.html) · [测试回执](checks.txt) · [三维网格](mixed.msh) · [双端第 64 项](../E01-Windows与Abaqus双端验收.md) · [剩余清单](../CAE现有交互补齐清单.md)

对照 Abaqus/CAE 的[创建几何表面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-sethelpcreatesurf.htm)和[选择表面的一侧](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-picconcside.htm)。本例关注同一几何表面包含壳面与实体外表面时，用户能否辨别哪些面需要选侧。

## 按录像复测

1. 以原点为圆心绘制半径 20 mm 的圆，拉伸 48 mm。从实体生成壳。另建方块，截面从 (−15, −15) 到 (15, 15)，拉伸 48 mm。
2. 分别创建独立实例，种子设为 4 mm。把壳实例沿 X、Y、Z 分别缩放到 1.5、0.75、1.25 倍。方块沿 X 正向平移 70 mm。
3. 选择工具 → 表面 → 创建。输入 Mixed，选择几何并继续。点击椭圆柱侧壁，按住 Shift 加选方块顶面。中键结束选面，检查棕紫选侧按钮和方向固定的橙色顶面。返回上一步应保留两个面，再按中键，选两侧。
4. 保存重开。双击 Mixed，按中键，选紫色。再次保存重开，检查壳面上次保留的一侧显示为棕色。取消后构建装配，按 [MCP 手册 AO 节](../MCP跨AI会话使用手册.md)回读源模型。
5. 新建 Top 并引用源模型，沿 Z 正向平移 12 mm，绕 Z 轴转 90°。保存重开，构建装配并生成三维网格。检查继承的 Model-1-1.Mixed 组及顶层 MCP 会话。

## 核对依据

- 源模型中有两个实例各一张面。只有壳面记录方向，依次为 Both、Back，取消编辑后仍为 Back。顶层引用路径仍指向两个不同实例。
- 旋转后侧壁满足 (x/15)² + (y/30)² = 1，高度 12～72 mm。方块顶面在 z = 60 mm，x 为 −15～15 mm，y 为 55～85 mm。复查侧壁的 1400 个三角形和顶面的 64 个四边形，排除端盖、侧边和底面。网格本身只证明选区归属，方向另由模型记录核对。
- 工程定向测试拒绝遗漏选侧、给固定面或已移除的面附加方向，以及内部面选择双侧。

在仓库或解压后的验收包根目录执行以下命令。视频检查需要 FFmpeg。

```sh
python3 -B tests/verify_mixed_sides.py --video
```

在已构建的开发目录复跑定向测试。

```sh
ctest --test-dir build -R '^gmp_project_store$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=part_ui_e03_mixed_sides GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
```

橙色固定面提示和实例缩放是本机实现。双端复核时可直接创建同尺寸的椭圆柱壳，记录 Abaqus 版本、混合选择限制、两侧选项是否可用及实际颜色。双侧在 Abaqus 中有适用条件。本轮未验证 Windows 与 Abaqus 实机表现、任意自由曲面或有向压力及接触求解，也未提交计算作业。

# E03F · 镜像装配几何集的坐标与网格复核

[分段实录](index.html) · [定向测试及 MCP 回执](checks.txt) · [双端对照](../E01-Windows与Abaqus双端验收.md) · [剩余工作](../CAE现有交互补齐清单.md)

对照 Abaqus/CAE 的[实例定位与顶点查询](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-asmconceptassembly.htm)、[部件集与装配集](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-setconcdifference.htm)和[几何集](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-setconcset.htm)。本端提供点和法向镜像、列表坐标切换和物理组名称。双端验收时请分别记录入口和提示，并用顶点查询核对全局位置。

1. 草图矩形对角点为 (0, −15)、(40, 15)，拉伸 48 mm。创建独立实例，网格尺寸 6 mm。
2. 选择原实例，中键完成。选择通过 (−40, 0, 0)、法向 (1, 1, 0) 的镜面，保留原实例。副本位置按 (x, y, z) → (−40−y, −40−x, z) 核算。
3. 装配 → 创建集。点选副本，中键完成，输入 MirrorRim。选择局部区域，范围选几何。筛选面，点顶面。切换边、顶点，分别按 Shift 加选顶面长边及端点。每次切换装配坐标和实例局部坐标，已选数量应保持不变。切回全部应有三项，中键完成。
4. 构建装配。再次镜像副本，选择 XY 平面，偏移 30 mm，取消保留原实例。原顶面变为底面，Z 值等于 60−48。撤销后回到 48，重做后应为 12。实例总数始终为二。
5. 保存重开，构建并生成三维网格。逐组核对下表，面和边显示质心，顶点显示位置，单位为 mm。节点数随网格而变，所有成员都应在副本上。

| 物理组 | 局部坐标 | 第一次镜像后 | 第二次镜像后 | 本机节点数 |
|---|---|---|---|---|
| MirrorRim_faces | (20, 0, 48) | (−40, −60, 48) | (−40, −60, 12) | 59 |
| MirrorRim_edges | (20, −15, 48) | (−25, −60, 48) | (−25, −60, 12) | 8 |
| MirrorRim_vertices | (0, −15, 48) | (−25, −40, 48) | (−25, −40, 12) | 1 |

## 定向复验

设置 `GMP_TOUR_STEP_FILTER=part_ui_e03_mirrored_set` 运行仓库定向巡览。Qt 驱动点击和控件赋值，测试程序在每次构建后核对实例标识、局部引用和 Gmsh 几何位置，末次逐节点检查并通过独立 MCP 进程只读复核。未提交求解。嵌套装配、源拓扑多次编辑、重合边界消歧及 Windows 和 Abaqus 双端实测仍待完成。

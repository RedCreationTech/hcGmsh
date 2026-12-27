# E03E · 在一个装配集合中混选体、面、边和顶点

[分段实录](index.html) · [定向测试与 MCP 记录](checks.txt) · [MCP 跨会话操作](../MCP跨AI会话使用手册.md) · [剩余清单](../CAE现有交互补齐清单.md)

## 跟片复核

按 Abaqus 的[几何集](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-setconcset.htm)和[选择过滤器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picconcfilterstype.htm)检查跨类型选择和按适用类型使用集合。下面的范围选项、物理组名和 MCP 字段是本端实现。两端的入口、提示与按键请按[双端手册](../E01-Windows与Abaqus双端验收.md)分别记录。

1. 沿用 [E03D 工字梁](../p0-e03d/verification.md)的独立实例。梁长 200 mm，腹板厚 10 mm，上翼缘为独立壳。实录从创建 WebDetail 开始。
2. 在装配模块创建集。点选实例，中键完成，输入 WebDetail。勾选“选择局部区域”，范围选“几何 · 体、面、边、顶点”。筛选“体”，点选腹板。
3. 切换到“面”，按 Shift 点腹板右侧外表面。再切换到“边”，按 Shift 点梁末端该面上的竖边。切换到“顶点”，按 Shift 点竖边上端。
4. 切回“边”，按 Ctrl 点同一条边，选中数应从 4 变为 3。按 Shift 加回，切回“全部”，四项应同时选中。按中键完成。
5. 构建装配，保存并重开，再次构建。模型树中只有一个 WebDetail。下表四个物理组各含一个几何成员。几何位置单位为 mm，前三项为质心，最后一项为顶点坐标。
6. 生成三维网格。逐节点核对面上 x = 5，边上还需 z = 200，顶点另需 y = 40。节点数会随网格密度改变。属性 → 截面指派 → 集合，体列表可选 WebDetail，壳列表只能选有独立壳面的集，如 Hybrid 和 SkinOnly。
7. 后半段为同一巡览中的跨实例与截面回归。核查 WebDetail 时使用“生成三维网格”处的 MCP 记录。后面切换工程后的对象数量属于另一个模型。

| 物理组 | 几何位置 | 本机节点数 |
|---|---|---|
| WebDetail_cells | (0, 0, 100) | 2117 |
| WebDetail_faces | (5, 0, 100) | 806 |
| WebDetail_edges | (5, 0, 200) | 17 |
| WebDetail_vertices | (5, 40, 200) | 1 |

## 自动复验与边界

运行 `ctest --test-dir build -R '^gmp_project_store$' --output-on-failure` 检查仅含边与顶点的混合集只生成两个物理组。用仓库定向巡览命令设置 `GMP_TOUR_STEP_FILTER=part_ui_r07_regions`，检查视口拾取、减选、重开、网格和独立 MCP 进程。录像由 Qt 事件和控件设值驱动，物理组、坐标及节点由测试程序读取。

边界引用按实例局部位置、几何量和包围盒记录。重新构建时发现缺失或歧义应停止并提示重选。本片只覆盖原位独立实例。镜像、嵌套、源拓扑反复修改后的迁移和求解仍待核验。

# E03H · 在上层装配中复用源模型的集合

[分段实录](index.html) · [定向测试与 MCP 回执](checks.txt) · [双端验收](../E01-Windows与Abaqus双端验收.md) · [剩余清单](../CAE现有交互补齐清单.md)

对照 Abaqus/CAE 的[模型实例及树层级](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-asmconceptsmodelinstancesinp.htm)与[装配集](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-setconcdifference.htm)。本端将源模型中的装配几何集显示为只读条目。构建时按实例路径生成物理组，源对象只在所属模型中维护。双击跳转、物理组命名和提示文字的两端差异请单独记录。

## 跟片检查

1. 按 [E03F](../p0-e03f/verification.md) 的前三步建立斜面镜像副本及 MirrorRim。选择副本顶面、长边和顶点后中键完成。本片不执行第二次镜像。
2. 新建 Middle，从模型创建实例，引用源模型并上移 11 mm。在 Middle 选择整个模型实例建立 Both，包含原件和镜像件。
3. 新建 Top，引用 Middle，绕 Z 旋转 90°，上移 13 mm。模型树中展开装配和 Middle-1。在其“集”下查看 Both，再展开下一级 Model-1-1 的“集”查看 MirrorRim。展开集合查看体、面、边和顶点。单击“面”在装配视口下方的提示栏查看物理组全名，也可以悬停查看或用完整组名搜索。Top 自己的选择集列表应为空。
4. 构建并保存重开。Both 包含两个体，MirrorRim 仍只含镜像件的三个成员。注意面、边和顶点分别对应一个物理组。
5. 在模型树搜索 MirrorRim，双击集合名，核对上下文回到源模型。清除搜索，将镜像件沿 Z 上移 10 mm。保持原集合成员和引用不变。
6. 切回 Top，重开并生成三维网格。逐组查询位置，坐标单位为 mm。顶层和源模型各运行独立 MCP 只读自测。

| 本例物理组 | 变换前质心或顶点 | 移动副本后 | 本机节点数 |
|---|---|---|---|
| Middle-1.Model-1-1.MirrorRim_faces | (60, −40, 72) | (60, −40, 82) | 59 |
| Middle-1.Model-1-1.MirrorRim_edges | (60, −25, 72) | (60, −25, 82) | 8 |
| Middle-1.Model-1-1.MirrorRim_vertices | (40, −25, 72) | (40, −25, 82) | 1 |

## 复验范围

定向巡览过滤词为 `part_ui_e03_inherited_sets`。Qt 驱动控件设值、点击和双击，测试程序对照模型树、不同模型下的对象、实体成员、物理组位置和节点。运行 `ctest --test-dir build -R '^gmp_project_store$' --output-on-failure`，另验同一模型的左右两份引用、切分体路径、嵌套边引用，以及源部件被同名新对象替换时拒绝绑定。

本片覆盖装配几何集 InstanceSet。独立定义的接触表面、孤立网格集、历史载荷与结果不会由本次改动自动复制。多次修改源拓扑、实际载荷求解及 Windows 和 Abaqus 同版本实测待验。

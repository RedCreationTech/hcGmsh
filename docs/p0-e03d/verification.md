# E03D · 混合几何集与嵌套装配选体

[分段实录](index.html) · [定向测试与 MCP 记录](checks.txt) · [MCP 会话操作](../MCP跨AI会话使用手册.md) · [剩余清单](../CAE现有交互补齐清单.md)

## 工字梁的体和独立壳面

1. 在部件模块将长 200 mm 的工字梁切分成三域，把上翼缘转成壳。保留腹板和下翼缘两个体。切换到属性模块，检查面筛选列出独立壳面。此时模型中只有实体截面，在壳面上不能直接选用。
2. 进入装配，创建独立实例。创建集，点选实例并中键完成。输入 SkinOnly，勾选“选择局部区域”，筛选“面”。在视口点选上翼缘，确认列表高亮，再按中键。该集只应引用一个独立壳面。实体的外表面不属于此筛选范围。
3. 再建 Hybrid，仍点选同一壳面。把筛选器改为“体”，按 Shift 点选腹板。返回“全部”，应看到两个选中项。切换到体筛选，按 Ctrl 点腹板减选，检查原来的壳面仍被选中。再加回腹板，中键完成。
4. 构建、保存、重开并再次构建。模型树中只有一项 Hybrid。核对以下物理组。面实体的上级体列表应为空，腹板质心的 Y 坐标应为 0。实际节点数随网格参数变化，验收时先检查成员和坐标。
5. 重复使用 Hybrid_faces 名称创建集，应提示重名。取消后确认原集仍在。回到属性模块，指派截面时在“选择区域”中选 Hybrid。体筛选只能取腹板，面筛选只能取上翼缘的独立壳面。SkinOnly 不得出现在体列表中。

| 几何集 | 构建后的物理组 | 核对内容 |
|---|---|---|
| SkinOnly | SkinOnly | 一个独立壳面 |
| Hybrid | Hybrid_faces | 与 SkinOnly 相同的面，节点 Y ≥ 40 mm |
| Hybrid | Hybrid_cells | 一个腹板体，节点 Y 在 −40～40 mm 内 |

## 在三级装配中选取一个子体

1. 按 [E03C](../p0-e03c/verification.md) 连续切分。首件有三个体，第二件有两个体。保留源部件。
2. 新建 Middle，在“创建实例”中从模型选择原装配，整体上移 11 mm。再建 Top，引用 Middle，绕 Z 轴旋转 90°，上移 13 mm。两次切分均在独立实例上完成。
3. 在 Top 创建 NestedTip。选模型实例后中键完成，开启局部区域选择。在五个体中只点首件最上层，确认其余体未选中。切换到源区域会清空选择，需重新选择。
4. 保存重开并构建。仍有五个体，NestedTip 只含一个体。以局部质心 (20, 0, 42) mm 为起点，顶层质心应为 (0, 20, 66) mm，体积为 14400 mm³。对照 MCP 读出的顶层实例、叶实例、源部件和切分引用，确认没有因编号变化而串到另一个实例。

## 证据和限制

参照 [Abaqus 几何集](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-setconcset.htm)、[按对象类型筛选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picconcfilterstype.htm)、[装配切分](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-asmconcpartition.htm)。本端仍先选实例，再选局部区域。维度筛选会保留已选区域，切换源区域和切分后区域会重置选择。多维几何集按维度写入 Gmsh。实体边界面、自由边和顶点的任意混选仍待补齐。

复测分别使用真实点击巡览 part_ui_r07_regions 和 part_ui_r18_assembly。视频包含界面操作和 Qt 驱动的输入，网格节点、几何量与对象标识由测试程序回读。独立 stdio MCP 校验握手、工具清单、会话和对象数。隔离环境测试预检、幂等写入、过期版本与清理。工程数据检查使用 `ctest --test-dir build -R '^gmp_project_store$' --output-on-failure`。没有向求解队列新增作业。

本轮未验客户旧库、改动源形状后的任意选区迁移、混维接触与跨实例载荷、材料轴传递、实际求解和双端实机一致性。不同几何体体积及质心重合时仍可能需要重新选区。

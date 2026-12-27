# E03I · 在装配中创建和继承实体接触表面

[分段视频](index.html) · [定向测试与 MCP 回执](checks.txt) · [双端验收](../E01-Windows与Abaqus双端验收.md) · [剩余清单](../CAE现有交互补齐清单.md)

对照 Abaqus/CAE 的[创建表面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-sethelpcreatesurf.htm)、[选择侧面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-picconcside.htm)和[模型实例](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-asmconceptsmodelinstancesinp.htm)。本例只选择有唯一所属实体的外表面。实例筛选列表和物理组路径为本端辅助定位方式。

## 跟片复测

1. 按 [E03G](../p0-e03g/verification.md) 第一步创建长方体和镜像副本，保留原件。两件在 X=40 mm 贴合。
2. 在装配模块选择“工具 → 表面 → 创建…”，输入 Trial，选几何并继续。空选时中键应提示至少选一个面。点原件顶面，按 Shift 加选副本顶面，按 Ctrl 减选原件顶面。按 Esc 后模型树不保留 Trial。
3. 创建 MainFace，按原件筛选，单击质心为 (40, 0, 24) 的面，中键完成。再用同名创建应被拒绝。改用 OtherFace，按镜像件筛选并选择同一位置的另一面。
4. 双击本地 MainFace，试选顶面后取消，检查原成员不变。再次打开并保存顶面，再改回贴合面，两次保存均应保留原表面 ID。
5. 在 Middle 中引用源模型，上移 11 mm。在 Top 中引用 Middle，绕 Z 旋转 90°，上移 13 mm。保存重开，在装配树中展开两层实例的“表面”，检查两条只读记录。
6. 构建装配，用 6 mm 网格尺寸生成三维网格。贴合面的质心均为 (0, 40, 48)，两个实体的质心 Y 坐标分别为 20 和 60。检查两个面组均有节点，Y 坐标均为 40，且两组节点编号没有交集。
7. 在相互作用模块创建表面与表面接触 Joint。主面选 MainFace，尝试把相同面指定为从面，应无法继续。改选 OtherFace，交换主从面，再交换一次恢复，保存并重开。

| 核对项 | 主面 | 从面 |
|---|---|---|
| 源模型中的所属实例 | 原件 | 镜像件 |
| 顶层物理组 | Middle-1.Model-1-1.MainFace | Middle-1.Model-1-1.OtherFace |
| 生成输入中的字段 | primary | secondary |

## 验证范围

定向巡览过滤词为 `part_ui_e03_contact_surfaces`。巡览通过 Qt 触发菜单动作、设值、点击和中键完成选择，调用网格面板生成网格。独立 MCP 进程分别核对源模型和顶层模型。另运行 `ctest --test-dir build -R '^gmp_project_store$' --output-on-failure` 检查同一模型的两份引用不会串用路径。

验证截止到生成接触输入。未提交求解作业，未核验接触场及反力。壳面和内部面选侧、网格表面、孤立网格集及 Windows 与 Abaqus 实机对照仍待验。

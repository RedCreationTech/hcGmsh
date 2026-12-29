# E05AT · 批量编辑单元格与转换接触类型

[逐步实录](index.html) · [连续底座网格](bar.msh) · [求解输入](model.i) · [十帧场值](field.e) · [支座反力](history.csv) · [求解摘要](solver.txt) · [验证记录](checks.txt)

对照 Abaqus/CAE 的[多单元格编辑和全选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-itndetectionmisc.htm)及[修改接触对定义](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-itndetectionmodifications.htm)。先在同一列选中多个单元格，再用右键“编辑单元格”或表格上方的铅笔按钮。弹窗“确定”只更新选中单元格的草稿。查找接触对窗口中的“确定”才提交整个批次。

## 准备

沿用 [E05AS](../p0-e05as/verification.md) 的 Initial 步、两对局部摩擦接触 DraftA、DraftB，以及抑制的绑定 DraftTie。DraftA 与 DraftB 分别连接 Base 和 SecondaryA、SecondaryB，均使用系数 0.21、刚度 4×10⁸ 的罚函数。DraftTie 从 FixedA 指向 FixedB，位置容差 0.0007。记录三个对象的标识。准备 Steel 压力表，压力 0、1000、2000 分别对应摩擦系数 0.1、0.18、0.3。

## 对照录像复测

| 实录 | 操作 | 预期 |
|---|---|---|
| [01～02](index.html#E05AT-01) | 显示已有相互作用和绑定。单击第一个类型单元格的文字，再按 Shift 单击第二个。右键编辑单元格，改为绑定后取消。 | 选中两个单元格，两条仍是接触，外层确定不可用。 |
| [03～04](index.html#E05AT-03) | 用表格上方铅笔按钮改成绑定。再右键全选。 | 两条改成绑定，接触属性列留空。选择跨列后禁用统一改值。 |
| [05～06](index.html#E05AT-05) | 三条绑定的离散化统一改为面到面。选中三个调整单元格，在名称筛选框输入 `*Tie` 并回车，只把可见行改为否。清空筛选再按回车。 | 只有 DraftTie 关闭调整。先前已改的离散化全部保留。 |
| [07～08](index.html#E05AT-07) | 把第二个名称改成 DraftTie 并提交，再改回 DraftB 提交。 | 第一次指出重名，工程版本不变。修正后一次提交，三条均位于约束分支，原罚刚度与摩擦参数已移除。 |
| [09～11](index.html#E05AT-09) | 重开，按 Ctrl 多选 DraftA、DraftB 类型并转回接触。右键统一选择 Steel，改名为 PairA、PairB 后确认。 | 工程版本再增加一次。两个接触引用同一个 Steel，三个对象的标识不变。原抑制绑定的容差不变。 |
| [12～15](index.html#E05AT-12) | 保存、重开、检查摘要及输入并提交。 | 两对共用 Base，各有独立从面。求解使用压力表，接触中没有绑定调整参数和旧罚刚度。 |
| [16～24](index.html#E05AT-16) | 检查预压、正向滑移、反向滑移和卸载。 | 第 4 秒两端达到摩擦极限。B 在第 6 秒、A 在第 7 秒反向达到极限。第 9 秒卸载。 |
| [25](index.html#E05AT-25) | 用 MCP 读取相互作用、绑定和属性。 | 对照转换前标识，检查 Steel 的引用、绑定的离散化、调整和容差。 |

## 独立复算

在仓库根目录使用带 numpy、netCDF4 的 Python，先对照 E05AQ 分离支座，再对照 E05AS 直接编辑的同一模型。逐帧比较全部节点场和支座反力。位移绝对误差上限为 1×10⁻⁹，其他场与反力为 2×10⁻⁶。

```bash
PYTHONPATH=tests python3 -c "from pathlib import Path; from verify_continuous_main import check, compare_conversion; check(Path('docs/p0-e05at'), Path('docs/p0-e05aq'), 'E05AT'); compare_conversion(Path('docs/p0-e05at'), Path('docs/p0-e05as'))"
```

## 本机复测结果

macOS 定向巡览完成 25 步。模型事务测试验证目标名称冲突后整批回滚、双向转换和跨步保护。工程重开后，MCP 读取 28 个对象，版本 25，两对接触和一条绑定的 ID 均与首次转换前一致。

138 节点完成十帧计算，两个支座与加载端的合力最大不平衡为 5.46×10⁻¹²。与 E05AS 逐帧比较，13 个节点场及 6 条支座反力时程的最大绝对差为 0。

## 验收边界

类型转换保留对象标识、主从面和抑制状态。新类型使用对应的专用参数，确认转换后旧类型的局部参数会清除。只对已解析的初始步命名网格面开放转换，节点区域、未知面、后续步创建或已有跨步修改的对象保留原类型。宏录制会提示跳过类型转换。筛选会移除隐藏行的选择，但保留其先前已有的草稿。

实算使用转换回接触后的模型，第三条绑定保持抑制。混合求解、曲面与高阶面、跨步类型转换、Windows 和 Abaqus 实机仍待核验。请按 [E01 第 236 项](../E01-Windows与Abaqus双端验收.md) 分别记录两端结果。

# E05AY · 设置接触创建步并合并跨步记录

[逐步实录](index.html) · [含后续修改的工程](History.gmp.yaml) · [恢复传递后的工程](Balance.gmp.yaml) · [网格](bar.msh) · [求解输入](model.i) · [十帧场值](field.e) · [支座反力](history.csv) · [求解摘要](solver.txt) · [自测记录](checks.txt)

对照 Abaqus/CAE [修改接触对定义](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itndetectionmodifications.htm)、[检查与合并候选](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itndetectionsurfaces.htm) 和 [相互作用管理器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-itnmanagemanager.htm)。

## 两个样例分别验证什么

完整复制本目录，保留隐藏目录 .work。操作副本。两个工程使用同一网格和相同的三个瞬态步。Push 持续 4 秒，Reverse 持续 4 秒，Release 持续 1 秒。每步增量为 1 秒。

| 样例 | Initial | Push | Reverse | Release | 用途 |
|---|---|---|---|---|---|
| History.gmp.yaml | 未创建 | 已创建，Steel | 已修改，Glide | 已停用 | 第 11～13 步，核对保存重开和逐步预览。此组合不能连续提交。 |
| Balance.gmp.yaml | 未创建 | 已创建，Steel | 已传递 | 已传递 | 第 15～28 步，三个步使用同一接触定义，连续实算。 |

## 操作和预期

1. 第 1～3 步。在 History.gmp.yaml 的副本中先删除已有 PairA，保留属性和分析步。选择“相互作用 → 查找接触对”，填分离容差 0.0032，默认属性选 Steel，开始查找。通过“编辑可见列”显示“创建步”。左、右候选分别命名 PairA 和 PairB。把第二行改为 Reverse，尝试合并时应提示创建步不同。按 Shift 多选创建步列两格，右键选择“编辑单元格”，统一设为 Push。确认创建两条记录。
2. 第 4～7 步。在管理器中逐个编辑两行的 Reverse 格，选 Glide，确定。只在 Release 停用 PairB。再次查找，显示已有记录及创建步列。把 PairA 创建步后移至 Reverse，提交应被拦截。改回 Push，多选后合并，应提示 Release 状态不同。取消窗口，工程保持原状。
3. 第 8～10 步。把 PairA 也在 Release 停用。重新打开检测窗口，显示已有记录。合并两行后取消，核对两行均保留。再用右键菜单合并并确认，保留最上方 PairA 的标识，主面 Base，从面 SecondaryA SecondaryB。
4. 第 11～13 步。保存重开，编辑 Reverse，应同时看到 Glide 和两个从面。进入“分析步 → 逐步输入预览 → 相互作用”。Push、Reverse 均使用合并从面，Release 没有活动接触。勾选连续预览，应提示有效定义不同。
5. 第 14～17 步。在相互作用管理器中选 Reverse，点“恢复传递”。选 Release，点“激活”。重开核对三个步都使用 Steel。创建完整分析作业，核对一个合并接触，提交。
6. 第 18～27 步。观察从初始状态到卸载的十帧。第 4 秒达到摩擦极限，右、左两侧分别在第 6、7 秒达到反向极限。第 9 秒完全卸载。
7. 第 28 步。MCP 只读核对创建步标识、PairA 标识、两个从面成员、属性引用和作业。

## 复算与限制

138 节点实际计算中，九个增量均收敛。相对于 E05AS 的直接建模基准，十帧共对照 10 个节点场和 6 个支座反力分量。位移最大差异 1.92e-13，反力最大差异 4.57e-8，所有对照量的最大差异 1.55e-7。支座与顶部反力之和的最大绝对值为 2.63e-10。

在仓库根目录使用安装了 NumPy 和 netCDF4 的 Python。按节点位置合并 E05AS 的两组乘子再对比，位移绝对容差 1e-9，其他量为 2e-6。

```bash
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
PYTHONPATH=tests python3 -c "from pathlib import Path; from verify_continuous_main import check, compare_conversion; d=Path('docs/p0-e05ay'); check(d,Path('docs/p0-e05aq'),'E05AY',merged=True); compare_conversion(d,Path('docs/p0-e05as'),'E05AY',merged=True)"
```

为保护工程历史，本实现要求合并前创建步、后续属性修改和启停记录相容。后续真正换面的记录需要先恢复传递。这里的连续求解验证只覆盖恢复后有效定义相同的三步。含属性切换与停用的版本仅验证管理器、保存与预览。动态接触切换实算、跨步类型转换、复杂曲面及 Windows 和 Abaqus 双端差异仍待复核。

# E05AZ · 跨步切换接触摩擦并核对连续传力

[逐步实录](index.html) · [含后续修改的工程](History.gmp.yaml) · [切换属性的实算工程](Balance.gmp.yaml) · [网格](bar.msh) · [求解输入](model.i) · [十帧场值](field.e) · [支座反力](history.csv) · [求解摘要](solver.txt) · [自测记录](checks.txt)

对照 Abaqus/CAE [分析过程中修改摩擦属性](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEITNRefMap/simaitn-c-friction.htm)、[修改接触对定义](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itndetectionmodifications.htm)、[检查与合并候选](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itndetectionsurfaces.htm) 和 [相互作用管理器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-itnmanagemanager.htm)。

## 两个样例分别验证什么

完整复制本目录，保留隐藏目录 .work。操作副本。两个工程使用同一网格和相同的三个瞬态步。Push 持续 4 秒，Reverse 持续 4 秒，Release 持续 1 秒。每步增量为 1 秒。

| 样例 | Initial | Push | Reverse | Release | 用途 |
|---|---|---|---|---|---|
| History.gmp.yaml | 未创建 | 已创建，Steel | 已修改，Glide | 已停用 | 第 11～13 步，核对保存重开和逐步预览。此组合不能连续提交。 |
| Balance.gmp.yaml | 未创建 | 已创建，Steel | 已修改，Glide | 已传递 | 第 14～32 步，保留属性切换并连续实算。 |

## 操作和预期

1. 第 1～3 步。在 History.gmp.yaml 的副本中先删除已有 PairA，保留属性和分析步。选择“相互作用 → 查找接触对”，填分离容差 0.0032，默认属性选 Steel，开始查找。通过“编辑可见列”显示“创建步”。左、右候选分别命名 PairA 和 PairB。把第二行改为 Reverse，尝试合并时应提示创建步不同。按 Shift 多选创建步列两格，右键选择“编辑单元格”，统一设为 Push。确认创建两条记录。
2. 第 4～7 步。在管理器中逐个编辑两行的 Reverse 格，选 Glide，确定。只在 Release 停用 PairB。再次查找，显示已有记录及创建步列。把 PairA 创建步后移至 Reverse，提交应被拦截。改回 Push，多选后合并，应提示 Release 状态不同。取消窗口，工程保持原状。
3. 第 8～10 步。把 PairA 也在 Release 停用。重新打开检测窗口，显示已有记录。合并两行后取消，核对两行均保留。再用右键菜单合并并确认，保留最上方 PairA 的标识，主面 Base，从面 SecondaryA SecondaryB。
4. 第 11～13 步。保存重开，编辑 Reverse，应同时看到 Glide 和两个从面。进入“分析步 → 逐步输入预览 → 相互作用”。Push、Reverse 均使用合并从面，Release 没有活动接触。勾选连续预览，应提示有效定义不同。
5. 第 14～16 步。打开相互作用管理器，只激活 Release，保留 Reverse 的修改。回到分析步管理器，保持“连续求解”并勾选“按步切换载荷、边界条件与接触摩擦”。在连续预览的输出请求页核对同步时刻 4，在相互作用页核对摩擦函数。第 4 秒收敛后，下一增量改用 Glide。
6. 第 17～20 步。保存并重开，检查合并从面。创建完整分析作业，摘要应同时显示 Steel 和 Reverse 步的 Glide。提交后核对九个增量和十帧结果。
7. 第 21～31 步。检查预压、水平位移、反向滑移和卸载。逐帧读支座反力，按下表比对。
8. 第 32 步。使用 MCP 的 cae_session_get 和 cae_model_read 回读工程和作业。按稳定标识关联 Steps、Interactions 与 InteractionProperties。确认 PairA 创建于 Push，Reverse 引用 Glide，Release 继承该修改。

## 如何复核数值

| 时间（秒） | 检查项 |
|---|---|
| 0～4 | 对照 E05AY 的全程 Steel 解。10 个节点场和 6 个支座反力分量应保持一致。第 4 秒两处切向乘子模长与法向压力之比均应符合压力表。 |
| 5 | 左侧四点达到新极限 0.08。左支座水平反力从基准的 -406.720161 变为 -186.815157。 |
| 6 | 右侧四点达到 0.08，右支座水平反力为 106.669469。 |
| 7～8 | 八个点都反向滑移，摩擦比值为 0.08。 |
| 9 | 接触乘子与支座反力归零。 |

在仓库根目录使用安装了 NumPy 和 netCDF4 的 Python。场值比较采用绝对容差，位移为 1e-9，其他场与支座反力为 2e-6，摩擦比值为 2e-7。

```bash
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
PYTHONPATH=tests python3 -B -c "from verify_continuous_main import Path, check_switch; check_switch(Path('docs/p0-e05az'), Path('docs/p0-e05ay'))"
```

## 适用范围

本例在同一组主从面上连续使用三维拉格朗日库仑接触，选择新步开始时立即切换。求解器摩擦函数用 x 接收接触压力，另用上一收敛时刻判断换步，避免在第 4 秒提前切换。该模式需要启用输出，且不能另设同步时刻。取消分步修改后重新生成输入，时间记录和同步指令应消失。

本轮不覆盖摩擦斜坡、任意幅值、换面、跨步停用后再接触和接触类型转换。Windows 与 Abaqus 的界面及数值对照见 E01 第 242 项，待双端实测。

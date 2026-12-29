# E05AR · 查找接触对与连续底座传力

[27 步实录](index.html) · [网格](bar.msh) · [求解输入](model.i) · [场数据](field.e) · [六路反力](history.csv) · [求解摘要](solver.txt) · [测试记录](checks.txt)

参考 Abaqus/CAE 的[查找接触对](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-itnhelpdetectionsearch.htm)和[接触检测对话框](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-itnautodetectiondialog.htm)。先查找候选，再逐行复核、选择参数和确认。实录从已准备好的网格、Steel 压力表和载荷开始。Steel 沿用 [E05AP 的设置](../p0-e05ap/verification.md)。

## 操作和验收

| 录像 | 操作 | 观察点 |
|---|---|---|
| [01～03](index.html#E05AR-01) | 约束 → 查找接触对，范围选 Base，分离容差填 0.002。查找后取消。 | 只列出 SecondaryA，初始类型为绑定。取消不创建对象。 |
| [04～06](index.html#E05AR-04) | 相互作用 → 查找接触对，试填负数，再改为 0.002。 | 负数被拒绝，修正后列出间隙 0.001 的接触。 |
| [07～08](index.html#E05AR-07) | 改为 0.0032，默认属性选 Steel，重新查找，点第二行。 | 旧结果清空。按间隙 0.001、0.003 排列。红色为主面，品红色为所选从面。 |
| [09～11](index.html#E05AR-09) | 交换第二行，点确定，恢复后试同名，再改成 PairA、PairB。 | 两次冲突均保留候选，工程中没有新增对象。修正后一次创建两对。 |
| [12～14](index.html#E05AR-12) | 再次查找，勾选显示已有相互作用和绑定后重查。取消后保存重开。 | 默认不重复创建。已有两行只读，两对仍引用同一 Steel。 |
| [15～17](index.html#E05AR-15) | 检查 Base、两个从面和分析作业，提交。 | 生成一个主面块、两套乘子和一套完整 SMP 与 MUMPS 配置。 |
| [18～26](index.html#E05AR-18) | 查看预压、正向加载、换向和卸载，比较两条反力曲线。 | A、B 在第 4 秒均达到正向摩擦极限。B 第 6 秒、A 第 7 秒反向达到极限。第 9 秒压力归零。 |
| [27](index.html#E05AR-27) | 独立 MCP 进程读取工程、对象和作业。 | 仅有两对接触，主面都是 Base，从面分别是 SecondaryA 和 SecondaryB，属性 ID 与压力表一致。 |

## 对比实算

在 [E05AQ](../p0-e05aq/verification.md) 两底座之间增加一个共节点六面体，并将其顶面并入 Base。保持两端支座、间隙、材料和位移历史不变。直接使用原 LU 配置时，首增量出现 FACTOR_NUMERIC_ZEROPIVOT。共用主面的拉格朗日接触改用 MUMPS，显式冲突的预处理设置会阻止生成。修改仅作用于派生输入。

用安装了 numpy 和 netCDF4 的 Python 在仓库根目录执行 `python3 tests/verify_continuous_main.py`。脚本读取本批与 E05AQ 的场数据和支座反力。连续底座会在两端之间传力，需要把两端支座和两块顶面的力合计后检查平衡。

- 第一秒 A、B 竖向支反力分别为 1775.483404、723.643367。两端单独合计支座和顶面竖向力为 −51.916877、+51.916877。
- 第四秒 A 有两个节点压力超过表格上限 2000，摩擦比保持在端点系数 0.3。第七秒 A 四个节点都达到反向极限，独立底座此时仍低于极限。
- 检查十帧三向整体平衡、节点摩擦限值、位移历史和卸载。支反力绝对容差 2×10⁻⁶，摩擦比绝对容差 2×10⁻⁷。

## 仍需复核

本次使用 macOS 和 138 节点直算。检索面向已命名、法向相对、投影有正面积重叠的平行线性三角形及四边形表面，按每组最小间隙报告，优先把总面积较大的一侧作为主面。请在视口复核方向和遮挡。曲面、高阶面、几何自动分面、穿透检测、编辑已有记录、绑定批量实算、跨步切换和 LIMS 队列未验。Windows 与 Abaqus 实机按 [E01 第 234 项](../E01-Windows与Abaqus双端验收.md) 记录差异。

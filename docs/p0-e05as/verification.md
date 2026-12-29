# E05AS · 编辑已有接触和绑定

[逐项实录](index.html) · [连续底座网格](bar.msh) · [输入文件](model.i) · [十帧场值](field.e) · [支座反力](history.csv) · [求解摘要](solver.txt) · [验证记录](checks.txt)

按 Abaqus/CAE 手册的[候选表显示设置](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-itndetectiontable.htm)和[接触对参数修改](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-itndetectionmodifications.htm)复测。已有记录可直接调入候选表。名称筛选只改变显示范围，按确定时仍提交被筛掉的修改。

## 复测准备

使用 [E05AR](../p0-e05ar/verification.md) 的连续底座、位移历史和 Steel 压力表。Initial 步的 DraftA 和 DraftB 分别使用 Base → SecondaryA 和 Base → SecondaryB。初始为本地罚函数摩擦，系数 0.21，罚刚度 4×10⁸，切向容差 0.005。另建一条 FixedA → FixedB 的绑定 DraftTie，采用默认离散化，初始调整打开，位置容差 0.0007，保持抑制。记录三个对象的 ID 和工程版本。

| 实录 | 操作 | 观察点 |
|---|---|---|
| [01～03](index.html#E05AS-01) | 查找接触对 → 显示已有相互作用和绑定。把第一行改为小滑移和 Steel，取消后重开。 | 无需重新搜索。两行接触、一行绑定。原本地摩擦和有限滑移保留，版本不变。 |
| [04～05](index.html#E05AS-04) | 打开编辑可见列，勾选主面和从面，应用，再取消勾选名称，点击取消。 | 已应用的设置保留。名称列仍可见。也可在表格上点右键进入。 |
| [06～08](index.html#E05AS-06) | 交换第二对主从面并确认。恢复后两行改用 Steel，改名为 PairA、PairB，取消再勾选显示已有记录。 | 冲突时不提交。隐藏已有记录期间不提交其修改，再显示时恢复草稿。 |
| [09～10](index.html#E05AS-09) | 在名称筛选中输入 `*Tie` 并回车。绑定离散化改为面到面，调整改为否。 | 只显示绑定，接触属性及滑移单元格留空。 |
| [11～12](index.html#E05AS-11) | 清空筛选并回车，单击名称表头排序。输入 PairB 回车后点击确定。 | 排序后属性仍跟随对应对象。即使只显示 PairB，三条记录也一起更新，工程版本只加一。 |
| [13～16](index.html#E05AS-13) | 保存重开，检查主从面、属性与作业摘要，提交。 | 两对引用同一 Steel。输入使用压力表，不带原常数摩擦和罚刚度。绑定仍抑制。 |
| [17～25](index.html#E05AS-17) | 对照十帧位移和反力，检查正向加载、卸载和反向加载。 | 第 4 秒两对达到摩擦极限，B 第 6 秒、A 第 7 秒反向达到极限，第 9 秒完全卸载。 |
| [26](index.html#E05AS-26) | 独立 MCP 读取已保存的接触和绑定。 | 三个 ID 不变，主从面和 Steel 引用匹配，绑定的调整关闭，位置容差为 0.0007。 |

## 独立检查

在仓库根目录使用带 numpy、netCDF4 的 Python 执行以下命令。复算使用本批输出和 E05AQ 分离底座的基线。

```sh
PYTHONPATH=tests python3 -c "from pathlib import Path; from verify_continuous_main import check; check(Path('docs/p0-e05as'), Path('docs/p0-e05aq'), 'E05AS')"
```

本机 macOS 使用 138 节点直算。绑定处于抑制状态，本例验证绑定定义和保存，未验证绑定与接触混合求解。已有对象保留类型，暂不支持在候选表中跨类别转换。接触的离散化由求解映射决定，绑定可选默认、节点到面或面到面。小滑移仅保存定义。高级曲面搜索、多行统一改值、跨步覆盖、Windows 和 Abaqus 实机仍待复核。请按 [E01 第 235 项](../E01-Windows与Abaqus双端验收.md) 记录双端结果。

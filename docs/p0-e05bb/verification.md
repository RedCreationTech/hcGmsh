# E05BB · 导入摩擦压力表并核对跨步滑移

[逐步实录](index.html) · [三行数据](../../tests/fixtures/cae/pressure-ramp.csv) · [瞬时对照工程](History.gmp.yaml) · [斜坡实算工程](Balance.gmp.yaml) · [网格](bar.msh) · [求解输入](model.i) · [十一帧场值](field.e) · [支座反力](history.csv) · [求解摘要](solver.txt) · [自测记录](checks.txt)

依据 Abaqus/CAE [录入表格数据](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-intdialogspreadsheet.htm)、[分析中改变摩擦属性](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEITNRefMap/simaitn-c-friction.htm)和[默认载荷变化](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEANLRefMap/simaanl-c-over.htm)。完整解压验收包，在工程副本上操作，保留隐藏目录 .work。

## 复现表格操作

1. 第 1～3 步。视频从已建好的 PairA 和两种常数属性开始。若使用随附的 History 工程，Glide 已含压力表。先在 Reverse 格恢复传递，编辑 Glide，取消压力相关数据、将常数改为 0.08 并确认。重新编辑 Glide，在切向行为中勾选“使用接触压力相关数据”。右键第一行第二列，选“从文件读取…”，选择 pressure-ramp.csv。两列数据从第二列写入应提示越界，原表不变。将起始列改为 1 再确认。
2. 第 4～5 步。在第二行上方插入空行，点确定。应定位至第二行的摩擦系数。右键删除空行，选择第三行的压力单元格，按 Enter。末尾出现空行。取消再勾选压力相关选项，常数和压力表分别保留草稿。确定后只保存三行有效值。
3. 第 6 步。再次编辑，删除首行后取消。重开检查首行系数仍为 0.04。手工录入也可用右键的“在下方插入行”。小数和科学计数法均可使用，表格按摩擦系数、接触压力排列，文件不带标题行。

| 摩擦系数 | 接触压力 |
|---:|---:|
| 0.04 | 0 |
| 0.08 | 1000 |
| 0.12 | 2000 |

## 检查跨步变化

4. 第 7～14 步。Push 采用 Steel 的 0.2，Reverse 改为 Glide，Release 传递。开启连续求解与按步切换。History 保留瞬时设置，Balance 在 Reverse 的“其他”页选择“在分析步内线性变化”。核对取消和重开，连续预览检查同步时刻 4 和 8。
5. 第 15～19 步。重开后核对合并从面、三行压力表、作业摘要和十个增量，含初始帧共十一帧。
6. 第 20～30 步。切换压力、水平位移和支座反力。时刻 4 到 8 的过渡比例为 (t−4)/4，系数从 0.2 逐步过渡到按当前节点压力查得的表值。超过表格范围取端点。第 9 秒继续减压，检验继承的表格仍按当前压力求值。第 10 秒完全卸载。
7. 第 31 步。用 MCP 回读 Steps、Interactions 和 InteractionProperties，检查 Reverse 以标识引用 Glide，Release 没有覆盖，Glide 有两个三项数列且无常数系数。

| 秒 | 观察点 | 水平反力 |
|---|---|---:|
| 4 | 左支座，仍为 0.2 | -369.513183 |
| 5 | 左侧两点滑移，另两点仍粘着 | -320.986504 |
| 6 | 右侧四点达到极限 | 63.354899 |
| 7 | 右支座，两侧均反向滑移 | 144.163668 |
| 8 | 左侧四点极限为 0.095060～0.104356 | 48.525446 |
| 9 | 左侧四点极限降至 0.087458～0.095660 | 35.810323 |

## 独立校验

用安装了 NumPy 和 netCDF4 的 Python 在仓库根目录执行。前五帧与 E05BA 核对，之后按每个点的法向乘子计算目标值。接触时只要求粘着点在摩擦极限内，对滑移点要求切向乘子模长与压力之比等于极限，绝对容差 2e-7。完全卸载时直接检查乘子和支座反力归零。

```bash
PYTHONPATH=tests python3 -B -c "from verify_continuous_main import Path, check_pressure_ramp; check_pressure_ramp(Path('docs/p0-e05bb'), Path('docs/p0-e05ba'))"
```

实算范围为同一组持续接触的主从面，常数起点，压力表目标。前一步末摩擦系数本身依赖压力时仍缺少求解器逐点历史。接触面变更、接触类型转换和双端差异尚待验证。Windows 与 Abaqus 对照见 E01 第 244 项。

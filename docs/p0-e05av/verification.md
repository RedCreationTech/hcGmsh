# E05AV · 合并接触对与复核传力

[逐步实录](index.html) · [已合并工程](Balance.gmp.yaml) · [连续底座网格](bar.msh) · [求解输入](model.i) · [十帧场值](field.e) · [支座反力](history.csv) · [求解摘要](solver.txt) · [验证记录](checks.txt)

对照 Abaqus/CAE [检查检测到的接触对](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-itndetectionsurfaces.htm)。多选要合并的行，右键选择“合并”，或点击表格上方的合并图标。主面与从面分别取并集，参数沿用选中行中位置最靠上的一行。改变排序会改变保留的对象。

## 复测操作

若要直接检查最终结果，请完整复制本目录，包括隐藏目录 .work，打开 Balance.gmp.yaml。从第 15 步核对。若要从两对接触开始，可打开 [E05AU 示例工程](../p0-e05au/Balance.gmp.yaml) 的副本，显示已有相互作用和绑定，只选择 PairA 和 PairB，保持 FixedTie 抑制且未选中。请勿覆盖原始样例。

1. 第 1～3 步。在未创建接触的连续底座网格上选“相互作用 → 查找接触对”，填入 0.0032 并选 Steel。交换第二行主从面后多选两行尝试合并。Base 同时出现在主从两侧，应拒绝操作且保留两行。恢复方向，把第二行改为无摩擦。
2. 第 4～7 步。按 Shift 在类型列多选两行，右键合并。打开可见列查看主面 Base、从面 SecondaryA SecondaryB 和首行属性 Steel。旧间隙清空，按网格重算最近距离为 0.001。取消后工程中没有新增对象。
3. 第 8～12 步。重新查找并分别创建 PairA、PairB。显示已有记录，选中两行后筛选 PairA，合并按钮应禁用。清除筛选，按名称降序排列。多选并点工具栏合并，保留 PairB。取消后两条记录和标识均保留。
4. 第 13～15 步。再次显示已有记录，按原顺序合并并确定。一次事务保留 PairA 的标识，移除 PairB。再次检测不会重复列出两个成员面。保存重开后，在编辑窗口复查合并从面。
5. 第 16～18 步。检查作业摘要只有一条使用 Steel 的接触。输入用 ParsedGenerateSideset 额外构造合并面，保留原始物理组。主面和从面各一个低维块，只有一组法向和切向乘子。
6. 第 19～27 步。查看预压、切向位移、反向滑移和卸载。第 4 秒两处达到摩擦极限，右侧第 6 秒、左侧第 7 秒反向到达极限，第 9 秒卸载。
7. 第 28 步。独立 MCP 回读一条 PairA 接触，核对标识、主面、两个从面成员和 Steel 引用。合并动作在桌面执行。

## 数值复核

按节点位置把 E05AS 的两组乘子映射到同一场，再逐帧比较 10 个节点场和 6 个支座反力。位移绝对容差为 1e-9，其他量为 2e-6。另用 E05AQ 分离底座对照两端传力。执行以下命令需位于仓库根目录，Python 需安装 NumPy、netCDF4。

```bash
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
PYTHONPATH=tests python3 -c "from pathlib import Path; from verify_continuous_main import check, compare_conversion; d=Path('docs/p0-e05av'); check(d,Path('docs/p0-e05aq'),'E05AV',merged=True); compare_conversion(d,Path('docs/p0-e05as'),'E05AV',merged=True)"
```

## 验收边界

新候选和已有记录分别合并。含跨步修改、未解析区域、新旧混选或成员名称有歧义的情况会被拦截。本次实算覆盖两处共用主面的三维有限滑移摩擦接触。双侧同时合并已测输入生成。复杂曲面的方向和连通性、绑定合并后的实算、按角度自动合并及 Windows 与 Abaqus 双端实机操作仍待复核。

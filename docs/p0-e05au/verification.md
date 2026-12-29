# E05AU · 按网格或原始几何重新计算间隙

[逐步实录](index.html) · [示例工程](Balance.gmp.yaml) · [网格](bar.msh) · [原始几何](.work/case/Balance/support.brep) · [求解输入](model.i) · [十帧场值](field.e) · [支座反力](history.csv) · [求解摘要](solver.txt) · [验证记录](checks.txt)

对照 Abaqus/CAE 的[重新计算间隙](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-itndetectionmisc.htm)与[接触检测算法](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-itnautodetectionexa.htm)。同一对表面按网格测量得到 0.003，按原始圆弧测量得到 0.002。重算用于检查最短距离，不会移动节点、修改接触容差或改变求解输入。

## 直接复测已有对象

复制整个目录，保留隐藏目录 .work、网格和工程的相对位置。用“文件 → 打开”载入副本 Balance.gmp.yaml，进入“相互作用 → 查找接触对”，显示已有相互作用和绑定。从录像第 10 步开始对照。仅下载工程文件会缺少网格和关联几何。

1. 查看两条接触和一条已抑制的绑定。初始间隙显示为横线。选中 PairA，右键选择“重新计算间隙”，使用“网格”，确定后读数为 0.001。
2. 选中 PairB，点表格上方的双向箭头。选“几何”再确定，读数为 0.002，第一行不变。保留默认搜索容差 0.001 也能测量已有对象。
3. 选中 FixedTie，按网格测量，底面之间相距 2。关闭窗口，确认两条接触仍共用 Steel，绑定仍被抑制。保存后重开工程，重新测量 PairB 的几何间隙，应仍为 0.002。
4. 在独立副本中移走 support.brep 后再测。几何测量应不可用或拒绝写入，不能把网格值当作几何值。恢复原文件再测。

## 从候选表开始的定向巡览

第 1～9 步使用测试夹具建立网格与原始几何的关联。搜索容差设为 0.0032。孤立网格只能选择网格。关联几何后，取消重算应保留 0.003。依次按几何、网格测量第二行，再交换主从面按几何测量，依次读取 0.002、0.003、0.002。临时改变几何文件内容，确认拒绝写入。恢复文件后创建 PairA 和 PairB。夹具关联过程没有新增手动导入入口。

主面高度为 1。第二处网格角点高度为 1.003，圆弧半弦长为 0.5，弓高为 0.001，圆柱半径为 125.0005。圆弧最低点高度为 1.002，对照这两个距离可查出误用网格的情况。

## 求解和 MCP

第 15～19 步复查重开、作业预览和提交。第 20～28 步检查 138 节点上九次增量收敛后的十帧。第 4 秒两处达到摩擦极限，第二处第 6 秒、第一处第 7 秒反向达到极限，第 9 秒卸载。支座与顶部最大不平衡量为 5.46e-12。与 E05AS 对比，13 个节点场及 6 个反力在十帧中的最大差异为 0。抑制的绑定不参加求解。

第 29 步独立启动 MCP，核对会话、模型对象和版本。重算值仅在当前窗口中显示，MCP 不新增间隙字段。

在仓库根目录执行定向检查。数值复核需要 NumPy、netCDF4 和 E05AQ、E05AS 数据目录。

```bash
ctest --test-dir build -R '^gmp_contact_gap$' --output-on-failure
PYTHONPATH=tests python3 -c "from pathlib import Path; from verify_continuous_main import check, compare_conversion; check(Path('docs/p0-e05au'), Path('docs/p0-e05aq'), 'E05AU'); compare_conversion(Path('docs/p0-e05au'), Path('docs/p0-e05as'), 'E05AU')"
```

## 限制

自动搜索仍限于满足朝向条件的平行平面。网格测量按三角化结果计算，高阶曲面可能有离散误差。几何测量使用唯一匹配的完整几何面，局部裁剪面、合并接触对、Windows 与 Abaqus 双端操作仍待验证。

# E05AW · 按角度延伸表面与自动合并接触对

[逐步实录](index.html) · [折面网格](../../tests/fixtures/cae/contact-ramp.msh) · [三段底座网格](bar.msh) · [示例工程](Balance.gmp.yaml) · [求解输入](model.i) · [十帧场值](field.e) · [支座反力](history.csv) · [求解摘要](solver.txt) · [验证记录](checks.txt)

对照 Abaqus/CAE [附加检测条件](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-itnautodetectionfilter.htm)、[高级搜索设置](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itndetectionadvanced.htm)、[面法向判据](https://abaqus.uclouvain.be/English/SIMACAECAERefMap/simacae-c-itnautodetectionexa.htm)和[过闭合标记](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-itnautodetectionoverclosed.htm)。

## 在折面网格上比较两个角度

在单独工程中加载 contact-ramp.msh。选择“相互作用 → 查找接触对”，在“常规”页把搜索范围设为 X，分离容差填 0.02。通过“编辑可见列”勾选主面和从面。每次修改条件后重新查找，观察候选表和视口高亮。

| 录像步骤 | 常规页延伸 | 高级页合并 | 预期从面 |
|---|---|---|---|
| 1～2 | 20° | 20° | 一行 B C D，最近距离 0.01 |
| 3～4 | 关闭 | 20° | 一行 B C |
| 5 | 关闭 | 关闭 | 两行，B 和 C |
| 6 | 关闭 | 181° | 阻止搜索，定位到角度输入框 |
| 7～8 | 关闭 | 14°，再改为 16° | 先两行，后合成一行 B C |

B、C、D 依次相邻，每条公共边上的法向夹角为 15°。B、C 在容差内，D 的最低点距 X 约为 0.278。延伸可以沿公共边递进到 D，单独使用合并时只组合已检测出的面。夹角正好等于 15° 的情形由定向算法测试覆盖。

## 过闭合和横向错位

- 第 9～10 步。范围切到 CrossBase，保持容差 0.02。相交面显示红色零并带提示。关闭“包括过闭合表面”再搜，候选数为零。仅相触的面保持普通零值。
- 第 11～12 步。范围切到 OffsetBase，容差填 0.15。默认没有重叠投影，候选数为零。勾选“包括不重叠的相对表面”后应有一对，距离为 √(0.1² + 0.01²)，约 0.100499。
- 第 13 步。取消窗口，确认模型版本未改变。录像用第二份网格继续求解，折面夹具只用于搜索。

## 三段底座与两处接触

完整复制本目录，包括 .work 和 bar.msh。打开副本 Balance.gmp.yaml 可直接检查保存结果。如需重做第 14～17 步，先在副本中删除 PairA 和 PairB，保留 Steel 属性。

1. 搜索全部命名网格表面，分离容差设为 0.0032，默认属性选 Steel。关闭延伸，查到 BaseA 和 BaseB，桥段 Bridge 不在候选内。
2. 恢复 20° 延伸。两条记录共用主面 BaseA BaseB Bridge，独立的从面为 SecondaryA、SecondaryB。两处从面没有公共边，不能只因主面相同而合并。
3. 命名 PairA、PairB，确定后只增加一个工程版本。再次搜索不应重复列出已创建的接触。
4. 第 18～21 步。重开、预览并提交作业。求解输入应只生成一个三段主面并集和一个主面低维块，保留两套独立乘子。
5. 第 22～30 步。检查初始帧、预压、往复滑移和卸载。第 4 秒两处达到摩擦极限，右侧第 6 秒、左侧第 7 秒反向达到极限。第 9 秒卸载。
6. 第 31 步。独立 MCP 回读两条接触、各自主从面、Steel 标识、压力表、作业和模型版本。搜索开关仅作用于桌面候选表。

## 数值复核

138 节点的九个增量全部收敛。含初始帧在内的十帧中，13 个节点场和 6 个支座反力与未分段基准的最大差异为 0，顶部与支座反力之和的最大绝对值为 5.46e-12。

在仓库根目录运行。数值脚本需要 NumPy、netCDF4 和 E05AQ、E05AS 两份基准数据。与 E05AS 未分段的连续底座按相同节点和时间对照，位移绝对容差为 1e-9，其他量为 2e-6。

```bash
ctest --test-dir build -R '^gmp_contact_gap$' --output-on-failure
PYTHONPATH=tests python3 -c "from pathlib import Path; from verify_continuous_main import check, compare_conversion; d=Path('docs/p0-e05aw'); check(d,Path('docs/p0-e05aq'),'E05AW',segmented=True); compare_conversion(d,Path('docs/p0-e05as'),'E05AW')"
```

## 验收边界

本轮验证命名网格面的离散三角片和共享节点拓扑。相邻面必须共边，并且沿各自面边界遍历时经过公共边的方向相反。算法测试还检查了一个六节点三角形，只有边中节点进入容差范围。仅共点、节点不同但坐标重合以及非流形边不参与延伸。原始 CAD 曲面搜索、非共形接缝、复杂高阶面、跨步转换、过闭合自动调整以及 Windows 与 Abaqus 双端实机复核仍待完成。

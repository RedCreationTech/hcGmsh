# E05W　结果显示组与绑定内部节点集

[从显示组开始](index.html#E05W-23) · [31 步完整实录](index.html) · [定向测试与 MCP](checks.txt) · [网格](bar.msh) · [输入](model.i) · [求解摘要](solver.txt) · [场](field.e) · [时程](history.csv) · [显示节点记录](sets.csv)

在[半宽支座样件](../p0-e05v/verification.md)中，主面只覆盖上体的一半。结果查看时，可以通过内部节点集检查哪一侧受到绑定。Abaqus 的[绑定节点判定](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECSTRefMap/simacst-c-tiedconstraint.htm)和[显示组操作](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEGSARefMap/simagsa-t-displayingasubsetofthemodel.htm)是本批对照依据。GMP 采用工具菜单进入。结果树双击、真实 ODB 和同版本双端操作仍需按 [E01 第 213 项](../E01-Windows与Abaqus双端验收.md)复测。

## 视频操作

| 片段 | 动作与预期 |
|---|---|
| [01～06](index.html#E05W-01) | 创建面到面绑定 Bond，交换后主面为 Lower、从面为 Upper。 |
| [07～10](index.html#E05W-07) | 检查容差后恢复默认值，按建模网格查看 8 个绑定节点与 5 个未绑定节点。 |
| [11～15](index.html#E05W-11) | 给 Roof 施加 100 N 总力，选择 Ramp，保存重开后取消临时交换。 |
| [16～22](index.html#E05W-16) | 完整分析，查看三帧结果和支座反力，满载竖向约 78.9481 N。 |
| [23～24](index.html#E05W-23) | 工具 → 显示组 → 创建 → 节点 → 内部集。开启在视口中高亮显示所选项，选 gmp_tied。 |
| [25～26](index.html#E05W-25) | 点击替换，只显示支座一侧的 8 个节点。选 gmp_untied，在当前组之外预览外伸端的 5 个节点。关闭高亮后替换。 |
| [27～28](index.html#E05W-27) | 将当前显示组另存为 FreeEnd，再选 gmp_tied 并点击添加。应显示 13 个节点，公共边没有重复点。 |
| [29～30](index.html#E05W-29) | 将时间调至 1 秒，选择显示组 FreeEnd 并替换。应恢复外伸端 5 个节点，位移变为半载值。选择全部并替换，恢复实体。 |
| [31](index.html#E05W-31) | 交换页启动独立进程只读自测。核对 18 个对象与会话版本。桌面 RPC 另按原始主从面和载荷字段核验。 |

## 独立复核

本批使用 macOS Qt 定向巡览。材料、支座、分析步及幅值预置。138 节点通过 SSH 运行 hc_moose-opt，未走 LIMS。求解时在当前网格上从边界建立节点集，gmp_tied 取已覆盖面片的节点，gmp_untied 取原从面扣除已覆盖部分的差集。共用边节点属于绑定组。全覆盖时只生成非空绑定集。

- 本例原网格中未绑定节点编号为 21、22、25、26、28。Exodus 文件中同一组的一基行号为 21、22、25、26、27。编号会随网格转换变化。结果组以文件内的集合名定位，避免套用原始标签。
- 在仓库或总包解压根目录，以安装 numpy 和 netCDF4 的 Python 运行 `python3 -B tests/verify_tie_sets.py`。[脚本](../../tests/verify_tie_sets.py)检查两组互斥、并集等于 Upper、绑定组等于 gmp_covered。将视口导出的 31 条记录与场文件逐坐标匹配，分别核对满载 8、5、13 个节点及半载 5 个节点的三向位移。另复核界面力、力矩及三帧支座反力。
- ODB 转换器根据 [OdbSet.isInternal](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKERRefMap/simaker-c-odbsetpyc.htm) 分开读取普通节点集和内部集。用模拟接口检查实例与装配同名、跨实例重号和缺省标记。没有用 Abaqus 许可证环境打开真实 ODB。
- 本轮新增的原生内部集来自新求解文件。缺少集合的历史结果不按编号猜测。未验证其他求解器的命名约定、跨版本文件、结果树双击入口和多对绑定。

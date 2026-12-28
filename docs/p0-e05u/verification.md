# E05U　绑定面初始间隙与位置容差

[23 步实录](index.html) · [自测与 MCP](checks.txt) · [原始网格](bar.msh) · [独立核验脚本](../../tests/verify_gap_pressure.py)

本批验证 HC 小应变、单对平行面、独立节点和相同投影轮廓。操作参考 [Abaqus/CAE 绑定编辑器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itnhelptied.htm)。默认位置容差与初始调整参考 [Abaqus 绑定约束说明](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECSTRefMap/simacst-c-tiedconstraint.htm)。Windows 和 Abaqus 同机对照见 [E01 第 211 项](../E01-Windows与Abaqus双端验收.md)，尚待执行。

## 跟随录像复测

| 片段 | 操作与判断 |
|---|---|
| [01～03](index.html#E05U-01) | 打开相互作用模块的约束管理器，新建绑定 Bond。先选 Upper，再选 Lower，观察方向提示。 |
| [04～06](index.html#E05U-04) | 交换后主面 Lower、从面 Upper。切到节点到面核对限制，再选面到面。默认位置容差约 0.141421，间隙 0.04。 |
| [07～09](index.html#E05U-07) | 指定距离 0.02，保存超限定义，工作流应报告 Bond 错误。编辑为 0.04，等于间隙时可用。取消“调整从面初始位置”，确认保留间隙。 |
| [10～12](index.html#E05U-10) | 在载荷模块创建压力 Press，选 Roof，总力 100 N，选择幅值 Ramp。 |
| [13～15](index.html#E05U-13) | 保存重开，复查绑定，临时交换后取消。原方向与保留间隙选项不变。再次编辑，勾选初始调整，保存重开。 |
| [16～18](index.html#E05U-16) | 创建完整分析作业，核对 MUMPS 和调整 13 个从面节点的提示，提交并监控。 |
| [19～22](index.html#E05U-19) | 查看初始、半载与满载三帧，检查 Fixed_reaction_z 约为 0、39.47406、78.94812 N，横向反力接近零。 |
| [23](index.html#E05U-23) | 交换页独立进程自测核对会话、版本及 18 个对象。另用桌面 RPC 读回 Bond 的方向、surface、tolerance、adjust，及压力和作业。 |

录像来自 macOS Qt 定向巡览，已预置材料、分析步、支座和幅值。界面提交的是开启调整的配置。保留间隙的输入在重新开启调整前导出，另由命令行求解。工作流错误、坐标、力矩和 MCP 字段由断言复核。两组均经 SSH 在 138 节点执行，没有使用 LIMS 队列。

## 两组结果

| 初始调整 | 从面 z 坐标 | 满载峰值竖向位移绝对值 | 满载竖向反力 | 复核材料 |
|---|---|---|---|---|
| 开 | 0 | 6.118526 nm | 78.948115 N | [输入](model.i) · [求解摘录](solver.txt) · [场](field.e) · [时程](history.csv) |
| 关 | 0.04 | 6.012384 nm | 78.948115 N | [输入](keep/model.i) · [求解摘录](keep/solver.txt) · [场](keep/field.e) · [时程](keep/history.csv) |

沿用 [E05T](../p0-e05t/verification.md) 的一个 HEX8 和两个 HEX20。仅将上体底面 13 个节点抬高 0.04 m。HC 在生成求解网格时按法向移回这些节点或保留原位置，不会改写源文件。两组顶面相同，压力为 100 N 除以曲面面积约 1.26665 m²，投影面积为 1 m²。初始构形不同，因此同一载荷下的位移有差异。

在各自空目录放入对应的 model.i 与 bar.msh，用已配置的 hc_moose-opt 运行 `hc_moose-opt -i model.i`。要核验存档，在仓库或解压根目录使用装有 numpy 和 netCDF4 的 Python 运行 `python3 -B tests/verify_gap_pressure.py`。脚本逐体比较全部 40 个原始节点的坐标，检查初始位移和节点力为零。再按双线性插值核对三帧界面位移，按转置权重核对界面力，另积分检查顶面节点力、合力和力矩。位移允许误差 10⁻¹⁵ m，力和力矩分别为 10⁻⁶ N、10⁻⁶ N·m。

### 求解器环境差异

复录时将 138 的 MOOSE 编译工具加入 PATH，开启即时编译的坐标变换导致求解器在原固定点 (0, 0, −1) 查找节点失败。相同输入仅在 ParsedNodeTransformGenerator 中加入 `enable_jit = false` 后两步收敛。正式生成器显式写入该设置，只影响初始坐标变换。具体编译器或函数库原因尚未定位。

## 适用边界与差异

- 本批面到面默认距离取主面典型尺寸的 10%。GMP 对四边形取两条对角线均值，对三角形取最长边，再按面片平均。该尺寸估计是本地实现，尚无不规则网格的 Abaqus 实机对照。
- GMP 对本例的整面超限直接阻止求解，避免无约束的上体参与分析。Abaqus 对超限节点的处理须单独对照。若调整可能误选其他节点、使单元无效或改变相邻受载面，则拒绝调整。
- 只覆盖一阶主面、二阶从面，且二阶面边中点居中。尚未覆盖部分绑定、曲面、多对绑定、节点到面求解、壳厚度与转角、有限应变和非线性接触。

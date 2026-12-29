# E05AM · 两对接触的压缩、卸载和分离

这次复测检查两对接触能否独立承压和分离，以及修改一对的罚刚度选项是否会影响另一对。打开[视频目录](index.html)可跳至对应操作。

## 跟随实录复测

[试件](bar.msh)有两列互不连接的单位立方体，每列上下各一个 HEX8。预设材料 E = 10⁶、ν = 0，底面完全固定，顶面水平固定，竖向位移在 0、2、4 秒依次为 0、−0.004、0。采用小应变准静力分析，步长 1 秒，时间用于控制位移。

| 片段 | 操作和判据 |
|---|---|
| [01～06](index.html#E05AM-01) | 在相互作用管理器新建表面与表面接触 PairA，创建步为 Initial。依次选择 MainA 和 SecondaryA。选择有限滑移、无摩擦、罚函数，罚刚度 1e8，切向容差 0.001，勾选按节点分摊面积归一化。 |
| [07～12](index.html#E05AM-07) | 新建 PairB。再次指定第一对的主从面，确认提示重复且编辑内容仍在。改选 MainB 和 SecondaryB，使用相同参数，取消面积归一化。 |
| [13～14](index.html#E05AM-13) | 编辑第二对、交换主从面、取消。保存重开后核对 [Contact 定义](model.i)，两对次序不变，normalize_penalty 分别为 true、false。 |
| [15～17](index.html#E05AM-15) | 创建完整分析作业，复核首个活动步的主从面、罚刚度和归一化设置，提交并等到完成。 |
| [18～22](index.html#E05AM-18) | 在结果中查看 contact_pressure 和五帧数据。初始两对分离，随后仅 A 承压、两对承压、仅 A 承压、两对分离。 |
| [23～24](index.html#E05AM-23) | 切换 FixedA_reaction_z 与 FixedB_reaction_z 两条历史曲线，按下表核对峰值与回零。 |
| [25](index.html#E05AM-25) | 启动独立 MCP 进程，只读核对会话、版本和对象，检查作业标识和两对接触的主从面、摩擦模型、罚刚度与归一化选项。 |

## 用解析解复核

两列截面积均为 1。设压下量为 d，初始间隙 g 分别为 0.001、0.003。两个单位厚度实体和接触弹簧串联，反力 F = max(d − g, 0) / (2/E + 1/K)。A 的四个节点各分摊 1/4 面积，合计 K = 10⁸。B 的四个节点各使用 10⁸，合计 K = 4 × 10⁸。

| 时间（秒） | 0 | 1 | 2 | 3 | 4 |
|---|---:|---:|---:|---:|---:|
| A 支座竖向反力 | 0 | 497.512438 | 1492.537313 | 497.512438 | 0 |
| B 支座竖向反力 | 0 | 0 | 499.375780 | 0 | 0 |

在仓库根目录使用带 NumPy 和 netCDF4 的 Python 运行 `python3 tests/verify_contact_pairs.py`。脚本读取[时程](history.csv)和[场数据](field.e)，逐帧核对 32 个节点的竖向位移、内力残差和 8 个从面节点的压力与穿透量。位移和穿透量绝对误差限 1e−10，力和压力限 1e−6。可在独立目录放置 model.i 和 bar.msh，执行 `hc_moose-opt -i model.i`，将输出的 model_history_csv.csv、model_field_exodus.e 分别以 history.csv、field.e 保存至同一目录，调用脚本的 check(Path(...)) 复验。

[求解摘要](solver.txt)记录了 138 节点程序版本及输入校验。桌面作业使用 SSH 转交 hc_moose-opt，未经过 LIMS 队列。参见[自测记录](checks.txt)。

## 双端验收边界

参照 [Abaqus/CAE 接触创建](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-m-ItnHelpSurftosurf-sb.htm)和 [Abaqus/Standard 接触对](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEITNRefMap/simaitn-c-contactpair.htm)，按主面、从面顺序建立两对接触，采用节点到面离散，记录创建、修改、取消、开闭和反力变化。面积归一化是 HC 求解器选项，跨求解器比较须先匹配有效刚度。双端操作一致性、摩擦滑移、共享接触面、多步切换、通用接触与真实 ODB 对照仍待验证。

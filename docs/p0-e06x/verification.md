# E06X　坐标系管理器、结果树与跨库隔离

[分段视频](index.html) · [模拟输入](manager.odb.mock.json) · [场副本](odb.e) · [显示集合和方向矩阵](display.csv) · [节点和箭头读数](manager.csv) · [独立复算](../../tests/verify_axes_manager.py) · [定向测试与 MCP 回执](checks.txt)

本轮在 macOS 使用两个独立的模拟 odbAccess 输入，执行只读转换、Qt 操作、VTK 绘图及 MCP 自测。JSON 供巡览使用。双端验收须换用真实 ODB。菜单命令由巡览触发，结果树使用 Qt 点击事件，右键菜单复用程序的菜单构建及动作。

## 对照视频验收

1. [只读和当前会话](index.html#E06X-01)　打开第一个库。首帧选择 U，放大四倍，符号图选择 U1。工具 → 坐标系 → 管理器，默认显示当前会话。改选当前 ODB 后能看到 Plate-45。只读时不能移至 ODB，已存轴不可重命名或删除。
2. [创建并应用](index.html#E06X-05)　建立下表的 Beam 和 Joint。结果 → 选项 → 变换，用户指定 Beam。左侧实例 U1 应为 −0.025。
3. [重名和改名](index.html#E06X-07)　管理器中尝试把 Beam 改为 Plate-45，检查重名提示。再改成 Beam-Y，回到变换页核对新名称仍被选中。图中节点位置、局部分量和方向不变。
4. [结果树高亮](index.html#E06X-09)　切到结果页，在同一数据库下展开 ODB 坐标系和会话坐标系。单击 Plate-45，应在其实际原点看到带名称的红色坐标轴。右键添加 Plate-45 和 Joint，确认三组轴同时显示。
5. [布尔显示操作](index.html#E06X-11)　多选 Beam-Y 与 Joint 取交集，剩两组会话轴。用 Joint 作异或，剩 Beam-Y。用 Plate-45 替换后只剩数据库轴，再移除它。全部隐藏后 U1 仍然是 −0.025。
6. [从树管理](index.html#E06X-13)　右键将 Joint 改为 Pivot，从该行打开管理器，检查选中项。关闭管理器，取消树选择，核对临时高亮消失。
7. [跨库隔离](index.html#E06X-14)　打开第二个库，检查会话列表为空。在该库创建也叫 Beam-Y 的坐标系，采用表中 B 的方向。切回仍打开的首个库，检查原有两个名称和 A 的计算方向。
8. [取消与确认删除](index.html#E06X-16)　试删正在使用的 Beam-Y，取消时保留读数。多选两个会话轴确认删除，检查列表及按钮，U1 回到全局 0.05。选带星号的 Plate-45，U1 变为 0.01767767。切回第二个库，Beam-Y 仍在。
9. [MCP](index.html#E06X-19)　回读 Load 步时间 0.5，检查原作业清单和模型版本，运行交换面板只读自测。两个模拟输入均按文本与初始内容核对，未提交作业。

## 数值对照

| 代号及名称 | 原点 | X 轴点 | XY 平面点 |
|---|---|---|---|
| A，Beam 改为 Beam-Y | (0.3, 0.5, 1.25) | (0.3, 1.5, 1.25) | (−0.7, 0.5, 1.25) |
| B，Joint 改为 Pivot | (1.5, 0.5, 1.25) | (1.5, 0.5, 2.25) | (2.5, 0.5, 1.25) |
| D，库内 Plate-45 | (3.4, 0.5, 1.25) | 绕全局 Z 转 45° | 与全局 XY 平面平行 |

左实例首帧位移为 (0.05, −0.025, 0.04)。U1 是位移在局部第一轴上的投影。Beam-Y 的第一轴指向全局 Y，Plate-45 的第一轴为 (1,1,0)/√2。放大显示只影响变形图坐标。右实例位移为左侧两倍。

从总包根目录执行 `python3 tests/verify_axes_manager.py`，需要 ncdump。脚本逐项检查 13 组显示集合中的位置、方向、红色高亮及标题，再由场副本独立核对 8 个结果状态的 128 条节点和符号读数。GUI 过滤词为 `cae_ui_e06_axes_manager`，配套 CTest 为 `gmp_native_input`。

## 双端核对范围

依据 Abaqus 手册的[坐标系管理器与写入权限](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescsysmovetoodb.htm)、[单个坐标系的显示和高亮](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dspdynamiccsys.htm)及[会话坐标系生命周期](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-m-ResCsys-sb.htm)。在 Windows 目标程序与有许可的 Abaqus/CAE 上使用等效真实文件，单独记录删除活动轴时的提示和后续方向。当前实现删除后恢复默认方向。

本轮验证限定在只读 ODB 和直角坐标系。切换两份仍在会话中的库不等同于关闭文件后重新加载。写回 ODB、显式关闭后的资源释放、曲线坐标系、持久化显示组及 Windows 与 Abaqus 双端实机验收尚未完成。

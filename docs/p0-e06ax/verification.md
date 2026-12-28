# E06AX　常规壳单元探查与报告

[分段实录](index.html) · [模拟输入](../p0-e06av/envelope.odb.mock.json) · [探查报告](probe.rpt) · [转换副本](odb.e) · [形心记录](odb.sections) · [积分点与单元节点记录](odb.envelope) · [自测回执](checks.txt)

依据 Abaqus/CAE 2026 的[探查规则](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-probeunderstand.htm)、[单元探查步骤](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-probeelements.htm)及[报告文件设置](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-reportfileframe.htm)。可视化模块打开只读结果库，点击工具栏「探查值」或「工具 → 查询 → 探查值」。用对话框中的步帧、场输出和截面点按钮改变查询上下文。

## 视频逐段核对

| 片段 | 操作 | 预期 |
|---|---|---|
| [01～03](index.html#E06AX-01) | 打开模拟双实例库，切到 Load 步 0.5 帧和 S11，选「顶部和底部」，打开探查值。 | 视口正面显示顶部。探查从底部取值。 |
| [04～05](index.html#E06AX-04) | 悬停左侧单元，左键保存，再移到右侧。点击铺层表头。 | 两个单元均为 31 号。West-1 的底部 1 号截面点依次为 −10.4、9.6、−10.4、9.6。East-1 的底部 2 号点为 −9、−7、−9、−7。存储行仍为 West-1。 |
| [06～08](index.html#E06AX-06) | 右键创建 WestProbe 显示组，选 East-1 后输入 31, 999，再单独输入 31。开启标注，隐藏连接关系列，写入文件。 | 无效标签阻止整组加入。两个实例独立标注。文件按积分点分行，保留隐藏列中的节点编号 101～104。 |
| [09～10](index.html#E06AX-09) | 只选顶部，取形心值，切换全部直接分量、全部主值、已选分量和单元节点，向同一文件追加。 | 形心 S11 为 4 和 3。左侧直接分量为 4、−4、0，最大主值约 4.47214。单元节点外推值逐个列出。 |
| [11～13](index.html#E06AX-11) | 切到 Release 末帧再返回。选择 WestProbe，改为形心，截面点改选铺层 Web。 | 无单元节点输出时显示缺值，回到 Load 后恢复。显示组替换存储行，West-1 的形心值从 4 变为 −10。 |
| [14～15](index.html#E06AX-14) | 取消时先拒绝清除数据，右键清空后按中键退出。执行交换面板 MCP 只读自测。 | 拒绝清除时保留表格。退出后恢复视口操作。模型版本、归档作业与当前帧读回一致。 |

## 复算与签收边界

在仓库或解压后的总包根目录运行 `python3 tests/verify_element_probe.py`，按模拟输入的 S11 线性分布、四个积分点的位置、节点外推坐标和应力矩阵特征值核对报告。GUI 定向用例为 `cae_ui_e06_element_probe`，回归用例为 `cae_ui_e06_plies`。两者使用模拟 odbAccess 和归档作业，无新增求解。

本轮核验常规 S4 实数应力，报告采用 UTF-8 制表符分列。核对数据内容，未比对 Abaqus 报告的逐字符版式。单元面位置暂不可选。节点探查、真实库多坐标系和复数、包络规则、报告格式选项、路径报告、标注样式与超大库性能另验。未把模拟样件计作 Windows 或 Abaqus 双端实测。双端按 E01 第 117 项留存操作录像、点号和原始报告。

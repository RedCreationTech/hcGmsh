# E04Z · 混阶特征边的预览、轮选与载荷归属

[按步骤播放](index.html) · [导入模型](../../tests/fixtures/cae/e04-mixed-rims.inp) · [网格](mixed_rims.msh) · [载荷输入](mixed_rims.i) · [复算脚本](../../tools/verify_e04_mixed_rims.py) · [巡览与 MCP 记录](checks.txt)

## 为什么要轮选

左边是一次六面体 C3D8，右边是二次六面体 C3D20，两侧各有独立编号。前缘都在 z = 1.5，相隔 1/256 个模型长度单位。顶视图适配窗口后，两个实例各有一条前缘、一条背面边投影到窄缝附近。旧版点击这里会直接选中一个单元，无法在边段上切换实例。

Abaqus/CAE 的[位置筛选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picconcfiltersposition.htm)默认优先选择前方对象。关闭后可[逐个查看候选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-piccycle.htm)，用上一个、下一个切换，再点确定或按中键接受。按[特征边](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picbyangle.htm)选择时，只有相邻单元面的转角大于设定值，才属于候选。

## 复测步骤

1. [第 1～4 步](index.html#E04Z-01)　文件 → 导入模型，选 e04-mixed-rims.inp，模量选 MPa。切到网格，顶视图适配窗口，巡览设置平行投影。在“验证”中选择单元边、按特征边、20°。点击窄缝靠左、从下往上约四分之一处，避开节点。应提示关闭最近优先，原选区不变。关闭角度框旁带准星图标的“最近优先”，悬停应显示 4 个候选。
2. [第 5～9 步](index.html#E04Z-05)　单击固定候选，点下一个看单元 2，再点上一个和确定。只应高亮单元 1。重新点选并切换，按 Esc 保留单元 1。再次切换后中键确认单元 2，仍处于验证选区步骤。打开候选并将角度改为 90°，候选消失，点同一处提示未命中，单元 2 保留。取消验证。
3. [第 10～13 步](index.html#E04Z-10)　载荷管理器新建集中力 TipPair，选 Push 步。空选时中键不能完成。保持“全部实体”，按特征边设 20°。点同一位置，检查提示后关闭选择工具栏的“最近优先”。点边段，确定第一条，应得到 6、7。再点一次，切到右侧后取消，编号应保持不变。
4. [第 14～17 步](index.html#E04Z-14)　从第一项点上一个，循环到左侧背面。中键接受，核对 2、3。再选第二项，中键接受，核对右侧 13、16、24。按 Shift 点边段，确认追加左侧 6、7。按 Ctrl 点同一处，确认移除 6、7。只余右侧三点，再按中键结束选区。
5. [第 18～20 步](index.html#E04Z-18)　设恒定幅值，CF3 输入 −8 N，确定。保存重开后编辑 TipPair，区域保持“全部实体”，三个节点均属于 RIGHT.BODY。取消编辑，启用“工具 → MCP Live Bridge”，保持写入关闭，在“交换”中执行 MCP 只读自测。

| 本例顺序 | 所属实例与位置 | z | 节点 |
|---|---|---|---|
| 1 | LEFT.BODY 前缘 | 1.5 | 6、7 |
| 2 | RIGHT.BODY 前缘 | 1.5 | 13、16、24 |
| 3 | RIGHT.BODY 背面 | 0.25 | 9、12、20 |
| 4 | LEFT.BODY 背面 | 0 | 2、3 |

第三项的几何和编号由网格复算，录像实际确认了第 1、2、4 项。从另一侧点击时同深度的先后次序可能改变。确认前以屏幕上的单元或区域、节点编号为准。

## 证据与边界

解压总包后在根目录运行 `python3 tools/verify_e04_mixed_rims.py`。脚本核对两个单元、28 个节点、窄缝宽度、前后位置和输入中的三个 Z 向点源，合计 −24 N。未提交求解。两项定向巡览为 `cae_ui_e04_mixed_rims` 与 [上一轮回归](../p0-e04y/verification.md) `cae_ui_e04_partial_rims`。

本项目按显示边段与光标相距 8 个逻辑像素内收集候选。等深的独立边投影相距不超过 1.5 个逻辑像素时提示消歧。手册未规定这两个值。此例不涉及共节点混阶网格生成或过渡约束。透视视角下的曲边、密集交叉、多视口性能及 [E01 第 142 项](../E01-Windows与Abaqus双端验收.md) Windows 与 Abaqus 实机一致性仍待核。

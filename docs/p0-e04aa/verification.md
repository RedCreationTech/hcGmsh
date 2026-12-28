# E04AA · 透视视图下的曲边和四层交叉选择

[按步骤播放](index.html) · [导入 INP](../../tests/fixtures/cae/e04-perspective.inp) · [网格](perspective.msh) · [输入](perspective.i) · [复算脚本](../../tools/verify_e04_perspective.py) · [回执](checks.txt)

## 复现误选

四个实例各有一个二次六面体，节点编号互相独立。前两层各有一条弧形边，后两层各有一条斜边。沿指定视线观察，前两条弧线的投影重合。上方点 A 应有两项，下方点 B 同时穿过两条斜边，应有四项。修复前将弧线画成两段折线，在 A 点启用最近优先，实际选中了单元 3。

[Abaqus/CAE 位置筛选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picconcfiltersposition.htm)默认优先选择前方对象。关闭后可以[切换并确认候选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-piccycle.htm)。[按特征边扩选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picbyangle.htm)时，先设角度，再选边段或节点。本例的交叉只出现在投影中，不能跨实例沿另一条边扩选。

## 按录像复测

1. [第 1～3 步](index.html#E04AA-01)　导入 e04-perspective.inp，弹性模量单位选 MPa。进入网格并切到顶视图。巡览将相机设为透视，位置 (0, 0, 6)，焦点 (0, 0, 0)，向上方向 +Y，垂直视角 36°。在“验证”中选择单元边、按特征边、20°。点击右侧弧线的上半段 A，默认应只高亮单元 1。
2. [第 4～5 步](index.html#E04AA-04)　关闭角度框旁的“最近优先”。再点 A，应有两个候选。核对第一项节点，点下一个，确认第二项。应只高亮单元 2。
3. [第 6～9 步](index.html#E04AA-06)　点下半段交点 B。依次切换到第三项和第四项，核对下表编号。确认后应只高亮单元 4。巡览将相机放大 1.24 倍，再点 A，仍有两个候选，确认第一项。取消验证。
4. [第 10～12 步](index.html#E04AA-10)　创建集中力 TipPair，选 Push 步。空选时中键不能完成。恢复上面的透视相机，保持“全部实体”，按特征边设 20°。点 A 取前层三点。关闭最近优先，在 A 点切换到后层，中键确认三点。
5. [第 13～16 步](index.html#E04AA-13)　点 B 后选上一个，确认最深的第四层。再点 B，从第一项反向切到第三项，中键确认。区域切到 RIGHT.BODY，点原折线位置 C 应未命中。再点 A，应只写入 26、27、34。在逐个和按特征边之间切换，确认显示恢复、编号不变。中键结束选区。
6. [第 17～19 步](index.html#E04AA-17)　恒定幅值，CF3 输入 −8 N，确定。保存并重开后编辑 TipPair，检查区域与三个编号。取消编辑，打开“工具 → MCP Live Bridge”并保持写入关闭，在“交换”中执行 MCP 只读自测。

| 从前到后 | 实例 | 右侧边的真实节点 | 通过 A | 通过 B |
|---|---|---|---|---|
| 1 | LEFT.BODY | 6、7、14 | 是 | 是 |
| 2 | RIGHT.BODY | 26、27、34 | 是 | 是 |
| 3 | CROSSA.BODY | 46、47、54 | 否 | 是 |
| 4 | CROSSB.BODY | 66、67、74 | 否 | 是 |

## 数值复核与限制

以 z = 2 为投影面，投影坐标为 (4x/(6−z), 4y/(6−z))。A = (0.90625, 0.5)，B = (0.90625, −0.5)，C = (0.6875, 0.5)。第三层的深度沿边变化。A 与 C 的横坐标相差 7/32。图中两个插值位置都不应生成新的工程节点。

在解压根目录运行 `python3 tools/verify_e04_perspective.py`。脚本从 MSH 读取四个 C3D20 和 80 个节点，用二次插值独立复算 A、B 的深度顺序，并检查输入中的三个 Z 向点源合计 −24 N。本轮未提交求解。

定向巡览为 `cae_ui_e04_perspective` 与 [E04Z 回归](../p0-e04z/verification.md) `cae_ui_e04_mixed_rims`。本项目按弯曲程度最多把一条二次边细分为 64 段，命中范围为 8 个逻辑像素。面片细分另受网格规模限制。上述数值由项目设定。相机穿过单元、近裁剪边界、大网格下曲面精度、更多层交叉及 [E01 第 143 项](../E01-Windows与Abaqus双端验收.md) Windows 与 Abaqus 双端一致性仍待验证。

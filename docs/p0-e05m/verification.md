# E05M　受力节点的拖选形状与范围

[逐段实录](index.html) · [双四面体](../../tests/fixtures/cae/e05-moment.inp) · [定向巡览和 MCP 回执](checks.txt) · [剩余工作](../CAE现有交互补齐清单.md)

对照 Abaqus/CAE 的[拖选形状](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picconcfiltersdragshape.htm)、[范围筛选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picconcfiltersdragnet.htm)与[清空选择](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-picmulti.htm)。本例用相同的投影和矩形区分五种规则。

## 操作顺序

1. 文件 → 导入模型，打开 e05-moment.inp，源弹性模量选 MPa。分析步管理器中勾选连续求解。载荷管理器 → 创建 TipPair，选 Push、力学、集中力，单击继续。
2. 检查选择工具栏默认值为矩形、内部及相交。切换圆形，在节点 4 按下左键，拖到圆周后松开。按 Shift 圈选节点 5，编号变为 4 5。单击视口空白处，编号应清空。
3. 改用矩形。用竖边穿过节点 4，将节点 5 放在框内，其余三个节点留在框外。每次切换范围后重新拖出相同矩形，按下表核对选区。
4. 恢复内部及相交，形状改为多边形。拖出第一条边，只有两个顶点时按中键应提示继续添加顶点。按 Esc 放弃本次轮廓，原选区保留。
5. 再次拖出首边，单击另外两个顶点，围住节点 4、5。按中键闭合，检查两个节点高亮且仍处在选择步骤。切换到集合时工具栏隐藏，返回视口后已选节点保留。再按中键完成选区。
6. 按 [E05L 的分量表](../p0-e05l/verification.md)填写并保存。重开后试移除节点 5，再取消修改。检查四个点源不变。执行交换 → MCP 只读自测。按[用例 O](../MCP跨AI会话使用手册.md)核对两个受力节点、分量和网格指纹。

| 拖选范围 | 应选节点 | 数量 |
|---|---|---:|
| 仅内部 | 5 | 1 |
| 内部及相交 | 4、5 | 2 |
| 仅相交 | 4 | 1 |
| 外部及相交 | 1、2、3、4 | 4 |
| 仅外部 | 1、2、3 | 3 |

## 验收边界

此处以屏幕投影的节点中心计算，距轮廓不超过约 1.5 个逻辑像素算相交。这是本地实现的容差，需在双端同缩放下复核。拖选贯穿网格。当前验证限实体集中力的节点选择。遮挡筛选、自由手绘套索、其他对象类型与大网格性能仍待核对。本次未向计算队列提交任务。

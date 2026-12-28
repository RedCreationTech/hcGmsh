# E06AW　按铺层选取截面点与跨库联动

[分段实录](index.html) · [模拟库 A](plies.odb.mock.json) · [模拟库 B](linked.odb.mock.json) · [视口读数](plies.csv) · [库 A 转换副本](odb.e) · [库 B 转换副本](linked.e) · [库 A 截面点](odb.sections) · [库 B 截面点](linked.sections) · [自测回执](checks.txt)

对照 Abaqus/CAE 2026 的[按铺层选择](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-resvisvariablebyply.htm)和[联动视口](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-cnvlinkoptions.htm)。在可视化模块绘制实数 S11 云图，打开「结果 → 截面点 → 铺层」。输入名称或通配符并按回车，选中一层和取值位置。应用后看图例与场值，确定关闭，取消保留上次应用的设置。

## 视频逐段核对

| 片段 | 操作 | 预期 |
|---|---|---|
| [01～04](index.html#E06AW-01) | 只读打开库 A，在 Load 步 0.5 帧筛选 `Missing*`，再筛选 `Sk?n-*`。 | 输入后按回车才筛选。空列表禁止提交。选择 Skin-X 最底部，左、右两单元读数为 101、112。 |
| [05～07](index.html#E06AW-05) | 切换中间、最顶部、取消、重开和双面。 | 中间按可用点顺序取值，左侧 1、3、5 取 3，右侧 2、8 取 8。顶部为 105、118，改选底部后取消保留顶部。双面正面为顶部值，背面为底部值。 |
| [08～09](index.html#E06AW-08) | 选择中间并绘制材料方向，切至 Release 首帧，再返回。 | 两处局部 1 轴对应 31° 和 81°。缺失 SPOS 后取 303、312，返回后为 103、118。 |
| [10～12](index.html#E06AW-10) | 在视口二打开库 B，返回视口一，联动管理器仅勾选截面点。筛选共有铺层。 | 仅剩 Skin-X。两库分别解析各自的截面点。中间值在库 A 为 103、118，在库 B 为 109、121。 |
| [13～15](index.html#E06AW-13) | 取消共有筛选，选 Core-A，再按类别取底部，最后按 Skin-X 取底部。 | Core-A 只在库 A 左单元有值 107，右单元无值。库 B 缺层或缺类别时保持原值。重新按共有层取底部后为 106、121。 |
| [16～18](index.html#E06AW-16) | 关闭截面点联动，库 A 取顶部，往返切换视口，执行 MCP 只读自测。 | 库 A 为 105、118，库 B 保持 106、121。两份源文件不变，当前步帧、模型版本和归档作业与预期一致。 |

## 独立复核和签收边界

在仓库根目录运行 `python3 tests/verify_section_plies.py`。脚本按样件的层名、点号、帧系数和单元顺序复算截面记录及视口值。GUI 定向巡览使用 `cae_ui_e06_plies`，包络回归使用 `cae_ui_e06_envelope`。两个用例均使用模拟 odbAccess 和归档作业，无新增求解。

本例限于常规 S4R 壳，铺层名称来自截面点描述中的显式 `Ply = 名称`。同名层按各自截面类别中当前变量、当前帧有记录的点排序。无名称时仅可按类别选择。真实 ODB、其他命名格式、同一类别内逐单元缺样、同名异义铺层、连续壳和复合实体的两个独立显示面，以及同类别跨库联动和包络跨库联动仍待实机复核。按 E01 第 116 项保留 Windows 与 Abaqus 的同模型双端截图、点号、读数及差异记录。

# E06AD　按节点预定义方向显示结果

[分段实录](index.html) · [模拟库](nodal.odb.mock.json) · [配套模型定义](nodal.inp) · [场副本](odb.e) · [节点](vectors.csv) · [节点张量](tensors.csv) · [单元形心](centers.csv) · [复算程序](../../tests/verify_nodal.py) · [自测结果](checks.txt)

## 操作与判据

1. [准备与取消](index.html#E06AD-01)　文件 → 打开，选择模拟双实例库。以四倍变形显示 Load 步首帧，选择符号 U1。打开结果 → 选项 → 变换，默认按全局方向显示节点结果。选“节点”，检查同名 INP 的 12 个节点提示。名称过滤器、列表、视口拾取、变形影响和刚体选项应禁用。点取消，读数不变。
2. [固定局部方向](index.html#E06AD-05)　再次选“节点”并应用，切换 U1、U2、U3。两个实例使用相同的节点编号。West-1 的节点 11 位于原点，圆柱径向 U1 由全局的 0.05 变为约 −0.05590170。East-1 的节点 11 使用球系。两实例的节点 81 采用相同部件内方向，但定位不同，首帧局部 U1 分别为 −0.025 和 −0.1。未设方向的四个节点沿用全局轴。
3. [换帧与切换模式](index.html#E06AD-07)　转到 Load 步 0.5。节点方向固定在初始位置，四倍显示只改变箭头起点。重开选项仍为节点模式。切换到用户指定的 Plate-45 后先取消，确认节点投影保留。再确定一次，全模型统一采用 Plate-45。切回节点。
4. [复数与张量](index.html#E06AD-10)　选反力 RF1，核对实部及谐波动画 90° 的负虚部。切换至未变形形状，节点张量 NT 显示三个直接分量。每个节点有三对箭头。再检查单元形心工程应变 E，恢复默认前后，单元材料方向、E 和 S 分量都应一致。
5. [异常与隔离](index.html#E06AD-15)　打开另一个配套文件重复定义 Tube 节点变换的库。选“节点”应提示重复变换，整套方向停用。再打开没有同名 INP 的第三个库，默认模式不继承前一库的选项。两个回退场景都核对第二帧全部 16 个节点的全局 U。检查原文件未改写，MCP 回读步帧、归档作业及模型版本，在交换面板执行只读自测。

## 独立复算

解压本地总包后在根目录运行 `python3 tests/verify_nodal.py`，需要 ncdump。复算按配套模型的几何位置和实例旋转推导各节点方向，比较 11 个状态的 176 条节点位移、反力、箭头与变形位置，96 个节点张量箭头、六个分量和 24 个单元形心符号。GUI 巡览过滤词为 `cae_ui_e06_nodal`，配套 CTest 为 `gmp_native_input`。模拟库为 JSON，配套 INP 是模型数据示例，不能直接提交求解。

## 依据与限制

- [Abaqus 结果变换](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm)说明默认、节点与用户指定模式的区别。[预定义节点方向](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEMODRefMap/simamod-c-transform.htm)和 [*TRANSFORM](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-transform.htm)说明定位、原始坐标与 R、C、S 三类变换。
- [FieldValue](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKERRefMap/simaker-c-fieldvaluepyc.htm)未保证普通节点矢量提供局部矩阵。本轮从 ODB 同目录同名的 UTF-8 `.inp` 读取变换卡，用 [OdbSet](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKERRefMap/simaker-c-odbsetpyc.htm) 中的实例和节点号匹配成员，部件和实例方向按实例定位转换。仅从原始节点位置计算一次，源库和输入文件均只读。
- 请使用该计算对应的原始 INP。实例名和节点集相同的其他版本仍可能给出错误方向。当前支持单行六个坐标的变换数据，不展开 INCLUDE、参数或脚本。无配套文件或无法完整解析时回退全局方向。内嵌节点四元数直读、复杂输入文件、真实 ODB 和 Windows 与 Abaqus 双端对照尚待验证。

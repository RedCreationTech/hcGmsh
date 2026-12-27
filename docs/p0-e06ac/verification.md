# E06AC　从视口选择结果坐标系

[逐段实录](index.html) · [模拟输入](pick.odb.mock.json) · [原始场副本](odb.e) · [节点与箭头](vectors.csv) · [独立复算](../../tests/verify_pick_axes.py) · [定向测试](checks.txt)

## 对照视频操作

1. [显示条件](index.html#E06AC-01)　文件 → 打开，选择双实例模拟库。选择 Load 首帧、四倍变形、符号 U1。打开结果 → 选项 → 变换。默认模式下无法点选轴，切换到用户指定，单击名称过滤器右侧的“从视口选择坐标系”。若没有可拾取的轴，检查过滤条件，并在结果树右键添加坐标系。
2. [会话轴](index.html#E06AC-05)　工具 → 坐标系 → 创建。用 (1.75,0.5,1)、(2.75,0.5,1)、(1.75,1.5,1) 建立圆柱系 Ring。回到用户指定，单击拾取按钮，再点 R 轴中段。列表选中 Ring，点取消，符号仍沿全局 X。
3. [隐藏与类型](index.html#E06AC-07)　结果树中右键用 Plate-45 替换，再添加 Sphere，保留 Tube 隐藏。三个库内轴的原点均为 (1,−0.5,0.25)。角度模式下点原点，只有球系 Sphere 可选，库内轴带星号。
4. [重叠候选](index.html#E06AC-09)　添加 Tube 后切换至用户指定。点空白处不提交。悬停原点，检查三组轴预亮。点击后从 Plate-45 开始，上一个回绕到 Tube，下一个回到 Plate-45。按 Esc 返回原列表并恢复原显示。输入 `Pl*` 回车，再点原点只会选中 Plate-45。
5. [确认与应用](index.html#E06AC-13)　清空过滤并回车，切换到角度模式。点击原点，在 Sphere 与 Tube 之间选择 Tube，点提示区“确定”。此时仅回填列表，点击结果选项“应用”才更新 U1。关闭对话框，重新添加 Sphere，重复选择，右键切换候选并用鼠标中键确认。
6. [切库与 MCP](index.html#E06AC-16)　在候选轮换中打开第二个数据库，旧提示和草稿应关闭。新库处于默认模式，无 Ring。核对源库未改写，选择 Load 步 0.5，通过 MCP 回读步帧、作业与模型版本，再在交换面板执行只读自测。

## 数值判据

在解压后的总包根目录执行 `python3 tests/verify_pick_axes.py`，需要 ncdump。GUI 定向过滤词为 `cae_ui_e06_pick_axes`，配套 CTest 为 `gmp_native_input`。

- 比较 16 个节点在初始、取消、待应用、应用及重新打开后取消五个状态下的 U、RF、变形位置、箭头和读数，共 80 条。前三个状态使用全局 U1，后两个状态取到 Tube 轴的半径差。Tube 轴平行全局 X。
- 原点节点的 U1 从 0.05 变为约 −0.03966644。半径差按实际位移计算，四倍变形图上的该点仍位于 (0.2,−0.1,0.16)。

## 依据与边界

[Abaqus 结果变换](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm)列出列表与视口两种入口、名称过滤和角度模式条件。[重叠对象选择](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-piccycle.htm)说明预亮、逐项轮换、右键菜单及中键确认。

本轮使用模拟 odbAccess 和本机 VTK 视口。按当前静态视口中显示的原点与轴线投影判断命中，采用边长 12 个 Qt 逻辑像素的方框，候选按结果列表顺序排列。名称标签不参与命中，未按实体遮挡剔除后方轴。窗口缩放、遮挡、真实 ODB 和 Windows 与 Abaqus 双端手感仍待核验。

# E06W　随节点运动的直角坐标系

[逐段录像](index.html) · [模拟输入](motion.odb.mock.json) · [原始六帧场](odb.e) · [坐标轴矩阵](triads.csv) · [节点和符号读数](motion.csv) · [复算程序](../../tests/verify_moving_frames.py) · [测试与 MCP 回执](checks.txt)

本轮使用模拟 odbAccess。录像中的 ODB 文件名指向巡览专用输入，实际运行只读转换、VTK 绘制、交互控件和 MCP 桥接。验收时请用带实数位移 U、转角 UR 和反力 RF 的真实 ODB 替换模拟输入。

## 视频验收步骤

1. [准备](index.html#E06W-01)　文件 → 打开，选择只读输出数据库。第 0 帧选择位移 U，变形放大四倍。绘图 → 符号 → 变形形状，选择 RF1。核对变形变量仍然是 U。
2. [三个节点](index.html#E06W-04)　工具 → 坐标系 → 创建，保留默认名称 CSYS-1，选择跟随三个节点和直角坐标系。依次拾取左侧上表面的 (0,0,1)、(2,0,1)、(0,1,1)。重复原点应提示重合。返回上一步可重选。
3. [真实变形与显示比例](index.html#E06W-06)　结果 → 选项 → 变换，用户指定 CSYS-1。默认勾选包括变形影响。切到第 1 帧，调整显示比例从四倍至一倍。轴线应贴合放大后的节点。左侧 RF1 保持 3.933054。
4. [关闭变形影响](index.html#E06W-09)　取消勾选并确认。模型仍显示变形，但计算采用初始方向。第 1 帧和第 2 帧左侧 RF1 均为 3。再勾选，检查正转和负转时的分量。
5. [共线与恢复](index.html#E06W-11)　第 4 帧人为构造共线。该帧没有唯一的三点坐标系，本程序提示回退默认方向，隐藏无效轴，下一帧恢复随动。请单独记录 Abaqus 对此异常的处理。
6. [圆弧三节点](index.html#E06W-12)　返回第 0 帧，创建 CSYS-2，选择跟随圆弧上的三个节点，依次点选与第 2 项相同的节点。原点为 (1,0.5,1)，第一轴从圆心指向第一个节点。应用坐标系，在第 1 帧检查两倍显示。
7. [单个节点](index.html#E06W-15)　返回第 0 帧，建立 CSYS-3，点右实例的 (2.3,0,1)。两个实例的节点号相同，转动方向相反。选用 CSYS-3 时，两侧都应按右侧转角分解。切换未变形形状再恢复默认变换。
8. [MCP](index.html#E06W-18)　回读 Load 步和步时间 0.5，检查模型版本、归档作业及交换面板握手和工具清单。全程没有提交求解作业。

## 复算

两实例的平面反力分别为 (3,4) 和 (−1,2)。设第一轴在全局平面的角度为 θ，左侧反力分量为 3 cos θ + 4 sin θ。箭头方向向量等于这一分量乘第一轴单位向量。只放大几何显示，不放大计算使用的位移与转角。

| 帧号 | 左侧转角 | 三节点 RF1 | 右侧单节点转角 | 切换到右侧轴后左侧 RF1 |
|---|---:|---:|---:|---:|
| 0 | 0° | 3 | 0° | 3 |
| 1 | 15° | 3.933054 | −15° | 1.862501 |
| 2 | 30° | 4.598076 | −30° | 0.598076 |

总包解压后，在根目录运行 `python3 tests/verify_moving_frames.py`，需要 ncdump。程序用平面复数运算独立核对两实例六帧的原始数据、16 个显示状态和 256 条节点及箭头读数。GUI 巡览过滤词为 `cae_ui_e06_motion`。配套 CTest 为 `gmp_native_input`。

## 参照和限制

按 Abaqus 手册核对[跟随三个节点](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescsys3nodes.htm)、[跟随圆弧上的三个节点](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescsys3nodescircle.htm)、[跟随单个节点](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescsyssinglenode.htm)及[变形影响开关](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm)。

测试输入为固定拓扑和实数场，转角采用弧度。这里只验证了绕 Z 轴的单节点转角。真实 ODB 与 Windows 双端、复数位移、相对刚体运动、柱面及球面变换、坐标系管理仍待验证或补齐。测试采用合成场，不能据此判断求解器的力学精度。

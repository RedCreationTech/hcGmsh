# E06AB　随动坐标系与刚体相对运动

[逐段实录](index.html) · [模拟输入](rigid.odb.mock.json) · [原始场副本](odb.e) · [节点和符号](vectors.csv) · [坐标轴](triads.csv) · [形心](centers.csv) · [独立复算](../../tests/verify_rigid.py) · [定向测试](checks.txt)

## 对照视频操作

1. [准备与拾取](index.html#E06AB-01)　文件 → 打开，只读载入双实例模拟库。首帧按四倍显示 U，绘图 → 符号 → 变形形状，选择 U1。工具 → 坐标系 → 创建，选跟随三个节点。依次点取 West-1 的 (0,0,1)、(2,0,1)、(0,1,1)。切至 Load 步 0.5。
2. [切换模式](index.html#E06AB-06)　结果 → 选项 → 变换 → 用户指定。固定轴 Plate-45 的刚体选项应禁用。选择 CSYS-1，检查两项默认关闭。先应用普通投影，再勾选“主变量”并应用。West-1 的刚体位移应归零，图形仍保留原运动。改选“主变量和变形变量”，检查前项自动取消，West-1 回到初始位置，East-1 保留相对运动。
3. [取消和倍率](index.html#E06AB-09)　重开时检查后项已勾选，试关后取消，图形和读数应保持。把四倍调为一倍。比例因子动画从零推进至一半，形状增量与箭头值同步缩放。结束后恢复一倍显示。
4. [云图](index.html#E06AB-12)　切换主变量 U2、Magnitude、COORD1，图例应带 (RT: CSYS-1)。在一倍图上，原位置加相对位移应等于复位坐标。切到 RF1，检查反力只按方向分解，不附加位移修正。
5. [平移与局部变形](index.html#E06AB-14)　回到 U1 符号。Load 步 1.0 是共同平移帧，两侧相对位移都为零。进入 Release 步首帧，检查 West-1 两个节点的局部伸长。切换工程应变 E 的全部直接分量，降低不透明度，检查复位后两个单元的形心和箭头方向。
6. [退化与恢复](index.html#E06AB-18)　Release 步 0.25 的三节点共线，随动轴隐藏，图例移除 RT，当前帧回退至全局显示。下一帧绕 X 轴旋转，自动恢复相对位移和坐标轴。切回首帧，用相同三点创建跟随圆弧的 CSYS-2，再用 East-1 的 (2.3,0,1) 创建跟随单节点的 CSYS-3。分别在 Load 步 0.5 核对偏心圆心和单节点转角 UR。
7. [退出与 MCP](index.html#E06AB-21)　关闭刚体变换，检查普通投影恢复，再选默认，确认读数回到全局坐标。核对源库未改写。用 MCP 回读 Load 步 0.5、归档作业及模型版本，再从交换面板进行只读自测，无新作业。

## 判据与复算

- West-1 的 (2,0,1) 在 Load 步 0.5 只调主变量时，U1 为零，四倍显示位置约为 (1.847407,1.990552,1.04)。同时调整变形变量后，U1 仍为零，位置回到 (2,0,1)。
- Release 步首帧，West-1 的 (2,1,0) 和 (2,1,1) 的 U1 均应为 0.08，该单元形心为 (1.02,0.5,0.5)。East-1 方向不同，用同一参考系去除整体运动后仍有相对位移。
- 解压总包后在根目录执行 `python3 tests/verify_rigid.py`，需要 ncdump。脚本直接读场副本，按已知平移及绕 Z 或 X 轴的转角独立逆变换，检查 16 组轴状态、256 条节点和箭头记录、12 个形心符号。GUI 过滤词为 `cae_ui_e06_rigid`，配套 CTest 为 `gmp_native_input`。

## 依据与边界

[Abaqus 结果选项](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm)给出两个作用范围与 RT 标识。[结果计算说明](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-resconceptcompute.htm)说明如何抵消节点随动坐标系的平移和旋转。[BasicOptions](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKERRefMap/simaker-c-basicoptionspyc.htm)给出默认关闭状态。

本轮使用模拟 odbAccess 和 VTK 实际渲染。取真实位移求随动轴当前姿态，把移动后的节点还原到初始姿态后减去原位置。两种模式采用互斥、可取消的勾选项。只对实数 U 和 COORD 进行位置修正，联动变形限 U。其他矢量仍按选定方向投影。退化帧回退、模长和符号图标记、COORD 约定、复数随动、曲线坐标、其他变形变量、多轴叠加及 Windows 与真实 ODB 双端尚需核验或补齐。

# E06Z　圆柱与球坐标的场结果变换

[分段实录](index.html) · [模拟输入](curved.odb.mock.json) · [场副本](odb.e) · [节点和箭头](vectors.csv) · [形心及张量](centers.csv) · [独立复算](../../tests/verify_curved.py) · [定向测试与 MCP](checks.txt)

## 按视频验收

1. [准备](index.html#E06Z-01)　文件 → 打开，载入双实例模拟库。主变量选 U，首帧显示四倍变形。绘图 → 符号 → 变形形状，选择 U1。记录箭头起点和方向。
2. [创建圆柱坐标系](index.html#E06Z-04)　工具 → 坐标系 → 创建。名称 Ring，运动选固定，类型选圆柱。依次输入 (0,0,0)、(1,0,0)、(0,1,0)，确认提示从原点到 R 轴，再到 R–θ 平面。
3. [变形影响](index.html#E06Z-05)　结果 → 选项 → 变换 → 用户指定，选择 Ring。先取消再勾选“包括变形影响”，比较 U1。切到 U2，确认每个箭头沿所在节点的局部圆周切线。
4. [球坐标和管理器](index.html#E06Z-08)　创建固定球坐标系 Ball，输入 (2.15,0.5,0.25)、(3.15,0.5,0.25)、(2.15,1.5,0.25)。管理器应显示会话中的 Ball 和 Ring。当前 ODB 中 Plate-45、Sphere、Tube 分别为直角、球、圆柱。切到 Ball，核对 U3 的方向和变形影响。
5. [随动球心](index.html#E06Z-11)　创建 Track，选跟随单个节点和球坐标。在四倍变形图上拾取 West-1 实例原位置为 (0,0,1) 的顶点，图上位置约为 (0.2,−0.1,1.16)。应用 Track 后，球心应位于 (0.05,−0.025,1.04)，East-1 按相对位置计算局部方向。
6. [库内坐标系与复数](index.html#E06Z-12)　改选带星号的 Tube，U3 对应全局 X。切到 Sphere、第二帧和 RF1。谐波推进至 90° 时，检查反力负虚部的径向投影。
7. [单元张量](index.html#E06Z-15)　在未变形形状上选择工程应变 E 的全部直接分量，降低不透明度并加长箭头。依次检查 Sphere、Ring、排除变形的 Ball 和默认方向。每个实体的六个面应显示同一个单元形心的分量，两个实例分别计算。
8. [MCP](index.html#E06Z-19)　回读 Load 步时间 0.5 和模型版本，核对原作业列表。交换面板执行只读自测。本轮没有提交作业。

## 数值复核

在解压的总包根目录运行 `python3 tests/verify_curved.py`，需要 ncdump。脚本直接读场副本，利用方位角和仰角独立构造基底，逐项对照 10 个节点状态的 160 条记录、4 个张量状态的 48 个符号及表面读数。GUI 过滤词为 `cae_ui_e06_curved`，配套 CTest 为 `gmp_native_input`。

- 方向 1、2、3 在圆柱坐标下依次为 R、θ、Z，在球坐标下为 R、θ、φ。库内 Tube 和 Sphere 的原点为 (1,−0.5,0.25)，零角径向、切向、极轴依次指向全局 Y、Z、X。
- 首帧原点位移为 (0.05,−0.025,0.04)。启用变形影响后，Ring 下 U1 约为 0.0559017，U2 为 0，箭头起点位于 (0.2,−0.1,0.16)。关闭变形影响后，该点在极轴上，本实现取零角方向，U1 为 0.05。
- 张量先按各实例的原局部轴还原，工程剪切在旋转前减半，输出时再恢复工程量。形心由原单元插值，计算方向只使用一次实际位移。箭头在世界坐标中绘制。

## 手册和待验项

对照 Abaqus/CAE 的[固定坐标系](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescsysfixed.htm)、[单节点随动](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescsyssinglenode.htm)、[结果变换](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm)和 [OdbDatumCsys 数据成员](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKERRefMap/simaker-c-odbdatumcsyspyc.htm)。

本轮用 macOS、模拟 odbAccess、Qt 菜单动作和控件事件，实际执行 VTK 绘图。请在 Windows 和有许可的 Abaqus/CAE 中用等效真实 ODB 复测。重点记录轴线及球心处的提示与取向、已存坐标系成员、拾取落点和分量符号。极轴处使用零角参考方向、球心处使用参考基底是本实现的选择，尚无双端一致性结论。复数位移驱动的方位变化、三节点及圆弧随动曲线轴的双端验证、壳面投影、角度变换、相对刚体运动和写回未覆盖。

# E06AA　节点角度变换

[分段实录](index.html) · [模拟输入](angular.odb.mock.json) · [原始场副本](odb.e) · [云图](contours.csv) · [符号](vectors.csv) · [独立复算](../../tests/verify_angular.py) · [测试记录](checks.txt)

## 验收步骤

1. [准备](index.html#E06AA-01)　文件 → 打开，载入双实例模拟数据库。主变量选择 U，显示首帧，变形倍率设为 4。绘图 → 符号 → 变形形状，先看 U1。
2. [比较切向投影与角度](index.html#E06AA-04)　工具 → 坐标系 → 创建，固定圆柱系 Seam。依次输入 (2.15,−0.01,0)、(3.15,−0.01,0)、(2.15,0.99,0)。结果 → 选项 → 变换，先按用户指定投影，选择 U2。再选“角度”，列表应只有 Seam、带星号的 Tube 与 Sphere。应用 Seam 后，图例显示 U2、rad 和 (AT: Seam)。
3. [拒绝与取消](index.html#E06AA-07)　输入 Plate* 并回车，直角坐标系不得进入角度列表。空选应用时提示选轴，原图不变。重新打开时应记住 Seam，试选 Sphere 后取消，读数仍与 Seam 一致。
4. [云图与模长](index.html#E06AA-09)　主变量选择 U2，检查图例与箭头的角度读数。切换到 Magnitude，查看原始位移长度。使用 Tube 查看 U1、U2、U3，依次为半径差、方位角差和轴向位移。
5. [球坐标](index.html#E06AA-12)　改用 Sphere，查看 U3 仰角变化，切至 Load 步 0.5。主变量改选 COORD，依次核对球半径、方位角与仰角。切换到 RF1，反力仍按全局方向显示且没有 AT 标记。
6. [恢复与自测](index.html#E06AA-15)　回到 U3 符号，检查局部方向。恢复默认后箭头沿全局 Z。MCP 回读 Load 步 0.5、模型版本和归档作业，在交换面板运行只读自测。本轮不提交作业。

## 复算判据

- 首帧 West-1 原点位移为 (0.05,−0.025,0.04)，四倍显示位置为 (0.2,−0.1,0.16)。在 Seam 下切向投影约为 0.02535650 个长度单位，角度差约为 0.01179386 rad。该点及另三个点跨越 ±π 分界，不应跳变近一周。
- 库内坐标系原点为 (1,−0.5,0.25)，局部基底依次沿全局 Y、Z、X。第二帧 West-1 原点在 Sphere 下的 U3 约为 −0.01888266 rad。COORD 三分量约为 1.02049008、−0.36120376 rad、−1.07993931 rad。
- 在总包根目录执行 `python3 tests/verify_angular.py`，需安装 ncdump。脚本从原始场副本独立读取位置、位移、坐标与反力，用复数比值的相位复核有符号角差，逐节点检查 11 个云图状态和 7 个符号状态。巡览过滤词为 `cae_ui_e06_angular`，定向 CTest 为 `gmp_native_input`。

## 依据与边界

[Abaqus 2025 结果变换手册](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm)规定角度选项使用圆柱或球坐标系，角分量以弧度显示，分量标注 AT 和坐标系名。[角度与常规变换示例](https://help-3dexperience.aesvietnam.com/English/MprUserMap/dsc-c-Results-Plotting.htm)用于区分径向位移与矢量投影。

本轮用模拟 odbAccess 和真实 VTK 绘图管线。只处理实数节点 U 和 COORD 的场分量。U 两端按同一当前坐标系取差，方位角差取主值，球面第三分量取仰角，极轴方位和球心仰角取零。以上约定、随动坐标、跨多圈与奇点行为仍需真实 Abaqus 双端确认。复数位移、其他距离场、视口拾取坐标系、刚体相对运动、历史曲线及表格的角度变换未覆盖。Windows 和真实 ODB 未验。

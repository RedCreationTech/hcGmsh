# E06AR　隐藏参考节点后继续使用随动坐标系

[分段录像](index.html) · [双实例模拟输入](../p0-e06w/motion.odb.mock.json) · [视口读数](anchors.csv) · [结果值规则](groups.xml) · [只读转换副本](odb.e) · [自测回执](checks.txt)

在可视化模块用一个实例定义局部坐标系，隐藏该实例，再用该坐标系查看另一实例的反力和位移。两侧节点号相同，转向相反。沿 Z 轴正俯视，使上下两层投影重合，检查是否选中距离相机最近的顶面节点。筛选时保留 TEMP 云图，打开「显示组 → 节点 → 结果值」，数值区间取目标值上下各 0.000005。以下数值只适用于本组模拟数据。

**如何核对点数**　正俯视时，上下两层的 8 个节点重叠成 4 个可见点，角度筛选的 2 个节点也会重叠成 1 个点。打开视口读数表，按 stage 列选 westAxis 或 angular。查看 count 和 z 列，同一对 x、y 坐标各有 z 为 0 和 1 的两行。要在视口中区分两层，可在筛选后略微旋转视角。

## 逐段验收

| 片段 | 操作与预期 |
|---|---|
| [01～04](index.html#E06AR-01) | 以只读方式打开，首帧变形倍率为 1。工具 → 坐标系 → 创建。依次选择 West-1 顶面的 (0,0,1)、(2,0,1)、(0,1,1)。共创建三套坐标系，分别为三节点直角轴 CSYS-1、圆心直角轴 CSYS-2 和三节点圆柱轴 CSYS-3。 |
| [05](index.html#E06AR-05) | 通过显示组只保留 East-1。在顶面 (2.3,0,1) 选节点 81 创建单节点随动轴 CSYS-4。后续检查其轴向是否一直跟随东侧转角。 |
| [06～08](index.html#E06AR-06) | 在 Load 步 0.5 帧打开「结果 → 选项 → 变换」，用户指定 CSYS-1，勾选包括变形影响。RF1 取 −0.448288，保存 East。东侧 8 点入选。显示倍率调到 2，轴的绘制位置改变，读数不变。恢复一倍，跳到下一帧应为空组，返回时恢复 8 点。 |
| [09～10](index.html#E06AR-09) | Release 步首帧反向旋转，旧区间清空。改选 −1.483564 找回东侧 8 点。下一帧三点共线，坐标轴隐藏。返回上帧后坐标轴和选区均恢复。 |
| [11](index.html#E06AR-11) | 回到 Load 步 0.5，改用 CSYS-2。三个定义点均已隐藏，外接圆心仍为 (0.866516, 0.721782, 1.01)。按 RF1 取 −0.578737 找到东侧 8 点。 |
| [12～13](index.html#E06AR-12) | 指定 CSYS-4，RF1 取 1.862501，保存 West。选中西侧 8 点，定义轴用的东侧节点随之隐藏。到 Release 步首帧后旧区间清空。按 3.933054 重选，应命中相同的西侧 8 点。 |
| [14～16](index.html#E06AR-14) | 回到 Load 步 0.5，选择「角度」和 CSYS-3。U2 取 −0.0088103 弧度，只选中东侧两点。分别切到 Load 步 1.0 和 Release 步 0.25，两次都应清空。第一种情况坐标系仍然有效，第二种情况三点共线，轴应隐藏。每次返回均恢复两点。 |
| [17～18](index.html#E06AR-17) | 重新指定 CSYS-1，重绘 East。确认东侧 8 点恢复，导出 East、West 的 XML 表达式。MCP 回读 Load 步 0.5，归档作业与模型修订号未变，交换面板只读自测通过。 |

## 复核方法

- 测试按输出数据库的原始行号追踪拾取的节点。正俯视时，顶面参考点初始高度为 1。记录表中每行列出求解帧序号、显示倍率、轴原点、第一轴、未变形节点坐标及实际分量。空组时保留一行轴状态，变换退化时轴数据记为零。
- 首个非零帧，西侧逆时针旋转 15°，东侧顺时针旋转 15°。东侧反力 (−1, 2, 1) 沿西侧第一轴的分量为 −cos(15°) + 2 sin(15°)。西侧反力 (3, 4, −2) 沿东侧第一轴的分量为 3 cos(15°) − 4 sin(15°)。圆柱角位移用同一个当前原点计算两个端点的方位角之差。
- 解压总包后在根目录运行 `python3 tests/verify_moving_groups.py`，按夹具中给定的转角复算四组轴、18 个状态、6 个空组、78 条点读数和两条 XML 规则。源码目录可按以下命令独立复跑两个用例。

```bash
for test in cae_ui_e06_moving_groups cae_ui_e06_rigid; do
  out=$(mktemp -d)
  GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER="$test" GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
done
```

操作依据为 Abaqus 的[三节点坐标系](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescsys3nodes.htm)、[圆心坐标系](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescsys3nodescircle.htm)、[单节点坐标系](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescsyssinglenode.htm)与[结果变换](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm)。本机使用模拟 odbAccess 与归档作业，未提交求解。隐藏定义点、空组、共线时的具体表现仍需 Windows 和 Abaqus 实机核对。本次按投影重合的两层节点核对前层拾取，重合容差为半个设备像素。复杂遮挡消歧、复数位移与转角、曲线轴单元投影和大库性能仍待验证。

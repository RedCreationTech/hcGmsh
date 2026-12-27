# E06AQ　按结果坐标系筛选显示组

[分段实录](index.html) · [模拟数据](projection.odb.mock.json) · [节点方向](projection.inp) · [视口读数](projected.csv) · [显示组定义](groups.xml) · [只读转换结果](odb.e) · [单元节点贡献](contributions.bin) · [自测回执](checks.txt)

在可视化模块打开双实例模拟库。保留 TEMP 云图，用「显示组 → 节点 → 结果值」指定筛选分量。每个目标值的上下限为目标值减、加 0.000005。用「结果 → 选项 → 变换」切换方向。先看节点是否正确进出选区，再对照读数表。空组应隐藏图例，恢复命中时应恢复图例。

## 逐段验收

| 片段 | 操作 | 预期 |
|---|---|---|
| [01～04](index.html#E06AQ-01) | 只读打开，选择 Load 步 0.5 帧。默认方向按 NT11 等于 4 筛选，再应用「节点」 | 默认全局值为 −8，选区为空。切到同名输入文件中定义的方向后，TUBE 的 4 个点重新出现 |
| [05](index.html#E06AQ-05) | 改筛 RF1 等于 8，保存为 Tips。选择默认方向后先取消，再次打开并应用 | 取消时保留 West-1 两点，应用后清空 |
| [06～08](index.html#E06AQ-06) | 用户指定 Plate-45，RF1 实部取 7√2，再改幅值并重选 10。筛选 E11 幅值 5，改回实部再选 4 | 反力两次均选中西侧 21 点，包含独立节点。应变两次均选中首点。切换复数形式后旧区间均清空 |
| [09～11](index.html#E06AQ-09) | 按单元节点 S11 等于 3.5 选点，换全局直角坐标。关闭区域边界，平均后取分量，筛选 4.5 并保存 Joint。改回 Plate-45，重选 6.25，再切换平均顺序 | 首单元 8 点先出现再清空。共享面 4 点在全局和斜轴下分别对应 4.5 和 6.25。该例两种平均顺序命中相同 4 点 |
| [12](index.html#E06AQ-12) | 恢复区域边界，按单元节点 V1 等于 3/√2 选点 | 西侧首单元的 8 点入选 |
| [13～14](index.html#E06AQ-13) | 选择圆柱系 Ring，U1 取 −0.080498。勾选「包括变形影响」，重选 −0.075046。再选球坐标 Ball，关闭变形影响并筛选 −0.126566 | 5 点 → 空组 → 同一列 5 点 → 西侧首点 |
| [15～17](index.html#E06AQ-15) | 切到「角度」。Ring 的 U2 取 0.102444，COORD2 取 −0.361204。Ball 的 U3 取 −0.018883 | 方位角差、终点方位角、仰角差分别命中 5、5、1 点。角度单位均为弧度 |
| [18～19](index.html#E06AQ-18) | 导出 XML，重绘 Tips 并应用节点方向。用 MCP 读取当前帧、归档作业并运行交换面板只读自测 | 两个西侧节点恢复，Load 步时间仍为 0.5，作业记录和模型修订号不变 |

## 独立复算

- Plate-45 第一轴平分 X 和 Y。反力实部为 (6+8)/√2，虚部为 (4−2)/√2，幅值为 10。首点工程剪切为 8+6i，换到斜轴后 E11 为 4+3i。工程剪切仅折半一次。
- 两侧材料方向不同。共享面全局 S11 的均值为 (5+4)/2，斜轴下为 (3.5+9)/2。表中单元节点行核对成员、坐标和温度，reading 留空。表面单元中心的值与单元节点贡献属于不同位置。
- Ring 和 Ball 原点为 (1, −0.5, 0.25)，局部轴依次沿全局 Y、Z、X。西侧首点相对原点的局部坐标为 (0.5, −0.25, −1)，位移为 (−0.05, 0.08, 0.1)。径向投影取位移与单位径向量的点积。角度位移取终点与起点角度之差，方位差归入一个周期内。

解压总包后在根目录执行 `python3 tests/verify_projected_groups.py`，核对 26 个状态、104 条点记录、76 条分量读数及两条 XML 规则。源码目录可复跑以下定向测试。

```bash
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_projected_groups GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
```

参考 [Abaqus 结果变换](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-restransform.htm)和[按结果值筛选](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgphlpselect.htm)。本轮使用模拟 odbAccess 和归档作业，未提交求解。上述数值对应本轮夹具。真实 ODB、Windows 与 Abaqus 实机、随动轴参考点隐藏、曲线轴单元分量、壳面投影、奇点规则、复杂分区及大库性能另行核验。

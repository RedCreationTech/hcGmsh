# E07AN 在草图中指定旋转轴

[分步实录](index.html) · [输入数据](axis.json) · [测试回执](checks.txt) · [跨 AI 手册](../MCP跨AI会话使用手册.md)

目标是让手工编辑和 MCP 共用同一条有方向的旋转轴。参考 Abaqus/CAE 的[旋转实体操作](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtsolidrevolvebtn.htm)。在这里用两点定义一条直线，箭头指向第二点。旋转使用延长后的整条轴线。实录使用隔离空工程，MCP 的操作由独立客户端发出。桌面部分通过 Qt 操作按钮和坐标框。

## 操作与判断

| 章节 | 操作 | 应看到的结果 |
|---|---|---|
| [01](index.html#E07AN-01) | 用 profile 在 XY 平面画两个圆 | 圆心 (9,2)、(15,10)，半径 2、3 mm |
| [02](index.html#E07AN-02) | 双击草图，单击直线下方的虚线箭头，依次输入 -14,-12 和 16,28，各按回车 | 出现斜虚线，箭头朝右上。闭合轮廓仍是两个圆 |
| [03](index.html#E07AN-03) | 撤销、重做，再尝试从 MCP 写入 | 只有构造线消失和恢复。写入返回 EDITOR_BUSY |
| [04](index.html#E07AN-04) | 取消桌面草稿，通过 MCP 向原草图预演并追加 axis，再尝试添加第二条 | 共三图元，两闭环，零开口或分支。第二条被拒绝，原轴编号保留 |
| [05](index.html#E07AN-05) | 用 forward 旋转 +180° | 两个半环的重心 Z 均为负 |
| [06](index.html#E07AN-06) | 沿同一轴用 reverse 旋转 −180° | 第二个部件的重心 Z 均为正，体积与第一个相同 |
| [07](index.html#E07AN-07) | 用 cross 将轴改到 y=2 | 穿过第一个圆，拒绝重建。核对模型版本、对象、文件清单、当前网格路径和修改标志不变 |
| [08](index.html#E07AN-08) | 用 horizontal 预演并提交水平轴 | 预演列出两个部件，正式提交后两个部件更新 |
| [09](index.html#E07AN-09) | 保存重开，重新取得写权限，打开草图 | 水平轴、草图编号、特征关联和体域名称保留 |
| [10](index.html#E07AN-10) | 取消查看，改用 vertical | 两个部件均绕 x=−1 的正向竖轴旋转 |
| [11](index.html#E07AN-11) | 用原 axis 恢复斜轴 | 体积与正反方向恢复 |
| [12](index.html#E07AN-12) | 再次双击草图 | 虚线箭头和两圆可继续手工编辑 |

## 独立验算

半环体积为 π²r²D，其中 D 为圆心到轴的垂直距离。表中顺序为小圆、大圆。两部件各自的体域名在改轴前后应保持一致。

| 轴 | D（mm） | 每件两体积（mm³） | 正转时两重心的 Z 符号 |
|---|---|---|---|
| 斜轴 | 10、10 | 40π²、90π² | 负、负 |
| 水平 | 10、18 | 40π²、162π² | 正、正 |
| 竖直 | 10、16 | 40π²、144π² | 负、负 |

从落盘 BREP 读取各实体的质量属性，核对体积和重心高度绝对值 2(D + r²/(4D))/π，反转时高度变号。MCP 返回的分体积也与计算值逐个核对。以 mm 和 mm³ 为单位，绝对误差均须小于 10⁻⁵。落盘显示网格另查两个体域均有四面体。

```bash
cmake --build build -j4 --target gmp_ise gmp_mcp gmp_native_session_test
ctest --test-dir build -R '^gmp_native_session$' --output-on-failure
d=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_axis_contract \
  GMP_SCREENSHOT_DIR="$d" ./build/gmp_ise
```

本例仅覆盖 XY 草图单条有向构造线和无螺距的基本旋转实体。多个候选构造线的选择、指定角度的构造线工具、螺距及面上旋转加工未在本例验证。Windows 与 Abaqus 对照见 [E01 第 159 项](../E01-Windows与Abaqus双端验收.md)。

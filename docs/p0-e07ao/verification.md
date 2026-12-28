# E07AO 多条构造线与旋转轴选择

[章节演示](index.html) · [示例输入](guides.json) · [测试回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

对照 Abaqus/CAE 的[基本旋转](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtsolidrevolvebtn.htm)、[水平构造线](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-skehorconstructbtn.htm)及[指定角度构造线](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-skeangconstructbtn.htm)。所有坐标用毫米，角度用度。演示从新建旋转部件的草图开始。工具组由 Qt 激活，选轴用视口鼠标事件，后半程由独立 MCP 客户端接手同一个工程。

## 按章节复测

| 章节 | 操作 | 核对 |
|---|---|---|
| [01](index.html#E07AO-01) | 新建三维可变形实体 Oblique，选择旋转，近似尺寸 60 | 竖直构造线穿过原点，无实体轮廓 |
| [02](index.html#E07AO-02) | 打开虚线图标的下拉菜单，选择水平构造线，输入 0,-12 后回车 | 第二条虚线水平穿过 y=−12 |
| [03](index.html#E07AO-03) | 选择指定角度构造线。先输无效字符，再输入 −45，回车，输入 0,-5 并回车 | 无效输入不落线。斜线从左上延伸到右下 |
| [04](index.html#E07AO-04) | 用圆工具输入圆心和圆周点。第一对为 (10,4)、(12,4)，第二对为 (18,10)、(21,10)。点完成，再点圆边 | 两个闭环，三条构造线。点圆边仍停在选轴步骤 |
| [05](index.html#E07AO-05) | 取消选轴，检查草稿。再点完成，在 (−14,9) 附近点斜线，转角设为 180°，确定 | 取消保留全部五个图元。选中斜线后才进入角度对话框 |
| [06](index.html#E07AO-06) | 让 MCP 回读这张草图，尝试省略轴编号、用圆编号及小数编号 | 三次均拒绝。版本、对象、当前显示网格路径、修改状态和特征文件清单不变 |
| [07](index.html#E07AO-07) | 同张草图绕水平构造线旋转 180° | Horizontal 使用水平轴 |
| [08](index.html#E07AO-08) | 同张草图绕默认竖轴旋转 180° | Vertical 使用竖轴。三个部件共用一张草图，各有两个体域 |
| [09](index.html#E07AO-09) | 水平线移到 y=4 | 水平线穿过小圆圆心，报告 Horizontal 对应特征失败，整个更改回滚 |
| [10](index.html#E07AO-10) | 预演后将水平线移到 y=−8 | 预演列出三件，提交后只有水平旋转件体积改变 |
| [11](index.html#E07AO-11) | 保存重开并恢复写权限。将斜线改为 −30°，保持通过 (0,−5) | 三项选轴关联和六个体域名保留，只有斜轴旋转件体积改变 |
| [12](index.html#E07AO-12) | 用示例 profile 预演后另画一张 Directions | 回读三个候选编号、两个闭环、零开口和分支，不自动指定唯一旋转轴 |

## 体积复核

每个半环体积为 π²r²D，D 为圆心到对应轴线的垂直距离。用 cae_part_faces 按体域名称读取分体积，和下表代入计算的结果比较，绝对误差小于 10⁻⁵ mm³。

| 特征轴 | 小圆 D，r=2 | 大圆 D，r=3 |
|---|---:|---:|
| 初始斜轴 −45° | 19/√2 | 33/√2 |
| 初始水平轴 | 16 | 22 |
| 竖直轴 | 10 | 18 |
| 水平轴上移 4 mm | 12 | 18 |
| 斜轴改为 −30° | 5 + 9√3/2 | 9 + 15√3/2 |

```bash
cmake --build build -j4 --target gmp_ise gmp_mcp gmp_native_session_test
ctest --test-dir build -R '^gmp_native_session$' --output-on-failure
d=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_construction_contract \
  GMP_SCREENSHOT_DIR="$d" ./build/gmp_ise
```

本例使用未旋转 XY 网格，按两个记录点之间的可见虚线拾取，旋转运算使用延长后的轴线。旋转网格、重合构造线消歧、螺距及空间路径未覆盖。Windows 和 Abaqus 实机对照见 [E01 第 160 项](../E01-Windows与Abaqus双端验收.md)。

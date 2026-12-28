# E04L · 相邻区域的六面体主导与楔形扫掠

[分段实录](index.html) · [几何](shape_sweep.geo) · [二次网格](shape_sweep.msh) · [定向测试与 MCP](checks.txt)

## 逐步复测

1. 导入 shape_sweep.geo。两个长方体各为 30 × 20 × 10 mm，在 X = 30 处共面。进入网格模块，种子 → 部件，尺寸设为 5，应用并确定。
2. 网格 → 控制，选左区，中键结束，选 Hex-dominated 和扫掠，确定。右区单独选 Wedge 和扫掠。两个区域都沿厚度方向扫掠。
3. 再次打开网格控制，全选并按中键。形状应提示“多个形状”，此时无法直接确定。试选统一楔形后取消。后续网格应保留左区的六面体主导设置。
4. 网格 → 单元类型，右区单独选择二次。检查共用边界提示和禁用的确定按钮，取消。重新点选右区，按住 Shift 加选左区，中键完成，统一改为二次。切换 Hex 与 Wedge 页签，应分别显示 HEX27、WEDGE18。确认后生成部件网格。
5. 网格验证，先选整个部件，再分别选左区、右区，按下表核对统计。关闭验证后执行 MCP 只读自测，核对独立进程握手、工具清单、会话、对象与版本。

| 范围 | HEX27 | WEDGE18 | 合计 | 体积 mm³ |
|---|---:|---:|---:|---:|
| 左区 Left | 58 | 8 | 66 | 6,000 |
| 右区 Right | 0 | 128 | 128 | 6,000 |
| 整个部件 | 58 | 136 | 194 | 12,000 |

## 连接检查

在仓库或离线总包根目录运行 `python3 tools/verify_e04_shapes.py`。脚本直接读 MSH 2.2，按物理组和坐标检查单元归属，按有向底面积和层高复算体积。在 X = 30 的界面上，逐面比对四个角点、四个边中点和一个面心的节点编号。录制网格共有 8 对六面体与楔形交界面，45 个共享节点，总面积 200 mm²。几何坐标相同但编号不同也会判为失败。

其他 Gmsh 版本可能生成不同数量。验收时核对左区以六面体为主、右区全为楔形、两区体积、二次节点及共面连接。不要按整件六面体占比判定左区。MCP 测试只核对接口状态，网格连接由独立脚本验证。

## 对标与边界

依据 Abaqus/CAE 2026 [网格控制](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnattributescontrols.htm)、[形状选择](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnattributesshape.htm)及[单元类型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnattributestype.htm)。在 Abaqus 端可建 60 × 20 × 10 mm 实体，沿 X = 30 切分后复测。按 E01 第 127 项记录两端可选项、提示、单元公式、节点数和连接差异。

本机验证范围为 macOS 上等截面、同向、同层高的平移扫掠。HEX27 和 WEDGE18 是 Gmsh 网格类型，未验证 Abaqus 求解公式。共边混阶、异向扫掠、自由四面体过渡与 Windows 和 Abaqus 双端实测待核。

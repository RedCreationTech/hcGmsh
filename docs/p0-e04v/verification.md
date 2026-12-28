# E04V · 按角度选中整圈孔边和孔壁

[操作实录](index.html) · [复测工程](split_rims_project.zip) · [原始几何](split_rims.geo) · [参考网格](split_rims.msh) · [检查记录](checks.txt)

## 先试一次扩选

导入 split_rims.geo。左半部有圆孔，右半部有椭圆孔，每个孔的上缘都由四条弧组成。进入网格模块，选择 **种子 → 边**。在底部提示区将选择方法从“逐个”切换到“按角度”，输入 5°，单击圆孔上缘的一段。整圈四条弧应高亮。按住 Shift 点另一孔加选至八条边，再按住 Ctrl 点椭圆孔上缘，剩下四条圆弧。

Abaqus/CAE 的[播种选区](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-mgnconcseedtowhat.htm)与[按角度选择](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picbyangle.htm)用于核对交互。相邻几何的转角小于输入值时继续扩选。这里以 CAD 公共顶点处的切线判断边的转角，以公共边上三处法向判断面间转角。输入范围为 0°～90°。遇到奇异导数时停止该方向的扩选。

## 逐段复测

1. [第 1～3 步](index.html#E04V-01)　部件种子设为 3 mm，网格控制中全选两区，选择六面体主导、扫掠。重新定义路径，左区向上，翻转右区，确认两区共享分层。
2. [第 4～8 步](index.html#E04V-04)　用“逐个”和 0° 分别点圆孔上缘，均只选一段。改成 90° 后点同一位置，选中四段，直角处停止。按上述方法加选再移除整圈椭圆弧。过滤器切到“面”，设为 5°，点椭圆孔内壁，应选中四个面、共十二条不同的边。切到“体”，角度选项隐藏，取消本次选择。
3. [第 9～12 步](index.html#E04V-09)　按 5° 扩选两个上孔缘，中键完成。按数量每条分四段，统一指定位置为 22%、68%，相邻尺寸比上限为 2。重选椭圆孔，每条改成五段。混选两孔，预览 23%、65% 后取消，原值应保留。
4. [第 13～19 步](index.html#E04V-13)　右侧厚度边分五层，指定 18%、68%。左侧试设 21%、71%，再试双向偏置。两次冲突都应阻止确定。取消，在网格控制中试设自底向上四层，应提示与五层冲突。改为五层后切回扫掠，保存重开。工程内应只保留八条原始弧和一条厚度边的指派。
5. [第 20～23 步](index.html#E04V-20)　全选两区，指定二次单元，生成网格。网格验证先检查整件，再看左区。打开 **工具 → MCP Live Bridge**，保持编辑权限关闭，从“交换”运行 MCP 只读自测。检查独立进程的握手、工具列表、会话、版本和两个对象。

## 实测网格

精确弧长位置和指定层位属于 GMP-ISE 扩展。弧长按每条弧的黄色箭头单独量取。下表列出角点，不含二次中间节点。

| 区域 | 每条弧的相对位置 | 每圈分段 | HEX27 | WEDGE18 |
|---|---|---:|---:|---:|
| 左区圆孔 | 0%、22%、45%、68%、100% | 16 | 650 | 200 |
| 右区椭圆孔 | 0%、22%、45%、68%、84%、100% | 20 | 620 | 200 |

两区层面高度均为 0、1.8、4.3、6.8、8.4、10 mm。40 对界面共用 187 个节点，面积为 240 mm²。复算脚本读取导出的 MSH，独立积分椭圆弧长，核对各层位置、单元类型与共享节点编号。

## 从已保存工程复测

解压复测工程，保留 split_rims.geo 和隐藏的 .work 目录。使用 gmp_ise.exe 打开 SplitRims.gmp.yaml，可从第 20 步开始。执行只读自测时保留同版 gmp_mcp.exe。复算命令在仓库根目录执行。

```bash
python3 -B tools/verify_e04_bores.py --split docs/p0-e04v/split_rims.msh
python3 -B tools/verify_e04_bores.py --pins docs/p0-e04u/pinned_sweep.msh
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=mesh_ui_e04_split_rims GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=mesh_ui_e04_pinned_sweep GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
```

本轮在 macOS 实测等截面平移扫掠和几何边、面播种，未提交求解。按特征边选择、复杂曲面转角、跨段统一弧长、变截面孔壁及 [E01 第 138 项双端验收](../E01-Windows与Abaqus双端验收.md)仍待核对。

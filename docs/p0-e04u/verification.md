# E04U · 双孔弧长定位与五层反向扫掠

[操作实录](index.html) · [完整复测工程](pinned_sweep_project.zip) · [几何](pinned_sweep.geo) · [参考网格](pinned_sweep.msh) · [检查记录](checks.txt)

## 双端对照范围

依照 Abaqus/CAE 的[指定扫掠路径](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnattributessweeppath.htm)与[扫掠原理](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-mgnconcmeshingswept.htm)，检查选择体、设置楔形扫掠、重新定义路径、接受或翻转方向，以及轮廓沿路径复制。[种子约束](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnseedconstraintedge.htm)控制单元数量。精确弧长定位、黄色方向箭头和指定层位是 GMP-ISE 扩展，单独记录实测。

## 从几何开始

1. [第 1～3 步](index.html#E04U-01)　导入 pinned_sweep.geo，在网格模块将部件种子设为 3 mm。网格控制全选左右体，指定楔形与扫掠。点击重新定义扫掠路径，接受左区向上，翻转右区后确认。应显示反向路径共享分层提示。
2. [第 4～7 步](index.html#E04U-04)　种子 → 边，点圆孔上缘，按 Shift 加选椭圆孔上缘，中键完成。两边按数量各 16 段。“指定节点”选择统一指定位置，填写 17%、62%，相邻尺寸比上限为 2。按下表核对黄色箭头。单独重选椭圆改为 20 段。再选两边，预览修改为 23%、65%，取消。重选后仍为 17%、62%。
3. [第 8～11 步](index.html#E04U-08)　选右侧厚度边 (60, 0, 8)，分 5 段，勾选按弧长指定节点，填 18%、68%，相邻尺寸比上限为 2。再选左侧厚度边 (0, 0, 2)，也分 5 段，试填 21%、71%，应显示位置冲突。取消勾选并试设双向偏置，确认提示偏置与层位冲突。两种情况都不能确定。取消退出。
4. [第 12～14 步](index.html#E04U-12)　网格控制全选两体，试选自底向上，4 层与路径的 5 段冲突，改为 5 层后可确定。切回扫掠，再确定。保存后重开，应只保存三条原始边，沿层复制的边不作为额外局部指派。
5. [第 15～18 步](index.html#E04U-15)　全选两区，改成二次单元，生成网格。网格验证先检查整个部件，再检查左区。开启 MCP Live Bridge，保持写入关闭，在“交换”里运行只读自测。

## 实际位置和网格

| 原始边 | 弧长起点及方向 | 验收结果 |
|---|---|---|
| 圆孔上缘 | 从 (20, 12, 10) 向 +Y，俯视逆时针 | 每个层面 16 段，沿原边量得 17%、62% |
| 椭圆孔上缘 | 从 (52, 12, 10) 向 −Y，俯视顺时针 | 每个层面 20 段，沿原边量得 17%、62%。若按逆时针量，等效值为 38%、83% |
| 右侧厚度边 | 从 (60, 0, 0) 向 +Z | 两区共同的层面高度为 0、1.8、4.3、6.8、8.4、10 mm |

左区 1,370 个 WEDGE18，右区 1,360 个。两区堆叠方向相反，40 对共享面共用 187 个节点，界面总面积 240 mm²。圆孔与椭圆孔分别有 80、100 个孔壁面。核验脚本逐层比较对应角点，在层面和层中检查二次节点，对圆和椭圆分别积分求弧长。体积按孔周弦线构成的多边形计算。

## 直接复测

解压工程包，保留同目录的 pinned_sweep.geo 与 .work。打开 PinnedSweep.gmp.yaml 即可从第 15 步开始。请在副本上生成网格，避免覆盖参考文件。工程中的输入文件用于保存和重开，本例没有提交求解。

在仓库根目录执行以下命令。第一条复算本批网格，第二条复算此前的等距四层偏置网格。其后为两项定向巡览。

```bash
python3 -B tools/verify_e04_bores.py --pins docs/p0-e04u/pinned_sweep.msh
python3 -B tools/verify_e04_bores.py docs/p0-e04q/bore_sweep.msh
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=mesh_ui_e04_pinned_sweep GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=mesh_ui_e04_bore_sweep GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
```

macOS 实测仅覆盖等截面直线平移、单条闭合孔边、二次楔形及 MCP 只读交接。六面体主导组合、多段孔边、变截面、不同层位之间的过渡和 E01 第 137 项双端验收待核。

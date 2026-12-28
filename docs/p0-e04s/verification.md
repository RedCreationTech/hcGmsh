# E04S · 多边播种时分别保留尺寸、偏置和约束

[分步视频](index.html) · [完整工程](mixed_seeds_project.zip) · [几何文件](mixed_seeds.geo) · [参考网格](mixed_seeds.msh) · [自测记录](checks.txt)

Abaqus/CAE 在选中参数不同的边时，允许对[偏置和尺寸](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnedgebiasedbtn.htm)与[约束](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnseedconstraintedge.htm)分别选择 As Is。这里对应“保持原设置”。新局部种子默认部分约束，允许增加单元数量。已有自由约束继续沿用。

## 跟随录像从头复测

1. [第 1～6 步](index.html#E04S-01)　导入 mixed_seeds.geo，部件种子取 5。将左右两区设为楔形扫掠，左区向上，右区反向。选择“种子 → 边…”，点右区上边靠右位置 (54, 0, 10)，中键完成。按数量 8 段、单向、偏置比 4。在约束页核对默认部分约束，改为自由并确定。另选厚度边 (60, 0, 8)，按尺寸 0.86～3.44、双向、中心加密，约束固定。核对为 5 段。
2. [第 7～9 步](index.html#E04S-07)　点上边，按 Shift 加选厚度边，中键完成。核对方法、偏置、约束均可各自保持。试用数量 7，点应用，再切回保持。到约束页改为部分约束，应用后取消。重新打开仍应是原有两组参数。
3. [第 10～12 步](index.html#E04S-10)　只改数量为 7，确定。上边仍为单向和自由，厚度边仍为双向中心加密和固定。分别重选，恢复上边 8 段和厚度边按尺寸 0.86～3.44。
4. [第 13～16 步](index.html#E04S-13)　再次多选，只把约束改为部分约束。确定后重选，保持方法，指定双向偏置。点“选择反向边…”，只点厚度边，中键完成。确定后保存，关闭并重开。核对下表。
5. [第 17～20 步](index.html#E04S-17)　全选两区，设为二次单元，生成网格。用“验证”依次检查整件和左区。开启本机 MCP 桥，保持写权限关闭，从“交换”启动只读自测，核对工程、对象和版本。

| 重开后的边 | 方法 | 段数 | 偏置比 | 加密位置 | 约束 |
|---|---|---:|---:|---|---|
| 上边 | 按数量 | 8 | 4 | 两端 | 部分约束 |
| 厚度边 | 按尺寸 0.86～3.44 | 5 | 4 | 中心 | 部分约束 |

## 直接检查结果

将工程包解压到空目录，保留 .work 及同目录的几何。打开 MixedSeeds.gmp.yaml 即为第 16 步，网格生成请用副本。随附输入文件为占位文件，本例不提交求解作业。

在仓库根目录执行以下命令。第一条复用 E04P 网格校验器的双向分布判据。后两条为两个定向用例。

```bash
python3 -B tools/verify_e04_bias.py --double docs/p0-e04s/mixed_seeds.msh
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=mesh_ui_e04_mixed_seeds GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=mesh_ui_e04_seed_sets GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
```

macOS 实测左区 320、右区 370 个 WEDGE18，体积各 6000 mm³。20 对共享面共用 99 个节点，面积合计 200 mm²。检查器从网格坐标复算两种加密方向及比例。几何集回归核对三个集迁移、19 条边去重、重新播种及失效引用拒绝。两次 MCP 自测只覆盖桌面只读交接。

指定节点仍需逐边编辑。批量替换会影响指定节点时，界面提示单独处理。跨实例、孤立网格与 Windows 和 Abaqus 的实机对照另行验收，见 E01 第 135 项。

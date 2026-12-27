# E06AN　显示组的张量不变量与平均顺序

[分段实录](index.html) · [模拟输入](tensors.odb.mock.json) · [转换结果](odb.e) · [单元节点贡献](contributions.bin) · [视口读数](values.csv) · [保存的显示组](groups.xml) · [测试回执](checks.txt)

录像使用的[起始工程](../p0-e06n/domains.gmp.yaml)仅有一份合成归档作业和[配套场](../p0-e06n/domains.e)，没有可提交的建模定义。左侧工作流提示缺项属样例范围。这里通过模拟接口另开两实例结果，检查筛选前后原作业与模型修订号保持不变。

## 为什么同一个共享面会得到 8 和 √19

在 Load 步 0.5，West-1 中编号 31 和 41 的实体单元共享 x = 0.5 的四个节点。两个单元分属不同截面，第二个单元的局部坐标绕 Z 轴旋转 90°。把两个单元在共享面上的应力都写到全局坐标后，对角分量分别是 (8, 2, 2) 和 (4, 14, 4)，剪切分量为零。这里使用单元节点外推值，模拟库特意设置了不同的形心值。

- **平均前计算**会先得到 Mises 6 和 10。关闭截面边界且阈值允许合并时，两者平均为 8。
- **平均后计算**会先将两个张量转换到同一方向再平均，对角分量变为 (6, 8, 3)。Mises 是 √19，约为 4.358899。此模式不使用平均阈值。
- 两个方向的平均局部坐标旋转了 45°。在这个方向提取 S11，结果是 7。原始分量顺序特意打乱，按分量名查找。

## 跟随录像复测

| 片段 | 操作 | 预期结果 |
|---|---|---|
| [01～03](index.html#E06AN-01) | 文件 → 打开，只读打开模拟库。主变量选 TEMP，选择 Load 步 0.5。工具 → 显示组 → 创建 → 单元 → 结果值 → 场输出，选择 S 的 Mises，范围 7.9999～8.0001。另存为 First | 初始显示两个实例、40 个相连节点。默认保留截面边界，范围内无单元，空组隐藏图例 |
| [04～05](index.html#E06AN-04) | 结果 → 选项 → 计算。启用节点平均，取消区域边界，选择平均前。阈值依次设为 75%、1%、100%，分别应用 | 命中两单元、空组、两单元。视口保持用 TEMP 着色。共享面两侧差值 4，全模型范围 314，故 1% 不合并 |
| [06～07](index.html#E06AN-06) | 选平均后，检查阈值禁用，取消。重新进入，平均前阈值改为 0 并应用。再选平均后并应用 | 取消保留两个单元。0% 不平均，First 为空。改为平均后时保留 0 的输入值但不使用，First 仍为空 |
| [08～09](index.html#E06AN-08) | 改用节点 → 结果值 → S 的 Mises，范围 4.35880～4.35900，另存为 Joint。开关截面边界，切至下一帧并返回 | 关闭边界时显示四个共享节点。开启边界或切至下一帧后清空，恢复原设置与原帧后四点重现 |
| [10～12](index.html#E06AN-10) | 依次按下表的数值筛选。按目标值上下各约 0.0001 设置范围 | 最大主值同时命中 x = 0 的四个西端面节点和四个共享节点。其余指标只命中四个共享节点 |
| [13～14](index.html#E06AN-13) | 选 S11，范围 6.999～7.001。改选 V 合量，范围 1.999～2.001 | 两次都得到四个共享点。相反方向的 6 和 10 先作矢量平均，所得合量为 2 |
| [15～16](index.html#E06AN-15) | 节点场 E 选择 Mises，范围 6.928～6.929。再选择原始 E12，范围 8～8。试选 S 后取消 | 两次都命中 West-1 的首个节点。工程剪切 8 在计算不变量时减半，原始 E12 仍为 8。只列各帧共有的 Mises 和六个原始分量，取消保留 E12 |
| [17～18](index.html#E06AN-17) | 保存显示组到 XML，绘制 Joint，删除后重新加载。先绘制 Joint，切回平均前并恢复 75%，再绘制 First | Joint 先有四点，切换后清空。First 恢复两个单元，共 12 个相连点和 10 个外表面。XML 记录条件，平均顺序取当前会话设置 |
| [19](index.html#E06AN-19) | 交换 → MCP 只读自测 | 回读 Load 步 0.5、原归档作业和模型修订号。核对握手、工具清单、会话与对象一致性 |

| 指标 | Mises | Tresca | 压力 | 第三不变量 | 最大主值 | 中间主值 | 最小主值 |
|---|---|---|---|---|---|---|---|
| 共享面先平均再计算 | √19 | 5 | −17/3 | −∛28 | 8 | 6 | 3 |

## 如何独立核对

前两项从仓库根目录执行。第三项也能在解压后的总包根目录执行，需要 Python 3 和 NetCDF 的 ncdump。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_invariants GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
python3 -B tests/verify_tensor_groups.py
```

[复算脚本](../../tests/verify_tensor_groups.py)按模拟输入独立枚举两个实例的端面及共享面，直接从全局对角应力求主值，不调用应用的张量算法。检查 27 个状态下的 146 条显示点读数，包含坐标、温度和位移，逐项核对六帧的 6144 个贡献数据项、252 个原始工程剪切值和两条 XML 条件。贡献文件各帧按压力、六个应力分量、两个局部轴的六个分量、三个矢量分量排列，各列包含 64 个大端双精度数。

## 手册依据与验收边界

- Abaqus/CAE 2025 的[结果值选择](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgphlpselect.htm)、[平均原理](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-resconceptaverage.htm)和[结果选项](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-resaverage.htm)用于核对筛选、区域边界、计算顺序和阈值。
- [FieldOutput](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKERRefMap/simaker-c-fieldoutputpyc.htm)用于核对可用不变量和工程剪切。[应力不变量约定](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEMODRefMap/simamod-c-conventions.htm)用于核对压力符号、Mises 和第三不变量。
- 本轮在 macOS 用[模拟接口](../../tests/odb_fixture_launcher.py)驱动[只读转换程序](../../tools/cae_odb_reader.py)。JSON 只是测试输入，不能直接在 Abaqus 打开。没有发起新求解。真实 ODB 需在有授权的环境另验。
- 当前覆盖完整实数三维对称张量和有完整单元节点贡献的实体场，计算页设置仅作用于显示组筛选。平均方向通过对局部基矩阵之和求最近旋转得到。退化或大角度分散方向、复杂分区、复数、壳和截面点、用户变换坐标下的筛选及 Windows 与 Abaqus 双端行为待核。XML 为项目会话格式。

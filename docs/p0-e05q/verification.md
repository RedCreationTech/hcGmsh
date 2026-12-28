# E05Q　按步切换压力与变幅力偶

[分段实录](index.html) · [测试回执](checks.txt) · [逐帧平衡](balance.txt) · [输入](model.i) · [网格](bar.msh) · [时程](history.csv) · [场结果](field.e)

## 如何复测

在工程副本中使用三维线弹性杆件，单位 m、N、s。长度 1，截面 0.05 × 0.05，左端三个平移自由度固定，弹性模量 30 GPa，泊松比 0.2。初始温度和无应力温度均为 293.15 K。三步 Push、Tip、Release 各 2 s，每秒采样。Ramp 用步时间定义，从 (0,0) 到 (2,1)。巡览预置材料、网格、支座、输出请求、分析步和幅值。实录从打开分析步管理器开始。

| 片段 | 操作和预期 |
|---|---|
| [01～03](index.html#E05Q-01) | 选连续求解和按步切换。去载荷模块创建 Press，选择 Push、压力全分量和 right 面。分布选总力，输入 100，选择 Ramp。初始面积 0.0025 m²，压力系数 40000 Pa。 |
| [04～06](index.html#E05Q-04) | 在 Tip 停用。检查 Release 空白且不能编辑或激活。回到 Tip 激活，Tip 和 Release 都恢复传递。再在 Tip 停用。 |
| [07～09](index.html#E05Q-07) | 在 Tip 创建 Corner。区域 concrete，节点 7，三个分量依次输入 120、−20、30 N，幅值 Ramp。在 Release 停用。 |
| [10～12](index.html#E05Q-10) | 在 Tip 创建 Twist。选节点 7 和 5，绕 Z 轴 0.5 N·m，幅值 Ramp。在 Release 停用。节点 7 和 5 相距 0.05 m，满载时分别施加 −10 N 和 +10 N 的 X 向等效力。 |
| [13～15](index.html#E05Q-13) | 保存并重开。检查 Press 仅在第一步有效，Corner 和 Twist 仅在第二步有效。作业管理器中新建 Balance，完整分析，提交。 |
| [16～18](index.html#E05Q-16) | 打开结果，含初始帧共七帧。查看 left_reaction_x 与 left_reaction_y。第一步 X 反力约为 50、100 N，第二步为 −60、−120 N，Y 反力为 10、20 N，末步归零。 |
| [19](index.html#E05Q-19) | 执行独立 MCP 只读自测。巡览另经桌面 RPC 将 Steps 的对象 ID 与三项 Loads 的起始步和停用记录对应，核对幅值、总力及作业编号。 |

## 实测结果

本次实算的最大力不平衡为 4.608 × 10⁻¹⁰ N，最大力矩不平衡为 6.522 × 10⁻⁹ N·m。第 4 秒支座三向反力为 (−120, 20, −30) N，绕原点力矩为 (−2.5, 24, 25.5) N·m。第五和第六秒的三向反力绝对值均小于 10⁻⁹ N。

## 独立核算

在仓库或总包根目录运行以下命令。只读复核需 Python、NumPy 和 netCDF4，无需访问计算节点。

```bash
python3 tests/e05_point_balance.py --pressure docs/p0-e05q/history.csv docs/p0-e05q/field.e
```

独立脚本从 Exodus 的 TET4 连通表找出右端面三角形。按变形后坐标计算面积向量，法向朝外，每个顶点分配三分之一的压力合力。第二步按坐标定位两个角点，独立叠加集中力和力偶。逐节点比较残差场并将左端合力与 CSV 对照。对未变形坐标原点取矩，检查合力、合力矩、端部约束和末步位移。压力由初始面积换算，求解中受力面会变形，合力允许有微小变化。

## 执行范围

- `ctest --test-dir build -R '^gmp_native_input$' --output-on-failure` 额外核对停用后在第三步换面并施加负总力的输入，以及缺面积时禁止生成。该换面分支未做实算。
- 桌面巡览需要有图形环境、可执行的 hc_moose-opt 或等价启动器。设置 `GMP_E05_SOLVER` 为绝对路径，设置 `GMP_TOUR_STEP_FILTER=cae_ui_e05_load_balance`、`GMP_TOUR_REAL_CLICKS=1`、`GMP_SCREENSHOT_DIR` 为新目录，运行 `./build/gmp_ise`。此项会实际求解。也可在隔离目录将 model.i 和 bar.msh 放在一起运行 `hc_moose-opt -i model.i`。
- 本次由 macOS 作业管理器调用本地启动器，经 SSH 在 138 节点单进程运行，核对两端输入和网格摘要。未走 LIMS 队列。自动巡览用 Qt 点击、输入框赋值和程序读回。
- 对照 [Abaqus 压力](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorspressure.htm)、[步间状态](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-intstepchangestatus.htm)、[集中力](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorsconcforce.htm)和[力矩](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorsmoment.htm)。连续求解开关属于本软件的求解设置。实体节点用两点力偶等效，不能代替转动自由度。Windows 与 Abaqus 双端手势、同模型对算、曲边混阶单元、二维和轴对称压力另验。

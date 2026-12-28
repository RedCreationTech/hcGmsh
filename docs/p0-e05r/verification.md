# E05R　曲面总力与混阶外表面

[分段实录](index.html) · [测试回执](checks.txt) · [混阶交互样件](../../tests/fixtures/cae/curved-pressure.msh) · [独立核算脚本](../../tests/verify_curved_pressure.py)

## 逐项复测

对照 [Abaqus/CAE 压力编辑器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorspressure.htm)，从力学载荷进入压力，分布选总力。用未变形面积计算均布压力。曲面上法向随位置变化，某个方向的合力通常与输入总力的绝对值不同。

| 步骤 | 复验动作和判据 |
|---|---|
| [01～03](index.html#E05R-01) | 打开混阶样件，创建静力步 Load。创建压力 Press，选 MixedRoof。分布从均布改为总力，输入 100，应显示面积 4.166636715、压力 24.00017252。确认后核对[压力片段](MixedRoof.i)。 |
| [04～06](index.html#E05R-04) | 在载荷管理器双击已创建格或选格点编辑。点上一步改选 Interface。两侧单元共用角点，一侧有边中点，另一侧没有。应提示多个相邻实体。点确定后留在编辑器，原来的 MixedRoof 和工程版本不变。 |
| [07](index.html#E05R-07) | 重新选 WrongEdge。节点集合相同，但两个边中点放错了边。检查错误提示、确认拦截和原值保护。 |
| [08～09](index.html#E05R-08) | 改选 CurvedBase，提示消失，总力仍为 100，面积 1.266654686。改为 −100，压力系数应为 −78.94811514。 |
| [10～11](index.html#E05R-10) | 保存副本后重开，再次编辑核对负值。取消，打开分析步的逐步输入预览，核对[底板压力片段](CurvedBase.i)。 |
| [12](index.html#E05R-12) | 从交换工具执行独立 MCP 只读自测，核对工程和 3 个模型对象。巡览另用桌面 RPC 读取 Loads，核对受力区域、带符号总力、压力系数、网格摘要及错误换面后的状态。 |

录像在 macOS 以 Qt 点击、控件赋值及程序断言完成，人工复测时选取等价实体外表面。专门构造的 Interface 和 WrongEdge 用于错误检查，禁止把这个含错配的混阶样件当作有效求解网格。

## 独立面积对照

将每个面的局部横坐标记为 x，范围为 0 到 1。曲面相对高度为 1.4x(1−x)。单位宽度外表面积 A 是 √(1+[1.4(1−2x)]²) 的积分，等于 (√(1+1.4²)+asinh(1.4)/1.4)/2。三角形宽度为 1−x，利用对称性得到 A/2。MixedRoof 由 QUAD8、QUAD9、TRI6 和一个平面 QUAD4 组成，合计 2.5A+1。程序使用 [Gmsh 网格接口](https://gmsh.info/doc/texinfo/gmsh.html#Namespace-gmsh_002fmodel_002fmesh) 的雅可比矩阵，在单元参数域递归细分，比较父区域和四个子区域的数值积分。超出细分上限仍不收敛时停止总力换算。

## 求解验证

[计算输入](model.i) · [单元网格](bar.msh) · [计算摘要](solver.txt) · [反力时程](history.csv) · [Exodus](field.e)

单独取样件中第一个 HEX20，保留曲面底板，固定上表面，长度单位 m，力单位 N。此段在录像外执行。最初求解失败，MOOSE 自动创建二阶位移，反力辅助变量默认为一阶。修正后，生成器对自动位移使用匹配的反力阶次。定向测试以解析面积生成完整求解输入，与桌面从曲面网格积分得到的压力系数对照。经 SSH 在 138 节点运行 hc_moose-opt，未走 LIMS。

| 判据 | 实测 |
|---|---|
| 曲面底板未变形投影面积 | 1 m² |
| Z 向支座反力 | 78.9481147 N，接近初始压力绝对值乘投影面积 |
| 各方向最大力不平衡 | 6.555 × 10⁻¹³ N |
| 各方向最大力矩不平衡 | 1.497 × 10⁻¹¹ N·m |

独立脚本使用变形后 QUAD8 的形函数导数与 5×5 积分，逐个比较底板节点力、侧边节点残差、固定面合力和时程。对小应变模型按未变形坐标取矩。脚本需要 NumPy 和 netCDF4。前一条命令在解压后的总包根目录也可运行。其余命令在已构建的仓库执行，最后一条需要桌面环境。

```bash
python3 tests/verify_curved_pressure.py
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_STEP_FILTER=cae_ui_e05_curved_pressure GMP_TOUR_REAL_CLICKS=1 GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
```

需要重算时，将本页的 model.i 和 bar.msh 放在独立空目录，运行 `hc_moose-opt -i model.i`。也可从仓库根目录用 `./build/gmp_native_input_test --write-e05r <新文件路径>` 生成同一算例的输入。旧工程若只保留主导单元类型，可能无法识别少量二阶单元，需重新读取网格并核对阶次。

**待验范围**　混阶整件求解、高于二次的边节点排列、非共节点或部分重叠界面、极端曲率及大网格耗时、二维厚度和轴对称权重、Windows 与 Abaqus 双端复核。

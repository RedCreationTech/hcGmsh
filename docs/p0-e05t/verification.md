# E05T　混阶实体的非共节点面到面绑定

[19 步实录](index.html) · [检查记录](checks.txt) · [样件](bar.msh) · [输入](model.i) · [求解摘录](solver.txt) · [时程](history.csv) · [场值](field.e)

对照 [Abaqus/CAE 绑定约束](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-itnhelptied.htm) 与 [压力编辑器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorspressure.htm)。GMP 使用 [MOOSE EqualValueConstraint](https://mooseframework.inl.gov/moose/source/constraints/EqualValueConstraint.html) 的面上拉格朗日乘子约束三向平移。两种软件的算法和数值一致性仍待实机对照。

## 视频复测

| 片段 | 操作和判据 |
|---|---|
| [01～03](index.html#E05T-01) | 在相互作用模块打开约束管理器，创建绑定 Bond。先故意选 Upper 为主面，继续，选 Lower 为从面。主面标红，从面标为品红。两面重合时着色会覆盖，用名称确认方向。 |
| [04～06](index.html#E05T-04) | 根据提示点击交换。一阶下体顶面 Lower 应为主面，二阶上体底面 Upper 为从面。切到节点到面检查限制提示。改选面到面，保留默认位置容差与调整从面初始位置，确认。 |
| [07～09](index.html#E05T-07) | 在载荷模块创建压力 Press，选择上体曲面 Roof，总力 100 N，幅值 Ramp。支座 Fixed 只在下体底部。 |
| [10～11](index.html#E05T-10) | 保存重开，在约束管理器编辑 Bond，核对两个面和离散化方法。交换后取消。输入与 MCP 应保留主面 Lower、从面 Upper。 |
| [12～14](index.html#E05T-12) | 创建完整分析，检查两个体组位移阶次、三条 EqualValueConstraint 和 MUMPS 提示。提交并监控。 |
| [15～18](index.html#E05T-15) | 打开结果，逐帧确认变形向量为 disp，选 Fixed_reaction_z。0、1、2 秒分别约为 0、39.47406、78.94812 N。横向合力接近零。 |
| [19](index.html#E05T-19) | 交换页启动 MCP 只读自测，独立进程核对会话和 18 个对象。桌面 RPC 另按 Constraints、Loads、Jobs 检查主从方向、离散化方法、初始调整、顶面压力和作业编号。 |

录制使用 macOS Qt 定向巡览。分析步、材料、约束支座和幅值已预置。几何反例及输入检查由自动断言完成。没有替代 E01 第 210 项 Windows 与 Abaqus 双端复核。

## 独立验算

下体为一个 HEX8，上体沿 X 方向分为两个 HEX20。两个体组在 z = 0 处分别有 4 个角点和 13 个节点，节点编号完全分离。主面为一个四边形，从面为两个八节点四边形。弹性模量 30 GPa，泊松比 0.2，小应变。下体底面全固定，曲面顶板 z = 1 + 1.4x(1−x)，0 到 2 秒线性加载。顶面面积约 1.26665 m²，水平投影面积 1 m²。满载竖向支座反力为 100 / 1.266654686 ≈ 78.94812 N。

1. 在支持相应生成器及 MUMPS 的 hc_moose-opt 环境中，将 model.i 和 bar.msh 放入空目录，运行 `hc_moose-opt -i model.i`。对比 model_history_csv.csv 与 history.csv。本次经 SSH 在 138 节点运行，输入与网格哈希一致，未走 LIMS 队列。
2. 求解器只在一阶域补几何边中点，保留原来的位移阶次。位移自由度为 3 × (8 + 32) = 120，乘子自由度为 3 × 13 = 39，非线性系统共 159 个自由度。采用完整 SMP 和有主元选择的 MUMPS 直接求解。默认不带主元选择的 LU 在本算例遇到零主元。
3. 在仓库根目录用安装 numpy 和 netCDF4 的 Python 运行 `python3 -B tests/verify_tied_pressure.py`。该[脚本](../../tests/verify_tied_pressure.py)读取归档的三帧场数据，用主面双线性权重矩阵 W 核对从面位移与 W 乘主面位移，反向用 W 的转置将从面节点力投影回四个角点，再与主面节点力相加。另按曲面形函数积分，检查顶面节点力、整件合力与力矩。位移差容限 10⁻¹⁵ m，力与力矩容限分别为 10⁻⁶ N 和 10⁻⁶ N·m。
4. 场数据的 disp_x、disp_y、disp_z 与相应 _f 分量分属两个体组，另一侧为零。结果页按节点合成 disp，保留原始标量。绑定乘子 gmp_lm_ 代表界面力学量，不用于变形。巡览核对三帧显示数据，满载上体与下体的最大竖向位移绝对值约为 6.119 和 2.530 nm。
5. 定向 CTest 验证重新生成、移除绑定且保留手写约束、错误主从面和节点到面拦截。巡览另用平移半个面宽的同平面反例、等面积偏移平面、不同面积及未绑定模型检查拒绝行为。

## 适用范围

本批只对 HC 三维小应变、单对完全重合的平面、一阶主面和二阶从面开放求解。绑定面须为独立外表面，轮廓相同，二阶边中点居中，平面将两侧体组分开。其他接触、按步切换及自定义冲突求解器设置会阻止提交。这里的分析默认值按面到面处理。几何已重合，指定距离不会扩展可接受间隙，也无需移动节点。

原型测试中直接用节点投影出现失衡和进程异常，交付代码不走这条求解路径。节点到面仍只能保存定义。共节点混阶过渡、曲面绑定、非零间隙调整、多对绑定、壳转角、有限应变、真实接触与 Explicit 均未通过本批验收。

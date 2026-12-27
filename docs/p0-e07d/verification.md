# E07D · 静力步、节点集约束和集中力

[分段实录](index.html) · [定向与 MCP 记录](checks.txt) · [手算校核](reference.txt) · [双端操作](../E01-Windows与Abaqus双端验收.md) · [剩余清单](../CAE现有交互补齐清单.md)

## 从导入到结果

1. 从“文件 → 导入 → 模型…”选择[双实例样例](../../tests/fixtures/cae/e07-instances.inp)。先取消，再尝试重名。选择 MPa 后以默认名确认。在截面指派管理器中定位左右实体，抑制、恢复右体，用视口重选区域，中键完成。
2. 在分析步管理器编辑 Step-1，核对“静力，通用”、自动增量、最大增量数 100、最小增量 1e-5，把初始增量改成 0.25。在载荷模块的边界条件管理器逐项看 JOINT。节点 5、6、7 的三个平移方向均固定。保存重开，切回原模型再切回本模型。旧版 E07C 录像中的四项预检阻断在这里剩物理过程和输出两项。此样例左体未支承，不用于实算。
3. 再导入[双支座样例](../../tests/fixtures/cae/e07-supported.inp)，同样选择 MPa。静力步 Push 的周期为 1，固定增量为 0.25。BASE 和 JOINT 各生成三条零位移约束。在载荷管理器编辑 Force-1，应选中 RIGHT.BODY 的节点 8，CF3 为 10000 N。工程重开后仍保留三个方向的分量和所属步。
4. 从“交换…”执行 MCP 只读自测。独立 stdio 进程应完成握手、列出工具、读取会话和 13 个对象。导入前的旧会话应返回 SESSION_MISMATCH。自测不发起求解。
5. 实录最后从作业管理器打开已归档的 Push 结果。初始帧位移为零。切换到第 4 帧，位移模长色标的上限应约为 2.12245e-7，右端顶点应出现高值颜色。检查 tip_z、left_reaction 和 right_reaction 的末值和单位。测试夹具将下载的真实结果挂入当前模型，打开前会核对网格和输入。视频没有重复提交远端作业。

## 求解来源与复测

作业 job_20261227_102200_nplhgo 在 138 的 hc_moose-opt 求解成功。界面生成[网格](mesh.msh)和[导入输入](imported.i)，后者仅将网格路径改为相对路径。[验证脚本](../../tests/e07_support.py)另补小应变线弹性应力、物理过程、求解选项、反力与位移采样、场和时程输出，形成[实际提交文件](model.i)。导入命令不会自动推断这些配置。可以直接下载[时程](history.csv)和[场结果](field.e)。

归档场文件的一条说明记录已移除服务器本地目录。已与下载原件逐数组核对，场值、网格和时间均不变。

本例使用 m、N、Pa。导入时将 210000 MPa 转为 2.1e11 Pa，保留源坐标和力数值。Abaqus 直接实算需在副本中把弹性模量改为 2.1e11 并请求 U、RF 和 S。每个四面体体积为 1/6 m³，高 1 m。底面全固定，右体顶点轴向刚度为 E(1−ν) / [6(1+ν)(1−2ν)]。故四个加载增量的顶点 U3 均为 2.12244897959e-7 m，左支座 RF3 为 0，右支座合计 −10000 N，右体 S33 为 60000 Pa。

在仓库根目录运行以下命令。最后一条需要 numpy 与 netCDF4，只读归档的 5 帧。需要复建输入时，使用新目录执行 `python3 tests/e07_support.py 输出目录 --prepare 巡览目录`。脚本不访问队列。

```bash
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e07_model_import GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
python3 tests/e07_support.py docs/p0-e07d
```

## 对照与边界

对照 [Import Model](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-impinputfilereader.htm)、[STEP](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-step.htm)、[STATIC](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-static.htm)、[CLOAD](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-cload.htm) 和 [libMesh 的 Gmsh 读取器](https://github.com/libMesh/libmesh/blob/master/src/mesh/gmsh_io.C)。本端用独立网格、节点物理组和分量对象表达源定义。单位确认、实例展开、按分量拆分边界和按节点拆分集中力属于已知差异。

只映射常规小变形静力步、命名节点集上的零位移以及 AMPLITUDE=STEP 下无额外选项的非零平移集中力。节点集上每个节点分别施力。重复自由度、找不到集合或加载节点所属实体不唯一时停止本次导入。遇到斜坡集中力、局部节点坐标、非零位移或不支持的过程选项时在预览中提示并省略该组分析定义。原始文件仍保留在快照中。接触、非线性、通用幅值、多步重定义及客户装配仍待补齐，尚未完成 Windows 与同版 Abaqus 实机对照。

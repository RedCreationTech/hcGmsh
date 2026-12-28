# E04AE · 百万变形六面体的质量检查与内部翻转识别

[分段实录](index.html) · [同机计时](measurements.json) · [定向测试和 MCP](checks.txt) · [复建与边长核对](../../tools/verify_e04_warped_hex.py)

## 准备相同的三维网格

在总包或源码根目录运行以下命令。使用 Python 3 标准库。输出路径需要空闲，省略文件参数可以只读复核。

```bash
python3 tools/verify_e04_warped_hex.py --measure --write warped_hex.msh --abaqus warped_hex.inp
```

GMP-ISE 载入 MSH 2.2。Abaqus/CAE 在 File → Import → Model 选择 Abaqus 输入文件，[导入模型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-impinputfilereader.htm)后在 Mesh 模块选 Block。两份文件共用 1,030,301 个节点、1,000,000 个八节点单元及相同的连接顺序。C3D8 文件供网格检查使用，未定义材料、分析步或载荷。不要提交求解。导入若发生重编号，记录编号映射后比较。

网格沿三个方向各 100 格，保留三层细长单元。节点各坐标施加确定性的微小偏移，另在三处保留可手算的单角点变形。连接关系仍为结构化排列。此次没有任何单元复用规则长方体的指标。Python 工具从坐标独立计算每个单元的十二条边，逐一判断长宽比及最短边阈值。

## 逐段核对

按 Abaqus/CAE 的[验证单元质量](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnverifybtn.htm)和[网格验证说明](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-mgnconcpartitionverify.htm)核对选部件、中键完成、形状和尺寸条件、消息区统计及创建集。页码、最小雅可比显示和 MCP 属于 GMP-ISE 复测项。

1. [第 1～3 步](index.html#E04AE-01)　打开网格 → 验证，点选整个部件，确认已选百万个单元，按中键进入对话框。录像从网格已载入开始，首次计算的静止等待压缩至约 20 秒。请以独立计时记录为准。
2. [第 4～6 步](index.html#E04AE-04)　恢复默认条件，按长宽比大于 10 高亮。应有 30,000 个单元，零错误，平均 1.54274，最差 16.9137。保留形状条件，在尺寸页设置最短边小于 1.1 并高亮，结果取并集，100 万项，5,000 页。
3. [第 7～9 步](index.html#E04AE-07)　第 2,526 页第 26 行点 505063。该单元的一角沿 X 移动 0.125，最短边 0.875。参考域为边长 2 的立方体，最小雅可比行列式为 0.875 ÷ 8，即 0.109375。第 50 行点 505087，核对内部定位、长宽比 16 和最短边 1。
4. [第 10～11 步](index.html#E04AE-10)　最短边改为 0.5，先不点高亮。末页首项 999838，末项 1000037，点击末项，两项原因仍在。
5. [第 12～14 步](index.html#E04AE-12)　创建 Slender 集并高亮，结果回到 30,000 项。关闭后回选集，核对全部成员及最后一页的编号。
6. [第 15 步](index.html#E04AE-15)　关闭验证，执行交换 → MCP 只读自测。独立进程核对握手、工具清单、会话、对象和版本。网格编号由 GUI 巡览核对。

## 内部翻转反例与数值对照

仅优化交互验证中的线性六面体。三线性映射的雅可比行列式在每个变量上最高二次。按 [Johnen 等的六面体有效性研究](https://arxiv.org/abs/1706.01613)所述的 Bernstein 凸包性质，用 27 个系数约束整个单元。若最小角点值为正，且与非角点系数之间有足够的数值余量，则该角点达到全域最小值。其余情况调用 [Gmsh 自适应 minDetJac](https://gmsh.info/doc/texinfo/gmsh.html#index-gmsh_002fmodel_002fmesh_002fgetElementQualities)。体积和 minSICN 继续由 Gmsh 计算。提交前的独立预检不走这条优化路径。

本次网格中，879,459 项通过全域下界判定，120,541 项交给自适应计算。另用 4,100 个单元逐项与 Gmsh 对照，2,527 项走快速计算，1,573 项回退，正负判定一致，最大绝对差 5.55 × 10⁻¹⁷。反例将单位立方体顶面的 X、Y 坐标分别乘以 −2 和 −0.5，八个角点均正常，内部中面行列式为 −0.015625。测试确认回退并识别为负值。反例在数值测试中运行，录像展示的是百万单元的正体积网格。

## macOS 单次对照

Intel Core i7-1068NG7，32 GiB，Debug。基线为 676b6d5 加同一巡览。两次计时及录像的 MSH 摘要一致。记录一次完整基线和新版复测。新版首次测试期间系统负载较高，打开验证 86.388 秒，整轮 169.07 秒，慢于基线，原始结果另存于测量记录 first_after。表内列出随后同一程序的复测，未将调试中断的运行计入基线。点击时间为 Qt 按下至释放处理返回，包含同步计算和渲染调用。进程时间另含启动、造网格、导入、操作间等待、自测和退出。RSS 来自 /usr/bin/time -l，未单测显存。

| 项目 | 改造前 | 改造后 |
|---|---:|---:|
| 打开验证 | 76.872 秒 | 130.379 秒 |
| 点击部件 | 2.441 秒 | 4.417 秒 |
| 中键完成 | 0.274 秒 | 0.496 秒 |
| 高亮三万项 | 1.411 秒 | 2.997 秒 |
| 联合高亮百万项 | 2.038 秒 | 3.991 秒 |
| 更新条件并创建集 | 1.526 秒 | 2.631 秒 |
| 立即回选集 | 1.851 秒 | 2.968 秒 |
| 进程峰值 RSS | 1.522 GiB | 1.296 GiB |
| 巡览进程用时 | 124.75 秒 | 220.10 秒 |

两次新版的打开时间均长于基线。同期系统负载变化明显，这次未证实打开速度提升。首次打开仍有同步等待。未据此推算任意非结构网格、高阶单元、连续切换大模型或其他硬件的耗时。过滤高亮后的分析总数另列回归项。

## 定向复测

在启用 Gmsh 的源码构建中执行数值对照。Windows 多配置构建时为构建命令加 --config Release，并为 ctest 加 -C Release。

```bash
cmake --build build --target gmp_hex_jacobian_test
ctest --test-dir build -R '^gmp_hex_jacobian$' -V
```

Windows 在解压目录用 PowerShell 运行。同版 gmp_mcp.exe 与运行库放在程序旁。核对日志中的巡览 PASS、自测结果和计时，记录 E01 第 147 项。Windows 与已授权的 Abaqus/CAE 均待实机验证。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'mesh_ui_e04_warped_hex'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ("GMP-E04AE-" + [guid]::NewGuid())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
$p = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
Get-Content $log -Encoding UTF8
if ($p.ExitCode -ne 0) { throw 'E04AE' }
```

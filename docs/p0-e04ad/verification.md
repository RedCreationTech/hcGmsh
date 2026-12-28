# E04AD · 百万六面体的质量检查、内部定位与集回选

[分段实录](index.html) · [测量记录](measurements.json) · [复建网格](../../tools/verify_e04_bulk_hex.py) · [定向测试与 MCP](checks.txt)

## 在两端准备同一份网格

在仓库或解压后的总包根目录运行下列命令。只需 Python 3 标准库，两个输出路径都应空闲。省略输出参数可以只核对摘要与计时记录。

```bash
python3 tools/verify_e04_bulk_hex.py --write bulk_hex.msh --abaqus bulk_hex.inp
```

GMP-ISE 打开 MSH 2.2 网格。Abaqus/CAE 按[导入模型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-impinputfilereader.htm)选择 File → Import → Model，选择 Abaqus 输入文件并打开 bulk_hex.inp，在 Mesh 模块选择 Block。该文件供检查网格使用，无材料和分析步，请勿提交作业。已逐行核对两份文件的 1,030,301 个节点编号和坐标、1,000,000 个单元编号和八节点顺序。实际导入及是否重编号须在 Abaqus 中另验。

实体沿三个方向各有 100 格。沿 X 的第 1、50、100 列宽 16，其余方向和列的间距为 1。将内部节点 (40, 50, 50) 的 X 坐标改为 40.125，周围 8 个单元随之变形。编号从 38 到 1000037，按 X、Y、Z 顺序递增。

## 按录像复测

参考 Abaqus/CAE [验证单元质量](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnverifybtn.htm)和[验证网格](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-mgnconcpartitionverify.htm)。两端都记录选择方式、指标、统计结果和集成员。分页、缓存及 MCP 属于 GMP-ISE 检查项。

1. [第 1～3 步](index.html#E04AD-01)　从已加载的网格开始，点网格 → 验证，选整个部件并按中键确认。应选中一百万个单元。
2. [第 4～6 步](index.html#E04AD-04)　按长宽比大于 10 高亮。核对 30,000 条警告、零错误、平均值显示 1.45、最差值 16。保留形状条件，切到尺寸页，启用最短边小于 1.1，再点高亮。两项取并集，结果从 150 页变为 5,000 页，每页 200 行。
3. [第 7～9 步](index.html#E04AD-07)　第 2,526 页点第 26 行 505063，核对最短边 0.875。再点第 50 行 505087，确认内部单元定位，长宽比 16、最短边 1 同时超限。
4. [第 10～11 步](index.html#E04AD-10)　最短边改为 0.5，暂不点高亮。末页首行 999838，末行 1000037。点击末行，检查七位编号完整、上次的两条原因仍在。
5. [第 12～14 步](index.html#E04AD-12)　勾选创建集，填 Slender，再点高亮。页码回到 1，共 150 页。关闭验证应恢复原视口。立即回选集，核对 30,000 个原始编号，末项 1000037。
6. [第 15 步](index.html#E04AD-15)　关闭验证，在交换中运行 MCP 只读自测。检查独立进程的握手、工具清单、桌面会话、对象数和版本。单元编号由 GUI 巡览核对。

## 同机单次计时

macOS，Intel Core i7-1068NG7，32 GiB，Debug。基线为 b4afc06 加本次巡览，改后增加复用断言。网格摘要相同，录像另跑。基线首次验证期间做过一次短时进程采样，结果只能作为本机参考。

| 操作 | 改造前 | 改造后 |
|---|---:|---:|
| 打开验证 | 81.396 秒 | 10.167 秒 |
| 整件选择 | 2.472 秒 | 2.071 秒 |
| 中键确认 | 0.314 秒 | 0.264 秒 |
| 长宽比高亮 | 1.378 秒 | 1.194 秒 |
| 联合高亮 | 2.023 秒 | 1.774 秒 |
| 更新阈值并创建集 | 1.580 秒 | 1.306 秒 |
| 关闭后立即回选 | 102.753 秒 | 1.611 秒 |
| 进程峰值 RSS | 1.61 GiB | 1.54 GiB |
| 整次巡览进程 | 228.04 秒 | 55.02 秒 |

点击耗时从 Qt 鼠标按下到释放事件处理返回，含同步计算与渲染调用。进程用时另含启动、网格创建、导入、巡览等待、自测及退出。峰值来自 macOS 的 /usr/bin/time -l，未单测显存。

仅对八角点逐坐标精确匹配、正向且轴对齐的 HEX8 按三个边长分组。此例每个质量指标由 [Gmsh](https://gmsh.info/doc/texinfo/gmsh.html#index-gmsh_002fmodel_002fmesh_002fgetElementQualities) 计算 2 个规则代表和 8 个独立变形单元。每个原始编号仍独立参与选择与统计。作业预检继续对提交文件逐单元计算。

关闭后最多保留最近一次检查 60 秒，网格与单元数组估算超过 384 MiB 时不保留。回选须文件路径及 SHA-256 一致。模型、视口数据源和模块切换会清除缓存。另用带孔四面体网格验证几何偏差计算后跳过缓存、同一文件再次回选可复用、等长改写拒绝旧集及独立副本禁用偏差。未计量百万不规则体单元、高阶几何偏差或连续切换时的内存。

## Windows 复测

在解压的程序目录用 PowerShell 执行。保留同版 gmp_mcp.exe，逐个运行两个过滤词。检查输出目录、控制台 PASS 与只读自测，记录机器配置、耗时及差异到 E01 第 146 项。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($step in 'mesh_ui_e04_bulk_hex','mesh_ui_e04_deviation') {
    $env:GMP_TOUR_STEP_FILTER = $step
    $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ("GMP-" + $step + "-" + [guid]::NewGuid())
    New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
    $p = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError (Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log')
    if ($p.ExitCode -ne 0) { throw $step }
    Get-Content (Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log') -Encoding UTF8
}
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

Windows 和已授权的 Abaqus/CAE 均待实机核对。

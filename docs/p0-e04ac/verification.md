# E04AC · 百万四边形网格的验证、高亮与集回选

[分段实录](index.html) · [测量记录](measurements.json) · [复建网格](../../tools/verify_e04_million.py) · [定向测试与 MCP](checks.txt)

## 复现网格

在解压总包或仓库根目录运行以下命令。脚本仅用 Python 3 标准库，生成约 56 MiB 的 MSH 2.2 文件，目标路径必须未被占用。省略两个输出参数 可直接核对网格摘要和测量记录。

```bash
python3 tools/verify_e04_million.py --write million.msh --abaqus million.inp
```

网格含 1,002,001 个节点和 1,000,000 个 QUAD4。单元按行编号，从 38 到 1,000,037。每行第 1、500、1000 列宽 16，其余宽 1，行高为 1。三条细长带共 3,000 个单元，长宽比平均 1.045、最差 16，所有单元的最短边都为 1。复建工具逐字节计算输入摘要并与巡览读取的网格比较。

另一个输出是供 Abaqus/CAE [导入模型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-impinputfilereader.htm)的 CPS4 平面网格。选择 File → Import → Model，文件类型选择 Abaqus 输入文件，打开 million.inp。在 Mesh 模块检查 Plate。两份文件共用原始编号、平面坐标和节点顺序。INP 仅用于网格质量检查，不含材料、分析步或载荷。不要提交求解。若导入器重新编号，先建立标签映射再逐个比较。

## 按录像验收

操作依据为 Abaqus/CAE 的[网格验证步骤](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnverifybtn.htm)和[质量指标定义](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-mgnconcpartitionverify.htm)。手册中的部件选择、中键确认、跨页签条件、高亮和创建集用于对照。每页 200 行及以下性能数据属于 GMP-ISE。

1. [第 1～3 步](index.html#E04AC-01)　从网格已加载的顶视图开始。选择网格 → 验证，范围保留部件。点击网格，确认已选 1,000,000 个单元，按中键进入验证对话框。
2. [第 4 步](index.html#E04AC-04)　使用默认条件点高亮。应有 3,000 条警告、零错误，三条细长带在整件视图中仍显示为黄色，表格共 15 页。消息区检查长宽比平均值和最差值。若本机曾改过条件，先恢复默认。
3. [第 5～6 步](index.html#E04AC-05)　在尺寸指标勾选最短边，输入 1.1。保留形状页的长宽比检查，点高亮。全部单元应被选中，两个条件均超限的单元只计一次。共 5,000 页，巡览逐一核对全部文件编号。
4. [第 7～8 步](index.html#E04AC-07)　将最短边阈值改为 0.5，暂不点高亮。到第 5,000 页，首行 999838，末行 1000037。末行仍列出长宽比 16 和最短边 1。点末行，应定位至右上角单元，编号完整可见。
5. [第 9～11 步](index.html#E04AC-09)　勾选创建集，填入 Slender 并点高亮。结果回到第 1 页，共 15 页。首行不再显示最短边超限。关闭后应恢复普通视图。回选 Slender，确认全部 3,000 个原始编号和第 15 页末行的集合名称。
6. [第 12 步](index.html#E04AC-12)　关闭验证，启用 MCP Live Bridge，保持编辑关闭，在交换中运行 MCP 只读自测。确认独立进程的工具、会话、对象和版本一致。此检查验证桌面桥连接，单元编号由 GUI 巡览校验。

## 同机对照

macOS，Intel Core i7-1068NG7，32 GiB，Debug。基线为 0e2e2c7 加本次巡览，改造后另加列宽和警告轮廓颜色断言。使用相同网格及点击顺序，各测一次，录像另跑。基线载入期间曾进行一次短时进程采样。下表为现场记录，不能推断其他机器的耗时。

| 操作 | 改造前 | 改造后 |
|---|---:|---:|
| 打开网格验证 | 13.256 秒 | 10.906 秒 |
| 点击整件 | 1.672 秒 | 0.561 秒 |
| 中键完成 | 0.902 秒 | 0.256 秒 |
| 默认高亮 3,000 个单元 | 1.797 秒 | 0.910 秒 |
| 联合高亮 1,000,000 个单元 | 4.397 秒 | 1.262 秒 |
| 更新阈值并创建集 | 2.057 秒 | 1.013 秒 |
| 关闭后回选集 | 15.015 秒 | 11.386 秒 |
| 进程峰值 RSS | 1.92 GiB | 1.62 GiB |
| 完整巡览进程用时 | 97.17 秒 | 69.21 秒 |

操作时间取 Qt 鼠标按下至释放事件处理返回，含同步计算和同步渲染调用，不含随后等待及屏幕呈现延迟。进程时间含启动、网格构造、载入、巡览等待、MCP 和退出。峰值 RSS 来自 macOS 的 `/usr/bin/time -l`，不含独立显存测量。视频含讲解停留，不作计时依据。

```bash
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=mesh_ui_e04_million GMP_SCREENSHOT_DIR="$out" /usr/bin/time -l ./build/gmp_ise
```

Windows 使用同版两个 EXE 和依赖。在解压目录另开 PowerShell 运行下列定向巡览，留存截图和峰值工作集。巡览在临时目录生成测试网格。若要复测两档缩放，请分别启动新进程。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'mesh_ui_e04_million'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR | Out-Null
$p = Start-Process .\gmp_ise.exe -PassThru
$peak = 0L
while (!$p.HasExited) {
    $p.Refresh()
    $peak = [Math]::Max($peak, $p.PeakWorkingSet64)
    Start-Sleep -Milliseconds 100
}
$p.ExitCode
$peak
$env:GMP_SCREENSHOT_DIR
```

另回归[一阶、二阶混合四面体](../p0-e04j/verification.md)的区域检查与保存集。打开验证及回选仍同步读取文件和计算质量。百万体单元、曲边偏差、图形内存与 [E01 第 145 项](../E01-Windows与Abaqus双端验收.md) Windows 和 Abaqus 双端尚待检验。本轮未向计算节点提交作业。

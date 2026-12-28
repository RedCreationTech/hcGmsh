# E07BY · 复合壳逐层厚度分布

[分章实录](index.html) · [定向检查](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [Windows 双端第 198 项](../E01-Windows与Abaqus双端验收.md)

## 对照依据

按 Abaqus/CAE [常规壳复合铺层](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpcompositesshellplies.htm)核对右键编辑厚度、指定值、分布及自动对称限制。按[分析中积分](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEELMRefMap/simaelm-c-usingshellsection.htm)及[分析前积分](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEELMRefMap/simaelm-c-usingshellgensect.htm)核对局部厚度换算。先保存其他工程再导入样件。

| 定位 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E07BY-01) | 文件 → 导入 → 模型，选择 [LayersField.inp](LayersField.inp)，指定源单位 MPa、t/mm³。在属性模块编辑 Skin。 | Outer 用 OuterGauge，默认 0.25，21 号单元覆盖为 0.5。Inner 起始为固定值 0.5。对称铺层不可用。 |
| [04～05](index.html#E07BY-04) | 右键外层厚度 → 编辑厚度 → 指定值，输入 0.8，取消。 | 表格仍显示 OuterGauge (D)，版本不变。 |
| [06～08](index.html#E07BY-06) | 右键内层厚度 → 编辑厚度 → 分布 → 新建离散场，命名 InnerGauge，默认 0.5，21 号取 0.25。确认离散场及厚度对话框。 | 内层显示 InnerGauge (D)。截面总厚度场仍为 ShellGauge，外层仍用 OuterGauge，工程尚未提交。 |
| [09～11](index.html#E07BY-09) | 编辑截面总厚度场，清空默认值并确认。恢复 0.625，把 21 号改为 2.25。 | 默认值缺失时保留草稿并定位错误。确认后两层独立的场仍保留。 |
| [12～14](index.html#E07BY-12) | 切换积分时机后选分析前、铺层均化。在铺层堆叠中选择单元 21，确认截面。 | 仅两层。底面 −1.125，层间 0.375，顶面 1.125。具体算法见下表。 |
| [15～22](index.html#E07BY-15) | Back 复用 ShellGauge，默认改成 0.875，选分析前、仅弯曲。膜 Film 创建 FoilGauge，默认 0.2，42 号取 0.3。 | 10 号壳用 0.875，21 号壳仍为 2.25，70 号膜保持 0.2。 |
| [23～27](index.html#E07BY-23) | 仅反转 21 号壳法向。保存重开，带当前截面和弹性材料导出，再导入 [changed.inp](changed.inp)。 | 一张 LENGTH 表和四个分布。两层厚度列保留场名，未写 SYMMETRIC。反转只改变单元节点顺序。 |
| [28～31](index.html#E07BY-28) | 编辑重导后的 Skin，核对字段，临时切到均匀和分析过程中后取消。运行 MCP 只读自测。 | 仍使用分析前积分及原来的三个厚度场。独立进程核对 8 个对象。 |

## 21 号单元的厚度复算

| 层名 | 场默认值 | 21 号局部值 | 按总厚度 2.25 缩放 | 底面至顶面 |
|---|---:|---:|---:|---|
| Outer | 0.25 | 0.5 | 2.25 × 0.5 / 0.75 = 1.5 | −1.125 至 0.375 |
| Inner | 0.5 | 0.25 | 2.25 × 0.25 / 0.75 = 0.75 | 0.375 至 1.125 |

先取各层在同一单元上的覆盖值，缺少时使用各自默认值。没有额外的总厚度场时直接使用局部厚度。此例默认值与局部值的总和恰好相等，比例相反。按默认比例分配会把层间位置错算为 −0.375。

## 范围和限制

macOS 采用 Qt 事件、控件设值和直接回读。逐层场接入现有复合壳截面表，支持独立网格的标量离散场。基准表显示场默认值，单元视图提供实际数值复核。Abaqus 的[铺层示意图](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-advlayupsviewing.htm)另有绘制约定，当前未复现其图形布局。逐层分布与节点总厚度组合只验输入。解析场、逐层角度分布、逐区域铺层、装配映射、独立铺层管理器、真实求解及 Windows 与 Abaqus 双端实测仍待完成。

## Windows 复测

使用与本轮提交相同的双程序包，在解压目录执行下列 PowerShell。保留日志与两档系统缩放的录屏，再在 Abaqus/CAE 按表用同份样件对照。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'part_ui_e07_ply_thickness'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
$proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern 'part_ui_e07_ply_thickness PASS')) {
  throw "请检查 $log"
}
Get-Content $log | Select-String 'E07BY|PASS|FAILED|MCP'
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

# E07BX · 壳与膜的单元厚度分布

[分章实录](index.html) · [定向检查](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [Windows 双端第 197 项](../E01-Windows与Abaqus双端验收.md)

## 复现实验

参照 Abaqus/CAE [均质壳基本页](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpsectionhomogeneousshellbasic.htm)、[单元分布定义](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEMODRefMap/simamod-c-definingdistributions.htm)、[通用壳截面](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEELMRefMap/simaelm-c-usingshellgensect.htm)和[膜截面](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-membranesection.htm)。请先保存其他工程。

| 定位 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E07BX-01) | 文件 → 导入 → 模型，选 [Gauge.inp](Gauge.inp)。选择 MPa、t/mm³，在属性模块编辑 Skin。 | ShellGauge 默认值 0.625。Skin 集先赋值 1.25，21 号单元随后改为 1.75，后者生效。 |
| [04～06](index.html#E07BX-04) | 壳厚度 → 单元分布 → ShellGauge (D) → 编辑。清空默认值，点确定。填回 0.625，把 21 改成 2.25，再确定。 | 默认值必填。错误时焦点回到默认厚度，表格保留原值。只确认离散场时工程版本不变。 |
| [07～09](index.html#E07BX-07) | 选分析前、铺层均化，切回分析过程中，再选分析前并启用对称。在铺层堆叠页选择单元 21，核对后确定。 | 基准总厚 1.5，局部总厚 2.25。由底向顶边界依次是 −1.125、−0.75、0、0.75、1.125。 |
| [10～14](index.html#E07BX-10) | 编辑 Back，从均匀切到单元分布，选已有的 ShellGauge。保持 10 号单元留空，将默认值改为 0.875，选分析前、仅弯曲并确定。 | 两个截面共同引用更新后的场。10 号使用 0.875，21 号仍为 2.25。 |
| [15～17](index.html#E07BX-15) | 编辑 Film，选择单元分布 → 新建离散场 → 创建，命名 FoilGauge，保留默认值 0.2。只填写 42 号厚度 0.3。 | 70 号留空，继承 0.2。该场独立于 ShellGauge。 |
| [18～22](index.html#E07BX-18) | 只反转 21 号壳，保存重开。导出独立网格并包含当前截面和弹性材料。重导 [changed.inp](changed.inp)。 | 导出一张 LENGTH 表、两个分布。两张壳卡引用同一个场，膜卡用 MEMBRANE THICKNESS 且没有厚度数据行。单元编号不变。 |
| [23～26](index.html#E07BX-23) | 重导后编辑 Skin，检查默认厚度，切到均匀及分析过程中后取消。运行 MCP 只读自测。 | 仍使用共享场和分析前积分。独立进程比对 8 个对象，读取厚度时先查 overrides，再查 default。 |

## 范围和限制

macOS 定向巡览使用 Qt 事件、控件设值和直接回读。当前支持独立网格的单列 LENGTH 标量场。编辑器从截面收集可选场，外层确认时同步同名引用。导出按实际单元号展开集合和重复赋值，不保留未引用的分布。壳数据行中的均匀厚度或铺层基准值不能替代单元场。膜的单元分布按 Abaqus/Standard 语义处理。

尚未验证 Windows 与 Abaqus 双端、真实壳膜求解、跨装配编号、解析场和各铺层单独使用不同厚度场。独立离散场管理器、跨工程场复用及未引用场保留仍待开发。双端应检查场选择、输入错误落点、共享更新、取消和各单元的实际厚度。

## Windows 复测

使用与本轮提交相同的双程序包，在解压目录执行下列 PowerShell。保留日志与两档系统缩放的录屏，再在 Abaqus/CAE 按表用同份样件对照。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'part_ui_e07_element_thickness'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
$proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern 'part_ui_e07_element_thickness PASS')) {
  throw "请检查 $log"
}
Get-Content $log | Select-String 'E07BX|PASS|FAILED|MCP'
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

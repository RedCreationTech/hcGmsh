# E07BV · 均质壳与复合壳分析前积分

[分章实录](index.html) · [定向检查](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [Windows 双端第 195 项](../E01-Windows与Abaqus双端验收.md)

## 复现实验

参照 Abaqus/CAE [复合壳基本页](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpsectioncompositeshellbasic.htm)、[通用壳截面](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEELMRefMap/simaelm-c-usingshellgensect.htm)和 [SHELL GENERAL SECTION](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-shellgeneralsection.htm)。本例检查输入和截面设置。先保存其他工程。

| 定位 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E07BV-01) | 文件 → 导入 → 模型，选 [Before.inp](Before.inp) 和源单位 MPa、t/mm³。在属性模块编辑 Skin。 | 五个单元都有指派。21 号壳为两层，Outer 和 Inner 各 3 个积分点，厚度分别为 0.25 和 0.5。 |
| [04～06](index.html#E07BV-04) | 选择分析前积分，选铺层均化，临时切回分析过程中，再选分析前，勾选对称并确定。 | 分析前隐藏积分点列，提供无理想化、铺层均化、仅膜、仅弯曲四个选项。切换期间保留两侧草稿。提交后镜像为四层，总厚 1.5。 |
| [07～09](index.html#E07BV-07) | 编辑 Back，核对原有 7 个积分点。选分析前，先选仅膜，再改为仅弯曲并确定。 | 均质壳没有铺层均化选项。厚度 0.625、材料 Alloy 不变，Skin 仍为铺层均化。 |
| [10～12](index.html#E07BV-10) | 指派单元法向，只选 21 号壳，中键完成后反转。保存并重开。 | 21 的节点顺序为 1、4、3、2、8、7、6、5。两个截面的设置都保留，膜和实体未变。 |
| [13～17](index.html#E07BV-13) | 导出独立网格并包含当前截面和弹性材料。按相同源单位重导 [changed.inp](changed.inp)。打开复合壳，切换到分析过程中后取消，运行 MCP 只读自测。 | 两张 SHELL GENERAL SECTION 卡。SKIN 只写原始两层和对称标记，第二列留空。BACK 只写厚度。取消不改变设置，独立进程比对 8 个对象。 |

## 范围和限制

本轮在 macOS 使用 Qt 事件、控件设值和直接回读。只验证两种常数各向同性线弹性材料的数据传递。分析前的理想化选项单选。未计算或验证刚度矩阵，未覆盖真实复材、连续壳、变厚度、命名方向和求解。Windows 与 Abaqus 双端仍需检查入口、选项顺序、默认值、草稿切换、导入和计算差异。

## Windows 复测

使用与本轮提交相同的双程序包，在解压目录执行下列 PowerShell。保留日志与两档系统缩放的录屏，再在 Abaqus/CAE 按表用同份样件对照。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'part_ui_e07_preintegrated'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
$proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern 'part_ui_e07_preintegrated PASS')) {
  throw "请检查 $log"
}
Get-Content $log | Select-String 'E07BV|PASS|FAILED|MCP'
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

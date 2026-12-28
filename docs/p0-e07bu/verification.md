# E07BU · 复合壳截面与对称铺层

[分章实录](index.html) · [定向检查](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [Windows 双端第 194 项](../E01-Windows与Abaqus双端验收.md)

## 复现实验

参照 Abaqus/CAE 的[创建复合壳截面](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpsectioncompositeshellcreate.htm)、[基本页与铺层表](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpsectioncompositeshellbasic.htm)和[壳截面关键字](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-shellsection.htm)。本例为分析过程中积分的常规复合壳。先保存其他工程，再按以下步骤操作。

| 定位 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E07BU-01) | 文件 → 导入 → 模型，选择 [StackTest.inp](StackTest.inp)。选 MPa、t/mm³，进入属性，选 Skin 并编辑。 | 21 号壳属于 SKIN，铺层名 Shield。由底向上为 Outer、Inner，厚度 0.25、0.5，角度 0°、45°。省略的辛普森点数读作 3。 |
| [04～05](index.html#E07BU-04) | 右键第二行，在下方插入一行，材料 Alloy，厚度 0.125，方向角 −45°，层名 Bond。将该层改为 4 个积分点并确定。 | 辛普森要求奇数。输入保留在编辑器，工程版本不变。 |
| [06～07](index.html#E07BU-06) | 改用高斯积分，打开对称铺层，查看铺层堆叠并确定。 | 输入三行积分点依次为 2、2、4。查看页从顶面显示，底面起为 Outer、Inner、Bond、Sym_Bond、Sym_Inner、Sym_Outer。中间层也重复，范围 −0.875 至 0.875。只提交一次。 |
| [08～10](index.html#E07BU-08) | 选中壳 21，完成选择并反转法向。保存后重开。 | 仅 21 反向。铺层按新法向解释，三条输入行保持原序。膜 42 和 70 厚度仍是 0.2，体单元 50 的材料仍是 Alloy。 |
| [11～12](index.html#E07BU-11) | 导出独立网格，选择包含当前截面和弹性材料，再用同一源单位导入 [changed.inp](changed.inp)。 | 复合壳截面仅写三行和 SYMMETRIC 标志，重导为六层，总厚 1.75。检查 21 的连接为 1、4、3、2、8、7、6、5。 |
| [13～14](index.html#E07BU-13) | 创建截面 → 壳 → 复合 → 继续，取消编辑。交换 → MCP 只读自测。 | 取消后不增加截面，不改变版本。独立 MCP 进程读回与当前工程一致。 |

## 范围和限制

本轮在 macOS 通过 Qt 事件、控件设值和直接回读验证上述样件。右键菜单由巡览触发，表格数值通过控件写入。堆叠页以中面为零列出每层上下位置。用两种常数各向同性弹性材料检验铺层传递，不验证复材力学性能。GUI 与输入检查针对复合壳每层采用辛普森奇数 1～99、高斯 1～7。高斯上限按 CAE 基本页限定，部分求解器关键字允许更大值。

当前未覆盖分析前预积分、连续壳、命名方向、变厚度、正交各向异性、逐区域铺层、全模型层名冲突、三维铺层图及真实壳单元求解。双端需核对入口、默认值、错误落点、切换规则时已有积分点是否保留、对称层命名和堆叠视图。

## Windows 复测

使用与本轮提交相同的双程序包，在解压目录执行下列 PowerShell。保留日志与两档系统缩放的录屏，再在 Abaqus/CAE 按表用同份样件对照。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'part_ui_e07_composite_shell'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
$proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern 'part_ui_e07_composite_shell PASS')) {
  throw "请检查 $log"
}
Get-Content $log | Select-String 'E07BU|PASS|FAILED|MCP'
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

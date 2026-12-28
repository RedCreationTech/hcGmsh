# E07BW · 壳与膜的节点厚度

[分章实录](index.html) · [定向检查](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [Windows 双端第 196 项](../E01-Windows与Abaqus双端验收.md)

## 复现实验

参照 Abaqus/CAE [均质壳基本页](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpsectionhomogeneousshellbasic.htm)、[节点厚度输入](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-nodalthickness.htm)和[通用壳截面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-shellgeneralsection.htm)。先保存其他工程。

| 定位 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E07BW-01) | 文件 → 导入 → 模型，选 [Taper.inp](Taper.inp)。选择 MPa、t/mm³。在属性模块编辑 Skin。 | 21 号壳的节点厚度范围 1～1.75。五个单元均有指派。 |
| [04～06](index.html#E07BW-04) | 壳厚度 → 节点分布 → 编辑离散场。把 7 号节点改为 −1，确定后改为 2.25，再确定。 | 1～4 号依次为 1、1.25、1.5、1.75。Mid 集 5～8 号原值均为 1.125。负值时定位在第七行。此时尚未提交截面。 |
| [07～09](index.html#E07BW-07) | 选分析前、铺层均化，切回分析过程中，再选分析前并勾选对称。进入铺层堆叠，选择节点 7，检查各层位置后确定。 | 基准厚度由 0.75 变为 1.5。7 号节点的总厚度仍为 2.25。按比例换算，四层厚度依次为 0.375、0.75、0.75、0.375。 |
| [10～14](index.html#E07BW-10) | 编辑 Back，从均匀切换到节点分布，创建离散场。把 14 号节点改为 0.875，选分析前、仅弯曲并确定。 | 13、15、16 号节点保持 0.625。相邻膜仍为均匀厚度 0.2。 |
| [15～19](index.html#E07BW-15) | 只反转 21 号壳，保存重开。导出独立网格并包含当前截面和弹性材料。重导 [changed.inp](changed.inp)。 | 两张通用壳截面卡使用一张节点厚度表，按编号展开为 12 行。反转只变更单元连接顺序。两组厚度范围为 1～2.25 和 0.625～0.875。 |
| [20～23](index.html#E07BW-20) | 编辑 Skin，检查 7 号节点，切换为均匀厚度和分析过程中后取消。运行 MCP 只读自测。 | 重读仍为节点分布和分析前积分，7 号节点为 2.25。独立进程核对 8 个对象。 |

## 范围和限制

macOS 定向巡览使用 Qt 事件、控件设值和直接回读。膜的节点厚度另用输入测试覆盖。导出保留节点数值，节点集引用和 GENERATE 插值会展开。表格是截面内的标量离散场，只编辑本截面的已指派节点。共享节点如有不同厚度会拦截。复合壳堆叠预览可在基准铺层和各节点间切换，本例检查节点 7 的五个厚度边界。

尚未覆盖通用命名场管理、解析场、按单元分布、装配实例节点重编号、连续壳及实际求解。双端需复测创建和选择离散场的入口、布局、切换、错误定位与取消行为。不能据此判定已与 Abaqus 完全一致。

## Windows 复测

使用与本轮提交相同的双程序包，在解压目录执行下列 PowerShell。保留日志与两档系统缩放的录屏，再在 Abaqus/CAE 按表用同份样件对照。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'part_ui_e07_nodal_thickness'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
$proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern 'part_ui_e07_nodal_thickness PASS')) {
  throw "请检查 $log"
}
Get-Content $log | Select-String 'E07BW|PASS|FAILED|MCP'
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

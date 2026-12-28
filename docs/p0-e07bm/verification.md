# E07BM · 缺失截面的区域

[25 步实录](index.html) · [实测日志](checks.txt) · [MCP 跨会话手册](../MCP跨AI会话使用手册.md) · [双端验收](../E01-Windows与Abaqus双端验收.md)

对照 [Abaqus/CAE 属性查询手册](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpquery.htm) 中的 Regions missing sections。选择当前部件，在属性模块中打开 **工具 → 查询 → 缺失截面的区域**。系统检查整个部件，自动高亮缺失区域。需要记录时勾选“将区域保存到集合”，可改默认名称。可在指派截面时从集合回选。

## 按视频复查

| 步骤 | 操作和预期 |
|---|---|
| [01～03](index.html#E07BM-01) | 画一条直线和相连的半圆弧。在属性模块执行查询。两条边显示红色，名称框未启用。直接确定，模型版本和集合数不变。 |
| [04～06](index.html#E07BM-04) | 勾选后取消，无新增集合。再次查询，接受默认名，得到一个两边集合。重复使用同名，原集合不被覆盖。 |
| [07～10](index.html#E07BM-07) | 创建面积为 12.5 的桁架截面 Rod。从集合中选择两条边并指派。复查时消息区提示所有区域均已指派，无红色标记，无空集合。独立 MCP 进程执行只读自测。 |
| [11～12](index.html#E07BM-11) | 使用[同一面组三片壳的示例](../p0-e07ay/verification.md)。三片壳均有 Thin，上片另有 Thick。只抑制上片的 Thick，先前的 Thin 仍生效。查询只高亮未指派的实体。 |
| [13～16](index.html#E07BM-13) | 再抑制首条 Thin。查询得到一个体域和一片壳。勾选并命名为 Repair，保存重开，按部件 ID 和几何引用核对成员。 |
| [17～19](index.html#E07BM-17) | 指派截面时选择面域，回选 Repair 的面成员并指定 Thick。此时只有体域缺失。创建钢材的实体截面 Core。 |
| [20～21](index.html#E07BM-20) | 切换为体域，从同一个 Repair 中选择体成员，指派 Core。再次保存重开，查询缺失数为零。原集合仍保留当时的两个区域。 |
| [22～25](index.html#E07BM-22) | 自动载入独立网格夹具 TwoTets，检查两个体域同时高亮。保存 MeshRepair，退出后临时高亮被清除。独立 MCP 核对会话、对象及只读权限。 |

## 自测依据

- 两个用例都在临时工程内运行。第一段从创建线部件开始，材料已备好。第二段从截面指派管理器开始，预先生成实体、切槽壳片和四条指派。末段通过测试代码生成两组四面体，未演示 INP 导入。
- 几何用例同时核对消息区的数量、名称、实际图层红色像素和模型版本。对比混合部件四次查询，缺失数依次为 1、2、1、0。独立网格直接核对 VTK 高亮对象中的单元数、清除后的对象数量及显示偏移设置。
- 用 `cae_model_read` 比对部件与集合。Repair 的 `part_regions` 含一个键为 `2` 的壳片引用和一个键为 `3` 的体域名。MeshRepair 的体域为 Left 和 Right。集合是创建时的快照，不能用成员数推算目前仍有几处缺失。
- 检查以最后一条未抑制指派为准。没有截面、引用不存在或维度不符会被列出。即使全部区域已指派，仍需另查材料、方向、重叠、求解输入等。未对缺材料的截面重新分类。本例重开后消息区仍提示当前 MOOSE 接口不支持 Thin、Thick 两个壳截面，求解预检被阻断。本轮没有提交作业。

## E01 第 186 项双端复测

解压完整 Windows 构建包。在 100% 和 150% 缩放下分别打开新 PowerShell，进入包含两个 EXE 的目录后执行。不要遮挡窗口。检查输出目录内的高亮截图、工程及日志。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'missing_wire','missing_mixed') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
  Get-Content $log | Select-String 'E07BM|PASS|FAILED|MCP'
}
```

在 Abaqus/CAE 中建立相同的线部件和混合部件。选择 Tools → Query → Regions missing sections，逐项核对查询范围、抑制回退、对话框、默认集名、取消、保存及回选。记录语言、版本、缩放和实际截图。Windows、Abaqus 双端、极密集遮挡、重新切分后的集合迁移和其他来源的独立网格仍待核对。

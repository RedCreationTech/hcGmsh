# E07BG · 实体材料方向与三点基准坐标系

[19 步实录](index.html) · [回执](checks.txt) · [MCP 跨会话手册](../MCP跨AI会话使用手册.md)

## 对照实录复测

| 步骤 | 在 GMP-ISE 上操作 | 核对结果 |
|---|---|---|
| [01～04](index.html#E07BG-01) | 建立 100 × 60 × 60 mm 长方体。工具 → 基准 → 坐标系 · 三点（直角）。名称 Grain，原点 (5,10,15)，X 轴正向点 (8,14,15)，第三点先填 (11,18,15)，再改为 (5,10,17)。 | 第一次提示共线且没有新增对象。修正后只创建一个部件基准系。 |
| [05～06](index.html#E07BG-05) | 创建 Steel 材料与 Block 均质实体截面。点选实体，中键结束，再确认指派。 | 实体有生效截面。 |
| [07～08](index.html#E07BG-07) | 指派材料方向，选择实体后按中键。选择全局系，绕轴 3 旋转 90°。预览后确认、保存重开。 | 红色 1 轴指向正 Y，绿色 2 轴指向负 X，蓝色 3 轴指向正 Z。 |
| [09～14](index.html#E07BG-09) | 改选 Grain。分别绕局部轴 1、2、3 旋转 30°、−30°、30°，每次从原始坐标基出发。 | 每次预览、确认、保存重开并检查属性关键字。轴号对应的方向不变，其余两轴按右手定则旋转。 |
| [15～17](index.html#E07BG-15) | 预览全局方向但取消。属性模块中选择工具 → 查询 → 材料方向，点选实体后中键完成。 | 消息显示 SYSTEM、Grain、轴 3、30° 和方向 1 (0.5196, 0.6928, 0.5000)。查询与取消均不改变版本。 |
| [18～19](index.html#E07BG-18) | 巡览仅在临时副本中把 datum_id 改成缺失的 ID。检查 MCP 报错，恢复原文件并重新读取。 | 失效组有 material_error，无三轴数值。恢复后三轴与之前一致。 |

Grain 的原始 X、Y、Z 分别是 (0.6,0.8,0)、(0,0,1)、(0.8,−0.6,0)。INP 属性片段在 `*ORIENTATION` 下写原始 X、Y 和下一行的轴号、角度，`*SOLID SECTION` 引用同名方向。MCP 的 `cell_orientations` 直接给出旋转后的三轴，不能再次旋转。实体方向不进行壳面投影。

## Windows 复测

在软件解压目录打开新的 PowerShell 窗口，修改验收包路径。使用 Python 3 标准库复核四套数据。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'part_ui_e07_shell_cone','part_ui_e07_solid_axes') {
  $env:GMP_TOUR_STEP_FILTER = $case
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
}
python (Join-Path $review 'tests/verify_solid_axes.py') $env:GMP_SCREENSHOT_DIR
if ($LASTEXITCODE -ne 0) { throw '实体材料方向复核失败' }
```

## E01 第 180 项

在 Abaqus/CAE 用相同的坐标和截面，分别依照[三点直角坐标系](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-dtmtoolcsys.htm)、[指派材料方向](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignmatorient.htm)及[属性查询](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpquery.htm)复测。记录每次选区、中键、坐标系列表、转轴、预览和查询的差异。注意本软件用三个坐标输入框及列表选择，三轴绘于实体包围盒中心。

本机 macOS 通过两个定向用例，实录由 Qt 点击、控件设值与自动回读驱动。尚未核对 Windows 与 Abaqus 实机。三点直接拾取、柱面与球面基准系、壳面引用任意基准系、多体分裂后方向继承、逐单元方向场与真实求解仍待验。MCP 本轮提供只读查询，未增加写入材料方向的接口。

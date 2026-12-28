# E07BL · 梁方向查询与相邻壳片轴号避让

[21 步实录](index.html) · [自测回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [上轮极轴检查](../p0-e07bk/verification.md)

## 逐项查验

依据 Abaqus 的[属性模块查询手册](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpquery.htm)，从工具菜单进入查询，选择区域，在消息区核对梁方向或材料方向。本例额外显示参数中点的两根梁轴。标签的颜色、避让距离和显示数量属于本程序的显示设置，仍须实机比较。

| 步骤 | 操作与预期 |
|---|---|
| [01～02](index.html#E07BL-01) | 新建线部件，画从 (−40,−32) 到 (−40,0) 的直线及以原点为圆心、从 (40,0) 到 (−40,0) 的上半圆。属性 → 工具 → 查询 → 梁方向。选两条边，均提示未指派截面。 |
| [03～05](index.html#E07BL-03) | 新建 Aluminium 和工字形轮廓 I20，创建梁截面 Girder 并指派两条边。只查询其中一条，消息区用 ▶ 标识所选边，同时列出两条边均未指派梁方向。 |
| [06～07](index.html#E07BL-06) | 对两条边输入参考向量 (0,1,1)，预览后确认。保存重开，查询两条边。直边显示一对局部轴，半圆曲梁沿程显示五对。消息区列出实际生效的截面、近似 n₁ 和参数中点局部轴。 |
| [08](index.html#E07BL-08) | 单选半圆弧，视口只显示该边方向。消息区保留其他区域的方向记录。 |
| [09～11](index.html#E07BL-09) | 直边追加桁架截面 Rod。重新查询，直边只出现黄色杆轴 t，另一条边仍显示曲梁方向。独立 MCP 自测核对会话、对象和只读权限。 |
| [12～15](index.html#E07BL-12) | 打开三槽柱壳夹具，创建与母线重合的柱面基准。整组选中四片，指派方向后保存重开。基准尺寸见[极轴复测](../p0-e07bk/verification.md)。 |
| [16～17](index.html#E07BL-16) | 工具 → 查询 → 材料方向，选择四片壳，中键完成。每片消息含五个采样点和一段极轴重合。 |
| [18～21](index.html#E07BL-18) | 依次缩小，绕视角方位转 26°、仰角转 12°，再放大。四个极轴标签应可辨，各组数字不互相覆盖。读回的 20 组材料方向保持不变。 |

## 复算与读图

- 试件的截面转角为零。令 u = 1/√2，归一化参考向量为 (0,u,u)。将它投影到垂直于单位切向 t 的平面，再单位化得到 n₁。n₂ = t × n₁。直梁切向为 +Y，故 n₁ 为 (0,0,1)，n₂ 为 (1,0,0)。半圆弧中点切向为 −X，故 n₁ 为 (0,u,u)，n₂ 为 (0,u,−u)。
- 五次梁查询均检查模型版本和 `cae_model_read` 的部件字段保持不变。解析 `beam_axes` 时先查最后生效的截面。换成桁架后即使保留旧向量，也不能据此显示梁方向。
- 复验脚本直接检查 Qt 导出的九张 PPM 图层，识别标签底色、颜色和边框范围。未指派的两种状态应无轴号。梁全选、曲梁单选及桁架覆盖分别显示 12、10、11 个编号或杆轴标记。
- 壳片优先显示各片首组编号。一个采样点的编号需要整体放下，空间不足时会省略该组文字，箭头与实际几何数据保留。本机四个视角分别可见 4、4、4、5 组完整编号，每个视角均有 4 个极轴标签。其他分辨率和字体可能改变可见数量。脚本要求轴号数量一致且至少四组，并比较视角变化前后全部四片的 MCP 数据。
- 另在临时副本分别改错方向分量、选中标记、桁架消息、面数、壳片图层及梁图层，检查复验能否发现差异。图像检查按本程序配色和标签矩形执行，不能证明所有文字内容、引线归属或任意密集视图均正确。

## E01 第 185 项双端复测

Windows 完整免安装包与 Python 3.8 以上，分别在 100% 与 150% 缩放下新开 PowerShell，修改验收包路径后执行。避免遮挡窗口。每次使用新测试工程。首例先准备壳部件和已有材料，录像从新建线部件开始。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
$folders = @()
foreach ($case in 'beam_query','axis_labels') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $folders += $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
}
python (Join-Path $review 'tests/verify_orientation_labels.py') @folders
if ($LASTEXITCODE -ne 0) { throw "orientation label verification failed" }
```

Abaqus 端使用相同几何和有向边，核对 Tools → Query → Beam orientations 与 Material orientations 的选择范围、消息区、曲梁方向和视口符号。记录版本、缩放、图层、截面名称与差异。暂未核对任意三维曲梁、大规模重合对象、Windows 和 Abaqus 双端图符或求解器单元局部方向。

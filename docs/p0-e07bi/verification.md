# E07BI · 柱面和球面实体材料方向

[21 步实录](index.html) · [测试回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

## 按画面验收

| 片段 | 操作和预期 |
|---|---|
| [01～04](index.html#E07BI-01) | 建立长方体，范围为 X ±50，Y ±30，Z 0～60 mm。工具 → 基准 → 坐标系 · 三点。创建柱面系 Bore，依次输入 (0,0,30)、(3,4,30)、(0,0,31)。创建球面系 Ball，在 (0,0,30) 后留空回车。 |
| [05～06](index.html#E07BI-05) | 创建示例材料 Steel 与均质实体截面 Block，选择实体，中键完成并确认指派。 |
| [07～12](index.html#E07BI-07) | 属性 → 指派 → 材料方向。选实体，中键完成，选 Bore，分别绕局部轴 1、2、3 旋转 30°、−45°、90°。每次从原始坐标系计算，检查预览、保存重开和关键字。 |
| [13](index.html#E07BI-13) | 工具 → 查询 → 材料方向。点选实体后中键完成。参考点 (−28,−16.8,16.8) 的第一方向应约为 (0.2400,0.3200,−0.9165)。 |
| [14～19](index.html#E07BI-14) | 换用 Ball 重复三次指派。四处彩色三轴应随位置变化，中心为红色叉号并标有“极轴”。 |
| [20～21](index.html#E07BI-20) | 查询同一参考点，第一方向应约为 (0.5145,−0.8575,0.0000)。运行独立 MCP 只读自测。 |

## 如何核对方向

参照 Abaqus/CAE [材料方向指派](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignmatorient.htm)、[局部坐标系](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEMODRefMap/simamod-c-orientation.htm)和 [ORIENTATION 关键字](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-orientation.htm)。

- 柱面三轴依次为径向、周向和轴向。球面三轴依次为径向、周向和子午向。先在目标位置求局部坐标基，再绕指定局部轴按右手定则旋转。预览与查询按同一组部件坐标取样。
- 查看 `*ORIENTATION` 的 `SYSTEM`。柱面两点为 (0,0,30)、(0.8,−0.6,30)，球面两点为 (0,0,30)、(0,0,31)。检查下一行局部轴号与角度，以及 `*SOLID SECTION` 对该方向名的引用。其他软件可能选用同一极轴上不同的第二点，比较归一化后的轴向。
- 在各自实体内最多自动取五处。极轴或球心没有唯一周向，保留诊断且不返回三轴。中心不在实体内部时跳过，例如空腔。自动采样无法证明全体单元不存在奇点。

## MCP 与复核脚本

两种坐标系各做三次指派。每次经独立 `gmp_mcp` 进程查询五个自动点和七个指定点。指定点包含中心、另一处极轴点、三个内部点、一个外部点及一个边界点。共 72 条记录，42 组有效三轴和 30 条诊断。另验 32 点通过、33 点拒绝、错误体组、坐标数量和类型。查询前后版本不变。

独立脚本用方位角和纬度计算期望值，并检查六份 INP 与两次查询消息。另在临时副本中改动奇点结果、轴向、角度等九项，验证脚本能发现异常。全局与直角系另做回归，参见[上一轮操作](../p0-e07bh/index.html#E07BH-18)。

## Windows 与 Abaqus 双端复测

E01 第 182 项。在 Windows 软件目录新开 PowerShell，修改验收总包解压路径，使用 Python 3.8 或更高版本。两例分别保留临时目录。第一例生成 cylindrical1～3、spherical1～3 的 JSON 与 INP，以及两种方向的消息文本。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'polar_axes','solid_axes') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
  python (Join-Path $review "tests/verify_$case.py") $env:GMP_SCREENSHOT_DIR
  if ($LASTEXITCODE -ne 0) { throw "$case verification failed" }
}
```

Abaqus/CAE 端使用同样的实体、极轴和角度，记录选区、坐标系列表、附加旋转、方向预览及奇点提示。比较同一位置的轴向和导出属性。实录为 macOS 定向巡览，含 Qt 点击、控件设值及自动保存回读。Windows 和 Abaqus 实机尚待核对。当前验证范围为几何采样和属性片段，尚未覆盖空间变化附加角、壳面非直角基准系、逐单元求解以及 MOOSE 的空间方向映射。

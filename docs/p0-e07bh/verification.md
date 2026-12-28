# E07BH · 三点建立部件基准坐标系

[双章实录](index.html) · [测试回执](checks.txt) · [MCP 跨会话手册](../MCP跨AI会话使用手册.md)

本轮把 E07BG 的三行坐标表单替换为逐点提示。可交替使用视口拾取、提示区坐标输入和已有基准列表。选中原点后按空回车会直接创建，想继续定向请先选择轴点。

## 第一章　视口拾取与纠错

| 步骤 | 操作 | 预期 |
|---|---|---|
| [01～04](index.html#E07BH-01) | 建立 100 × 60 × 60 mm 实体。工具 → 基准 → 坐标系 · 三点，选直角，命名 Corner，继续。在原点提示按上一步。 | 部件原点有预览，返回定义框保留名称和类型。 |
| [05～07](index.html#E07BH-05) | 选 (50,30,60) 为原点，再点同一点。选 (0,30,60) 后退回，改选 (50,−30,60) 定义正 X。第三点先选 (50,0,60)，再改选 (50,30,0)。 | 重合与共线均给出提示，保留此前合法点。确认第三点才写入一次。X 沿负 Y，第三轴沿正 X。 |
| [08～09](index.html#E07BH-08) | 建柱面系 Bore，逐次输入 0,0,30 和 30,40,30，每次回车。平面点留空回车。 | 预览随输入更新。接受当前方向，径向基向量为 (0.6,0.8,0)。 |
| [10～11](index.html#E07BH-10) | 建球面系 Pole，选边中点 (0,−30,60)，输入 0,−30,70，平面点留空回车。 | 竖直径向有效，参考 R 沿全局正 Z。 |
| [12](index.html#E07BH-12) | 建直角系 Offset，输入原点 −32,10,20，下一步留空回车。 | 定义轴与全局方向一致。 |
| [13～15](index.html#E07BH-13) | 先用重名 Corner 再改名 Test。输入缺项坐标，改从视口拾取 Bore 原点，再退回用基准列表选择原点。坐标框按 Esc。 | 取消后仍只有四个基准，工程版本不变。 |
| [16～17](index.html#E07BH-16) | 保存重开，检查树、视口与 MCP。 | 直角系两套、柱面系与球面系各一套。对象编号、所属部件、原点与参考轴不变。 |

## 第二章　逐点输入与实体材料方向

[18～21](index.html#E07BH-18) 在另一个工程创建 Grain 直角系。按提示分别输入 (5,10,15)、(8,14,15)，第三点先用共线点 (11,18,15)，再改为 (5,10,17)。[22～31](index.html#E07BH-22) 依次核对均质实体截面、全局 3 轴正转 90°、局部 1、2、3 轴依次转 30°、−30°、30°。每次均从原始坐标基计算。 [32～36](index.html#E07BH-32) 检查取消、查询、失效引用和独立进程。最终材料方向 1 为 (0.5196,0.6928,0.5000)。数值依据见 [E07BG](../p0-e07bg/verification.md)。

## Windows 定向复测

解压软件和验收总包。在软件目录新开 PowerShell，按实际位置调整第一行。每例使用独立目录。保留第一例的 systems.json 和第二例的 axis0～3.json、axis0～3.inp、stale.json。复核脚本仅需 Python 3.8 或更高版本的标准库。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'datum_pick','solid_axes') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
  python (Join-Path $review "tests/verify_$case.py") $env:GMP_SCREENSHOT_DIR
  if ($LASTEXITCODE -ne 0) { throw "$case verification failed" }
}
```

## E01 第 181 项双端验收

按 Abaqus/CAE [三点定义基准系](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-dtmcsys3points.htm)执行相同操作，使用独立基准。核对原点、轴点与平面点的提示顺序、两种空回车、撤回、错误恢复、视口临时方向与树名称。第二章按[材料方向指派](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignmatorient.htm)记录方向和查询差异。尤其记录竖直轴后的默认方向。GMP-ISE 对非竖直首轴尽量保持第三轴朝上，对竖直首轴使用正 Y 作为第二轴。

本机实录由 macOS Qt 点击、键盘输入、控件设值和回读驱动。Windows 和 Abaqus 实机待核。GMP-ISE 把类型与三点方法放在同一项，按部件坐标创建独立基准。未实现随几何变化自动重建的关联基准、装配级三点坐标系、圆柱和球面材料方向场。柱面和球面的三轴仅标识定义基，实体材料方向仍只使用全局或直角系。

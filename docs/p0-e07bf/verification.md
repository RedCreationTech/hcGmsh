# E07BF · 查询曲面材料方向与截面指派

[双章实录](index.html) · [定向测试记录](checks.txt) · [MCP 跨会话手册](../MCP跨AI会话使用手册.md)

选中曲面后应当看到随表面变化的局部坐标轴。红色 1 轴和绿色 2 轴位于切平面内，蓝色 3 轴沿有向面法向。图中箭头来自几何上的内部采样点。每片最多五处，不能代表全部网格单元的积分点结果。

## 第一章　旋转锥壳的三条草图轴

| 实录步骤 | 操作和预期 |
|---|---|
| [01～04](index.html#E07BF-01) | 建立 100 × 60 × 60 mm 基体。在顶面用构造轴和一条斜线创建四分之一旋转壳，保留内部边界。草图线段端点为 (15,−3)、(21,3)。 |
| [05～06](index.html#E07BF-05) | 添加钢材与厚度 1 mm 的均质壳截面，按面集选中锥壳，指派 Skin。 |
| [07～08](index.html#E07BF-07) | 属性 → 指派 → 材料方向，选择旋转壳草图坐标系。选择法向轴 1，附加角 30°，继续，核对三轴并确认。 |
| [09～12](index.html#E07BF-09) | 依次改成轴 2、−30° 和轴 3、30°。每次保存重开，检查草图特征 ID、角度和五个面内点。 |
| [13～14](index.html#E07BF-13) | 自动化仅在临时工程副本中断开坐标系引用。MCP 应保留六个实体面，仅失效壳面带有 material_error。恢复原件，运行独立进程只读检查。 |

锥壳面积为 54√2π mm²。令原顶面上的局部坐标为 (x,y,z)，应满足 x²+z²=(18+y)²，−3<y<3。核对法向、旋转后下一轴的面内投影和两轴叉积。轴号只决定绕哪个参考轴旋转，最终局部 3 轴沿面法向。

## 第二章　从三槽壳片查询到支承面重选

从[三槽测试件](../p0-e07az/verification.md)副本开始。四片壳面共用原面组，薄截面覆盖全组，上面两片又被厚截面覆盖。

| 实录步骤 | 操作和预期 |
|---|---|
| [15～17](index.html#E07BF-15) | 在下方薄壳上选择旋转壳草图。轴 2 与该柱面相切，提示错误时工程版本保持不变。改选轴 1、30°。 |
| [18～19](index.html#E07BF-18) | 最上方厚壳选择草图轴 3、−30°，确认参考点和曲面箭头。 |
| [20～21](index.html#E07BF-20) | 工具 → 查询 → 截面指派，选面及整个面组，点选一片后中键完成。消息区四行里两行显示 Thin → Thick。退出查询。 |
| [22～23](index.html#E07BF-22) | 工具 → 查询 → 材料方向，仍按整组选取。核对两片 SYSTEM、一片手工指定向量 VECTOR、一片未指派。每个已指派的面有五组方向。查询前后工程版本和部件记录一致。 |
| [24～32](index.html#E07BF-24) | 把基体升到 110 mm，重新选择右侧面、原点和定向边。按顺序修复旋转壳及三条槽。最后一次确认才提交。 |
| [33～36](index.html#E07BF-33) | 检查截面覆盖，保存重开，再做材料方向查询。面域名改变，草图特征 ID、参考轴和角度不变。 |
| [37～39](index.html#E07BF-37) | 核对两个绑定方向的坐标基首行 (0,0,−1,0,1,0)，附加角行分别为 (1,30) 和 (3,−30)。检查装配网格和独立 MCP 自测。 |

前后两次查询的参考点坐标满足 (X,Y,Z) → (Z−10,Y,55−X)，方向满足 (x,y,z) → (z,y,−x)。脚本还检查半径 18 mm、螺距 12 mm、槽的位置、三轴正交与右手系、屏幕消息四位小数读数和关键字。两个用例合计核对 45 组方向。

## Windows 复测

在解压后的 Windows 软件目录新开 PowerShell 窗口，先修改验收包解压路径。两个巡览各用独立临时目录。需 Python 3 标准库。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
$folders = @{}
foreach ($case in 'cone','curved') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_shell_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  $folders[$case] = $env:GMP_SCREENSHOT_DIR
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
}
python (Join-Path $review 'tests/verify_shell_curved.py') $folders['cone'] $folders['curved']
if ($LASTEXITCODE -ne 0) { throw '壳面方向复核失败' }
```

第一目录包含 cone1～3.json。第二目录包含 top.json、side.json、两份同名消息文本和 curved.inp。按 E01 第 179 项复核 Abaqus/CAE 的[属性查询](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpquery.htm)、[坐标系选择](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignmatorient.htm)及[旋转和投影](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEMODRefMap/simamod-c-orientation.htm)。采用相同法向和坐标基，分别记录点选与结束动作、三轴位置、消息内容和退化方向提示。VECTOR 为本软件手工参考向量的标记。

本轮为 macOS 定向巡览，视频由 Qt 点击、控件设值与自动回读驱动。Windows 和 Abaqus 实机、实体材料方向、通用基准系、任意裁剪自由曲面、空间分布角和逐单元求解对照仍待核。

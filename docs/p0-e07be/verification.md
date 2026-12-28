# E07BE · 壳面法向轴、旋转投影和纯壳面查询

[14 步实录](index.html) · [自测回执](checks.txt) · [MCP 跨会话手册](../MCP跨AI会话使用手册.md)

测试从已指派 Skin 均质壳截面的水平矩形开始，长宽 100 × 60 mm。第二张矩形由测试程序绕过中心的 (−1,1,0) 方向旋转约 54.736°，法向为 (1,1,1)/√3。两张壳属于独立部件。斜壳是预制测试件，视频没有演示手工旋转部件。

## 逐步验收

| 实录 | 操作 | 预期 |
|---|---|---|
| [01～02](index.html#E07BE-01) | 在属性模块指派材料方向，按集选择水平壳，使用全局坐标系。把默认轴 3 改成轴 1 后继续。 | 轴 1 平行于该面，出现法向不合适的提示。版本不变，编辑器保留。 |
| [03～04](index.html#E07BE-03) | 选择轴 3，设置附加旋转 30°。预览面中心的 1、2 方向并确认，查看属性关键字。 | 材料 1 方向为 (0.8660,0.5000,0.0000)。原始基向量不预先旋转，角度单独写入。 |
| [05](index.html#E07BE-05) | 给新载入的斜壳指派 Skin。 | 斜壳面积 6000 mm²，法向三个分量相同，未沿用水平壳的方向。 |
| [06～07](index.html#E07BE-06) | 选轴 1、30°，继续、确认并预览关键字。 | 绕 X 轴旋转 Y，投影到斜壳。保存重开后读回 1 和 30。 |
| [08～09](index.html#E07BE-08) | 重进时检查回显，改轴 2、−30°。 | 绕 Y 轴负向旋转 Z。重开后保留负号。 |
| [10～11](index.html#E07BE-10) | 改轴 3、30°。 | 绕 Z 轴旋转 X。三次重开，水平壳保持轴 3 和 30°。 |
| [12～13](index.html#E07BE-12) | 选指定参考向量，输入 (1,1,0)，确认。再改成坐标系轴，试选轴 1，在预览时取消。 | 切换到向量时清除原法向轴编号。取消后仍保留向量，MCP 面记录和版本均未改变。 |
| [14](index.html#E07BE-14) | 启动独立 MCP 只读自测。 | 会话、对象数、版本与当前桌面一致。 |

## 独立判据

以单位法向 n 和附加旋转后的待投影轴 r 计算。用 n × r 归一化得到材料 2 方向，再用材料 2 方向叉乘 n 得到材料 1 方向。此方法与软件先求投影再取叉积的路径可相互校验。

| 斜壳法向轴和角度 | r | 材料 1 方向（部件坐标） |
|---|---|---|
| 1，30° | (0, √3/2, 1/2) | (−0.7406218, 0.6679844, 0.0726374) |
| 2，−30° | (−1/2, 0, √3/2) | (−0.6363806, −0.1248276, 0.7612082) |
| 3，30° | (√3/2, 1/2, 0) | (0.6679844, 0.0726374, −0.7406218) |

查看 `*ORIENTATION` 的两行数据。全局直角坐标系首行始终为 `1, 0, 0, 0, 1, 0`，下一行才是法向轴编号与角度。预览是属性片段，需匹配同名 ELSET。没有提交求解。

## MCP 复核

先用 `cae_session_get` 确认工程，按部件 ID 调用 `cae_part_faces`。纯壳面有独立的 `shell_region`，`cell_groups` 为空。按坐标系轴定义时，`material_normal_axis` 是选中的法向轴，`material_axis` 是旋转前的下一轴。对平面，`material_direction_1`、`material_direction_2` 是旋转并投影后的单位方向。曲面不能用单一投影值代表整片。另用 `cae_model_read` 对照同一壳片的 `material_normal_axes`、`material_angles` 和 `material_axes`。

## Windows 和 Abaqus 对照

在 Windows 解压目录另开 PowerShell，按实际验收包位置修改首行。使用 Python 3 标准库。结束后关闭窗口。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'part_ui_e07_shell_normal','part_ui_e07_shell_frame') {
  $env:GMP_TOUR_STEP_FILTER = $case
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
  if ($case -eq 'part_ui_e07_shell_normal') {
    python (Join-Path $review 'tests/verify_shell_normals.py') $env:GMP_SCREENSHOT_DIR
    if ($LASTEXITCODE -ne 0) { throw '壳面方向核对失败' }
  }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

脚本读取巡览输出目录下的 normal1～3.gmp.yaml、Flat 与 Slope1～3 的 INP 片段和同名 JSON 面记录。用例还会自动检查确认框的两条方向与 MCP 数值保留四位小数后是否一致。第二项复验上一轮的全局和草图向量随支承面变化的行为。

按 E01 第 178 项，在 Abaqus/CAE 的 Property 模块用 Assign → Material Orientation 对照[指派流程](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignmatorient.htm)、[旋转与投影规则](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEMODRefMap/simamod-c-orientation.htm)和 [ORIENTATION 数据行](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-orientation.htm)。保持面法向同向，分别记录轴选项、箭头方向、角度、导出的坐标基，以及平行轴时实际出现的提示。

本轮通过范围为 macOS 上两种平面壳的全局直角坐标轴与上一轮旋转壳向量回归。未验证 Abaqus 和 Windows 实机、旋转壳草图基下的三轴组合、任意基准系、空间变化角度及求解器逐单元场值。

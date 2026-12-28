# E07BB · 抑制与恢复切槽时的壳片合并和再分割

[实录](index.html) · [测试记录](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

从 [E07AZ](../p0-e07az/verification.md) 三槽部件开始。四个壳片属于同一面组，均指派 Thin，上部两片被 Thick 覆盖。两个厚壳片的材料方向都是正 Y，绕 3 轴附加旋转 15°。本次核对模型树中抑制和恢复第三条槽引起的几何变化。抑制截面指派本身不会改变几何。

| 实录 | 操作 | 验收结果 |
|---|---|---|
| [01～03](index.html#E07BB-01) | 在截面指派管理器抑制最末一条厚截面指派。在部件模块用第三条槽的特征菜单选择抑制。 | 提示两个壳片的指派或抑制状态不同。槽仍存在，版本、指派和部件均未变化。选择撤销更改，回到属性模块恢复最后一条指派。 |
| [04～06](index.html#E07BB-04) | 在较宽的厚壳片上把附加旋转改为 30°。再次抑制第三槽。 | 即使两个截面相同，方向不一致也要保留原部件。选择撤销更改，再把该片恢复到 15°。 |
| [07～09](index.html#E07BB-07) | 抑制第三条槽，查看截面指派管理器，保存并重开。 | 厚壳合并为一片，恢复到第二槽完成后的区域编号。三条薄截面加一条厚截面，只有一个材料方向。两个已合并的分片名应从网格中消失。 |
| [10～12](index.html#E07BB-10) | 在同一个特征菜单恢复第三槽，查看管理器，保存重开。 | 第三槽特征 ID 不变。恢复四片、六条指派和两处材料方向，逐条对照区域编号、几何引用、指派顺序和厚度。 |
| [13～14](index.html#E07BB-13) | 构建装配和网格，运行独立 MCP 只读自测。 | 四个分片组的并集与整组一致，各片均有三角形。独立进程握手、工具清单和会话对象一致。 |

## 几何复核

四分之一周的弧长是 9π mm。第三槽占去 0.5 × 9π mm²。抑制后合并的厚壳面积是 22.5π mm²，包括恢复的槽区。不能直接把两个旧面的面积相加。总壳面积从 40.5π 增至 45π mm²，恢复后回到 40.5π mm²。

复核脚本读取四份保存的工程和各自的 MSH 4.1 网格。joined 和 sections 的三片几何引用及厚度应一致。resumed 和 recut 的四片应一致。厚壳合并后 Y 范围为 2～6 mm，恢复后为 2～2.25 和 2.75～6 mm，另两片的厚度仍是 1 mm。

## 独立 MCP 写入复测

单独的 stdio 用例使用 [E07AX](../p0-e07ax/verification.md) 六特征部件，未配置截面。该用例与视频中的桌面操作分别执行。第二条槽在局部坐标中没有草图约束。对这张草图调用 `cae_sketch_edit`，先用 `dry_run=true` 预演，核对版本、回执和面积，换新请求号再提交。下面只生成操作列表，编号仅适用于这张原始草图。

```python
def notch(width_x):
    corners = [[-2, 1.5], [width_x, 1.5], [width_x, 2], [-2, 2]]
    return [dict(op="replace", entity_id=i + 1,
                 geometry=dict(type="line", points=[corners[i], corners[(i + 1) % 4]]))
            for i in range(4)]
```

1. 用 `operations=notch(15)` 和 `regenerate=true` 将贯通槽缩成缺口。三片变两片。两个旧区域映射到同一新区域，总面积为 45π + 9 arccos(15/18) mm²。
2. 重新查版本和图元，传 `operations=notch(20)` 还原贯通槽。两片变三片，映射方向相反，三个编号和原来一致。再用 `cae_part_faces` 验证。
3. 此流程只改草图，没有单独开放 MCP 特征抑制命令。受约束草图请先查阅 [E07BA](../p0-e07ba/verification.md)。

## Windows 与 Abaqus 复验

在 Windows 解压目录的新 PowerShell 窗口运行。先修改验收资料目录。测试使用临时工程，不连接用户工程。完成后关闭该窗口。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'part_ui_e07_shell_merge','native_shell_split_contract') {
  $env:GMP_TOUR_STEP_FILTER = $case
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
  if ($case -eq 'part_ui_e07_shell_merge') {
    python (Join-Path $review 'tests/verify_shell_sections.py') $env:GMP_SCREENSHOT_DIR --merge
    if ($LASTEXITCODE -ne 0) { throw '壳片网格核对失败' }
  }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

对照 Abaqus/CAE [抑制特征](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-ftsfeaturesuppressbtn.htm)和[重新生成部件](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsregenbtn.htm)。在两端对同一末级切槽执行 Suppress 和 Resume，逐项记录选择、提示、恢复范围和截面变化。冲突拦截是 GMP-ISE 的保护规则，Abaqus 对应行为尚待 E01 第 175 项实机比对。

本轮只验证同一支承面、同一面组的几何变化。跨组、改变支承面、全部壳片消失、大面积无重叠、多部件共享截面和壳求解未在本次验证。

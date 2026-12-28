# E07AZ · 已指派截面的壳片再次切槽

[操作录像](index.html) · [定向回执](checks.txt) · [操作前的双槽部件](../p0-e07ay/verification.md) · [MCP 手册](../MCP跨AI会话使用手册.md)

使用 E07AY 的三个壳片。下片、中片和上片都有 Thin 截面，厚 1 mm。上片另有后指派的 Thick，厚 3 mm。测试自动准备双槽部件，录像从保存重开后开始。

| 录像 | 操作 | 核对 |
|---|---|---|
| [01～03](index.html#E07AZ-01) | 打开属性模块的截面指派管理器。核对上片重叠行。仅选上片，指派材料方向 (0,1,0)，绕 3 轴附加旋转 15°，再抑制 Thick。 | 上片临时使用 Thin，Thick 保留在记录中。 |
| [04～05](index.html#E07AZ-04) | 在部件模块选择形状 → 切削 → 拉伸。选顶面，原点 (0,0,60)，以右侧直边定向。画矩形，角点 (−2,2.25) 和 (20,2.75)，翻转切削方向，深度 24 mm。 | 上片拆成两片。两个后继区域都保留 Thin 和已抑制的 Thick。共四个区域、六条记录。原面组不变。两个子面都继承材料方向和转角。 |
| [06～07](index.html#E07AZ-06) | 撤销切槽，重新进入指派管理器，恢复 Thick。 | 撤销后恢复原先三片、四条记录和两份截面区域清单。恢复后仅上片为 3 mm。 |
| [08～10](index.html#E07AZ-08) | 用 MCP 在同一顶面重做第三条槽。先不允许拆分，再允许拆分并预演，最后正式提交和重放。 | 默认拒绝和预演都不改变模型版本。预演只列一个原区域及两个子区域。正式提交只增加一次版本，子区域标识与桌面操作一致。 |
| [11～12](index.html#E07AZ-11) | 检查管理器和属性关键字。 | 两对重叠记录，均为厚截面生效。四个 ELSET 对应两处 1 mm 和两处 3 mm。两条 ORIENTATION 均为绕 3 轴旋转 15°。 |
| [13～15](index.html#E07AZ-13) | 保存重开，读取面和截面，构建装配，生成网格，运行独立进程只读自测。 | 原面组 ShellSlots 的成员和四个单片组的并集相同。各片都有三角形。原来的上片区域不再出现在新网格中。 |

## 独立判据

旋转半径 18 mm，四分之一圆周长 9π mm。第三条槽宽 0.5 mm，总面积从 45π 变为 40.5π mm²。厚壳两片的平均宽度分别为 0.25 和 1.75 mm，面积约 7.069、49.480 mm²。基体体积仍为 360000 mm³。

[核对脚本](../../tests/verify_shell_sections.py)分别读取 sections.gmp.yaml、recut.gmp.yaml 和工程各自的 MSH 4.1 文本网格。按三角形节点的 Y 范围应读到 −3～0.5、1～1.5、2～2.25 和 2.75～6 mm。核对旧区域消失、两个未切片标识不变、材料截面编号、各截面作用域和两个子面的材料轴及附加角度。脚本只针对本用例的固定输出格式。

## Windows 与 Abaqus 复验

在 Windows 解压目录的新 PowerShell 窗口运行。先修改验收资料目录。测试使用临时工程，不连接用户工程。完成后关闭该窗口。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'part_ui_e07_shell_recut','native_shell_split_contract') {
  $env:GMP_TOUR_STEP_FILTER = $case
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
  if ($case -eq 'part_ui_e07_shell_recut') {
    python (Join-Path $review 'tests/verify_shell_sections.py') $env:GMP_SCREENSHOT_DIR --recut
    if ($LASTEXITCODE -ne 0) { throw '壳片网格核对失败' }
  }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

参考 Abaqus/CAE [拉伸切削](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtcutextrudebtn.htm)、[截面指派](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignsection.htm)和[指派管理器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignsectionmanage.htm)。本例按几何内核提供的原面和子面关系保留指派。Abaqus 怎样组织切削后各条记录、抑制状态和颜色，须按 E01 第 173 项双端实测。

录像由定向巡览驱动。第 8～10 步直接调用桌面 MCP 处理函数，回执见 checks.txt。独立 stdio 子进程另测面查询、切槽映射与关联特征重建。工作流提示仍含未配置的分析条件，未提交求解。其他材料轴与坐标系、跨历史编辑、异源模型、任意旧网格和真实壳求解不计入本例通过范围。

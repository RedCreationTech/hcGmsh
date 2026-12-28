# E03O · 在嵌套装配中分别选择壳面片段

[分章演示](index.html) · [定向测试](checks.txt) · [整组选取](../p0-e03n/verification.md) · [MCP 使用手册](../MCP跨AI会话使用手册.md)

本例将两个相同部件放在左右两侧，再把它们依次引用到 Middle 和 Top。两侧面片在源部件中的形状、面积、位置都相同。请核对当前选中的是哪个子实例，避免只按面积判断。尺寸单位为毫米。

## 跟随视频复验

| 视频 | 操作 | 判据 |
|---|---|---|
| [01～08](index.html#E03O-01) | 按[双槽参数](../p0-e07ax/verification.md)在 100 × 60 × 60 的板上建立旋转壳并连切两槽。 | 总面积 45π mm²。三个片段仍属于一个源面组。 |
| [09～13](index.html#E03O-09) | 在装配模块创建独立实例。创建 ShellSlots，选择局部区域，以源区域为范围，筛选面后点击其中一片，中键完成，构建装配。 | 一个组名选中全部三片，均为独立壳面。 |
| [14～15](index.html#E03O-14) | 再创建一个独立实例，初始位置 X 平移 120。新建 Middle，创建模型实例，引用原模型并上移 10。 | 默认源模型即使没有独立工作区编号也可建立局部集。 |
| [16～17](index.html#E03O-16) | 创建 TwinFaces，选模型实例，中键完成。勾选局部区域，范围切到几何，筛选面。再筛选左侧子实例，点选局部 Y 大于 2 的壳片。 | 共有六个壳片条目。选中左侧一片后，该组其余两片保持未选。 |
| [18～19](index.html#E03O-18) | 切换右侧实例，Shift 加选对应片。Ctrl 减选右片再加回，切回全部实例，查看实例局部坐标，中键完成。 | 选中数依次为 2、1、2。两条引用的壳面几何特征一致，子实例路径不同。坐标切换不改变选择。 |
| [20～21](index.html#E03O-20) | 新建 Top，引用 Middle 并上移 12。创建 RightOnly，在几何范围中仅选右侧对应片。 | 右片路径包含中间层、右实例和源部件。顶层只有一个本地集，另两个集来自引用模型。 |
| [22～24](index.html#E03O-22) | 构建装配，保存重开，再构建并生成三维网格。执行 MCP 自测。 | 三个物理组分别包含 3、2、1 个面。核对成员关系、定位和网格节点，不能只检查数量。 |

**独立判据**　上方壳片的宽度沿四分之一圈从 1 增至 4，平均 2.5，半径 18，因此单片面积为 22.5π ≈ 70.686 mm²。ShellSlots 应只在左侧。TwinFaces 和 ShellSlots 交集为左侧一片，差集正好是 RightOnly。右片节点的 X 坐标位于 120 附近，两侧节点 Z 均在 82 到 100 之间。

## Windows 复测和双端差异

解压后单独打开 PowerShell，在应用目录执行，完成后关闭该窗口。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($step in 'part_ui_e03_shell_fragments') {
  $env:GMP_TOUR_STEP_FILTER = $step
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $p = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($p.ExitCode -ne 0) { throw "$step failed" }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

参照 Abaqus/CAE 的[创建部件或模型实例](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-asmcreateinstancebtn.htm)、[模型实例与集合继承](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-asmconceptsmodelinstancesinp.htm)及[几何集合](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-setconcset.htm)。按 [E01 第 171 项](../E01-Windows与Abaqus双端验收.md) 核对选择范围、子实例筛选、选中反馈及继承层级。实体与壳的截面仍应在源部件上指派。此例没有覆盖分片独立指派、同一子实例内重合面消歧、变形后迁移或跨实例求解。

# E03N · 在装配中选择分片后的壳面组

[分章实录](index.html) · [测试记录](checks.txt) · [源部件开槽](../p0-e07ax/verification.md) · [MCP 手册](../MCP跨AI会话使用手册.md)

本例验证一个源面组含多片互不相连的壳面时，装配局部集能否选中整个组，并准确传给装配物理组。长度单位为毫米。

| 章节 | 桌面操作 | 验收判据 |
|---|---|---|
| [01～04](index.html#E03N-01) | 创建 100 × 60 × 60 实体。选顶面、原点和右边，以正 Y 轴为构造线，将 (18,−3) 到 (18,3) 的线段旋转 −90°，螺距 12，保留内部边界。 | 板上出现一片旋转壳，体积 360000 mm³，壳面积 54π mm²。 |
| [05～08](index.html#E03N-05) | 从顶面向外拉伸切削，深度 24。两个矩形 X 都从 −2 到 20，Y 分别为 0.5 到 1 和 1.5 到 2。 | 壳面分为三片，仍是原来的一个面组。 |
| [09～11](index.html#E03N-09) | 切换至装配，创建独立实例。创建集合，选实例并中键完成，命名 ShellSlots。切换局部区域，筛选面。 | 未筛选时有一个体域和一个面组。筛选后只显示一个面组。提示指出该组含三片。 |
| [12～13](index.html#E03N-12) | 在视口点选开槽后的壳面，中键完成，生成装配。 | 三片共用一个选中行。只有一个名为 ShellSlots 的二维物理组，含 3 个独立面，均无上级体，面积之和 45π mm²，允许差 0.005。 |
| [14～15](index.html#E03N-14) | 保存、重开、再次生成装配。执行只读 MCP 自测。 | 实例 ID、集合 ID 和区域名保留。MCP 读取的 instance_regions 对该实例只记录一个组名，两次装配的三片面积之和相同。 |

## Windows 复测和双端差异

解压后单独打开 PowerShell，在应用目录执行，完成后关闭该窗口。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($step in 'part_ui_e03_shell_groups') {
  $env:GMP_TOUR_STEP_FILTER = $step
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $p = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($p.ExitCode -ne 0) { throw "$step failed" }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

参照 Abaqus/CAE 的[集合与表面工具](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-setintro.htm)和[编辑集合与表面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-sethelpeditsets.htm)，按 [E01 第 170 项](../E01-Windows与Abaqus双端验收.md) 对照集合创建、选择反馈、中键完成和重开。当前局部区域按源面组选择。本例未验证单独选取其中一片、多个嵌套实例、截面或载荷的求解映射。桌面负责创建集合，MCP 负责读回验证。

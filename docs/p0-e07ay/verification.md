# E07AY · 同一面组的壳片如何分别指派截面

[分章录像](index.html) · [定向回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [Windows 与 Abaqus 复测表](../E01-Windows与Abaqus双端验收.md)

目标是在同一旋转壳上切两条槽，使下片和中片厚度为 1 mm，上片厚度为 3 mm。用两层模型实例检查属性是否随两个副本继承。示例中所有长度均用毫米。厚度是壳截面的属性，选择厚截面不会改变壳面几何。

## 逐步验收

| 录像 | 操作 | 核对结果 |
|---|---|---|
| [01～08](index.html#E07AY-01) | 按[双槽示例](../p0-e07ax/verification.md)在实体顶面旋转生成壳面并切两槽。 | 源面组有三片，合计面积约 141.372 mm²，实体体积保持 360000 mm³。 |
| [09～13](index.html#E07AY-09) | 装配中创建独立实例，选择局部区域，按源区域选面，建立 ShellSlots。 | 整组高亮。按中键完成后，构建装配，核对三片独立壳面。 |
| [14～17](index.html#E07AY-14) | 回到源部件，在属性模块创建 Steel、均质壳 Thin 和 Thick，厚度分别填 1 和 3。选择指派截面，筛选面，点“集…”选择 ShellSlots，指定 Thin。 | 可选三片、整个面组或已有集合。三片各有一条薄截面记录。 |
| [18～19](index.html#E07AY-18) | 重新指派。在“整个面组”下点上片，再切到“部分壳面”，不按修饰键点同一位置。中键结束，选择 Thick 并确认。 | 选中数量从 3 变为 1。上片新增一条厚截面记录，另外两片仍为 Thin。 |
| [20～22](index.html#E07AY-20) | 打开截面指派管理器，查看重叠行。单击 Thick 行左侧图标抑制，再次单击恢复。 | 上片生效截面依次为 Thick、Thin、Thick，其他片不变。管理器中的未指派体域是实体基体。 |
| [23～24](index.html#E07AY-23) | 预览属性关键字，保存重开并通过 MCP 回读。 | 三个不同的 ELSET、三条有效壳截面关键字。工程保留四条有序指派，包括被覆盖的一条。 |
| [25～30](index.html#E07AY-25) | 沿 X 再放一个实例，间距 120。新建 Middle 引用源模型，上移 10。用[几何范围](../p0-e03o/verification.md)各取一片上片作为 TwinFaces。 | 两片的几何特征相同，所属实例不同。用 Shift 加选、Ctrl 减选后重新加回。 |
| [31～35](index.html#E07AY-31) | 新建 Top 引用 Middle，上移 12。单选右片建 RightOnly，构建、保存重开并生成网格。运行独立 MCP 只读自测。 | 三个分片区域各含左右两片，共六个独立面。厚截面对应的两个面必须和 TwinFaces 完全相同。每个面都有三角形。 |

**辨认界面提示**　源部件改动后已有装配会暂时标记 Stale，请按演示重建装配。管理器中的绿色表示一条有效指派，黄色表示同一区域存在重叠。演示工程没有配齐分析步、载荷和实体基体等求解条件，工作流检查仍有错误。当前 MOOSE 接口也未支持这里的壳截面，不能把装配网格生成成功作为作业可提交的依据。

**独立核对**　源工程的 MSH 4.1 文件应保留原面组，各片另外有独立的物理组。按三角形节点的 Y 坐标范围核对下片 −3～0.5、中片 1～1.5、上片 2～6。将组名与工程中该区域最后一条未抑制记录对应，再核对截面标识和厚度。不要把同时属于原组和单片组的单元重复计数。

## 复测范围

[Assigning a section](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignsection.htm) 和 [Managing section assignments](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignsectionmanage.htm) 是本轮参考。手册中的整片与部分选择针对 Skin，本例对象为与实体共存的独立壳面。需要在 Abaqus 实机上另核面筛选、提示区、颜色及指派管理器的差异。

在 Windows 新包解压目录的独立 PowerShell 窗口执行以下命令。把 `$review` 改为验收包解压目录。[网格核对脚本](../../tests/verify_shell_sections.py)只使用 Python 3 标准库，按此用例输出的 YAML 和 MSH 4.1 文本结构读取。结果写入新临时目录，测试后关闭该窗口。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'part_ui_e07_shell_sections','native_shell_split_contract') {
  $env:GMP_TOUR_STEP_FILTER = $case
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
  if ($case -eq 'part_ui_e07_shell_sections') {
    python (Join-Path $review 'tests/verify_shell_sections.py') $env:GMP_SCREENSHOT_DIR
    if ($LASTEXITCODE -ne 0) { throw '壳片网格核对失败' }
  }
}
```

本轮验收覆盖 macOS 上的新建工程、源部件属性、几何区域、装配投影、网格和 MCP 回读。旧工程已有网格不会自动补写单片物理组，应在副本上重建并核对。形状改变后需检查失效区域。真实壳单元求解、完整 INP 往返、复合铺层、截面偏置、其他拓扑变化和双端 UI 一致性未签收。

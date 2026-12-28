# E07BC · 基体高度变化后重新选择旋转壳与切槽的支承面

[分步实录](index.html) · [自测记录](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

从 [E07AZ](../p0-e07az/verification.md) 三槽部件副本开始。长宽为 100 × 60 mm，基础拉伸高度为 60 mm。原顶面上有旋转壳及三道槽，四个壳片属于同一面组。四条 Thin 指派中两条被 Thick 覆盖。厚壳采用正 Y 方向和 15° 附加角度。

## 桌面操作

| 实录 | 操作 | 应看到的结果 |
|---|---|---|
| [01～02](index.html#E07BC-01) | 部件模块双击基础拉伸，深度改为 85 mm。首次重选时取消。 | 系统定位到旋转壳失效的父面。取消后原部件、网格、指派和版本保持不变。可再次重选。 |
| [03～04](index.html#E07BC-03) | 重选顶面，指定原点 (0, 0, 85)，选右侧平行 Y 的边作为定向边。保留原轴、开放线段和螺距，完成草图并确认。 | 下一处为第一槽。已暂存的更改尚未写入部件。 |
| [05～10](index.html#E07BC-05) | 依次给三条槽选择同一顶面、原点和定向边。保留矩形、深度和翻转方向。 | 逐步定位下一处失效引用。确认第三槽后，五个特征一次性更新，版本只增加一次。 |
| [11～12](index.html#E07BC-11) | 打开截面指派管理器并滚动到最后两行，保存重开。 | 六条指派顺序与覆盖状态不变。体积 510000 mm³。四个新区域中仅两个厚壳片带有材料方向。 |
| [13～15](index.html#E07BC-13) | 将基础拉伸再改到 110 mm。重选 X=50 的右侧面，原点 (50, 0, 55)，选底部平行 Y 的边。 | 支承面法向为正 X，草图横轴朝负 Z，纵轴朝正 Y。旋转壳从顶面转到侧面。 |
| [16～21](index.html#E07BC-16) | 顺序修复三条槽。每次选择相同的侧面、原点与底边。 | 确认第三槽才提交。五个特征 ID 保持不变，体积 660000 mm³。 |
| [22～25](index.html#E07BC-22) | 复查六条指派，保存重开，构建装配网格，独立 MCP 进程只读自测。 | 重新读取四个新面域，确认两薄两厚、六条指派、两个材料方向。整组与四个单片物理组覆盖相同的三角形面。 |

## 核对几何和属性

新旧壳面在空间上没有交集。按旋转壳生成特征的原点、法向、横轴建立坐标变换，变换旧壳片后再在同组内比较实际相交面积。后续某条槽的局部坐标变化不能替代整个旋转壳的参考系。若变换后仍缺少来源或指派相互冲突，不应提交。

- 原始壳面 Z 在 60～78 mm 内，平移后 Z 在 85～103 mm 内。
- 以旋转壳的局部坐标 (x,y,z) 表示点，转到侧面后世界坐标为 (50+z, y, 55−x)。网格 X 为 50～68 mm，Z 为 37～55 mm。旋转轴平行 Y，因此原正 Y 参考向量不变。
- 四片的局部面积从下至上分别为 18π、4.5π、2.25π、15.75π mm²。厚度依次为 1、1、3、3 mm。用脚本分别检查 sections、recut、support、side 四份保存工程和网格，局部形心、面积、包围盒及厚度须一致。

## MCP 交接

本例中在桌面重选支承面。完成后使用 `cae_session_get` 确认会话与版本，再用 `cae_part_faces` 读取全部面。按 `shell_group` 筛选，核对 `shell_region`、`area` 和 `effective_section_id`。用 `cae_model_read` 回读部件的 `section_assignments`、`material_axes`、`material_angles`，以及四个后继特征的 `origin`、`normal`、`x_axis`。保存重开后必须重新读取会话。不要复用原面编号。

视频末尾运行独立只读自测。另一个独立 stdio 定向用例用原生草图测试切槽、回滚、缺口重建、重新分片和回读。未开放远程代替用户重选失效支承面的命令。

## Windows 与 Abaqus 复验

在 Windows 解压目录的新 PowerShell 窗口运行。先修改验收资料目录。测试使用临时工程，不连接用户工程。完成后关闭该窗口。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'part_ui_e07_shell_support','native_shell_split_contract') {
  $env:GMP_TOUR_STEP_FILTER = $case
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
  if ($case -eq 'part_ui_e07_shell_support') {
    python (Join-Path $review 'tests/verify_shell_sections.py') $env:GMP_SCREENSHOT_DIR --support
    if ($LASTEXITCODE -ne 0) { throw '壳片网格核对失败' }
  }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

参考 Abaqus/CAE [草图与部件模块](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-prtsketcher.htm)、[重新生成部件](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsregenbtn.htm)及[材料方向指派](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignmatorient.htm)。按 E01 第 176 项对照两端如何定位失效特征、暂存引用修复、重选原点和定向边、恢复几何与截面。若 Abaqus 自动保留引用，请记录实际过程和提示差异，不要求刻意制造相同弹窗。

本轮为 macOS 定向验收。同组内平行面重新定位和绕 Y 轴转到垂直侧面已验。任意斜面、材料参考轴不平行旋转轴、变形后局部不重叠、跨面组、逐片装配集重绑和壳求解不在本次通过范围。

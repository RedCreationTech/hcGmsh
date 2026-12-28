# E07BD · 旋转壳换面时区分全局方向和草图方向

[分步实录](index.html) · [自测记录](checks.txt) · [跨 AI 手册](../MCP跨AI会话使用手册.md)

同一个参考向量 (3, 4, 0)，换面后应该指向哪里？要先看它用哪个坐标系。[上一轮](../p0-e07bc/verification.md)只验了平行旋转轴的正 Y 方向。这次用带 X 分量的参考向量，在同一组壳片上对照两种设置。以 [E07AZ](../p0-e07az/verification.md) 的三槽部件为起点，部件高 60 mm。

## 操作与判据

| 实录 | 操作 | 验收点 |
|---|---|---|
| [01～02](index.html#E07BD-01) | 属性模块指派材料方向，点选最下方薄壳片，中键完成。参考坐标系选全局（部件），输入 3,4,0，附加角 15°。继续并确认。 | 预览材料轴。参考向量归一化为 (0.6, 0.8, 0)。 |
| [03～04](index.html#E07BD-03) | 点选最上方厚壳片，选择 Shell revolve-1 的草图坐标系，输入相同分量和角度。保存重开。 | 顶面草图的 X、Y 轴与部件同向，此时两片的参考向量相同。只有厚壳片记录了生成特征 ID。 |
| [05～13](index.html#E07BD-05) | 基体高度改为 110 mm。顺序重选旋转壳和三条槽的支承面，均选右侧面，原点 (50, 0, 55)，定向边选底部平行 Y 的直边。 | 新草图横轴为负 Z，纵轴为正 Y，法向为正 X。第四次修复确认前部件和版本不变，完成后版本只增加一次。 |
| [14～16](index.html#E07BD-14) | 检查截面指派，保存重开，预览属性关键字。 | 六条指派仍有两条厚截面覆盖。三个 *ORIENTATION 块的附加角均为 15°。对照下表核对方向。 |
| [17～18](index.html#E07BD-17) | 生成装配网格，运行独立 MCP 只读检查。 | 原面组和四个壳片覆盖同一批面。会话、版本和对象一致。 |

### 换面后的预期值

| 面积（mm²） | 生效厚度（mm） | 坐标系 | 部件坐标中的参考向量 |
|---|---|---|---|
| 18π | 1 | 全局 | (0.6, 0.8, 0) |
| 4.5π | 1 | 未指派 | 无 |
| 2.25π | 3 | 全局 | (0, 1, 0) |
| 15.75π | 3 | 旋转壳草图 | (0, 0.8, −0.6) |

本例中，局部向量 (x, y, z) 转为部件向量 (z, y, −x)。方向只应用旋转，不能加上原点位移。核对的是附加旋转前的参考向量。弯曲壳面上每个单元投影后的材料轴仍需结合局部法向检查。

## MCP 复核

在桌面保存重开后先用 `cae_session_get` 确认目标工程，再用 `cae_part_faces` 翻页。按 `shell_group` 筛出四个独立的 `shell_region`。本例可按面积区分壳片。读取 `effective_section_id`、`material_axis`、`material_angle` 及可选的 `material_frame_feature_id`。用 `cae_model_read` 对照部件的 `material_axes`、`material_angles`、`material_frames` 和生成特征编号。旧工程中已有方向且没有绑定记录的，沿用全局方向。

视频中人工操作由 Qt 巡览驱动，换面和指派在桌面完成。面查询与工程回读由测试自动比对，独立进程另验只读连接。另一个定向用例通过 stdio 操作原生草图、切槽和重建。没有新增远程指派材料方向的写命令。

## Windows 与 Abaqus 复核

在 Windows 程序解压目录打开新的 PowerShell 窗口，修改验收包路径。使用 Python 3，无需额外库。关闭窗口即可清除本次环境变量。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'part_ui_e07_shell_frame','native_shell_split_contract') {
  $env:GMP_TOUR_STEP_FILTER = $case
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
  if ($case -eq 'part_ui_e07_shell_frame') {
    python (Join-Path $review 'tests/verify_shell_sections.py') $env:GMP_SCREENSHOT_DIR --frame
    if ($LASTEXITCODE -ne 0) { throw '壳片网格核对失败' }
  }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

按 E01 第 177 项对照 Abaqus/CAE [材料方向指派](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignmatorient.htm)。在属性模块选择区域，分别使用全局和与特征关联的局部基准系，记录法向选择、附加旋转、方向预览和重建后的实际表现。若两端参考系定义不同，先记录基向量再比较。

本轮在 macOS 验证同一旋转壳从顶面转到垂直侧面。当前使用生成草图的直角坐标系和固定轴 3，尚未覆盖 Abaqus 的任意基准系选择、其他法向轴、空间变化角度、斜面和壳求解。Windows 与 Abaqus 实机待核。

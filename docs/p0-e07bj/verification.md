# E07BJ · 壳面部件基准与材料方向

[30 步实录](index.html) · [定向测试回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

## 逐段验收

| 片段 | 操作和预期 |
|---|---|
| [01～04](index.html#E07BJ-01) | 拉伸 100 × 60 mm 矩形，高 60 mm。顶面绘制从 (15,−3) 到 (21,3) 的线段，绕草图 Y 轴旋转 90°，保留四分之一锥壳。 |
| [05～09](index.html#E07BJ-05) | 工具 → 基准 → 三点坐标系。三次均输入 (0,0,60)、(1,0,60)、(0,0,59)，依次建立直角系 Local、柱面系 Bore 和球面系 Ball。指派 1 mm 均质钢壳截面。 |
| [10～12](index.html#E07BJ-10) | 属性 → 指派材料方向，选锥壳和 Local，绕轴 3 正转 30°。核对预览并确认，保存重开，检查输入预览。 |
| [13～16](index.html#E07BJ-13) | 改选 Bore。试用周向轴 2，提示与法向垂直且版本不变。选径向轴 1，正转 30°。首点的第一方向约为 (0.8436,0.2673,−0.4657)。 |
| [17～21](index.html#E07BJ-17) | 使用 Ball，绕轴 1 负转 30°。重开后读取五个点。在临时副本断开基准引用，受影响的壳片返回 material_error，其他六个实体面仍可查。恢复原工程并检查 MCP 只读权限。 |
| [22～26](index.html#E07BJ-22) | 从第二个定向用例已完成三槽切削的旋转壳开始。建立 Bore，整组选中四片，拒绝轴 2，改用轴 1 正转 30°。重开后检查四条壳截面关键字和独立方向引用。 |
| [27～30](index.html#E07BJ-27) | 工具 → 查询 → 材料方向，中键完成。对照四行参考点与每片的五组样本。改为部分壳面选择，只将上片切换到草图坐标系，轴 3 负转 30°。保存重开，另外三片应保持 Bore。 |

## 手册依据与数值核对

按 Abaqus 的[材料方向指派](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignmatorient.htm)、[方向投影](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEMODRefMap/simamod-c-orientation.htm)及[方向关键字](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-orientation.htm)核对。三个基准都以部件坐标定义。更换生成草图的支撑面时，独立基准保留在部件原位置。选择草图坐标系时，方向跟随草图。

- 以所选局部轴旋转，按 1 → 2 → 3 → 1 取下一轴，投影到壳面后单位化得到方向 1。壳面法向叉乘方向 1 得到方向 2。比较前先核对壳面正反向。
- 本例的极轴沿部件 +Y。柱面径向按 (x,0,z−60) 归一化，球面按 (x,y,z−60) 归一化。周向均按 (z−60,0,−x) 归一化。直角系的前两轴沿 +X 和 −Z。INP 预览写入原始基准和附加旋转，柱面或球面写入极轴上的两点。
- 复算脚本由几何独立求法向和局部参考轴，用两次叉乘计算面内方向。比较锥壳 15 组、四片壳 20 组、四份 INP 和四行查询消息。另在临时副本改错两条方向、参考轴、法向、角度符号和极轴位置，核对脚本逐一拒绝。
- MCP 通过 `cae_part_faces` 对照 `shell_region` 与 `effective_section_id`。柱面、球面没有统一旋转前向量，请看每条 `material_samples` 的 `reference_axis`。本轮由桌面指派，独立 MCP 子进程另核会话、对象和只读权限。

## E01 第 183 项双端复测

在 Windows 程序目录新开 PowerShell，修改验收包路径。需完整的同版桌面与 MCP 程序，以及 Python 3.8 以上。使用空测试会话，执行中保持桌面可见。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
$folders = @()
foreach ($case in 'shell_datum','piece_datum') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $folders += $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
}
python (Join-Path $review 'tests/verify_shell_datum.py') @folders
if ($LASTEXITCODE -ne 0) { throw "shell datum verification failed" }
```

第一目录包含 cone1～3 对应的 JSON 和 INP，第二目录包含 pieces.json、pieces.inp 和 top.txt。Abaqus 端按表重建同一几何，依次选择区域、基准、法向轴与角度，比较三轴、关键字和局部替换范围。记录版本、截图及差异。输入预览仅包含属性片段，不能单独提交求解。

**验收边界**　只在 macOS 上对上述两例进行定向验证。五处采样和 17 × 17 参数网格检查不能排除所有裁剪曲面的奇点。偏心极轴穿面、空间变化角度、求解器逐单元输出、Windows 及 Abaqus 实机一致性仍待核验。

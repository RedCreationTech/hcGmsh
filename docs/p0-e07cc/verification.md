# E07CC · 在视口和列表中选择铺层基准坐标系

[分章实录](index.html) · [测试记录](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [双端第 202 项](../E01-Windows与Abaqus双端验收.md)

## 操作依据

对照 Abaqus/CAE [常规壳复合铺层](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpcompositesshellplies.htm)中的 Edit CSYS 和 Edit Orientation。参照[指派材料方向](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignmatorient.htm)提供视口点选和提示区 Datum CSYS List。逐层右键入口与材料方向选取分别有手册依据，按钮位置、窗口焦点和重合候选行为仍需同版实机对照。

| 章节 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E07CC-01) | 在新工程中导入 [PickPly.inp](PickPly.inp)，选 MPa 和 t/mm³，进入属性模块编辑 Skin。 | 两层，Panel 为铺层基准，Outer 使用柱面 Warp，Inner 初始为相对角 45°。 |
| [04～06](index.html#E07CC-04) | 点铺层方向，试填 23.5°，点“从视口选择…”。点空白后按 Esc。 | 视口出现两个带名称的坐标系。空白点击不选中。Esc 返回后角度仍为 23.5°，取消方向编辑不修改 Panel。 |
| [07～08](index.html#E07CC-07) | 右键外层 → 编辑坐标系，在视口点 Panel 原点。取消。 | 坐标系变为 Panel，角度仍为 15° 且不可编辑。取消后表中仍是 Warp。 |
| [09～10](index.html#E07CC-09) | 右键内层 → 编辑方向，在视口点 Warp。确认轴 3 和 15°，把角度改为 −30°，确定。 | 内层独立为 PlyCSYS-1，外层保留 15°。 |
| [11～13](index.html#E07CC-11) | 再次编辑内层方向。打开提示区列表后取消，点重合的柱面原点选 Warp，再从提示区列表选择副本。 | 取消列表回到拾取。重合位置仅列两个候选，提示区列表列全部三个。两个方向分别显示 15° 和 −30°。 |
| [14～15](index.html#E07CC-14) | 再次拾取，点提示区取消，确定方向，提交截面。 | 提交前版本不变，提交后只增加一次，网格散列不变。 |
| [16～18](index.html#E07CC-16) | 保存重开，导出当前截面，对照 [changed.inp](changed.inp)，启动独立 MCP 只读自测。 | 两张柱面方向卡共用极轴，角度不同。Panel 仍为 5°。7 个对象一致。 |

## 验证边界

- 本次使用 INP 中的直角与柱面坐标系，核对了投影到屏幕的原点、重合候选、列表和取消。坐标轴以屏幕尺寸绘制，显示定义基准。单元中心的实际投影方向见 [E07CB](../p0-e07cb/verification.md)。
- 当前部件的原生基准按坐标快照加入选择，名称无效或重名时生成可导出的别名。原生基准改动后的关联更新、球面和斜视角命中、多显示器缩放、装配坐标映射、求解器积分点方向与双端签收仍待验。
- 录像由 Qt 定向巡览驱动，包含菜单和按钮点击、设值、相机定位与对象回读。独立 stdio 检查核对 54 个工具及相关说明。

## Windows 复测

使用与本轮提交相同的双程序包，在解压目录执行下列 PowerShell。保留日志与两档系统缩放的录屏，再在 Abaqus/CAE 按表用同份样件对照。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'part_ui_e07_ply_pick'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
$proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern 'part_ui_e07_ply_pick PASS')) {
  throw "请检查 $log"
}
Get-Content $log | Select-String 'E07CC|PASS|FAILED|MCP'
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

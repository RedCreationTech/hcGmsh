# E07BR · 遮挡候选切换与壳膜分层拖选

[26 步分章实录](index.html) · [定向检查](checks.txt) · [MCP 只读复核](../MCP跨AI会话使用手册.md) · [双端验收第 191 项](../E01-Windows与Abaqus双端验收.md)

## 试样与入口

两段分别从 [Layers.inp](Layers.inp) 原件开始，前一段的方向变化不带入后一段。文件 → 导入 → 模型，切到属性模块，选择指派 → 单元法向。使 +Z 朝向观察者。左侧三个单元自前向后为外凸弧边的 S8R 21、中层 M3D4 42、背向的 S4 10。右侧 C3D8 实体 50 完全挡住 M3D3 三角形 70。试样只含网格和集合，没有材料、截面或分析步。工作流检查会提示缺项，本次未提交求解。

操作依据为 [Abaqus/CAE 循环候选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-piccycle.htm)、[拖选多个对象](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-picmulti.htm)、[拖选范围](https://aei.colorado.edu/v2016/books/usi/pt01ch06s03s05.html)及[壳膜法向](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignnormals.htm)。工具栏靶标图标切换“最近优先”。拖选按二维投影选取各层，与单击的最近优先开关独立。

## 第一段 · 单击与参考法向

| 视频 | 操作 | 本机判据 |
|---|---|---|
| [01～03](index.html#E07BR-01) | 单击左侧中心，按 Shift 单击右下实体，再点空白。关闭最近优先，把鼠标移回左侧中心。 | 先选 21，不能加选实体背后的膜。清空后，预选同时显示三片青色轮廓及省略号。 |
| [04～05](index.html#E07BR-04) | 单击左侧中心，在视口右键菜单中选“下一个”。按提示区“上一个”两次，再按 Esc。 | 由 21 到 42，再返回 21 并循环到 10。取消后已选数为零。 |
| [06～08](index.html#E07BR-06) | 重新单击，按“上一个”，中键确认。Shift 加选中层并按“确定”，Ctrl 再移除。Shift 单击右侧 (20, −9)。再单击左侧并取消当前候选。 | 中键只确认 10。中层能加入和移除。右侧只命中 70。取消候选后 10 和 70 都保留。Ctrl 移除 70。 |
| [09～10](index.html#E07BR-09) | 再按中键完成选区，点“选择法向”。在左侧循环到 42 再回 21。中键确认参考，按“确定”。 | 确认候选时工程版本不变。确定对齐时新增一次修改，仅 10 反转。 |
| [11～13](index.html#E07BR-11) | 保存重开、导出当前网格，执行 MCP 自测。 | 对照 [aligned.inp](aligned.inp)。10 由 13、16、15、14 改为 13、14、15、16，其余四个单元连接不变。 |

## 第二段 · 拖选形状和范围

| 视频 | 操作 | 本机判据 |
|---|---|---|
| [14～17](index.html#E07BR-14) | 用 (−47, 25) 与 (−4, −25) 作矩形对角，正反拖动。依次切换“仅内部”“仅相交”“外部及相交”“仅外部”。 | 默认“内部及相交”两次均为 10、21、42。其余四种依次为 10 和 42、仅 21、21 和 70、仅 70。 |
| [18](index.html#E07BR-18) | 恢复默认范围，从 (38, 14) 拖至 (48, 7)。 | 位于 70 外接矩形内、三角形外，已选数为零。 |
| [19～21](index.html#E07BR-19) | 圆形选“仅内部”，圆心 (−26, 0)，半径 24。切换到多边形、内部及相交，拖首边后 Esc。重画三角形 (−33, 26)、(−17, 26)、(−25, 31)，中键闭合。 | 圆形只包含 42，取消未闭合多边形保留 42。闭合三角形只与外凸弧边区域 21 相交。 |
| [22～23](index.html#E07BR-22) | 关闭最近优先，Shift 点选 70，中键完成，全部反转。 | 只改变 21 和 70。21 的边中点次序随角点反向。 |
| [24～26](index.html#E07BR-24) | 保存重开，导出并检查 [flipped.inp](flipped.inp)，执行 MCP 自测。 | 70 的连接变为 17、19、18。50 仍为 20 至 27。反转编号与网格摘要均应和重开前相同。 |

## 复核范围

两份导出文件均需按编号核对 27 个节点、五个单元及 STACK 和 COVERED 的成员。MCP 读回 Parts 的 shell_normal_reversed 和 Mesh 的 inp_mesh_hash。临时预选、按键及焦点需要通过实录或实机复核。此处核对的是射线命中的不同深度、弧边轮廓投影和小样件。近邻像素容差、等深排序、强翘曲投影、多屏缩放及大网格性能仍需补测。

## Windows 复测

在包含同版 `gmp_ise.exe` 与 `gmp_mcp.exe` 的解压目录中打开 PowerShell。打开其他工程前先保存工作。分别在两档系统缩放下运行。独立测试进程只使用新目录。记录显示缩放、屏幕尺寸、版本、日志和两段录像。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'layer_pick','layer_drag') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
  if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern "part_ui_e07_$case PASS")) {
    throw "核对 $case 日志 $log"
  }
  Get-Content $log | Select-String 'E07BR|PASS|FAILED|MCP'
}
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

# E07BS · 壳膜近邻拾取与等深确认

[26 步分章实录](index.html) · [定向检查](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [双端复核第 192 项](../E01-Windows与Abaqus双端验收.md)

## 试样和操作依据

两次分别从文件 → 导入 → 模型打开 [Proximity.inp](Proximity.inp)，在属性模块选择指派 → 单元法向。从 +Z 看，左侧的外凸壳 21 和膜 42 高度相同，壳 10 在后层。21 右侧的窄膜 8 宽 0.05，与 21 的间隙为 1。右侧实体 50 遮住三角膜 70。试样只含网格和集合，工作流会提示材料、分析等缺项。此处不提交求解。

参照 [Abaqus/CAE 循环候选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-piccycle.htm)和[壳膜法向指派](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignnormals.htm)。手册描述了光标附近大小固定的方框、沿视线的候选和循环确认流程。下面的像素值、等深排序和视角变动处理是 GMP 本轮采用的规则，需在 Abaqus 实机校准。

## 第一段 · 窄膜

| 视频 | 操作 | 本机判据 |
|---|---|---|
| [01～03](index.html#E07BS-01) | 平行投影，每个模型单位对应 2 个逻辑像素。由 8 的右边缘向右偏移 3、6 像素分别单击，再点 (−2.5, 0)。 | 8 的投影宽约 0.1 像素。先选中 8，再清空。最后落在 21 上。 |
| [04～05](index.html#E07BS-04) | 关闭最近优先，仍在 (−2.5, 0) 预选并单击。按“下一个”，中键确认。 | 候选顺序为 21、8。中键只确认 8，尚未修改网格。 |
| [06～09](index.html#E07BS-06) | 放大四倍到每单位 8 个逻辑像素，再点同一位置。重复右移 3、6 像素。最后从窄膜右上角向右和向上各偏 3 像素单击，恢复全图并中键完成。 | 21 与 8 分开，原位置只选 21。两档偏移仍分别命中和清空，右上角斜向偏移可选 8。 |
| [10～13](index.html#E07BS-10) | 全部反转，空选中键退出，保存重开，导出并运行 MCP 自测。 | 对照 [narrow.inp](narrow.inp)，仅 8 从 28、29、30、31 变为 28、31、30、29。 |

## 第二段 · 等深与遮挡

| 视频 | 操作 | 本机判据 |
|---|---|---|
| [14～16](index.html#E07BS-14) | 重新导入，最近优先保持开启。点左侧中心 (−25, 0)，切到 42。改从背面观察后按中键。 | 21 和 42 都能预览。视角改变后不确认旧候选，已选数为零。 |
| [17～18](index.html#E07BS-17) | 从背面点同一位置，再关闭最近优先，点选并逐层切换，按 Esc。 | 背面最近为 10。完整顺序为 10、21、42。取消候选保留 10。 |
| [19～21](index.html#E07BS-19) | 从正面切换到透视投影。选第二个候选 42 并确定。开启最近优先，Shift 单击实体后方 (20, −9)。再关闭最近优先，Shift 加选、Ctrl 移除。 | 透视下仍能区分 21、42 和后层 10。开启时无法加选 70，关闭时可加选和移除，最后只剩 42。 |
| [22～26](index.html#E07BS-22) | 中键完成选区，选择法向，单击重合区后按“上一个”转到 10，中键确认参考。确定后保存重开并导出。 | 对照 [reference.inp](reference.inp)，仅 42 从 9、10、11、12 变为 9、12、11、10。共面的 21 不变。 |

## 回读与边界

- 本机以光标为中心取半宽 4 个 Qt 逻辑像素的方框，裁剪屏幕中的实际显示面片。同一单元的多片显示三角形合并为一项。按深度、光标距离和编号排序，前两项相同的最近候选保留给用户确认。
- 两次确认前工程版本和摘要应不变，反转各提交一次。核对两次导出的 31 个节点、6 个单元和原始集合。MCP 只读检查 Parts 的 shell_normal_reversed 以及重开前后的 Mesh.inp_mesh_hash。悬停和临时候选用实录复核。
- 巡览通过相机参数设置模型缩放与投影，用 Qt 鼠标事件选取。两档模型缩放不能替代 Windows 两档系统缩放。跨显示器、极限裁剪、超密集网格性能、重合面颜色与等深次序仍需双端核准。

## Windows 复测

在包含同版 `gmp_ise.exe` 与 `gmp_mcp.exe` 的解压目录中打开 PowerShell。打开其他工程前先保存工作。分别在两档系统缩放下运行。独立测试进程只使用新目录。记录显示缩放、屏幕尺寸、版本、日志和两段录像。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'narrow_pick','equal_depth') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
  if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern "part_ui_e07_$case PASS")) {
    throw "核对 $case 日志 $log"
  }
  Get-Content $log | Select-String 'E07BS|PASS|FAILED|MCP'
}
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

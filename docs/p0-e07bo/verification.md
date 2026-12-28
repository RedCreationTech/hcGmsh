# E07BO · 独立壳网格法向选择与 INP 往返

[23 步分章实录](index.html) · [定向测试记录](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [双端复核第 188 项](../E01-Windows与Abaqus双端验收.md)

## 试样与对照依据

下载 [Fold.inp](Fold.inp)。两次试验各自从原文件开始。它包含 9 个节点、4 个壳单元、两个单元集 PATCH 和 TIPS、一个节点集 EDGE。导入后可见额外的未指派区域 UNASSIGNED。所有坐标原值导入，不自动换算单位。

参照 [Abaqus/CAE 2025 壳与膜法向指派](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignnormals.htm)。从 +Z 侧观察。正面棕色、背面紫色。逐个选取时 Shift 加选、Ctrl 减选。按角度沿共边向外扩展，遇到与阈值相等或更大的夹角停止。按中键后可全部反转，也可以选参考法向。选择参考单元后需要点“确定”。

## 场景一 · 参考单元对齐

| 视频 | 操作 | 检查点 |
|---|---|---|
| [01～02](index.html#E07BO-01) | 文件 → 导入 → 模型，选原件。属性模块打开工具 → 查询 → 壳单元法向。 | 按左、中央、右下、右上的顺序，11、37、79、101 分别为棕、紫、棕、棕。取消查询。 |
| [03～05](index.html#E07BO-03) | 指派 → 单元法向 → 按角度。依次输入 0°、45°、46°，每次单击 11。 | 依次选中 1、2、3 个。11 与 37 反向但共面。37 与 79 的折角为 45°。101 只与该区域共用节点 6。 |
| [06](index.html#E07BO-06) | Shift 单击 101，再 Ctrl 单击 101。 | 已选数从 3 增至 4 再回到 3。 |
| [07～08](index.html#E07BO-07) | 中键 → 选择法向 → 单击 11 → 确定。空选中键退出。 | 橙色显示选区，青色标记参考单元。未指定参考前不可确定。确定前版本不变，确定后仅反转 37，四片均为棕色。 |
| [09～11](index.html#E07BO-09) | 保存重开，复查法向。导出当前 INP，做只读 MCP 自测。 | 参见 [aligned.inp](aligned.inp)。37 的节点顺序从 2、3、6、5 变为 2、5、6、3。其余三片不变。 |

## 场景二 · 两次按集反向

| 视频 | 操作 | 检查点 |
|---|---|---|
| [12～15](index.html#E07BO-12) | 重新导入原件。网格 → 方向 → 法向，逐个选择 11，中键后取消。 | 取消不改变版本或网格摘要。 |
| [16～17](index.html#E07BO-16) | 属性 → 指派 → 单元法向 → 集… → PATCH → 继续… → 全部反转。 | 列表排除节点集 EDGE。两片四边形反转，依次为紫、棕、棕、棕。 |
| [18～19](index.html#E07BO-18) | 在再次打开的列表选 TIPS，继续并全部反转。点“在视口中选择”，空选中键结束。 | 两片三角形反转，最终为紫、棕、紫、紫。两次确认各产生一次版本变化。 |
| [20～23](index.html#E07BO-20) | 保存、重开。导出当前网格，再勾选原件选项另存一份。运行 MCP 自测。 | 参见 [flipped.inp](flipped.inp)。79 为 5、6、7，101 为 6、9、8。原件和输入逐字节一致。 |

## Windows 复测

在包含同版 `gmp_ise.exe` 与 `gmp_mcp.exe` 的解压目录中打开 PowerShell。打开其他工程前先保存工作。分别在两档系统缩放下运行。独立测试进程只使用新目录。记录显示缩放、屏幕尺寸、版本、日志和两段录像。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'orphan_angle','orphan_set') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
  if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern "part_ui_e07_$case PASS")) {
    throw "核对 $case 日志 $log"
  }
  Get-Content $log | Select-String 'E07BO|PASS|FAILED|MCP'
}
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

## 判据与边界

- 测试对 VTK 帧缓冲取样，B 代表棕色、P 代表紫色，依次对应 11、37、79、101。按单元编号核对当前 INP 的节点顺序和集合成员。原始文件与当前网格分开保存。
- 本实现按相邻面夹角的锐角或直角判断，选定参考后按法向点积符号对齐。与参考垂直时不提交修改。翘曲四边形使用两对角线的叉积。以上规则在 Abaqus 实机仍需对照。
- 当前范围为通过“导入模型”打开的独立线性 S3、S4、S4R 壳网格和数字集合。模型导入限 16 MiB。实体与壳混合、高阶壳、膜、复合铺层、加强层、独立壳截面、分析定义、几何部件网格及生产求解方向未验。MCP 用于读回状态，不提供法向写入。

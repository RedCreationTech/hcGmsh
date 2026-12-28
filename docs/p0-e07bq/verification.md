# E07BQ · 实体与壳膜共存时的单元法向

[25 步分章实录](index.html) · [定向检查](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [Windows 与 Abaqus 第 190 项](../E01-Windows与Abaqus双端验收.md)

## 试样与对照依据

参照 [Abaqus/CAE 壳与膜单元法向指派](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignnormals.htm)的逐个选择、按角度选择、已有单元集和中键完成流程。实体类型参照 [Abaqus 三维实体单元库](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEELMRefMap/simaelm-r-3delem.htm)。实体显示颜色、混合集过滤、局部重合时的拾取次序需要在 Abaqus 实机上逐一核对。

两次分别从文件 → 导入 → 模型开始，先保存其他工作。沿 +Z 向原点看，壳或膜的 11、37、79、101 依次位于左、中央、右下和右上。B 表示棕色正面，P 表示紫色背面。实体 12 位于左下，80 位于右下。节点 1、2、5 由实体与壳膜共用。PATCH 含 11、12、37，CORE 只含实体 12 和 80，TIPS 含三角形 79、101。

## 第一段 · 壳与实体

| 视频 | 操作 | 本机检查点 |
|---|---|---|
| [01～03](index.html#E07BQ-01) | 导入 [Hybrid.inp](Hybrid.inp)。属性 → 工具 → 查询 → 壳单元法向。结束查询后指派 → 单元法向。点左下方实体，再按角度 0° 点弧边内。 | 36 个节点，4 个壳和 2 个实体。初始 BPBB，两个实体保持灰色。点 (−40, −40) 不选中，点 (−40, −26) 只选 11。 |
| [04～08](index.html#E07BQ-04) | 选取角度依次改为 21°、22°、66° 和 67°，每次仍点 11。Shift 加选 101，Ctrl 移除。 | 依次选中 1、2、2、3、4、3 个。实体不参与角度扩选。 |
| [09～13](index.html#E07BQ-09) | 中键完成 → 选择法向 → 单击 11 → 确定。结束操作后保存重开，检查法向并导出当前网格。 | 仅反转 37，重开为 BBBB。查看 [aligned.inp](aligned.inp)，12 为 C3D8，80 为 C3D10。两者节点次序与输入相同。 |

## 第二段 · 膜与实体

| 视频 | 操作 | 本机检查点 |
|---|---|---|
| [14～18](index.html#E07BQ-14) | 导入 [Skin.inp](Skin.inp)。从网格 → 方向 → 法向点选 11，中键后取消。回属性 → 指派 → 单元法向 → 集，选 PATCH 后继续。 | 42 个节点，4 个膜和 2 个实体。取消时版本和网格摘要不变。列表不出现纯实体集 CORE 或节点集 EDGE。PATCH 只选中 11 和 37。 |
| [19～21](index.html#E07BQ-19) | 全部反转，再从自动打开的集合列表选 TIPS，继续并全部反转。切回视口，空选中键结束。 | 先为 PBBB，再为 PBPP。两次反转各改变一次版本。 |
| [22～25](index.html#E07BQ-22) | 保存重开，导出当前网格，再选择原件另存。核对 MCP 自测。 | 重开为 PBPP。对照 [flipped.inp](flipped.inp)，C3D20 跨行节点和 C3D4 连接均未改变。原件和输入逐字节一致。 |

## 回读与判据

- 检查七个状态的画面，每次对四片壳膜取样 290 个面内点，同时检查两个灰色实体。重开时网格应保持有效。导出文件按编号比较坐标、单元类型、连接顺序与集合成员。核对二次实体的边中点次序时，先合并以逗号结束的续行。
- 两个网格的最高维度均为 3。GMP 把未指派实体和壳膜分别投影到三维物理组 UNASSIGNED 与二维物理组 UNASSIGNED_SURFACE。用户定义的混合集 PATCH 仍保留 12。按集合编辑法向只过滤当前选区。
- 独立 MCP 做握手、工具清单、会话和只读检查。用 cae_model_read 核对 Mesh 的 inp_shell_types、inp_sets、inp_mesh_hash 与 Parts 的 shell_normal_reversed。12、80 不应出现在壳膜类型表或反向标记中。

## Windows 复测

在包含同版 `gmp_ise.exe` 与 `gmp_mcp.exe` 的解压目录中打开 PowerShell。打开其他工程前先保存工作。分别在两档系统缩放下运行。独立测试进程只使用新目录。记录显示缩放、屏幕尺寸、版本、日志和两段录像。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'mixed_shell','mixed_membrane') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
  if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern "part_ui_e07_$case PASS")) {
    throw "核对 $case 日志 $log"
  }
  Get-Content $log | Select-String 'E07BQ|PASS|FAILED|MCP'
}
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

## 本轮边界

只验证以上两份未指派截面的独立网格。Skin.inp 使用膜单元，未定义加强层。本批不支持混合网格的截面指派与分析步导入。全遮挡、背向拾取、混合接触和真实求解方向待复核。Windows 与 Abaqus 录像和客户签收另记。

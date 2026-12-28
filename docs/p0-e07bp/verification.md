# E07BP · 二次壳与膜单元的方向

[25 步分章实录](index.html) · [定向测试记录](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [双端复核第 189 项](../E01-Windows与Abaqus双端验收.md)

## 试样与对照依据

分别通过文件 → 导入 → 模型打开两份原件。每份有 21 个节点和 4 个单元。从 +Z 看，按左、中央、右下、右上的顺序读 11、37、79、101 的颜色。正面为棕色 B，背面为紫色 P。

操作参照 [Abaqus/CAE 法向指派](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpassignnormals.htm)。类型和节点顺序参照 [壳单元](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEELMRefMap/simaelm-r-shellgeneral.htm)、[膜单元](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEELMRefMap/simaelm-r-membranelibrary.htm) 和 [Gmsh 节点顺序](https://gmsh.info/doc/texinfo/#Node-ordering)。

## 二次壳 · 从弧边内侧开始选取

| 视频 | 操作 | 检查点 |
|---|---|---|
| [01～03](index.html#E07BP-01) | 导入 [Quadratic.inp](Quadratic.inp)，属性 → 工具 → 查询 → 壳单元法向。退出查询，指派 → 单元法向 → 按角度。输入 0°，点击 11 的下沿内侧。 | S8R、S9R5、两个 STRI65。初始 BPBB。点 (−40, −26, 0) 落在直边以外、弧边以内，只选中 11。 |
| [04～08](index.html#E07BP-04) | 分别输入 21°、22°、66°、67°，每次从 11 开始。Shift 加选 101，再 Ctrl 移除。 | 依次选中 1、2、2、3、4、3 个。37 的中心节点 16 抬高 4，沿两条共边中点计算的夹角约为 21.80° 和 66.80°。79 和 101 共用角点 6、7，边中点 18、19 虽同在 (30, 10, 10)，编号不同，不能自动扩选。 |
| [09～13](index.html#E07BP-09) | 中键完成 → 选择法向 → 单击 11 → 确定。保存重开，导出当前网格，运行 MCP 自测。 | 仅反转 37。确认和重开后均为 BBBB。对照 [aligned.inp](aligned.inp)，37 从 `2 3 6 5 10 13 14 15 16` 变为 `2 5 6 3 15 14 13 10 16`。 |

## 二次膜 · 取消与连续反向

| 视频 | 操作 | 检查点 |
|---|---|---|
| [14～17](index.html#E07BP-14) | 导入 [Membrane.inp](Membrane.inp)。网格 → 方向 → 法向，选弧边内侧，中键后取消。 | M3D8R、M3D9R、两个 M3D6。初始 BPBB，取消不改变版本和网格摘要。 |
| [18～21](index.html#E07BP-18) | 属性 → 指派 → 单元法向 → 集。依次选择 PATCH 和 TIPS，每次继续并全部反转。切回视口，空选中键退出。 | 先 PBBB，再 PBPP。选集列表排除节点集。 |
| [22～25](index.html#E07BP-22) | 保存重开，导出当前网格和原件，运行 MCP 自测。 | 仍为 PBPP。对照 [flipped.inp](flipped.inp)，11 为 `1 4 3 2 12 11 10 9`，79 为 `5 6 7 14 18 17`，101 为 `6 8 7 21 20 19`。原件与输入逐字节一致。 |

## Windows 复测

在包含同版 `gmp_ise.exe` 与 `gmp_mcp.exe` 的解压目录中打开 PowerShell。打开其他工程前先保存工作。分别在两档系统缩放下运行。独立测试进程只使用新目录。记录显示缩放、屏幕尺寸、版本、日志和两段录像。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'quadratic_shell','membrane_flip') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
  if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern "part_ui_e07_$case PASS")) {
    throw "核对 $case 日志 $log"
  }
  Get-Content $log | Select-String 'E07BP|PASS|FAILED|MCP'
}
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

## 判据与边界

- 在七个状态分别检查 290 个面内点，另查四个代表位置及选区轮廓。六、八、九节点单元反向后，边中点仍对应原来的两个角点，中心节点保持末位。节点集 EDGE 仍为 2、3、10，CENTER 仍为 16。
- 用独立 MCP 进程核对会话、工具清单及只读权限。用 `cae_model_read` 核对 Parts 的 `shell_normal_reversed` 与 Mesh 的 `inp_shell_types`、`inp_sets`、`inp_mesh_hash`，不通过 MCP 改写法向。
- 本实现以共边中点处的无向夹角判断扩选，以面中心的法向点积符号判定参考方向。混阶或非流形共边停止扩选。这些计算规则及显示容差待双端复核。
- 本轮只验证上述六种独立网格单元。壳与实体混合、其他膜类型、强翘曲和非流形样件、大规模网格性能、装配和加强层、复合截面及真实求解方向仍待验。

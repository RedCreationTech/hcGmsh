# E07BZ · 复合壳逐层旋转角分布

[章节实录](index.html) · [定向检查](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [Windows 双端第 199 项](../E01-Windows与Abaqus双端验收.md)

按 Abaqus/CAE [常规壳复合铺层](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpcompositesshellplies.htm)核对旋转角的右键菜单、预设、均匀角、离散场及自动对称限制。按[分布定义](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEMODRefMap/simamod-c-definingdistributions.htm)核对层厚 LENGTH 与角度 ANGLE，正角沿法线按逆时针方向计，单位为度。先保存其他工程。

| 章节 | 操作 | 应观察到的结果 |
|---|---|---|
| [01～03](index.html#E07BZ-01) | 文件 → 导入 → 模型，选择 [Rotations.inp](Rotations.inp)，源单位 MPa、t/mm³。属性模块编辑 Skin。 | 五个单元都有指派。OuterSpin 默认 0°，集合 Skin 指定 45°，随后 21 号单元改为 −30°。 |
| [04～08](index.html#E07BZ-04) | 外层厚度改成固定值后取消。在内层厚度右键新建 InnerGauge，默认 0.5，21 号取 0.25。 | 两层厚度分别显示 OuterGauge (D) 和 InnerGauge (D)，没有改变角度。 |
| [09～10](index.html#E07BZ-09) | 右键外层旋转角 → 编辑旋转角，检查离散场，试选 90° 并取消。 | 候选项只有新建和 OuterSpin，不含厚度场。取消后仍显示 OuterSpin (D)。 |
| [11～12](index.html#E07BZ-11) | 右键内层旋转角，选择预设 −45° 并确定。再打开，选均匀，输入 12.5。 | 预设包含 0°、45°、90°、−45°。两次确认后表格依次显示 −45、12.5。 |
| [13～15](index.html#E07BZ-13) | 内层旋转角选离散场，新建 InnerSpin。单元 21 填 oops，确认后改为 −62.5，确认两级对话框。 | 默认 12.5°，错误定位到 21 号。内层厚度和旋转角各自显示正确的场。对称不可用。 |
| [16～20](index.html#E07BZ-16) | 编辑 ShellGauge，测试默认值留空后恢复，21 号总厚改成 2.25，切换积分时机。 | 厚度选择列表没有角度场。分析前隐藏积分点，切回后恢复两个 3。 |
| [21～22](index.html#E07BZ-21) | 选择分析前、铺层均化，在铺层堆叠中从基准切换到单元 21。 | 基准外层 0°、内层 12.5°。单元外层 −30°、内层 −62.5°。内层在预览上方。 |
| [23～30](index.html#E07BZ-23) | 背面壳复用 ShellGauge，默认改为 0.875。膜用 FoilGauge，默认 0.2，42 号取 0.3。 | 共享总厚度更新，单元 21 的四个铺层场保持不变。 |
| [31～35](index.html#E07BZ-31) | 只反转 21 号单元法向，保存重开，按现有指派导出再重导 [changed.inp](changed.inp)。 | 一张 LENGTH 表对应四份场，一张 ANGLE 表对应两份场。单元连接顺序反转，铺层角度数值不改写。 |
| [36～39](index.html#E07BZ-36) | 重导后查看铺层，试改总厚和积分时机，取消，再运行只读 MCP 自测。 | 模型版本未变，分析前积分和四个逐层场保留。独立进程核对 8 个对象。 |

## 单元 21 复算

层厚和角度均先读取覆盖值，缺少覆盖时各取本场默认值。外层和内层厚度按局部比例 0.5 比 0.25 分配 2.25，分别为 1.5 和 0.75。底面 −1.125、分界 0.375、顶面 1.125。角度独立读取，不参与厚度缩放。单元法向变化后，数值相同不能证明全局材料方向相同。

## 范围

macOS 定向巡览使用 Qt 事件、控件设值和回读。角度操作在现有复合壳铺层表中完成，支持独立网格的标量场。独立铺层管理器、命名方向与局部坐标系、装配映射、图形堆叠、真实求解和双端实机验证仍待完成。MCP 此处只读。

## Windows 复测

使用与本轮提交相同的双程序包，在解压目录执行下列 PowerShell。保留日志与两档系统缩放的录屏，再在 Abaqus/CAE 按表用同份样件对照。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'part_ui_e07_ply_rotation'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
$proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern 'part_ui_e07_ply_rotation PASS')) {
  throw "请检查 $log"
}
Get-Content $log | Select-String 'E07BZ|PASS|FAILED|MCP'
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

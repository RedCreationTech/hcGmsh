# E07BT · 实体、壳和膜的均质截面往返

[分章实录](index.html) · [定向检查](checks.txt) · [MCP 读回](../MCP跨AI会话使用手册.md) · [双端第 193 项](../E01-Windows与Abaqus双端验收.md)

## 样件与判据

在文件 → 导入 → 模型中选择 [LaminateTest.inp](LaminateTest.inp)。这是三类单元混合的独立网格，不含复合铺层。源应力用 MPa，密度用 t/mm³。厚度与网格坐标使用相同的长度单位。

| 定位 | 操作 | 预期 |
|---|---|---|
| [01～02](index.html#E07BT-01) | 检查预览，选择源单位，确定 | 体单元 50 用 Core 和 Alloy，壳 21 用 Skin 和 Alloy，膜 42、70 用 Film 和 Foil。壳 10 未指派。|
| [03～05](index.html#E07BT-03) | 在属性模块选中 Skin，编辑选中截面。厚度从 1.25 改为 1.75，厚度积分点从 7 改为 6 后确定，再改为 9 | 偶数被拦截，窗口保留，版本不变。9 点生效，膜厚 0.2 和实体材料均不变。 |
| [06～08](index.html#E07BT-06) | 选择壳 21，中键结束，反转，保存并重开工程 | 仅 21 号壳反向，网格摘要与保存前一致。MCP 读回 SKIN、FILM、CORE 的指派和参数。 |
| [09～10](index.html#E07BT-09) | 导出独立网格，先勾选原件，再勾选包含当前均质截面和弹性材料。用同样的单位重新导入 [changed.inp](changed.inp) | 两种选项互斥。导出 21 的节点顺序为 1、4、3、2、8、7、6、5。回读为厚度 1.75、9 点。新导入的连接成为基准，不再依赖原工程的反向标记。 |
| [11](index.html#E07BT-11) | 交换 → MCP 只读自测 | 独立进程与当前工程一致，写权限关闭。 |

## 依据和边界

对照 [Abaqus 模型导入](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-impinputfiles.htm)、[壳截面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-shellsection.htm)和[膜截面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-membranesection.htm)。常规均质壳使用辛普森积分，省略时为 5 点。膜只输入常厚度。输入合同另测负厚度、空厚度、错误列数、非法点数、错误单元族和复合参数。

“包含当前均质截面和弹性材料”为 GMP 单网格交换选项。保留集合并按当前分区写卡片，不恢复原始装配层级。仅导出已指派的均质截面和相应常数各向同性弹性、可选常数密度。未勾选时默认只导出网格与集合。原件选项只复制最初文件。模型导入不支持壳膜分析步和载荷，复合铺层、方向、变厚度、其他积分规则、塑性导出及 MOOSE 壳膜求解仍待完善。不可把交换文件直接当作完整求解输入。

## 复测

macOS 定向用例为 part_ui_e07_mixed_properties 和 gmp_native_input。Windows 在同版双程序目录按下列命令采集独立日志，再于同语言 Abaqus 中打开两份 INP，分别核对原值、修改值、法向和未指派区域。记录版本、两档缩放及界面差异。自动巡览用 Qt 事件、直接设置控件及相机，不能替代人工点击路径对照。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'part_ui_e07_mixed_properties'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
$proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern 'part_ui_e07_mixed_properties PASS')) {
  throw "请检查 $log"
}
Get-Content $log | Select-String 'E07BT|PASS|FAILED|MCP'
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

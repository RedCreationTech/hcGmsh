# E07CA · 复合壳铺层方向与局部坐标系

[分章实录](index.html) · [测试记录](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [双端第 200 项](../E01-Windows与Abaqus双端验收.md)

## 操作依据

对照 Abaqus/CAE [常规壳复合铺层](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpcompositesshellplies.htm)的坐标系、法向轴、编辑方向和旋转角操作。按 [ORIENTATION](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-orientation.htm)保留直角坐标系三点与附加旋转。按 [SHELL SECTION](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-shellsection.htm)及 [SHELL GENERAL SECTION](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-shellgeneralsection.htm)分别检查逐层引用。开始前请先保存其他工程。

| 章节 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E07CA-01) | 文件 → 导入 → 模型，打开 [PlyAxes.inp](PlyAxes.inp)，选 MPa、t/mm³。在属性模块编辑 Skin。 | 27 个节点、5 个单元，壳 21 使用 Shield，壳 10 未指派。外层引用 Warp，内层相对铺层基准旋转 45°。 |
| [04～05](index.html#E07CA-04) | 打开铺层方向。取消，在外层坐标系上右键编辑坐标系，试选轴 1 后取消。 | Panel 为轴 3、5°。外层仍是 Warp、轴 3、15°，只编辑坐标系时角度栏禁用。 |
| [06～07](index.html#E07CA-06) | 右键内层坐标系 → 编辑方向，选 Warp。单改内层角度为 −20°。 | 复用时两层都是 15°，修改后内层获得独立副本，外层不变。 |
| [08～10](index.html#E07CA-08) | 内层编辑方向 → 新建直角坐标系 Weft。原点 C 取 (10,1,0)，点 A 取 (11,1,0)。点 B 先取 (12,1,0)，确定。再改为 (10,1,1)，选轴 2、−20°。 | 三点共线时留在对话框。修正后显示 Weft · 2，截面仍未提交。 |
| [11](index.html#E07CA-11) | 试选分析前积分并确定，查看提示，切回分析过程中。 | 逐层命名方向与分析前积分冲突，提交被拦截，原草稿保留。 |
| [12～15](index.html#E07CA-12) | 在内层下方插入 Bond，厚度 0.125，角度 −45°，积分点 4。先确认，再改用高斯并启用对称，检查堆叠后提交。 | 辛普森四点被拦截。高斯点数 2、2、4，镜像展开六层，总厚度 1.75。Bond 沿用 Panel，只提交一个版本。 |
| [16～18](index.html#E07CA-16) | 只反转 21 号壳法向，保存、重开，核对指派和坐标系。 | 连接顺序改为 1、4、3、2、8、7、6、5。Panel、Warp、Weft 定义完整。 |
| [19～20](index.html#E07CA-19) | 导出独立网格并包含截面和材料。重新导入 [changed.inp](changed.inp)。 | 仅三份方向卡，临时副本未写出。三行加对称标记，第四列依次为 Warp、Weft、−45。 |
| [21～22](index.html#E07CA-21) | 创建壳复合截面并取消，运行独立 MCP 只读自测。 | 保留三个截面，版本不变。会话、权限和七个对象一致。 |

## 解释与范围

按 A、B、C 顺序记录九个坐标，省略 C 时补全为全局原点。Weft 的局部第一轴沿全局 X，第二轴沿全局 Z。附加旋转为绕第二轴 −20°。每层的命名方向覆盖整体基准。命名层的 angle 与 orientation.rotation 是同一个角，不能相加。Bond 使用相对铺层基准的角度，不能把两种写法混用。

macOS 采用 Qt 事件、控件设值和读回。入口位于复合壳截面铺层表。支持独立网格直角坐标系的三点输入和具名选择。当前未覆盖视口拾取基准、柱面及球面方向、空间变化坐标系、装配实例变换、三维方向绘制、真实材料轴求解或 Windows 与 Abaqus 双端操作。法向反转后仅验证连接关系和参数保留，全局材料方向需另行对算。

## Windows 复测

使用与本轮提交相同的双程序包，在解压目录执行下列 PowerShell。保留日志与两档系统缩放的录屏，再在 Abaqus/CAE 按表用同份样件对照。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'part_ui_e07_ply_csys'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
$proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern 'part_ui_e07_ply_csys PASS')) {
  throw "请检查 $log"
}
Get-Content $log | Select-String 'E07CA|PASS|FAILED|MCP'
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

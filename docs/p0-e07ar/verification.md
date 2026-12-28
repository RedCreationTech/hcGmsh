# E07AR · 斜轴法向预览和双视口交接

[12 步实录](index.html) · [示例参数](oblique.json) · [测试回执](checks.txt) · [跨 AI 手册](../MCP跨AI会话使用手册.md)

## 操作与复测

在空白测试工程中使用同版桌面程序和 MCP。独立进程通过本机桌面桥调用原生工具，未调用外部 Gmsh 程序。实录由定向巡览驱动，包含菜单命令、按钮点击、控件设值和模型回读。

| 章节 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E07AR-01) | 将示例 profile 交给 `cae_sketch_draw`，随后用返回的草图编号和 body 调用 `cae_part_revolve`。创建第二视口并开启联动，旋转观察方向。 | 构造线从 (2,1) 指向 (12,11)，圆心为 (8,−5) 和 (14,−11)，半径为 2 和 2.5 mm。旋转 135°、每转平移 30 mm，轴向总平移 11.25 mm。两个视口响应视图旋转。 |
| [04～06](index.html#E07AR-04) | 编辑旋转特征，取消再勾选“将草图调整至路径法向”，把螺距改为 48 mm。 | 黄色轮廓在平行与法向之间切换，淡色线保留原轮廓作为参照。两个圆心距轴不同，倾角也不同。另一视口保留原实体、文件和观察方向。 |
| [07～09](index.html#E07AR-07) | 先反转平移，再反转旋向，取消编辑后转动视图。 | 单独反转一种方向会改变倾转符号，两种都反转则恢复原倾转符号。取消后当前相机与模型版本不变，临时箭头和轮廓消失，原联动仍可用。 |
| [10～12](index.html#E07AR-10) | 关闭联动，切换视口，独立转动。重新编辑并提交 −135°、螺距 48 mm、正向平移和法向截面。 | 当前视口显示新实体，另一视口仍显示原文件。模型树只有一个双体部件。轴向总平移为 +18 mm。读取 BREP，检查四个端面和两条起始轮廓。 |

## 独立几何判据

圆心距轴分别为 6√2 和 12√2 mm。若旋转半径为 R，每转轴向平移为 p，则法向截面偏离草图平面的角度绝对值为 atan(|p|/(2πR))。螺距为 30 mm 时分别约为 29.37° 和 15.71°，改为 48 mm 后约为 42.00° 和 24.24°。

两块视口平铺时，测试要求特征对话框不遮挡任一画布中间 80% 的宽度。测试从渲染器读取两条折线，每条 96 段、97 个点，包含闭合端点。先根据螺旋切线核对各点所在平面和半径，误差小于 10⁻⁶ mm。正式提交后，以保存的端面为基准，要求各点到面距离和半径误差均小于 10⁻⁵ mm。另验起止圆心、面积和端面法向，并检查两份 MSH 文件各自的两个非空四面体域。

## Windows 与 Abaqus 对照

在 Windows 解压目录用单独的 PowerShell 窗口执行。测试只使用新建临时目录。结束后关闭该窗口，以免巡览变量影响手工启动。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'native_oblique_preview_contract'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$p = Start-Process .\gmp_ise.exe -Wait -PassThru
$p.ExitCode
Get-ChildItem $env:GMP_SCREENSHOT_DIR
```

对照 [Abaqus/CAE 法向截面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-prtconcrevolvenormal.htm)和[联动视口](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-cnvlinkintro.htm)。本软件按每个独立截面的面积质心确定螺旋路径，预览阶段只改变当前视口。淡色参照、双圆路径约定及临时视口行为需双端核对。样例覆盖同向视口联动及解除联动后的独立观察，异向视口保持相对转动、带孔及非圆截面、多于两个视口仍待验。实机签收见 [E01 第 163 项](../E01-Windows与Abaqus双端验收.md)。

# E07AT · 嵌套截面与螺旋孔道

[分步实录](index.html) · [草图及参数](nested.json) · [自测记录](checks.txt) · [跨 AI 手册](../MCP跨AI会话使用手册.md)

## 操作和验收

使用同版桌面和 MCP 客户端，打开空白测试工程并允许本机编辑。定向巡览用独立 MCP 进程建模，在桌面打开编辑特征对话框并操作控件，随后回读几何及网格。示例使用毫米。

| 跳转 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E07AT-01) | 把示例 profile 交给 `cae_sketch_draw`。将返回的草图编号填入 body，用 `cae_part_revolve` 绕正 Y 轴旋转半圈。 | 梯形与内矩形均为顺时针。四个闭环形成外框、矩形孔、孔中岛和岛上的偏心圆孔。螺距 36，轴向平移 18。两个实体各有贯通孔道。 |
| [04～06](index.html#E07AT-04) | 编辑旋转特征。先取消再启用“将草图调整至路径法向”，螺距改为 54。 | 黄色填充区对应材料，两个孔留空。取消时两块回到同一平面，启用后各自按净面积质心倾转。 |
| [07～09](index.html#E07AT-07) | 反转平移，确认并回读。再分别将岛上圆孔半径改为 2 和 2.3，要求重新生成。 | 实体平移 −27。前一次扩孔触及岛边，后一次越过岛边。两次失败后核对模型版本、草图、特征、部件和生成文件清单均未变化。 |
| [10～12](index.html#E07AT-10) | 用 `cae_sketch_edit` 先预演后正式将圆孔扩大到半径 1.4。打开特征核对材料预览，取消，再保存并重开。 | 预演与取消均不改变工程。重新生成后外框体积不变，岛上圆孔扩大。重开仍可按原编号读取两个域所属的部件和特征。 |

## 几何复核

外梯形面积 176，扣除矩形孔后为 96 mm²。岛的净面积 A 为 25 − πr²，质心到轴的距离为 19 + 12.5/A。外框的质心半径为 19 − 4/9。半圈路径长为 √((πR)² + (p/2)²)，法向扫掠体积为净面积乘以路径长。以下为解析预期值。

| 每圈有向平移 mm | 圆孔半径 mm | 外框 mm³ | 岛 mm³ |
|---|---|---|---|
| +36 | 1.0 | 5856.9364 | 1400.4108 |
| −54 | 1.0 | 6167.3482 | 1467.8745 |
| −54 | 1.4 | 6167.3482 | 1270.3064 |

- 从 BREP 读取两个实体的体积，允许相对误差 0.002%。四个端面各有两条边界，分别检查净面积、质心与法向。沿 45°、90°、135° 三处截面各取八个点，直接检查实体内外。圆孔中心右侧 1.2 mm 的点在扩孔前后须从材料变为空隙。
- 从预览三角面独立计算面积，并核对各顶点所在平面。圆孔边界为离散近似，岛的面积误差须低于 0.01 mm²。额外验证半径 10 mm 的圆盘，在 5° 方位、距轴 9.94 mm 处开半径 0.05 mm 的孔，拉伸 1 mm，保留 0.01 mm 的间隙。

## 核对落盘网格

在仓库或总验收包根目录执行 `python3 tools/verify_nested_revolution.py <巡览输出目录>`，传入第一个用例的输出目录。脚本检查三份 MSH 4.1 网格的六个体域、每个四面体的有向行列式及体积总和。预览网格的体积误差按 2% 检查，实体几何仍用上面的严格容差。

Gmsh 初次优化可能报告细长四面体。若内置库支持 Netgen 且开启了网格优化，程序在带孔螺旋体预览时追加优化，结束后恢复原设置。自测记录保留初次警告以及最终网格各域最小平均比质量，正四面体为 1。几何预览不替代求解前的网格质量验收。

## Windows 复测

解压后单独打开 PowerShell，在应用目录执行，完成后关闭该窗口。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($step in 'native_nested_revolution_contract','sketch_nested_loop_hole_extrude') {
  $env:GMP_TOUR_STEP_FILTER = $step
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $p = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($p.ExitCode -ne 0) { throw "$step failed" }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

参照 [Abaqus/CAE 带螺距旋转的截面控制](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-prtconcrevolvenormal.htm) 和 [E01 第 165 项](../E01-Windows与Abaqus双端验收.md)。按净面积质心分别确定路径、黄色填充、相切拦截容差为本软件实现，需双端对照。多圈自交、密集样条、带螺距壳及加料仍待验证。

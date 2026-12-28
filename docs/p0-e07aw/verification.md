# E07AW · 在带壳面的实体上旋转加料、切削和修剪

[分章演示](index.html) · [MCP 参数](hybrid.json) · [测试记录](checks.txt) · [跨 AI 使用手册](../MCP跨AI会话使用手册.md)

桌面和 MCP 分别从新工程开始。长度单位为毫米。以顶面中心为原点，右侧直边定向，局部正 Y 轴为构造线，螺距为 12。两组都先转出半径 18、长 6、转角 −90° 的壳，保留内部边界。随后在不同位置提交路径法向加料和切削。

## 逐项复验

| 视频 | 操作 | 判据 |
|---|---|---|
| [01～04](index.html#E07AW-01) | 画 100 × 60 矩形并拉伸 60。选形状 → 壳 → 旋转，指定顶面、原点和右边，沿构造线旋转 (18,−3) 到 (18,3) 的开放线段。 | 实体体积 360000 mm³，壳面积 54π mm²。 |
| [05～08](index.html#E07AW-05) | 选实体旋转，绘制 (8,−14) 至 (12,−10) 的矩形。启用路径法向，向外旋转 90°。换切削旋转，改为 (8,10) 至 (12,14)，反向平移，向内转 45°。 | 壳面组和体域名称保持原值。体积约 360127.935 mm³。 |
| [09～12](index.html#E07AW-09) | 用拉伸切削朝板外修剪壳，矩形下边 Y=2。撤销，保存重开，运行 MCP 只读自测。 | 壳面积先变为 31.5π，再恢复到 54π。两次实体体积都不变。 |
| [13～15](index.html#E07AW-13) | 由 MCP 绘制 80 × 50 × 10 安装板，检验编辑权限、顶面与定向边。用 shell 追加壳，核对面归属。 | 面组由 shell_group 标识，壳自身不属于实体的 cell_groups。 |
| [16～17](index.html#E07AW-16) | 每次重新查面，依次预演、提交 add 和 cut。 | 预演不改工程。体积约 40254.342、40127.935 mm³。两个操作后壳面积都为 54π。 |
| [18～19](index.html#E07AW-18) | 用 split 的点替换 trim 矩形坐标，试切壳中部，再按 trim 从 Y=1.5 开始向板外切。 | 第一次拒绝，模型和文件不变。第二次只修剪壳，壳面积为 27π，体积不变。 |
| [20～21](index.html#E07AW-20) | 用 cae_sketch_edit 把源线段下端改到 Y=−4，先预演再重建。保存重开。 | 重建 5 个特征，壳面积 36π，原面组和体域可查，壳与实体在 BREP 中共用长 5.5 的边。 |

矩形面积 16 mm²，中心半径 10。沿路径法向旋转时，每弧度中心线长 v = √(10² + (12/2π)²)。加料和切削各有约 1.52825 mm³ 因起点倾转与板面相交而需扣除，净增量为 4πv。核对体积允许差 0.01 mm³，面积允许差 0.005 mm²。

## Windows 复测和双端差异

解压后单独打开 PowerShell，在应用目录执行，完成后关闭该窗口。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($step in 'part_ui_e07_hybrid','native_hybrid_revolution_contract') {
  $env:GMP_TOUR_STEP_FILTER = $step
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $p = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($p.ExitCode -ne 0) { throw "$step failed" }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

对照 Abaqus/CAE 的[旋转加料](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtsolidrevolvebtn.htm)、[旋转切削](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtcutrevolvebtn.htm)和[截面法向](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-prtconcrevolvenormal.htm)，按 [E01 第 168 项](../E01-Windows与Abaqus双端验收.md) 记录实机差异。

本例限单个实体和具名壳面。加工需保留面组的一一对应关系和已有共享边。壳面删除或分裂、加料覆盖壳、多体内部边界及混合部件切分尚未支持或验证。macOS 回归不代替 Windows 和 Abaqus 实机验收。

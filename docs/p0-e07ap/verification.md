# E07AP · 从草图生成带螺距的基本旋转实体

[12 步实录](index.html) · [输入数据](pitch.json) · [测试回执](checks.txt) · [AI 接入手册](../MCP跨AI会话使用手册.md)

## 操作与几何验算

定向用例通过独立的 `gmp_mcp` 进程连接临时桌面工程。示例以毫米为单位，圆心 (10,0)，半径 2，旋转轴为正 Y。录制由固定用例驱动，前七步使用 MCP，后五步进入桌面草图和特征对话框。MCP 子进程的外部 Gmsh 路径设为无效。桌面仍使用随软件分发的几何库和网格库。

| 章节 | 操作 | 验收结果 |
|---|---|---|
| [01～03](index.html#E07AP-01) | 绘制构造线和圆，两次调用 `cae_part_revolve`，螺距均为 12 | 转 −450°，截面与轴平行，终点 (0,15,10)。转 +450°，反转平移，截面垂直路径，终点 (0,−15,−10)。两件共用同一张草图。 |
| [04～06](index.html#E07AP-04) | 传入 1 mm 螺距、零值、负数、缺失螺距的方向标志和无平移的超限角。保存重开，尝试让圆越过轴 | 非法参数返回 INVALID_FIELD，圈间重叠返回 REVOLUTION_FAILED，跨轴重建返回 REGENERATION_FAILED。检查模型版本、对象、网格路径、脏标记和特征目录文件名。 |
| [07](index.html#E07AP-07) | 用 `cae_sketch_edit` 把圆心移到 (12,0)，先预演再提交 | 预演列出两件且工程不变。提交后两件的旋转半径变为 12，方向及平移量保持。 |
| [08～10](index.html#E07AP-08) | 桌面新建实体基本旋转，完成圆形草图，设置 540°，勾选“包含平移”，螺距填 12 | 未勾选时超出一圈不能确定。启用后显示总平移 18 mm，终点 (−10,18,0)。 |
| [11～12](index.html#E07AP-11) | 编辑特征，反转旋转和轴向平移，勾选“沿路径法向扫掠草图”，取消“确定时重新生成”，再执行重新生成 | 待重建期间仍为原实体，重建后终点为 (−10,−18,0)，核对端面法向及体积。 |

令转角 θ 为有符号弧度，圆心距轴 R，轴向总平移 h 为螺距乘以转角绝对值再除以 2π，反转平移时取负。端面圆心为 (R cos θ, h, −R sin θ)。平行截面的理论体积为 4πR|θ|，法向截面为 4π√((Rθ)²+h²)。从保存的 BREP 独立积分，要求相对误差小于 10⁻⁵，端面圆心误差小于 10⁻⁵ mm，法向与目标方向点积的绝对值大于 1−10⁻⁷。

## 实机复测与边界

Windows 解压同版桌面程序、MCP 和运行库，单独打开 PowerShell，在解压目录运行以下命令，结束后关闭该终端。人工复测时从新的终端启动，按照 [E01 第 161 项](../E01-Windows与Abaqus双端验收.md) 记录显示缩放、控件和端面的差异。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'native_pitch_contract'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$p = Start-Process .\gmp_ise.exe -Wait -PassThru
$p.ExitCode
Get-ChildItem $env:GMP_SCREENSHOT_DIR
```

对照 Abaqus/CAE 的[实体旋转步骤](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtsolidrevolvebtn.htm)与[截面方向](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-prtconcrevolvenormal.htm)。本轮针对三维基本实体，带螺距的截面不允许接触旋转轴。本软件限制最多 100 圈，法向扫掠达到一圈时要求螺距大于原截面轴向高度。仅用圆截面作定量验算。复杂轮廓的自交判别、视口方向箭头、壳与已有实体加料及内部边界保留需继续核对。Windows 和同版 Abaqus 实机对照待验。

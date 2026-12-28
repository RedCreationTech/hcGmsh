# E07AU · 开放截面与螺旋壳

[分步实录](index.html) · [草图与旋转参数](shell.json) · [测试回执](checks.txt) · [跨 AI 手册](../MCP跨AI会话使用手册.md)

## 操作和验收

打开空白测试工程，允许本机 MCP 编辑。实录用独立的 MCP 进程画草图并创建特征，在桌面操作参数对话框，随后通过同一会话改尺寸。全程使用毫米。手工复现时新建三维可变形部件，选择壳、旋转，沿正 Y 轴画构造线，依次连接 (9,−2)、(13,−2)、(13,2)、(9,2)，保持左侧开口。已有默认轴时无需重画。若有多条构造线，完成草图后点选目标轴。

| 跳转 | 操作 | 核对 |
|---|---|---|
| [01～03](index.html#E07AU-01) | 把 profile 交给 `cae_sketch_draw`，将返回的 sketch_id 补入 body 调用 `cae_part_revolve`。 | 两个开放端点。Shell 绕正 Y 轴转 450°，螺距 16，前进 20。三片面、零个体，没有端盖。省略形状按实体处理，拒绝开放截面。非法形状和过小螺距也应拒绝。 |
| [04～06](index.html#E07AU-04) | 编辑旋转特征，关闭再开启“包含平移”，勾选路径法向。 | 开放截面没有材料填充。关闭平移时法向不可选，超过 360° 时不能确定。恢复平移后可倾转。 |
| [07～09](index.html#E07AU-07) | 反转旋转方向，再反转螺距方向，确定。 | 首次仅改转向，轴向仍为 +20。第二次变为 −20，转角 −450°。检查八个端点坐标。 |
| [10～12](index.html#E07AU-10) | 将下翼缘左端 X 改为 −1，确认拒绝跨轴。再改为 7，先预演再提交。打开特征翻转后取消，保存重开。 | 失败、预演和取消后版本、对象参数及文件清单保持。正式延长 2 mm 后三个面组名称保持，重开后反向螺距与几何一致。 |

初始截面三个线段各长 4，长度质心为 (35/3, 0)。本软件沿该质心的螺旋路径计算法向倾角，绝对值为 atan(16 / (2π × 35/3))。改长后使用更新的长度质心。定向测试独立计算起止位置，核对保存的 BREP 顶点，允许误差 0.00001 mm。狗骨头实体拉伸回归另见[草图示例](../p0-e07ad/dogbone.json)。

## Windows 与 Abaqus 复核

解压后单独打开 PowerShell，在应用目录执行，完成后关闭该窗口。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($step in 'native_shell_revolution_contract','native_sketch_contract') {
  $env:GMP_TOUR_STEP_FILTER = $step
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $p = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($p.ExitCode -ne 0) { throw "$step failed" }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

参照 [Abaqus/CAE 创建旋转壳](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtshellrevolvebtn.htm) 与 [E01 第 166 项](../E01-Windows与Abaqus双端验收.md)。本轮验证独立基本旋转壳。多圈壳暂要求螺距大于截面轴向高度，可能拒绝部分可行截面。既有部件上选面和定向边、附加旋转壳并保留内部边界、复杂自交、双端倾转基准与箭头表现仍待验证。

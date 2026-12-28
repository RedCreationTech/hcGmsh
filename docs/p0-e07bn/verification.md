# E07BN · 壳单元法向与梁单元切向

[CAE 总体进度](status.html) · [分章视频](index.html) · [定向巡览和 MCP 记录](checks.txt) · [双端验收第 187 项](../E01-Windows与Abaqus双端验收.md) · [MCP 手册](../MCP跨AI会话使用手册.md)

## 操作依据

- [常规查询](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-qregeneral.htm)用于查看方向。打开 **工具 → 查询**，在常规查询中选择 **壳单元法向** 或 **梁单元切向**。壳正面为棕色，背面为紫色。线部件以青色箭头标记方向。取消后检查原显示恢复。
- 需要改变方向时，在属性模块打开 **指派 → 单元法向／单元切向**，也可在网格模块选择 **网格 → 方向 → 法向／切向**。选取区域，中键反向。也可以点“集…”选择成员，单击“继续…”。继续选择其他集合，或点“在视口中选择”。取消集选择后，空选时中键或点击“完成”结束。参照[壳及膜法向](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignnormals.htm)与[梁及桁架切向](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassigntangents.htm)。
- [轴对称壳约定](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEELMRefMap/simaelm-c-shelloverview.htm)规定正法向由有向线段逆时针转 90° 得到。本例竖线从下往上，初始法向指左，反向后指右。

## 按章复查

| 步骤 | 操作及预期 |
|---|---|
| [01～04](index.html#E07BN-01) | 从已指派 Skin 的 100 × 60 mm 水平壳开始，使用全局坐标系，绕第三轴转 30°。在法向查询中从 +Z 和 −Z 侧观察同一面。分别应为棕、紫。退出后原始显示对象恢复。 |
| [05～06](index.html#E07BN-05) | 点选壳面，中键反向。+Z 侧变紫，空选中键结束。原几何法向仍为 +Z，单元法向为 −Z。 |
| [07～08](index.html#E07BN-07) | 保存重开，对照法向查询和 MCP。通过集合选择同一面再反向，恢复棕色。取消集合对话框并结束。 |
| [09～12](index.html#E07BN-09) | 使用网格菜单反向两次，退出后到属性模块再查询。检查没有额外模型修改，独立 MCP 读回对象及版本。 |
| [13～16](index.html#E07BN-13) | 在[直梁和半圆梁夹具](../p0-e07bl/verification.md)上，直边中点箭头向上，弧中点箭头向左。点选直边反向后，仅直边改为向下。通过集选择圆弧反向，箭头向右。切回视口。 |
| [17～18](index.html#E07BN-17) | 查询梁方向，确认第二轴随切向反转。保存重开两边仍保持反向，输入的近似第一轴不变。 |
| [19](index.html#E07BN-19) | 在网格菜单选择切向，一次选择两条边并反转。恢复向上和向左。 |
| [20～23](index.html#E07BN-20) | 创建轴对称线部件，绘制从 (30,−35) 到 (30,35) 的竖线。用壳单元法向查询和指派核对向左、向右。独立进程自测。 |

## 读数与范围

- 平壳的两次方向以几何坐标为准。第一材料轴为 (0.866025, 0.5, 0)。第二轴由法向与第一轴叉乘得到，从 (−0.5, 0.866025, 0) 变为 (0.5, −0.866025, 0)。实际取样来自 VTK 帧缓冲和 `cae_part_faces`。检查是否保持正反面的色差，不要求跨机器的颜色值完全一致。
- 直梁的第二轴反向后为 (−1, 0, 0)，半圆中点为 (0, −0.7071, 0.7071)。测试从实际图层比较箭头两端青色像素数量，核对消息区和 `cae_model_read` 返回的部件字段。
- 从部件或属性模块进入网格模块时，若当前视口网格路径能唯一对应一个部件，沿用该部件。本轮在同工程同时有壳和线时检查目标部件 ID 与路径。使用几何部件及其属性。网格菜单操作的是该部件的方向记录。当前不改写外部网格的节点连接顺序。尚未验证孤立壳单元的夹角选取和按参考法向对齐、装配级方向、蒙皮与加强筋、复杂裁剪曲面和求解器导出。本轮未提交求解。

## Windows 与 Abaqus 复测

在含同版两个 EXE 的完整解压目录中，分别用 100% 和 150% 缩放执行。每次打开新的 PowerShell 窗口，保留临时目录中的工程、截图及运行记录。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($case in 'shell_sides','wire_arrows') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
  Get-Content $log | Select-String 'E07BN|PASS|FAILED|MCP'
}
```

Abaqus 端按同一坐标、边方向和材料轴重复操作。记录版本、语言、缩放、查询列表、默认选择方式、两面颜色、反向前后局部轴、退出恢复和重开情况。两端实机结论留给 E01 核对。

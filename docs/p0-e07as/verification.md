# E07AS · 三视口联动与独立观察

[分步实录](index.html) · [MCP 输入](../p0-e07ar/oblique.json) · [自测记录](checks.txt) · [跨 AI 手册](../MCP跨AI会话使用手册.md)

## 复现步骤

用同版桌面程序和 MCP 客户端，在空白测试工程中开始。录屏由定向巡览驱动。建模通过独立 MCP 进程完成，视口操作通过桌面命令、勾选控件及相机接口执行，平移以渲染结果验算。

| 跳转 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E07AS-01) | 用示例的 profile 调用 `cae_sketch_draw`。将返回的草图编号补入 body，调用 `cae_part_revolve`。执行两次“视口 → 创建”，每次创建后调整当前观察方向和放大倍数。 | 同一双体部件在三窗中朝向和比例各异，标题无红链。 |
| [04～06](index.html#E07AS-04) | 选择“视口 → 联动视口”。在第三视口旋转、放大和向左平移。 | 三个标题左侧出现红色链环。开启瞬间三窗不跳转，旋转后仍能看到不同侧面。三个模型都向屏幕左侧移动。 |
| [07～09](index.html#E07AS-07) | 在“视口 → 联动视口管理器”取消勾选视口 2，确认后转动视口 3。再将视口 2 设为当前视口并转动。 | 仅视口 1、3 有红链且同步转动。操作视口 2 时，视口 1、3 都静止。 |
| [10～12](index.html#E07AS-10) | 重新勾选视口 2，切到视口 1 并来回转动。关闭联动，转动视口 1，切换透视、缩放并切出切回。 | 重新加入及切换均保留各自视角。关闭后红链消失，只有视口 1 变化，透视视角保持。特征和网格文件未被替换。 |

## 核对方法

- 双圆绕斜轴旋转 135°，螺距 30 mm，轴向总平移 11.25 mm。用 MCP 回读特征角度和模型版本，三窗指向同一份网格。示例不调用外部 Gmsh 程序。
- 对每次转动前的三台相机各取副本，分别向参与联动的副本施加同一水平角、俯仰角及缩放，再核对位置、焦点、向上方向、投影方式、平行比例和透视视角。各分量差值须小于 10⁻⁸。
- 按视口高度归一化，将原焦点投影回各窗屏幕。水平位移应为 −0.08，纵向位移应为 0，允许误差为 10⁻⁸。此处的 8% 是测试输入，手册只规定方向。
- 两模型回归用例先在未联动时独立旋转，再分别从视图工具栏应用同一等轴视图，检查同向相机的联动、保存和还原。

## Windows 复测

在解压目录单独打开 PowerShell，逐项启动。运行完关闭该窗口以清除环境变量。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($step in 'native_linked_views_contract','cae_p2a_models') {
  $env:GMP_TOUR_STEP_FILTER = $step
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $p = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($p.ExitCode -ne 0) { throw "$step failed" }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

参见 [Abaqus/CAE 联动视口说明](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-cnvlinkintro.htm) 和 [E01 第 164 项](../E01-Windows与Abaqus双端验收.md)。本例核对普通三维视图操作。三维罗盘沿模型轴移动、平行与透视混合联动、不同旋转中心及双端鼠标拖动手感仍待核对。

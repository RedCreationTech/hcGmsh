# E07AV · 在已有部件上旋转加料、切削和附加壳

[分章演示](index.html) · [MCP 参数](turn.json) · [测试记录](checks.txt) · [跨 AI 使用手册](../MCP跨AI会话使用手册.md)

两个示例使用不同尺寸的独立工程。桌面巡览从菜单创建加料和附加壳，并在模型树改角度。MCP 巡览启动独立进程，在当前工程通过查面、预演和提交完成三种加工。长度单位为毫米。

## 逐项复验

| 视频 | 操作 | 判据 |
|---|---|---|
| [01～03](index.html#E07AV-01) | 建立 100 × 60 × 60 基体。选形状 → 实体 → 旋转，点顶面，指定原点 (0,0,60)，以右边定向。 | 桌面进入局部草图，正 Z 为面外侧。 |
| [04～05](index.html#E07AV-04) | 从 (0,−20) 到 (0,20) 作构造线，画 (8,−2) 至 (12,2) 的矩形。完成后先设 450°，再启用包含平移，填螺距 12，转角调回 90°。 | 超过一圈未启用平移时不能确定。每转螺距与实际平移量分开显示。 |
| [06～08](index.html#E07AV-06) | 翻转转向再恢复，预览路径法向再取消，最后只反转平移。 | 橙色箭头指示旋转，青色指示平移。转角 −90°，平移 −3。合并后体积 360000 + 80π mm³。 |
| [09～10](index.html#E07AV-09) | 双击旋转特征，将转角大小改为 60°，确定再重开。 | 体积 360000 + 160π/3 mm³，保留定向边与螺距。 |
| [11～13](index.html#E07AV-11) | 选择形状 → 壳 → 旋转。沿相同构造线旋转从 (18,−3) 到 (18,3) 的直线，螺距 12，勾选保留内部边界。运行 MCP 只读自测。 | 增加独立壳面，面积 54π mm²，实体体积不变。只读回读核对会话、对象和版本。 |
| [14～16](index.html#E07AV-14) | MCP 按样例创建 80 × 50 × 10 安装板。查询顶面及右边，验证只读、非法轴号、参数冲突与负螺距拒绝。预演切削。 | 原板体积 40000 mm³。只读与失败请求不改工程。预演切去 40π mm³，不写入。保留边界加料预演产生两个体域。 |
| [17～18](index.html#E07AV-17) | 正式加料并合并，再查顶面，向内旋转切削 45°。 | 加料平移 +3，切削平移 −1.5。实体净体积 40000 + 40π mm³。每次提交与预演体积一致。 |
| [19～20](index.html#E07AV-19) | 查面后追加壳，保存重开，读取最后特征与 BREP。 | 壳属于原板，面积 54π mm²。逐边对比壳和实体的拓扑身份，共享边长为 6。 |

矩形截面面积 16 mm²，中心半径 10。平行于轴扫掠时，增减体积等于 16 × 10 × 转角绝对值（弧度）。壳由长 6 的线段绕半径 18 转四分之一圈形成。体积允许差 0.01 mm³，面积允许差 0.005 mm²。

## Windows 复测和双端差异

解压后单独打开 PowerShell，在应用目录执行，完成后关闭该窗口。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($step in 'part_ui_e07_revolve','native_face_revolution_contract') {
  $env:GMP_TOUR_STEP_FILTER = $step
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $p = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($p.ExitCode -ne 0) { throw "$step failed" }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

对照 Abaqus/CAE 2025 的[旋转加料](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtsolidrevolvebtn.htm)、[旋转切削](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtcutrevolvebtn.htm)和[附加旋转壳](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtshellrevolvebtn.htm)，按 [E01 第 167 项](../E01-Windows与Abaqus双端验收.md) 记录实机差异。

当前桌面无构造线时仍可用局部轴坐标和角度，MCP 面上旋转要求构造线。桌面验证路径法向预览后恢复平行，未在本例提交倾转后的布尔运算。附加壳切开实体、混合壳体继续加工、多体保留内部边界、多圈自交、不同支承方向和旧工程迁移仍待扩展或复核。未将 macOS 回归计为 Windows 或 Abaqus 实机通过。

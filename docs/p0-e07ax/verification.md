# E07AX · 连续开槽后保留壳面组

[分章演示](index.html) · [输入参数](split.json) · [定向测试和网格记录](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

本轮核对两件事。切削把一片壳分为多片后，原面组是否仍覆盖全部片段？源草图修改并重建后，每片是否仍与实体共用节点？

## 跟随视频复验

尺寸单位为毫米。两个独立工程均以板顶面中心为草图原点，以右侧直边定向。壳截面是从 (18,−3) 到 (18,3) 的线段，绕局部正 Y 轴旋转 −90°，螺距 12，保留内部边界。两条槽均从 X=−2 到 X=20。

| 章节 | 操作 | 预期 |
|---|---|---|
| [01～04](index.html#E07AX-01) | 桌面创建 100 × 60 × 60 实体。选形状 → 壳 → 旋转，创建附加壳。 | 1 个体域，1 个壳面组，面积 54π mm²。 |
| [05～06](index.html#E07AX-05) | 选形状 → 切削 → 拉伸。指定顶面、原点及定向边。画 Y=0.5 至 1 的矩形，完成草图，指定深度 24 并翻转朝板外。 | 壳分为 2 片，同一物理组含 2 个面，合计 49.5π mm²。实体仍为 360000 mm³。 |
| [07～08](index.html#E07AX-07) | 再次选顶面，改画 Y=1.5 至 2 的平行槽，其他参数相同。 | 3 片共用 1 个面组，合计 45π mm²。 |
| [09～11](index.html#E07AX-09) | 撤销第二次切削，保存重开，执行 MCP 只读自测。 | 重新得到 2 片，原组名、面积和网格清单一致。 |
| [12～16](index.html#E07AX-12) | MCP 在另一工程建立 80 × 50 × 10 安装板。追加壳后按[上轮参数](../p0-e07aw/verification.md)完成法向旋转加料和切削。 | 壳面积 54π mm²。主体约 40127.936 mm³，此后开槽不改变体积。 |
| [17～19](index.html#E07AX-17) | 先按旧客户端请求开槽。确认拒绝后，用布尔值 `allow_shell_split=true` 预演再提交，重新查面再切第二条槽。 | 默认拒绝拆分，字符串也无效。显式允许后，独立面数 1 → 2 → 3，面组数始终为 1。逐页面积和与桌面结果一致。 |
| [20～22](index.html#E07AX-20) | 以 erase 坐标尝试删除全壳。失败后用 resize 延长源线段至 Y=−4，预演、重建、保存重开。 | 删除被拒绝，工程版本、对象和文件清单不变。重建 6 个特征后 3 片壳合计 54π mm²。 |

壳面半径 18，扫过 π/2，每条槽均在整个扫角内，切去面积为 18 × π/2 × 0.5。面积允许差 0.005 mm²，体积允许差 0.01 mm³。重建后共享边位于 X=18、Z=10，Y 范围为 [−4,0.5]、[1,1.5]、[2,3]，总长 6。另读最终 MSH 4.1 的三角形和四面体节点编号，核对三段端点和共用节点。

## Windows 复测和双端差异

解压后单独打开 PowerShell，在应用目录执行，完成后关闭该窗口。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
foreach ($step in 'part_ui_e07_shell_split','native_shell_split_contract') {
  $env:GMP_TOUR_STEP_FILTER = $step
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $p = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($p.ExitCode -ne 0) { throw "$step failed" }
  Get-ChildItem $env:GMP_SCREENSHOT_DIR
}
```

按 Abaqus/CAE 2025 的[拉伸切削流程](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtcutextrudebtn.htm)逐步核对选择支承面、定向、轮廓、深度、箭头与确认。参照[集合定义](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-setconcset.htm)复核区域成员。原组继承和 MCP 保护规则为本项目实现，双端差异记入 [E01 第 169 项](../E01-Windows与Abaqus双端验收.md)。

本例验证单个实体上的同组分片。原来相连的片段均须继续接触实体。删除整片、断开共享边或无法唯一追溯来源时拒绝写入。拆分后的分片独立指派、装配局部集和截面继承的实机对照、多体内部边界仍待验证或扩展。

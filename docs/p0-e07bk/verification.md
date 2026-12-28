# E07BK · 壳面极轴奇点、切槽与重合段

[30 步实录](index.html) · [自测回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [方向投影规则](../p0-e07bj/verification.md)

## 按视频核对

Abaqus 的[材料方向指派手册](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpassignmatorient.htm)说明，无法解析有效材料方向的位置显示折叠坐标系。参照[局部坐标系和壳面投影](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEMODRefMap/simamod-c-orientation.htm)，逐点核对材料轴。本程序用红色叉标出极轴位置，重合部分沿极轴绘制带浅色描边的红线。标记和标签在材料轴之后绘制。缩小时同一片上过近的三轴只显示一组，放大后可见更多。屏幕上的箭头数量不影响查询和 MCP 采样数。四个重合标签已分开放置。窄壳片靠得很近时，不同壳片的数字轴号仍可能重叠，可放大或单独选择该片查询。图符外观、显示点选取及网格单元上的结果仍需双端实测。

| 片段 | 操作 | 预期 |
|---|---|---|
| [01～06](index.html#E07BK-01) | 基体顶面中心在 (0,0,60)。将从 (15,−3) 到 (21,3) 的斜线绕草图 Y 轴旋转 90°，指派 1 mm 钢壳截面。 | 保留面积为 54√2π mm² 的独立锥壳。 |
| [07～10](index.html#E07BK-07) | 工具 → 基准，三点建立 Pierce。属性 → 材料方向，选锥壳和该柱面系，轴 3 正转 30°。 | 极轴穿过常规采样点之间。预览显示 1 个奇点，另有 5 组有效方向。重开确认极轴与关键字。 |
| [11～15](index.html#E07BK-11) | 建立球面系 Center，将原点放到锥面第一个采样点。选择轴 3，正转 30°。 | 1 个球心奇点，其余 4 处仍显示方向。重开、检查输入预览和只读 MCP。 |
| [16～19](index.html#E07BK-16) | 从已切三道槽的柱壳开始。选 Slot，整组拾取四片，中键完成，轴 3 正转 30°。 | 极轴穿过已切除的第二道槽，四片均无警告。 |
| [20～23](index.html#E07BK-20) | 改用 Web，将极轴沿负 Y 移动 0.5 mm，其他选项保持。 | 仅面积 4.5π mm² 的壳片有 1 个交点，其他三片仍无交点。 |
| [24～27](index.html#E07BK-24) | 选择 Generator，极轴沿柱壳母线。整组指派，轴 1 正转 30°。 | 共 4 段，各片 1 段。槽口不连线。 |
| [28～30](index.html#E07BK-28) | 工具 → 查询 → 材料方向，整组拾取，中键完成。 | 查看四行消息，每片 1 段和 5 组有效方向。查询前后版本与部件字段不变。 |

## 几何复算依据

全部坐标以部件为准，单位 mm。三点依次为原点 O、O+(1,0,0) 和下表的第三点。Center 使用球面系，其余使用柱面系。取 a = 18/√2，输入约 12.72792206135786。

| 名称 | O | 第三点 | 极轴 |
|---|---|---|---|
| Pierce | (11.7,0.37,60) | (11.7,1.37,60) | +Z |
| Center | (a,0,60+a) | (a,0,59+a) | +Y |
| Slot | (11.7,1.737,60) | (11.7,2.737,60) | +Z |
| Web | (11.7,1.237,60) | (11.7,2.237,60) | +Z |
| Generator | (10.8,0,74.4) | (10.8,0,73.4) | +Y |

- 锥壳满足 x²+(z−60)²=(18+y)²，取 x>0 且 z>60。固定 x、y 后取正根求 Pierce 的 z。Center 的交点就是球心。
- 柱壳半径 18，轴向沿 Y，转过四分之一圈时前进 3 mm。三槽的 Y 范围分别是 0.5～1、1.5～2、2.25～2.75。Generator 处的轴向偏移 b = 6 atan2(14.4,10.8)/π。四个保留区间应为 [−3+b,0.5]、[1,1.5]、[2,2.25]、[2.75,3+b]。按实际面积区分壳片，无需假定遍历顺序。
- 离散交点通过极轴与裁剪面求交计算，容差为 10⁻⁷ mm。检查连续重合时，依据当前面及其边的最大建模公差设置额外布尔运算容差，最多 5 × 10⁻⁶ mm。本例样条面与理论母线相差约 1.95 × 10⁻⁶ mm。公差内的重合按工程几何解释，不能用来证明严格数学相等。
- `cae_part_faces` 按 `shell_region` 返回 `material_pole_contacts`。孤立交点有 `point`，连续段还有 `end`。各项带局部诊断。查看 `material_samples` 时只比较仍可定义的方向。接触结果与自动采样点分别计算。
- 独立脚本按解析几何核对 3 个交点、4 段端点、69 组方向、五份输入预览及查询消息。另在副本中分别改错交点、球心采样数、空槽结果、所属片、端点和角度符号，检查能否全部检出。

## Windows 与 Abaqus 双端复测

E01 第 184 项。在完整 Windows 免安装包目录新开 PowerShell。调整验收包路径，使用 Python 3.8 或更新版本，保持桌面可见。两例运行在临时目录。

```powershell
$review = 'D:\GMP-ISE-Review'
$env:GMP_TOUR_REAL_CLICKS = '1'
$folders = @()
foreach ($case in 'cone_poles','trim_poles') {
  $env:GMP_TOUR_STEP_FILTER = "part_ui_e07_$case"
  $env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
  New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
  $folders += $env:GMP_SCREENSHOT_DIR
  $proc = Start-Process .\gmp_ise.exe -Wait -PassThru
  if ($proc.ExitCode -ne 0) { throw "$case failed" }
}
python (Join-Path $review 'tests/verify_shell_poles.py') @folders
if ($LASTEXITCODE -ne 0) { throw "pole verification failed" }
```

第一目录保留 Pierce 和 Center 对应的 JSON、INP，第二目录保留 Slot、Web、Generator 及 top.txt。Abaqus 端按表重建同样几何、基准及附加旋转，对照材料轴，记录版本和显示位置。极轴穿过几何不保证有单元采样点恰好位于极轴上。应在配有相同网格的有效模型上执行数据检查并查看输出数据库。

**范围**　已验证 macOS 上的两个定向用例。预览中的 INP 为属性片段。切触、多重近重交点、任意高阶裁剪面、极轴以外的投影退化、Windows 与 Abaqus 端逐单元求解仍待验证。

# E07CB · 柱面、球面铺层与反转后的材料方向

[分章实录](index.html) · [测试记录](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [双端第 201 项](../E01-Windows与Abaqus双端验收.md)

## 操作依据

按 Abaqus/CAE [常规壳铺层](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpcompositesshellplies.htm)右键编辑坐标系和方向。按 [ORIENTATION](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-orientation.htm)定义极轴两点，按[壳面投影](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEMODRefMap/simamod-c-orientation.htm)与 [SHELL SECTION](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-shellsection.htm)区分坐标系附加旋转和逐层相对角。开始前保存其他工程。

| 章节 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E07CB-01) | 文件 → 导入 → 模型，选 [PolarPly.inp](PolarPly.inp)、MPa、t/mm³，在属性模块编辑 Skin。 | 27 个节点、5 个单元、3 类截面，单元 10 未指派。 |
| [04～07](index.html#E07CB-04) | 查 Panel，试换外层轴后取消。内层引用 Warp，再改角。 | 基准轴 3、5°。外层柱面仍为 15°，内层独立改角。 |
| [08～09](index.html#E07CB-08) | 临时设内层柱面极轴经过 (−25,5,0) 和 (−25,5,1)，在铺层堆叠选单元 21 和 Inner。 | 提示环向不唯一，旧方向读数消失。 |
| [10～13](index.html#E07CB-10) | 球面 Weft 的球心和极轴点都填 (−28,1,10)，再把后者改为 (−28,0,10)，轴 2、−20°。 | 拦截重合点。分析前积分不接受逐层命名方向，切回分析过程中。 |
| [14～17](index.html#E07CB-14) | 在内层下插入 Bond，厚度 0.125，相对角 −45°。试用四点辛普森后改高斯，启用对称。 | 三行展开六层，总厚度 1.75。 |
| [18～20](index.html#E07CB-18) | 选择单元 21，依次点击 Outer、Inner、Bond。 | 按下表核对中心和两轴。 |
| [21～25](index.html#E07CB-21) | 仅反转单元 21，重开并导出，重新导入[修改后输入](changed.inp)。 | S8R 连通顺序为 1、4、3、2、8、7、6、5，三份方向定义保留。 |
| [26～28](index.html#E07CB-26) | 再次核对三层。 | 两个命名方向的第二轴反号，Bond 合成角变为 50°。 |
| [29～30](index.html#E07CB-29) | 新建后取消，独立 MCP 回读。 | 核对 7 个对象和两次网格散列。54 个工具的清单与本批相关描述另见测试记录。 |

## 复算方法

S8R 的参数中心用角点权重 −0.25 和边中点权重 0.5 得到 (−25,5,10)。按所选轴旋转后取循环下一轴投影到壳面。第二方向由有向法向叉乘第一方向得到。下表省略均为零的 Z 分量。

| 层 | 反转前方向 1 | 反转前方向 2 | 反转后方向 1 | 反转后方向 2 |
|---|---|---|---|---|
| Outer | (0.9659, 0.2588) | (−0.2588, 0.9659) | (0.9659, 0.2588) | (0.2588, −0.9659) |
| Inner | (0.5465, −0.8374) | (0.8374, 0.5465) | (0.5465, −0.8374) | (−0.8374, −0.5465) |
| Bond | (0.7660, −0.6428) | (0.6428, 0.7660) | (0.6428, 0.7660) | (0.7660, −0.6428) |

Weft 的径向为 (0.6,0.8,0)，环向为 +Z，第三轴为两者叉积 (0.8,−0.6,0)。围绕环向转 −20°。Bond 继承基准方向，绕有向壳法向转 −45°，合成角由 5°−45° 变为 5°+45°。

本机检查限于孤立网格单元中心预览、INP 往返和 MCP 定义读回。视口拾取基准、近极轴容差、装配变换、积分点实算及双端一致性待验。

## Windows 复测

使用与本轮提交相同的双程序包，在解压目录执行下列 PowerShell。保留日志与两档系统缩放的录屏，再在 Abaqus/CAE 按表用同份样件对照。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'part_ui_e07_ply_polar'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$log = Join-Path $env:GMP_SCREENSHOT_DIR 'tour.log'
$proc = Start-Process .\gmp_ise.exe -Wait -PassThru -RedirectStandardError $log
if ($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path $log -Pattern 'part_ui_e07_ply_polar PASS')) {
  throw "请检查 $log"
}
Get-Content $log | Select-String 'E07CB|PASS|FAILED|MCP'
Remove-Item Env:GMP_TOUR_REAL_CLICKS, Env:GMP_TOUR_STEP_FILTER, Env:GMP_SCREENSHOT_DIR
```

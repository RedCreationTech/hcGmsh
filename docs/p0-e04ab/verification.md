# E04AB · 裁剪后的弧段与十二层交点轮选

[按步骤播放](index.html) · [导入 INP](../../tests/fixtures/cae/e04-clipping.inp) · [网格](clipping.msh) · [输入](clipping.i) · [复算脚本](../../tools/verify_e04_clipping.py) · [回执](checks.txt)

## 为什么看得见却选不中

前层单元的右弧边穿过相机所在平面。把深度限定为 3～5 后，两个端点和中间节点都在范围外，弧线中间仍有一段可见。修复前点击这一段会提示“未命中特征边”。现在逐段裁剪后进行拾取和预览。点击可见段会选中原网格边，裁剪产生的交点不会写入工程。

操作参照 Abaqus/CAE 的[位置筛选](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picconcfiltersposition.htm)、[候选切换和确认](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-piccycle.htm)和[特征边选择](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-picbyangle.htm)。默认选最靠前的对象，关闭最近优先后可以前后轮选，点确定或按鼠标中键确认。相机、裁剪距离和 8 个逻辑像素的拾取范围是本项目的测试设置。

## 对照录像复测

1. [第 1～3 步](index.html#E04AB-01)　导入 e04-clipping.inp，弹性模量单位选 MPa。进入网格验证，选择单元边、按特征边、5°。在深度 3～5 内点击前层可见弧段上的 A 点，应只高亮单元 1。
2. [第 4～6 步](index.html#E04AB-04)　关闭最近优先，放宽到 1～32。点 A，首项节点为 6、7、14。上一个跳到第 12 项，下一个回到首项。再回到第 12 项，确认后只选中单元 12。
3. [第 7～8 步](index.html#E04AB-07)　收窄到 7.5～14.5，再点 A。首项变为单元 2，反向切换至第四项并确认，检查高亮单元 5。取消验证。
4. [第 9～12 步](index.html#E04AB-09)　载荷管理器中创建集中力 TipPair，选 Push 步。保持全部实体，按特征边设 5°。深度 3～5 时点 A，检查编号 6、7、14。再点已被裁掉的中间节点和远端点，都应提示未命中，选集保持不变。
5. [第 13～15 步](index.html#E04AB-13)　关闭最近优先，放宽到 1～32，在 A 处反向切到第 12 项并确认。收窄到 7.5～14.5，中键确认首项。区域改选 RIGHT.BODY，原选集清空。将深度限定到 7.5～8.5，再点 A，核对 26、27、34，中键完成。
6. [第 16～18 步](index.html#E04AB-16)　使用恒定幅值，每点 CF3 输入 −8 N。保存重开并编辑，检查区域和节点。退出编辑，开启“工具 → MCP Live Bridge”，运行“交换 → MCP 只读自测”。核对握手、工具清单、会话及对象数量。

| 深度范围 | A 点候选单元，按从前到后排列 | 首项节点 | 末项节点 |
|---|---|---|---|
| 3～5 | 1 | 6、7、14 | 同首项 |
| 1～32 | 1 至 12 | 6、7、14 | 226、227、234 |
| 7.5～14.5 | 2、3、4、5 | 26、27、34 | 86、87、94 |
| 7.5～8.5 | 2 | 26、27、34 | 同首项 |

## 精确复现与限制

巡览脚本直接设置透视相机和裁剪面。相机位于 (0, 0, 6)，焦点为原点，向上为 +Y，垂直视角 36°。沿视线投到 z = 2 平面时，A = (0.53125, −0.5)。前层弧边参数从 0 到 1，深度为 6 − 8t，在 1/8 到 3/8 之间可见，A 在 1/4 处。双端若不能复现相同相机与裁剪条件，请记录差异并保留待核状态。

精确复现使用本地源码构建的巡览。Windows 下在构建机的仓库根目录另开 PowerShell，按实际位置替换下方程序路径。巡览从编译时的源码目录读取 tests\fixtures\cae，直接使用异机打包的 EXE 可能找不到测试文件。只有免安装版时请手动导入上方 INP，对照录像检查可复现的步骤。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'cae_ui_e04_clipping'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP 'gmp-e04ab'
New-Item -ItemType Directory -Force -Path $env:GMP_SCREENSHOT_DIR | Out-Null
& '.\dist-windows\gmp_ise.exe'
```

解压总包后，在根目录运行 `python3 tools/verify_e04_clipping.py`。脚本读取 240 个节点和 12 个二次六面体，复算四档深度下的交点顺序，检查三处真实点源合计 −24 N。未提交求解。另有[四层透视回归](../p0-e04aa/verification.md)。两项在 macOS 运行，百万单元性能、复杂裁剪曲面和 [E01 第 144 项](../E01-Windows与Abaqus双端验收.md) Windows 与 Abaqus 双端仍待核。

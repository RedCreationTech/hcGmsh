# E07AQ · 旋转方向与螺距方向

[分步实录](index.html) · [测试回执](checks.txt) · [MCP 使用手册](../MCP跨AI会话使用手册.md) · [对应输入](../p0-e07ap/pitch.json)

## 在基本旋转对话框检查方向

对照 Abaqus/CAE [实体旋转步骤 8～14](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtsolidrevolvebtn.htm) 和[截面方向](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-prtconcrevolvenormal.htm)。在一个空白测试工程中，创建三维可变形实体，选择基本旋转，近似尺寸为 48 mm。保留默认正 Y 构造线，画圆心 (10,0)、半径 2 mm 的圆。

| 章节 | 操作与判据 |
|---|---|
| [01～03](index.html#E07AQ-01) | 完成草图，在部件视图检查黄色轮廓、白色虚轴和橙色弧箭头。点击旋转方向图标，弧箭头反向，螺距方向此时不可用。 |
| [04～06](index.html#E07AQ-04) | 开启平移，角度填 450°，螺距 12 mm。青色箭头沿正轴，总平移 15 mm。点击螺距方向图标，青色箭头反向，总平移 −15 mm。橙色箭头不变。关闭平移后轴向箭头消失，角度仍为 450°，确定按钮禁用。 |
| [07～09](index.html#E07AQ-07) | 取消回到原草图。核对视角、画布、草图、工程版本，确认没有残留箭头。重新完成，选择负向旋转、正向平移，保持截面平行于轴。生成实体后末端圆心应为 (0,15,10)。 |
| [10～12](index.html#E07AQ-10) | 让 MCP 按示例 profile 和 normal 生成另一件。桌面编辑该特征，核对正转、负向平移、法向截面，再只反转旋转方向。末端从 (0,−15,−10) 移至 (0,−15,10)。 |

## 复核方法

录制由定向用例驱动，包含界面点击和控件设值。用例读取 VTK 场景中实际可见的折线，从弧线前两点的叉积判断绕轴方向，从直线前两点的差判断平移方向。按相机观察方向把两条路径投影到屏幕平面，本例要求轴向箭头尖端超出弧线沿轴的投影范围至少 2 mm（模型单位），防止两个箭头在斜视时重叠。取消后核对相机、可见性、图形数量、草图内容及模型版本。再从落盘 BREP 独立校验两端位置、法向与体积，误差要求见 [E07AP](../p0-e07ap/verification.md)。独立 MCP 子进程通过临时桌面桥读写，未调用外部 Gmsh 程序。

Windows 用同版程序，在解压目录的单独 PowerShell 终端运行以下命令。验收后关闭该终端。

```powershell
$env:GMP_TOUR_REAL_CLICKS = '1'
$env:GMP_TOUR_STEP_FILTER = 'native_revolution_preview_contract'
$env:GMP_SCREENSHOT_DIR = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $env:GMP_SCREENSHOT_DIR
$p = Start-Process .\gmp_ise.exe -Wait -PassThru
$p.ExitCode
Get-ChildItem $env:GMP_SCREENSHOT_DIR
```

预览保留可辨认的部件观察方向，正视时弧线退化为直线或轮廓侧对视线时，改用斜视并缩放到轮廓和箭头范围。箭头表示方向，弧长和箭长不按角度或螺距缩放。原始截面用黄色显示，尚未预览法向截面的初始倾转。定量用例覆盖正 Y 轴，斜轴、多视口、已有实体加料和内部边界、Windows 两档缩放和同版 Abaqus 双端录屏待核。见 [E01](../E01-Windows与Abaqus双端验收.md) 第 162 项。

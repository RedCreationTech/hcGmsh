# E07AJ 用共享截面创建旋转件与扫掠件

[十二步实录](index.html) · [示例参数](forms.json) · [测试回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

## 对照方式

参照 Abaqus/CAE 的[旋转实体](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prtsolidrevolvebtn.htm)、[路径和截面定义](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-prtconcsweeping.htm)和[特征重建](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsregenbtn.htm)。两端都取 XY 截面、Y 轴旋转和二维路径。GMP-ISE 本例走原生 MCP，录像显示桌面更新。对话框点击和指令回执分开核对。Abaqus 的任意构造轴、螺距、三维线框路径和扭转选项未在这两个接口中开放。

在空白工程启用桌面桥和本机编辑，所有坐标均为 mm。每次写入前核对会话、工程、最新模型版本和请求号。只在测试副本中执行故意失败的请求。

| 实录 | 输入与操作 | 应见结果 |
|---|---|---|
| [01](index.html#E07AJ-01) | 用 path 画 Route，先从 (0,0) 到 (50,0)，再以 (50,30) 为圆心画 R30 圆弧，从 −90° 到 0° | 两段相切，两个开放端点 |
| [02](index.html#E07AJ-02) | 用 profile 画 Twins，圆心 (14,−8) 和 (14,8)，半径均为 3 | 两个独立闭环，保留该草图 ID |
| [03](index.html#E07AJ-03) | 临时关闭写权限，检查两个接口。恢复后试零角、361°、开放截面、重复或不存在的路径 ID、无关字段 | 全部拒绝，工程版本、对象、网格文件和修改状态不变 |
| [04](index.html#E07AJ-04) | 用 turn 和 Twins 编号调用 cae_part_revolve，绕 Y 轴转 180° | Rings 有两个半环，等体积，两个组名不同 |
| [05](index.html#E07AJ-05) | 用 sweep 加 Twins 与 Route 编号调用 cae_part_sweep | Rails 两根弯杆分别经过内外弯。工程仍只有两张草图。两个创建请求重放均未重复创建，旧版本写入被拒绝 |
| [06](index.html#E07AJ-06) | 用 cross_axis 把第一个圆心改至 (2,−8)，保持 R3 | 轮廓跨轴，失败指向旋转特征，工程回到原状 |
| [07](index.html#E07AJ-07) | 对 Twins 用 resize 预演，第二个圆改 R4 | 两个部件、两项特征、四个体域，原工程未变 |
| [08](index.html#E07AJ-08) | 正式提交同一更改 | 各组名保持不变，分别读回新实体 |
| [09](index.html#E07AJ-09) | 从树切回 Rings | 两个半环半径分别为 3 和 4，视口对应旋转部件网格 |
| [10](index.html#E07AJ-10) | 对 Route 先用 gap 将直线终点缩至 (48,0)，再用 lengthen 将起点改至 (−15,0)，终点为 (50,0) | 断开时撤销，连续路径只重建 Rails，Rings 记录未变 |
| [11](index.html#E07AJ-11) | 保存重开，刷新会话 | 原编号可读，核对两条特征链的引用、各体域和体积 |
| [12](index.html#E07AJ-12) | 用 lower 将 Twins 的第一个圆改为 R2 | 两个部件各自保留 R4 的第二体域，第一体域按 R2 重建 |

## 独立验算

设圆截面半径为 r，直线段长为 L，结果单位为 mm³。用截面积乘以截面中心走过的距离，与每个实体的 BREP 体积及按组名读回的 cell_volumes 逐项核对。

| 位置 | Rings | Rails |
|---|---|---|
| 下圆 (14,−8) | πr² × 14π | πr² × (L + 11π) |
| 上圆 (14,8) | πr² × 14π | πr² × (L + 19π) |

路径起点切向为全局正 X。局部截面 X 指向全局正 Z，局部 Y 指向全局负 Y。因此两根弯杆中心分别沿半径 22 和 38 的四分之一圆弧移动。第 10 步以后 L 为 65，此前为 50。旋转中心线始终是半径 14 的半圆。

## 复测边界

```bash
ctest --test-dir build -R '^gmp_native_session$' --output-on-failure
GMP_SCREENSHOT_DIR="$(mktemp -d)" GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_profile_forms_contract ./build/gmp_ise
```

本例不涵盖任意截面拓扑变化、跨体合并与分裂、共用截面在桌面直接编辑时的对话框流程、装配引用及求解。Windows 和 Abaqus 实机请按 E01 第 155 项另行记录。

## 弯道网格检查

初次复测发现弯杆的几何体积正确，但按整件尺寸划分的粗网格在弯道产生重叠边界面，回退后没有体单元。修复后创建旋转和扫掠实体时，曲率采样最低采用每周 16 份，保留用户更高的设定，结束后恢复原设置。逐体检查存在三维单元后才提交。

录制完成后单独检查本次巡览生成的 MSH 4 文件。在每份文件的 `$Elements` 段按块读取维数、实体标签、单元类型和数量，两个不同的三维标签下均须有正数个 TET4 单元。各块数量之和应等于文件声明的单元总数。实测数量见 [on-disk MSH 回执](checks.txt)。不同平台网格数量可以不同。

Windows 在同一测试目录使用同版两个 EXE，设置 `GMP_TOUR_STEP_FILTER=native_profile_forms_contract`，将 `GMP_SCREENSHOT_DIR` 指向独立的空目录，启用 `GMP_TOUR_REAL_CLICKS=1` 后启动桌面程序。检查该目录中的截图、项目与 features 文件。另开正常会话时先清除以上环境变量。

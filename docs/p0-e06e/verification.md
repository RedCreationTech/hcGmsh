# E06E　多视口时间历程动画

[分段实录](index.html) · [三视口帧与场值](movie.csv) · [定向测试和 MCP 记录](checks.txt) · [双端第 70 项](../E01-Windows与Abaqus双端验收.md)

## 准备

打开 [E06D 归档工程](../p0-e06d/linked.gmp.yaml)，保持 E05B、E05C 和 E07D 的相对目录。按[归档来源](../p0-e06d/verification.md)在作业管理器打开 Thermal / Run，主变量选位移。从“垂直平铺”依次加入 Mechanical / Run、Mechanical / Push，关闭结果对话框。两个 Run 每秒存一帧，共 7 帧，Push 每 0.25 秒存一帧，共 5 帧。复核时无需提交新作业。

## 验收步骤

1. 在可视化模块选择“动画 → 时间历程”。三幅图开始循环，右侧上下文栏出现播放或暂停、首帧、上一帧、下一帧、末帧、帧选择器。此时收起应用和对象选择器，为主变量及播放器保留空间。按首帧，三图停在 0。逐次按下一帧、末帧、上一帧，核对总帧号依次为 1/1/1、6/6/4、5/5/4。
2. 打开帧选择器，输入 3 并回车，再把滑块移至 2。三图随之变化。关闭选择器。
3. 打开“视口 → 联动视口管理器”，启用联动和动画，取消视口 2 以及视图操作联动，点击“应用”。再取消动画并点“取消”。已应用的设置保留。点击播放器首帧，三图应为 0/2/0。
4. 从提示区打开“动画选项 → 播放器”。初始为循环，帧率设定为每秒 50 帧。调至 4，选择播放一次，应用并确定。点击播放。经过 6 次推进后自动暂停在 6/2/4。整个过程中视口 2 保持第 2 帧。
5. 恢复视口 2 的联动。进入“动画选项 → 时间历程”，勾选按时间，取消时间增量的自动计算，输入 0 并应用。确认有错误提示，原画面保持 6/6/4。
6. 改用 0.25 秒增量，指定最小和最大时间为 0.25 和 1 秒。确定后起点显示 0/0/1。帧选择器改用时间，输入 0.75，三图显示 1/1/3。再点下一帧，三图对应 1 秒，帧号为 1/1/4。
7. 从末帧切换到反向循环，再切换到往复，分别播放和暂停。按从 0 开始的共同时间轴序号记录。反向经过 2、1、0、3、2。往复经过 2、1、0、1、2、3、2。
8. 在联动视口管理器只取消动画，保留帧选择和帧导航。点击动画首帧，结果为 0/1/4。点击“完成”，原有帧导航和选择器恢复。点击普通末帧后应为 6/6/4。
9. 切换到“交换”并执行 MCP 只读自测。活动模型仍只有 Thermal / Run。检查对象、版本和授权状态。

## 独立核对

在解压目录或仓库根目录运行以下命令，需要 Python 3 和 NetCDF 工具 ncdump。

```sh
python3 -B tests/verify_animation.py
```

[脚本](../../tests/verify_animation.py)对照归档 Exodus 核验 13 个检查点共 39 条记录，包括作业编号、播放位置、各视口总帧号、实际时间、两个 Run 的 X 向和 Push 的 Z 向位移最大值。另在界面巡览中逐次核对单次播放的 6 个计时器事件及反向、往复序列。目标帧率受渲染耗时限制。

## 手册依据与边界

参照 [时间历程入口](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anmtimehistoryproduce.htm)、[多视口动画](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anmsynch.htm)、[播放器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anmplaystopstep.htm)、[速度和重复方式](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anmoncerepeatrate.htm)、[时间同步](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anmtimehist.htm)、[帧选择器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anmframeselector.htm)和[默认参数](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKERRefMap/simaker-c-animationoptionspyc.htm)。

本轮针对带有多帧 Exodus 的视口。按帧时较短的序列停在末帧。按时间时，各文件需使用同一时间单位。自动时间范围覆盖所有参与结果，增量取最小正采样间隔，按最近已存帧显示，等距时取较早帧。跨出单个文件时取其首末帧。切换活动视口、替换场文件或改变视口数量时结束当前播放。上述边界行为留待 Abaqus 实机逐项对照。原生 ODB、比例因子和谐波动画、活动步帧筛选、时变 XY 曲线联动及双端性能测试仍待完成。

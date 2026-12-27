# E06D　跨模型场结果联动

[分段实录](index.html) · [三视口记录](linked.csv) · [定向与 MCP 自测](checks.txt) · [双端第 69 项](../E01-Windows与Abaqus双端验收.md)

## 打开算例

完整解压验收包，打开 [linked.gmp.yaml](linked.gmp.yaml)，保留相邻的 p0-e05b、p0-e05c、p0-e07d 目录。工程引用节点 138 已完成的三份结果，复验不需要连接服务器或提交作业。

| 视口 | 模型 / 作业 | 作业编号 | 归档结果 | 时间 |
|---|---|---|---|---|
| 1 | Thermal / Run | job_20261227_091143_ng3w2k | [热膨胀](../p0-e05b/verification.md) | 0～6 s，7 帧 |
| 2 | Mechanical / Run | job_20261227_091642_wn6urh | [集中力与力偶](../p0-e05c/verification.md) | 0～6 s，7 帧 |
| 3 | Mechanical / Push | job_20261227_102200_nplhgo | [双实例支座](../p0-e07d/verification.md) | 0～1 s，5 帧 |

两个 Run 保留用户输入的英文名称。步名和时间范围由工程根据加载区间提供。前两份结果每 2 秒为一步，共享边界帧。第三份结果只有一步。

## 操作与判据

1. 进入作业管理器，打开 Thermal / Run 的结果。主变量选位移，在“垂直平铺”中依次选择 Mechanical / Run 和 Mechanical / Push，关闭对话框。逐次点击视口 3、2、1 的标题。检查图形、模型名、作业名及标题提示中的作业编号。
2. 在“视口 → 联动视口管理器”启用联动，取消“视图操作与旋转中心”，保留“场输出”“帧导航”和“帧选择”。主变量切到 T。两个 Run 末帧温度分别为 313.15 K 和 293.15 K。两个温度场均应显示单一颜色和一个刻度。归档中温度浮动约 2.84×10⁻¹³ K，自动色阶将不超过最大绝对值乘以 8 倍双精度机器精度的极差显示为单色，保留源数据和实际极值。Push 没有 T，应保留位移，约 2.12×10⁻⁷ m 的位移差仍应分色。
3. 切回位移。依次按上一帧、首帧和末帧，三个视口的总帧号分别应为 5/5/3、0/0/0、6/6/4。帧导航以每幅图自己的当前位置和帧数为准。
4. 打开“结果 → 步 / 帧”，选 Hold 的第 1 帧。视口 2 对应第 2 步 Couple 的第 1 帧，视口 3 缺少这一步，保持末帧。总帧号为 3/3/4。选 Load 的第 1 帧后，总帧号均为 1，时间依次是 1、1、0.25 秒。此处按步序和步内帧号联动。
5. 在联动管理器中取消“帧选择”，保留“帧导航”。再选 Hold 第 1 帧，只有视口 1 变化。按下一帧，总帧号从 3/1/1 变为 4/2/2。
6. 关闭联动，单独将视口 2 切换到温度。回到视口 1，另存工程并重开，再激活视口 3。核对原来的三份作业、位移/温度/位移及 4/2/2 帧号。检查三个视口的色标仍可见，标题与变量一致，右侧刻度向内显示。
7. 切换模型前后调用 cae_session_get 和 cae_model_read，按 Jobs 读取作业。核对上表中的名称与编号。旧会话跨模型读取应返回 SESSION_MISMATCH。最后在“交换”中执行 MCP 只读自测，核对独立进程的握手、工具、版本和对象。

## 数据复核

在仓库根目录或解压目录执行以下命令。需要 Python 3 和 NetCDF 工具 ncdump。

```sh
python3 -B tests/verify_linked_fields.py
```

[校验脚本](../../tests/verify_linked_fields.py)直接读取三份 Exodus 的时间和节点数组。对照 15 个操作状态下的 45 组视口记录，两个 Run 比较 X 向位移或温度，Push 比较 Z 向位移。视口记录取自 VTK 显示数据，完整网格节点数由 Exodus 读取器核对。此算例检查最大值和最小值，未逐节点比对所有场分量。

参照 [Abaqus 2026 联动视口](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-cnvlinkoptions.htm) 的 Field output 和 Frames 选项及 [Step/Frame 选择](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-m-ResStepframe-sb.htm)。缺步或缺帧时保持当前图是本次处理规则，仍需双端实测。原生 ODB、动画同步、结果文件失效后重绑及 Windows 与 Abaqus 实机对照尚未验收。

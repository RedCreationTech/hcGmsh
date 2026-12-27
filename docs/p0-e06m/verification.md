# E06M　复数场与谐波动画

[分章实录](index.html) · [工程](harmonic.gmp.yaml) · [合成场](harmonic.e) · [实测表](harmonic.csv) · [定向测试与 MCP 回执](checks.txt)

## 逐项复测

1. 将工程及场文件放在同一目录。打开工程，作业管理器选择 Response → 结果。样例是 8 个六面体单元、36 个节点的合成梁，帧 0 和帧 1 的幅值相差一倍。界面中的 t = 10 和 t = 20 是样例的帧标签，动画角度单独显示。作业 ID 为 `example_harmonic`，无需登录或提交计算。
2. 选星号标记的节点场 S，选择总帧 1，打开变形，比例为 1，关闭结果面板。观察实部。依照[复数结果选项](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescomplexform.htm)，进入结果 → 选项 → 复数形式，选幅值并确定。右端 S 从 3 变为 5。
3. 依照[谐波动画流程](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anmharmonicproduce.htm)，选动画 → 谐波。点首帧暂停，逐帧前进，观察相位角从 0° 到 180°，总帧始终为 1。90° 时开启探针，在梁中段拾取节点，读数为该点原始横坐标的 −0.5 倍。暂停时读数显示在相位旁，前进一帧即清除。本次节点 31 的原始 X 为 7，S 为 −3.5。点完成，静态云图回到幅值。
4. 切换到单元场 P。在选项 → 动画 → 比例因子 / 谐波，按[周期和帧数设置](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anmscaleframe.htm)选择全周期，设为 5 帧并确定。重新启动谐波，检查 −180° 和 180° 重合。完成后最右单元 P 回到 13。
5. 进入交换，保持写入关闭，运行 MCP 只读自测。用 `cae_model_read` 比对前后的 Jobs 对象和模型版本。该接口核对作业，显示值来自 GUI 侧 VTK 数据。
6. Abaqus 端选择具备实虚部的稳态 ODB。按同样次序设置当前帧、主变量与变形变量，分别记录半周期、全周期和退出动画的图例、角度及探针读数。使用实际输入计算预期值，按[双端记录表第 78 项](../E01-Windows与Abaqus双端验收.md)签收。

## 数值核对

按[谐波动画原理](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-anmunderstandharmonic.htm)，角度 θ 下的显示值为实部乘 cos θ 减去虚部乘 sin θ。下表采用最右端节点和最右单元。节点量沿原始 X 坐标从 0 到 8 线性增加，单元量按单元序号除以 8 缩放，实数温度始终为 293。

| 状态 | S | Y 位移 | Z 位移 | P |
|---|---:|---:|---:|---:|
| 静态幅值 | 5 | 0.6 | 0.8 | 13 |
| −180° 和 180° | −3 | −0.6 | 0 | −5 |
| −90° | 4 | 0 | 0.8 | −12 |
| 0° | 3 | 0.6 | 0 | 5 |
| 90° | −4 | 0 | −0.8 | 12 |

执行 `python3 tests/verify_harmonic.py`，核对 16 个状态的 576 行读数，包括实际变形后坐标与原坐标之差、单元场极值与求解帧。录制由 Qt 定向巡览驱动，含菜单动作触发、控件赋值、按钮点击和 VTK 投影坐标拾取。

## 适用范围

当前接收 Exodus 同一位置、同名且分量与元组数一致的 `.real` 和 `.imag` 数组，支持标量和三分量向量。存在同名基础场或缺少配对时保留原数组。相位角用于标量，三分量向量在该模式保持实部，避免将角度用作位移。动画显示帧与静态历史曲线分开。尚需验证张量不变量、路径曲线、联动多视口与符号图、原生 ODB、结果选项持久化和 Windows 双端差异。样例不提供稳态求解精度证据。

# E07K　平滑阶跃幅值

[分段实录](index.html) · [四步 INP](../../tests/fixtures/cae/e07-smooth.inp) · [定向与 MCP 回执](checks.txt) · [剩余清单](../CAE现有交互补齐清单.md)

按 Abaqus/CAE 的[平滑阶跃编辑流程与公式](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-ampsmooth.htm)及 [*AMPLITUDE 数据格式](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-amplitude.htm)核对。

## 跟片操作

1. 从文件菜单导入上面的模型，弹性模量选 MPa。报告应有两条分析步时间曲线和一条总时间曲线。
2. 在载荷模块打开幅值管理器。编辑 Drift，确认总时间为 0～4 秒。编辑 Rise，将第二行时间填 0，确认提示时间必须严格递增。取消后重开，原值应为 4。
3. 将 Rise 的末点时间改为 2 秒并确定。创建 Check，选平滑阶跃并继续，保留前两行，追加 (2, −1)。时间列可编辑，固定间隔和平滑系数应隐藏。Check 不指派给载荷。
4. 在分析步管理器逐步预览 Hold，然后切换到连续输入。Hold 中 CF1 固定，CF3 的时间起点偏移 1 秒。连续输入中 Release 从总时间 2 秒起算。保存重开，核对 Rise 的末点、载荷和时间窗。打开交换面板运行 MCP 只读自测。

## 每节点载荷核算

下表为 JOINT 中每个节点的输入值，单位 N。设区间内的相对时间比例为 u，插值权重为 u³(10−15u+6u²)。例如修改前 Rise 在 1 秒时只走过四分之一，故 120 × 0.103515625 = 12.421875。修改后到达曲线中点。

| 操作与时刻 | CF1 | CF3 |
|---|---:|---:|
| 修改前 Push 步末 | 12.421875 | −4.140625 |
| 修改后 Push 的 0.5 秒 | 12.421875 | −0.64208984375 |
| 修改后 Push 步末 | 60 | −4.140625 |
| 修改后 Hold 步末 | 60 | −20 |
| Unload 中点 | 15 | −28.99169921875 |
| Reset 步末 | 0 | 10 |

连续输入使用 ParsedFunction 表达五次曲线。传递时保留原始区间长度，分析步时间停在定义步末，总时间继续推进。逐步预览中已保持的常量可以用两个等值点表示。

本轮检查静力相对幅值的编辑和输入生成。未向计算节点提交作业，未核对求解场值。Windows 与 Abaqus 客户端的并排操作仍按 [E01](../E01-Windows与Abaqus双端验收.md) 记录。

# E07L　周期、调制和指数衰减幅值

[分段实录](index.html) · [四步 INP 算例](../../tests/fixtures/cae/e07-analytic.inp) · [巡览与 MCP 回执](checks.txt) · [剩余清单](../CAE现有交互补齐清单.md)

## 操作与判断

1. 从文件菜单导入算例，弹性模量单位选 MPa。报告应列出 Wave 的两阶周期系数、Beat 的总时间和 Fade 的分析步时间。载荷模块应有两个集中力对象。
2. 工具 → 幅值 → 管理器。编辑 Wave，核对圆频率 π、起始时间 0.5、初始幅值 0.25。添加第三行，只填 A，确定时应提示补齐 B。删除该行，取消。重开仍应有两行。将第一行 B 从 0.25 改为 0.5，确定。
3. 编辑 Beat。确认总时间和两项圆频率 π/2、π，试填零圆频率，确认被拦截后恢复。将幅值从 0.5 改为 1，保留初始幅值 0.25。编辑 Fade，起始时间保持 0.25，试填零衰减时间，改为 1 后保存。
4. 工具 → 幅值 → 创建。先填 1Check 并单击继续，确认名称仍可修改。改为 Check，选周期，继续。时间跨度选总时间，圆频率填 2，起始时间和初始幅值均为 0。依次输入 (1, 0)、(−0.25, 0.5)。两列分别对应余弦系数和正弦系数。
5. 在载荷管理器编辑 Push 的 CF1，临时将 Wave 改为 Check。总时间 0 秒时的每节点参考力应为 120 × (1 − 0.25) = 90 N。再换回 Wave，Hold 仍传递，Unload 仍单独修改。
6. 在分析步管理器预览 Hold，CF1 应保持 90 N，CF3 的时间原点应加上前一步的 1 秒。切到连续求解输入，确认 Fade 在总时间 2.25 秒开始生效。保存、重开并核对 Wave 的系数。通过交换面板执行 MCP 只读自测。

## 每个 JOINT 节点的载荷输入

下表为编辑后恢复 Wave 时的预期值。时刻采用总时间，力的单位为 N。Wave 在起始时间之前只取常数项，在起始瞬间加上余弦项。Beat 在跨步时持续使用总时间。Fade 在 Unload 开始后先保持零，到本步 0.25 秒跳至 60 N，再逐渐衰减。

| 时刻（秒） | 所在步 | CF1 | CF3 |
|---:|---|---:|---:|
| 0.25 | Push | 30 | −10 |
| 0.50 | Push | 90 | −10 |
| 1.00 | Push 末 | 90 | −38.284271 |
| 1.50 | Hold | 90 | −10 |
| 2.00 | Hold 末 | 90 | 18.284271 |
| 2.25 | Unload | 60 | 0.823922 |
| 2.50 | Unload | 46.728047 | −10 |
| 4.00 | Reset 末 | 0 | 10 |

## 复核生成的公式

[编辑前](analytic-before.i) · [临时指派](analytic-swapped.i) · [恢复后](analytic-combined.i) · [Hold 单步预览](analytic-hold.i)

这些文件为输入片段。可在仓库或离线包根目录使用 Python 3 运行[对应检查脚本](../../tests/verify_analytic_amplitude.py)。

```bash
python3 tests/verify_analytic_amplitude.py docs/p0-e07l
```

脚本按 1/32 秒的间隔检查各个派生函数，覆盖开始前、开始瞬间、跨步和截断。调制曲线使用余弦差独立核算。函数在载荷停用之后的值仅用于检查表达式，实际生效期间由时间窗决定。检查范围为静力相对幅值输入和单步预览。未向计算节点提交作业，真实响应及 Windows 与 Abaqus 客户端并排对照仍待验收。

## 手册依据

参照 Abaqus/CAE 的[选择与创建幅值](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-amphelp.htm)、[周期](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-ampperiodic.htm)、[调制](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-ampmodulated.htm)、[指数衰减](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-ampdecay.htm)和 [*AMPLITUDE 数据行](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-amplitude.htm)。本轮接受正圆频率、正衰减时间及有限的参数值，频率以弧度/时间表示。

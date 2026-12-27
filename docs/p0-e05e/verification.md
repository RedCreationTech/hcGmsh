# E05E · 共享节点上的集中力叠加

[分段实录](index.html) · [MCP 和测试回执](checks.txt) · [INP 试件](../../tests/fixtures/cae/e05-add.inp) · [剩余清单](../CAE现有交互补齐清单.md)

## 操作和预期

依据 Abaqus 的[载荷叠加与重定义](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEPRCRefMap/simaprc-c-loading.htm)以及[集中力编辑器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorsconcforce.htm)，核对同一静力步的节点分量。双端比较时使用同一个 INP，按集合及方向对应载荷。对象名和导入报告的排列可能不同。

1. 文件 → 导入 → 模型，打开 e05-add.inp。弹性模量按 MPa 读取。Push 步中 JOINT 包含右侧实例的局部节点 10、20、30，PAIRLOAD 包含其中 10 和 20。导入后节点可能重新编号。两个共享节点各有两个重复方向，报告应列出 4 个共享自由度。大量重合时仅展开前 12 项。
2. 打开载荷管理器。编辑第一条载荷，检查 JOINT 的 CF1 为 100 + 20 = 120 N，CF3 为 −30 N，取消返回。第二条 PAIRLOAD 仍可单独编辑，CF1 为 10 N，CF3 为 30 N。
3. 把 PAIRLOAD 的 CF1 改为 −120 N，确定。保存重开，复核下表。打开文件交换面板运行独立 MCP 只读自测。

| 核对位置 | 导入时每节点合力 (N) | 修改后每节点合力 (N) |
|---|---|---|
| 两个集共有的 10 和 20 | (130, 0, 0) | (0, 0, 0) |
| 只属于 JOINT 的 30 | (120, 0, −30) | (120, 0, −30) |
| 全部节点合计 | (380, 0, −30) | (120, 0, −30) |

## 判据与限制

同一个集内按方向求和。若整个向量抵消，报告提示并省略零载荷。不同集合保留独立定义。本端对该试件生成 10 个非零点源，逐坐标、逐方向求和检查导入、修改和重开三个时点。该试件只验输入和编辑，没有提交求解，也不作为收敛或反力证据。

定向执行 `ctest --test-dir build -R '^gmp_native_input$' --output-on-failure`，并按仓库命令设置 `GMP_TOUR_STEP_FILTER=cae_ui_e07_model_import`。录制截取该巡览从选择试件到只读自测的连续操作。脚本使用 Qt 点击、控件设值和输入文本回读。

当前限定为 AMPLITUDE=STEP、全局坐标、恒定平移分量。跨步对同一节点同一方向重定义、有相同自由度的位移约束、集合缺失或合力溢出时拒绝导入。多步修改及移除规则、局部方向和随动载荷仍待实现。

# E05D · 在节点集上施加集中力

[分段实录](index.html) · [定向检查与 MCP 回执](checks.txt) · [INP 试件](../../tests/fixtures/cae/e05-node-set.inp) · [剩余清单](../CAE现有交互补齐清单.md)

## 操作与核对

按 Abaqus 的[在框架上施加载荷](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEGSARefMap/simagsa-t-applyingaloadtotheframe.htm)和[集中力编辑器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorsconcforce.htm)核对选择区域、继续、编辑分量和返回管理器的顺序。本片截取模型导入定向巡览中从选取 e05-node-set.inp 到 MCP 自测结束的连续操作。

1. 文件 → 导入 → 模型，选择试件，弹性模量按 MPa 读取。进入载荷模块，检查 Push 步管理器只增加一条 Force-1。JOINT 有三个节点，每个节点的 CF1 为 120 N，CF3 为 −30 N。CF1 与 CF3 是同一集合的两个分量。
2. 编辑 Force-1，检查节点集名称、成员数和高亮，把 CF3 改为 −40。确认后新建 PairForce，选 Push、力学、集中力，继续 → 集合。未选集合直接继续，窗口应保留在选择区域。
3. 选 PAIRLOAD，核对两个节点，继续、上一步、继续，选择应保留。CF2 填 10，其他分量留空或填零，确定。管理器应有两行。
4. 保存并重开。编辑 PairForce，把 CF2 改成 90 后取消，复核输入不变。打开文件交换面板，运行 MCP 只读自测，检查当前会话、对象、版本与写入开关。

| 集合 | 节点数 | 每个节点的力 N | 合力 N | 非零点源数 |
|---|---|---|---|---|
| JOINT | 3 | (120, 0, −40) | (360, 0, −120) | 6 |
| PAIRLOAD | 2 | (0, 10, 0) | (0, 20, 0) | 2 |

## 验收边界

同一步、同一多节点集的恒定集中力按分量合并。各节点需能确定唯一的实体区域。编辑器使用网格中的零维物理组。输入生成核对网格摘要、组名、成员数量、节点编号格式、坐标和实体组，任一成员无效时拒绝整条载荷。单节点 INP 沿用节点编号编辑。共享节点同向载荷、局部方向、随动载荷、交互创建临时集合和旋转自由度仍需单独核验。

试件验证交互和输入展开，未配置完整求解约束，不用于平衡或收敛验收。已实算的单节点力和力偶见 [E05C](../p0-e05c/verification.md)。复测用例为 `ctest --test-dir build -R '^gmp_native_input$' --output-on-failure` 和 `GMP_TOUR_STEP_FILTER=cae_ui_e07_model_import` 定向巡览。

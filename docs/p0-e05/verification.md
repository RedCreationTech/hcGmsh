# E05 · 连续分析、集中力、等效力偶与接触冲突

[操作实录](index.html) · [定向检查与 MCP](checks.txt) · [工程清单](../CAE现有交互补齐清单.md)

1. 从 Loading 复制 Holding，两个周期均为 2。保持默认时多个活动步应阻断。在分析步管理器启用连续求解，核对单个 Transient 结束时间 4、步数上限求和，幅值按总时间计算。改动第二步体力后重试，必须拒绝合并。[跨步修改与传播](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-intstepmodify.htm)需区分总时间与步时间。
2. 载荷 → 创建 → 力学 → [集中力](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorsconcforce.htm)。选择 concrete，编号 9000 应拒绝，改为 5，disp_z 取 −12。检查 [ConstantPointSource](https://mooseframework.inl.gov/source/dirackernels/ConstantPointSource.html) 在 DiracKernels 下，保留实体范围，坐标来自节点。重新划分网格后须重新核对位置。
3. 选择力矩，绕 Z 轴取 20。节点 5 和 6 的连线平行于 Z，必须拒绝。改成节点 5 和 1，X 向间距为 1。保存重开后核对 Y 向 +20、−20 两个点力，合力为零，绕 Z 合矩为 20。
4. 有限滑移选 Main 和 Secondary，核对间隙和主从交换。绑定 Bond 后再选 Side 作从域，名称不同但共用两个节点，应提示 Bond 并阻止重复绑定。抑制原件后继续复测内嵌和 MCP。

连续求解只合并过程、步进设置和有效定义相同的时段，未强制在内部边界输出。实体力偶和单分量恒力只验输入投影，未验证旋转自由度、随动载荷、非线性跨步响应。通用接触、小滑移、绑定和内嵌仍保留求解阻断。生产算例需补场值、时程和反力平衡，不能依据预览签收。

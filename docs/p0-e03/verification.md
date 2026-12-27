# E03 · 三层装配与非主平面镜像

[逐步实录](index.html) · [定向检查与 MCP](checks.txt) · [工程清单](../CAE现有交互补齐清单.md)

1. 在装配中选择实例，镜像平面选“点和法向”。输入零法向应拒绝并保留原件。改用 x+y=-100，核对镜像体质心为 (-100,-123,34)，撤销后只剩原件。继续验证 YZ 反射以及线、壳、实体混合装配的偏移和重开。
2. 在 Top → Upper → 源模型三级装配的六个末级对象中选一个体建立 NestedFirst。将源部件长度从 48 改为 64，切回顶层重新生成，保存并重开。按集合查物理组应恰含一个体，不能扩展到整个实例。检查循环引用被拒绝。
3. 对照 Abaqus [基准几何](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-prtconcdatum.htm)和[部件变换](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prthelptransformpart.htm)。点和法向是本端的平面输入方式。需在同版 Abaqus 上另验入口、方向箭头、材料轴和跨实例载荷。

嵌套局部集用例采用同维度、无附加切分的末级对象。混维装配整体通过不能代替混维局部集、带切分的拓扑重绑或生产提交验证。

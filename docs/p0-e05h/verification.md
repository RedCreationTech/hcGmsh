# E05H　集中力的分析步幅值与总时间幅值

[逐段实录](index.html) · [四步双实体试件](../../tests/fixtures/cae/e05-amplitude.inp) · [定向测试与 MCP 回执](checks.txt) · [剩余工作](../CAE现有交互补齐清单.md)

参照 Abaqus/CAE 的[集中力编辑器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorsconcforce.htm)、[*CLOAD 选项](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-cload.htm)和[幅值的时间基准](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEPRCRefMap/simaprc-c-amplitude.htm)。每个节点的实际力等于参考分量乘以相对幅值。MOOSE 的 [FunctionDiracSource](https://mooseframework.inl.gov/source/dirackernels/FunctionDiracSource.html) 使用已缩放的力曲线。

1. 文件 → 导入 → 模型，选 e05-amplitude.inp。源弹性模量选 MPa。核对报告中 Rise 和 Release 按分析步计时，Drift 按总时间计时。确认导入。
2. 载荷 → 载荷管理器。JOINT 有三个节点。两个方向分别使用不同幅值，显示为两行。Push 创建，Hold 传递，Unload 只修改 CF1。Reset 停用 CF1，改 CF3 为恒定 10 N。
3. 编辑第二行 Push，把 Drift 试换成 Rise 后取消。重新检查应仍为 Drift。第一行 Push 的 CF1 从 120 改为 160 N，保留 Rise。第一行 Unload 的 CF1 从 60 改为 80 N，选择 Release。
4. 分析步管理器 → 逐步输入预览 → Hold。Rise 在定义步结束时只走到一半，保持值为 80 N。Drift 沿总时间继续，在本步从 −10 变为 −20 N。
5. 切到连续求解输入，核对下表。三个节点共九个函数点源和三个恒定点源。四组时间窗分别为 0～2、2～3、0～3 和 3～4 秒，每组对应三个节点。检查 2.5 秒卸载段中点。
6. 保存重开，核对点源、函数和启停时间。交换 → MCP 只读自测。另一个会话可按[跨会话手册](../MCP跨AI会话使用手册.md)的用例 K 复算。

| 每个节点（N） | 0 s | 1 s | 2 s | 2.5 s | 3 s 卸载步末 | 4 s |
|---|---:|---:|---:|---:|---:|---:|
| CF1 导入后 | 0 | 60 | 60 | 15 | 0 | 0 |
| CF1 编辑后 | 0 | 80 | 80 | 20 | 0 | 0 |
| CF3 | 0 | −10 | −20 | −25 | −30 | 10 |

Reset 采用步初突加，CF3 在进入该步时切换为 10 N。表中 3 秒记前一步结束值。集合合力是每个节点分量的三倍。

## 验收范围

本卷验证相对表格幅值、全局平移分量、相同静力过程的输入与管理器操作。定向 CTest 还检查同一幅值乘多个分量、OP=NEW、重复生成输入、缺失幅值及缩放溢出。未提交远端作业，表中数据为载荷指令，实算反力和场值仍待核验。未给幅值的默认线性加载、同一方向同一步重复指定不同幅值、随动载荷、力矩幅值及局部坐标需另验。

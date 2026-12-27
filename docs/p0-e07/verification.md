# E07 · 装配 INP、原件导出与独立队列

[逐步实录](index.html) · [检查与 MCP](checks.txt) · [工程清单](../CAE现有交互补齐清单.md) · [装配样件](../../tests/fixtures/cae/e07-instances.inp)

1. 文件 → 导入部件，选 Abaqus INP，读取样件。按 [Abaqus 输入文件导入](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-impinputfiles.htm) 和 [INSTANCE 定位](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-instance.htm)核对同一部件的两处放置。右实例沿 X 平移 2，再绕全局 Z 旋转 90°。预览显示 8 节点、2 个 C3D4、7 个集合及忽略的分析定义。确认仅导入网格和集合后写入，保存重开。
2. 文件 → 导出部件 → 独立网格。按展开后的编号，节点 6 为 (0,3,0)，LEFT.TIP 和 RIGHT.TIP 各含节点 2 和 6，JOINT 为 5、6、7。勾选“导出导入时的 INP 原件”后改用新文件名。原件须逐字节相同，保留材料和分析关键字。此方式保留导入时的快照，不回写编辑。超过 16 MiB 的源文件不嵌入工程。
3. 作业 → 创建 → 队列。检查同地址切换、两个独立本机 HTTP 服务和默认求解器。先探测 Slow 再切 Fast，迟到响应不能覆盖 Fast。用 `GMP_PART_RECORD=1 python3 tests/e07_queues.py /tmp/e07-queue` 复测，需安装 R11 参考求解器依赖。两个探测服务只响应健康检查，后续计算在本机执行。核对延迟取消、错误程序启动失败、修正后计算及末帧位移 0.0002。复查 MCP 写权限、版本、幂等、撤权和重连。
4. 客户复验需提供脱敏多实例 INP、授权队列及资源限额。用同一副本比对实例数、变换、集合成员、材料与载荷。分两条测试队列提交小算例，各自保存服务地址、作业号、资源、终态、结果摘要。断开后应按原编号恢复，不重复提交。

仅覆盖已支持的实体网格类型、线性变换和数字集合。尚未将通用输入卡片转换为可编辑分析树。未在客户文件和授权云端执行。模拟健康检查不能证明远端资源调度和计算正确。

# E04 · 同边多点、圆弧播种与四分区扫掠

[逐步实录](index.html) · [检查与 MCP](checks.txt) · [工程清单](../CAE现有交互补齐清单.md)

1. 按 [Seed Edges → By number](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnedgebynobtn.htm) 选择一条 30 mm 边，设 6 段。定位点先填 37%，追加相同位置应拒绝。改填 70%，确认再打开。回读 MSH 应在距起点 11.1 和 21 mm 处有节点。定位点是本端扩展，按参数正向的弧长百分比递增输入。
2. 载入半径 20 mm 的四分之一圆盘，点选圆弧，8 段，定位 30% 和 70%，最大相邻增长比 2。生成后核对半径 20、极角 27° 和 63°。曲线用 8192 段弦长近似反求参数，再在 CAD 曲线上取点。多点采用分区均匀间距，分层拉伸不开放此模式。另验[偏置方向](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnedgebiasedbtn.htm)及二次单元。
3. 变截面弯管选取源面和目标面，反向冲突应拒绝，校正后检查四个接合面共用节点与正雅可比。复测装配种子、保存重开和 MCP。
4. 另在仓库运行 `python3 tests/e04_million.py ./build/gmp_ise`。工作进程逐单元检查最小雅可比，测试回读 1,002,001 节点和 1,000,000 个 QUAD4 的连接。本机生成加回读 10.82 秒，子进程峰值 RSS 367,931,392 字节。此压力测试未包含 GUI 渲染和录像。

仍需同版 Abaqus 样件核对指标阈值、任意多源分叉和高曲率曲线的误差。计时与内存仅代表该机器的一次运行。

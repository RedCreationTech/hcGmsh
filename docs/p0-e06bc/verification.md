# E06BC · MPI 分布式作业中断和恢复分析

[分章实录](index.html) · [测试记录](checks.txt) · [三次运行的实参、文件摘要和步号](runs.json) · [双端第 204 项](../E01-Windows与Abaqus双端验收.md)

## 先看实际结果

同一根 1 m 杆件升温 20 K，热膨胀系数 10⁻⁵/K。完整作业计算 8 个增量。另一作业在第 5 步刚开始时收到人为注入的进程故障，最新检查点停在第 4 步 1 s，确认恢复后从第 5 步 1.25 s 继续，在第 8 步 2 s 完成。末端位移为 0.0002 m。9 个时刻与解析解 0.0001 × t 的最大绝对偏差为 1.91×10⁻¹⁶ m 以内。

| 证据 | 如何核对 |
|---|---|
| [完整 CSV](normal.csv) · [半程 CSV](half.csv) · [恢复 CSV](resumed.csv) | 前 5 行时刻到 1 s。恢复后 9 个时刻连续，完整和恢复两份 CSV 逐字节相同。第 0 行后处理器尚未执行，温度列的 0 不能解释为物理初温。 |
| [完整 Exodus](normal.e) · [恢复 Exodus](resumed.e) | 9 帧、46 个变量。网格、维度、掩码、时刻及有效场数据核对通过。忽略两份文件的运行说明和 QA 记录，场值比较相对与绝对容差均为 0。 |
| [输入](model.i) · [网格](bar.msh) · [参数](runs.json) | 原始输入是 Steady。三次均通过相同命令行参数改为 Transient，dt=0.25，终点 2，T=293.15+10t，采用分布式网格和 MUMPS，输出检查点。复算时要同时应用参数。 |

## 在界面复测

| 章节 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E06BC-01) | 作业 → 创建 → 提交，打开并行化。勾选使用多个处理器并设置 2。 | 默认单进程且数量不可编辑。勾选后可指定进程数。 |
| [04～05](index.html#E06BC-04) | 先完整分析，再在隔离目录提交带测试标记的作业。 | 两次均显示 2 个进程与 distributed。第二次在第 5 步开头中断，作业 Failed。 |
| [06～09](index.html#E06BC-06) | 仅在中断快照的测试副本中分别清空数据、移走一号状态目录、将状态头的进程数改成 1、移走第二片网格。逐次还原。 | 恢复禁用，指明 0004 的问题，不回退第三步。 |
| [10～11](index.html#E06BC-10) | 作业 → 编辑 → 提交 → 作业类型 → 恢复分析。取消再选，确定后回管理器。 | 原提交为两个进程，0004 含 9 个文件、2 片网格。并行化页锁定。取消保留原设置，确定后禁止写入输入。 |
| [12～14](index.html#E06BC-12) | 等长改写状态数据或改写输入，分别提交并还原，随后取消确认。 | 三次均未启动求解器，仍可重试。 |
| [15～17](index.html#E06BC-15) | 确认提交。检查恢复日志、CSV 和 MCP。 | 日志含 Using model_out_cp/0004 for recovery，随后仅有第 5～8 步。独立 MCP 核对 29 个对象和版本。 |

## 复算命令

在源码仓库根目录，使用支持 MUMPS 的同版 MOOSE 程序与兼容的 mpiexec，保证 Python 3 和 MPI 启动器在 PATH 中，按实际路径设置 GMP_E06_NATIVE。以下启动定向测试，会创建隔离工程并调用求解器三次。

```bash
export GMP_E06_NATIVE=/path/to/hc_moose-opt
export GMP_E06_MPI_SOLVER="$PWD/tests/e06_mpi_solver.py"
export GMP_SCREENSHOT_DIR="$(mktemp -d)"
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_mpi_checkpoint ./build/gmp_ise
python3 tools/verify_cae_results.py compare "$GMP_SCREENSHOT_DIR/normal.e" "$GMP_SCREENSHOT_DIR/resumed.e" --rtol 0 --atol 0
```

仅核对随包场值时，安装 numpy、netCDF4，在含 tools 和 docs 的目录执行下列命令。

```bash
python3 tools/verify_cae_results.py compare docs/p0-e06bc/normal.e docs/p0-e06bc/resumed.e --rtol 0 --atol 0
```

## 恢复与适用范围

- [Abaqus 并行化](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-anajobeditorparallelizationbtn.htm) 中先启用多处理器，再指定数量。当前仅实现 MPI 数量，未对照域分解及混合线程等选项。
- 对照 [Abaqus 作业类型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anajobeditortype.htm)。Recover 用于提前终止的 Explicit 作业，Standard 不适用。Restart 单列验收。此处用 [MOOSE Recover](https://mooseframework.inl.gov/moose/application_usage/restart_recover.html) 实现恢复操作，参见 [Checkpoint](https://mooseframework.inl.gov/moose/source/outputs/Checkpoint.html)。
- macOS 本机作业入口通过测试用 SSH 启动器在 138 隔离目录执行 hc_moose-opt，通过 mpiexec -n 2 运行。先核对一次小网格的目录布局，再运行完整、故障和恢复三段。仅在测试时由[注入脚本](../../tests/e06_mpi_solver.py)消费 --gmp-stop-step5，收到第五步日志时向自己启动的零号求解进程发送 SIGKILL，确认退出信号后返回 75。恢复时剥离标记，不再中断。恢复前将本地文件摘要与远端原件逐一比对。生产程序不注入故障。
- 对本次 MOOSE 目录布局，按步号检查进程状态 header/data、网格元数据 header/data 和压缩网格头、分片。网格元数据的 data 可以为空。对本次 64 位小端 RD v4 文件，读取偏移 14 处的进程数并核对原提交。其他版本仍需由求解器验证。本机失败时记录内容摘要，选恢复和提交确认时复核。旧项目缺少中断时摘要时无法追溯首次选择前的等长改写。文件筛查不保证求解器内部状态可反序列化。
- 本轮没有经过 LIMS 队列。跨节点作业、其他版本布局、非线性材料历史、断电和写入中途故障、超大检查点性能、Windows 和 Abaqus 实机仍待验。旧单文件参考路径见 [E06BA](../p0-e06ba/verification.md)。

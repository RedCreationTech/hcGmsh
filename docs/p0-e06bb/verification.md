# E06BB · 热膨胀作业的检查点校验和恢复分析

[分章实录](index.html) · [测试记录](checks.txt) · [三次运行的实参、文件摘要和步号](runs.json) · [双端第 203 项](../E01-Windows与Abaqus双端验收.md)

## 先看实际结果

同一根 1 m 杆件升温 20 K，热膨胀系数 10⁻⁵/K。完整作业计算 8 个增量。另一作业在第 4 步结束后写出到 1 s 的记录，确认恢复后从第 5 步 1.25 s 继续，在第 8 步 2 s 完成。末端位移为 0.0002 m。9 个时刻与解析解 0.0001 × t 的最大绝对偏差为 2.11×10⁻¹⁶ m 以内。

| 证据 | 如何核对 |
|---|---|
| [完整 CSV](normal.csv) · [半程 CSV](half.csv) · [恢复 CSV](resumed.csv) | 前 5 行时刻到 1 s。恢复后 9 个时刻连续，完整和恢复两份 CSV 逐字节相同。第 0 行后处理器尚未执行，温度列的 0 不能解释为物理初温。 |
| [完整 Exodus](normal.e) · [恢复 Exodus](resumed.e) | 9 帧、46 个变量。网格、维度、掩码、时刻及有效场数据核对通过。忽略两份文件的运行说明和 QA 记录，场值比较相对与绝对容差均为 0。 |
| [输入](model.i) · [网格](bar.msh) · [参数](runs.json) | 原始输入是 Steady。三次均通过相同命令行参数改为 Transient，dt=0.25，终点 2，T=293.15+10t，输出检查点。复算时要同时应用参数。 |

## 在界面复测

| 章节 | 操作 | 验收判据 |
|---|---|---|
| [01～03](index.html#E06BB-01) | 作业 → 创建 → 提交，先完整分析，再编辑同一作业进行半程测试。 | 完整作业禁用恢复。半程退出后显示 Failed，状态文件和网格各保留第 3、4 步。 |
| [04～05](index.html#E06BB-04) | 仅在测试快照中分别清空最新状态数据、移走网格分片，每次检查后还原。 | 恢复不可选。缺少网格分片时显示 0004 及原因，禁止改用第三步。 |
| [06～07](index.html#E06BB-06) | 作业 → 编辑 → 提交 → 作业类型 → 恢复分析。取消再选，确定后回管理器。 | 看到原程序、进程数、0004、六个文件。取消保持原设置，确定后禁止“写入输入”。 |
| [08～10](index.html#E06BB-08) | 在副本中等长改写一个状态字节、改写输入，分别提交并还原。之后取消恢复确认。 | 均未启动求解器，作业保留恢复意图。 |
| [11～13](index.html#E06BB-11) | 提交并确认。检查独立恢复日志、步号、CSV 和 MCP 只读自测。 | 日志包含 Using model_out_cp/0004 for recovery，随后仅有第 5～8 步。独立进程核对 29 个对象和版本。 |

## 复算命令

在源码仓库根目录，使用有执行权限的同版 MOOSE 程序，按实际路径设置 GMP_E06_NATIVE。以下启动定向测试，会创建隔离工程并调用求解器三次。

```bash
export GMP_E06_NATIVE=/path/to/hc_moose-opt
export GMP_E06_SOLVER="$PWD/tests/e06_transient_solver.py"
export GMP_SCREENSHOT_DIR="$(mktemp -d)"
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_checkpoint ./build/gmp_ise
python3 tools/verify_cae_results.py compare "$GMP_SCREENSHOT_DIR/normal.e" "$GMP_SCREENSHOT_DIR/resumed.e" --rtol 0 --atol 0
```

仅核对随包场值时，安装 numpy、netCDF4，在含 tools 和 docs 的目录执行下列命令。

```bash
python3 tools/verify_cae_results.py compare docs/p0-e06bb/normal.e docs/p0-e06bb/resumed.e --rtol 0 --atol 0
```

## 恢复与适用范围

- 对照 [Abaqus 作业类型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anajobeditortype.htm)。Recover 用于提前终止的 Explicit 作业，Standard 不适用。Restart 单列验收。此处用 [MOOSE Recover](https://mooseframework.inl.gov/moose/application_usage/restart_recover.html) 实现恢复操作，参见 [Checkpoint](https://mooseframework.inl.gov/moose/source/outputs/Checkpoint.html)。
- macOS 本机作业入口通过测试用 SSH 启动器在 138 隔离目录执行 hc_moose-opt，单进程，框架版本 4bce02d91b。先用小算例确认目录结构，再独立跑完整、半程和恢复三段。半程由 [测试启动器](../../tests/e06_transient_solver.py) 传入 --test-checkpoint-half-transient。求解器成功停在中点后启动器返回 75，使界面走失败恢复流程。真实求解器写入与读取检查点。未模拟断电或操作系统崩溃。
- 对本次 MOOSE 目录布局，按步号检查进程状态 header/data、网格元数据 header/data 和压缩网格头、分片。网格元数据的 data 可以为空。本机失败时记录内容摘要，选恢复和提交确认时复核。旧项目缺少中断时摘要时无法追溯首次选择前的等长改写。文件筛查不保证求解器内部状态可反序列化。
- 本轮没有经过 LIMS 队列。多进程、其他版本布局、非线性材料历史、无预警故障、超大检查点性能、Windows 和 Abaqus 实机仍待验。旧单文件参考路径见 [E06BA](../p0-e06ba/verification.md)。

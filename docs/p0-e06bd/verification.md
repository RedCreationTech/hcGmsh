# E06BD · 检查点写入中断与时程恢复

[20 步实录](index.html) · [测试记录](checks.txt) · [运行参数、步号和摘要](runs.json) · [双端第 205 项](../E01-Windows与Abaqus双端验收.md)

## 检查点与输出文件可能不同步

双进程热膨胀作业已经输出 1.25 s 时刻的结果，但第五步检查点的零号进程状态头只写出了 4096 字节。文件存在，开头的 RD 标记和进程数也正确。桌面现在逐项核对状态头记录长度与数据文件大小。中断时确认第五步写入不完整、第四步文件检查通过后，提示从第四步恢复并重算第五步。用户在提交确认中仍可取消。

| 实录 | 操作和判据 |
|---|---|
| [01～05](index.html#E06BD-01) | 作业 → 创建 → 并行化，启用两个处理器，完整分析。再次编辑，注入第五步写入中断。监控显示失败。 |
| [06～08](index.html#E06BD-06) | 编辑 → 提交，核对 0005 写入不完整和 0004 可用。仍默认选中完整分析。只在测试副本清空第四步数据或删除末字节，检查恢复不可选。逐次还原。 |
| [09～11](index.html#E06BD-09) | 分别移走第四步的一号进程目录、改写进程数、移走一个网格分片。必须报告对应问题，禁止继续回退到第三步。 |
| [12～13](index.html#E06BD-12) | 选恢复分析，核对原程序、进程、重算步和恢复起点。取消不保存。确定后管理器禁止写入输入。 |
| [14～16](index.html#E06BD-14) | 等长改变状态、追加输入，分别提交并还原。两次均拒绝启动。提交确认中同时显示 0005 和 0004，取消后作业仍可重试。 |
| [17～20](index.html#E06BD-17) | 确认续算，日志仅执行第五至八步。核对时程、九帧场值和独立 MCP 读回。 |

## 怎样复查数据

- [输入](model.i) 和 [网格](bar.msh) 配合 [三段命令行参数](runs.json) 使用。通过命令行将原始 Steady 改成 Transient。步长 0.25 s，终点 2 s，温升 20 K。1 m 杆件理论端位移为 0.0001 × t 米。首帧温度后处理器未执行。
- [中断时 CSV](half.csv) 到 1.25 s。[求解器原始 CSV](raw.csv) 在续写边界有两条完全相同的 1.25 s 记录。仅当存在单份标准时程、边界两行字节相同且其余时间严格递增时，生成新文件并作为作业时程。保留原文件。对照 [结果 CSV](resumed.csv) 与 [完整 CSV](normal.csv)，两份逐字节相同。
- [恢复 Exodus](resumed.e) 与 [完整 Exodus](normal.e) 在 9 帧、46 个变量（含元数据）的检查中通过。比较有效场数据时相对与绝对容差都为 0，忽略文件运行说明及 QA 差异。
- 在仓库或解压包根目录安装 numpy 和 netCDF4 后，可独立核对结果。

```bash
python3 tools/verify_cae_results.py compare docs/p0-e06bd/normal.e docs/p0-e06bd/resumed.e --rtol 0 --atol 0
```

## 如何重现故障

本次 macOS 作业编辑器通过测试用 SSH 启动器在 138 单节点隔离目录运行两个 MPI 进程。故障前先独立试算以确认重复时刻，随后在界面启动完整、中断、恢复三次计算。使用 Linux 测试机、4 KiB 页、支持 MUMPS 的同版 hc_moose-opt、匹配的 MPI 启动器和 Python 3，可在具备图形环境的源码根目录运行以下定向用例。

```bash
export GMP_E06_NATIVE=/path/to/hc_moose-opt
export GMP_E06_WRITE_SOLVER="$PWD/tests/e06_mpi_solver.py"
export GMP_SCREENSHOT_DIR="$(mktemp -d)"
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_torn_checkpoint ./build/gmp_ise
```

[测试脚本](../../tests/e06_mpi_solver.py) 在空白测试目录用 4096 字节管道截获第五步零号状态头写入。在写满时只中断本次启动的零号子进程，将已经写入的原始前缀落盘，不补写其余内容。恢复时不再注入。测试标记由脚本消费。提交前核对第四、五步共 18 个文件的摘要。故障注入不进入正式求解流程。

## 适用范围

[Abaqus 作业类型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-anaconcunjobtype.htm) 中 Recover 对应提前终止的 Explicit 作业，Restart 单独验收。这里用 [MOOSE Recover](https://mooseframework.inl.gov/moose/application_usage/restart_recover.html) 指定恢复基名。参见 [Checkpoint](https://mooseframework.inl.gov/moose/source/outputs/Checkpoint.html)。提示中断原因、复核上一步和保留原始时程属于本软件的保护措施。

本批仅验证 64 位小端 RD v4 布局下有文件且可识别的状态头与数据截断。仅当作业停止时已记录截断和上一份完整候选才提供上一步。事后删除最新文件不会自动恢复到旧步。文件结构校验不保证所有状态均可由求解器加载。网格压缩流写入中断、写入前文件缺失、多个历史文件、跨节点、队列续算、非线性材料历史、Windows 和 Abaqus 实机仍待验。

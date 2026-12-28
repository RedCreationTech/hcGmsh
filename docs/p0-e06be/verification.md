# E06BE · 压缩网格写入中断与多份历史输出

[25 步实录](index.html) · [定向测试记录](checks.txt) · [求解参数、日志、检查点摘要](runs.json) · [双端验收第 206 项](../E01-Windows与Abaqus双端验收.md)

## 如何验收

| 视频 | 操作 | 预期结果 |
|---|---|---|
| [01～05](index.html#E06BE-01) | 作业 → 创建，设置两个处理器。先完整分析，再通过测试脚本在写第五步分片时中断。 | 完整分析有八个增量，中断作业显示 Failed。 |
| [06～08](index.html#E06BE-06) | 编辑作业，核对中断原因、重算步与恢复起点。仅在测试副本中清空第四步数据、删除尾字节，各自检查后还原。 | 第五步的 split-2-0.gz 压缩流截断。第四步可用时提示可恢复，第四步也损坏时禁用恢复。 |
| [09～12](index.html#E06BE-09) | 分别移走第四步状态目录、改写进程数、仅改变 split-2-1.gz 的 CRC、移走该分片。逐次还原。 | 检查点均不可用，截断、校验失败和文件缺失的诊断不同。禁止继续回退。 |
| [13～17](index.html#E06BE-13) | 提交 → 恢复分析。取消、重选、确定。测试等长改写和输入变化，复原后取消提交。 | 需明确确认从 0004 恢复。中断后改动文件不触发自动回退。取消不启动求解。 |
| [18～20](index.html#E06BE-18) | 再次提交并确认，核对恢复日志、场值和原始时程。 | 从 1.25 s 重算第五步直到第八步，九帧结果与完整计算一致。 |
| [21～24](index.html#E06BE-21) | 在作业管理器打开结果，先切换侧栏的位移和温度请求。再选择结果菜单 → 历史输出。依次选主输出的 ux_right、位移专用输出的 ux_right、温度输出的 T_mean，绘制。 | 五个可选条目按来源区分。两条位移各 9 点且重合，温度 5 点。对照下表分别核对，不能靠可见线条数量判断。 |
| [25](index.html#E06BE-25) | 独立 MCP 进程核对会话和模型对象，并在同一工程只读查询 Jobs。 | 作业标识与桌面相同，有三份历史结果引用。 |

## 三组历史输出

| 请求 | 完整计算 | 现场原件 | 作业结果 | 边界 |
|---|---|---|---|---|
| 主输出 | [完整](normal.csv) | [原件](raw.csv) | [结果](resumed.csv) | 每 0.25 s 取样，1.25 s 重复一次。另有[中断时快照](half.csv)。 |
| 右端位移 | [完整](normal-ux_only.csv) | [原件](raw-ux_only.csv) | [结果](resumed-ux_only.csv) | 同一位移量独立输出，1.25 s 重复一次。 |
| 平均温度 | [完整](normal-temperature.csv) | [原件](raw-temperature.csv) | [结果](resumed-temperature.csv) | 每两步取样，1.25 s 不在采样点内，保留原文件。 |

恢复前分别记录每个文件的长度。只对续写处相邻且字节相同的两行去重，其余时刻必须严格递增。三个结果分别与完整计算逐字节一致。初始时温度后处理器尚未执行，首行的 0 不代表物理初温。1 m 杆件升温 20 K，末端位移为 0.0002 m。

工程可移植性另用 gmp_project_store 定向验证。测试在临时目录创建三份采样间隔不同的 CSV，保存工程后移除原始目录，再重新打开并逐份核对字节与主输出引用。

在仓库或总包根目录安装 numpy、netCDF4 后，运行下面的命令比较[完整场](normal.e)和[恢复场](resumed.e)。验证包含 9 帧和 46 个变量（含元数据），忽略运行说明和 QA 差异。

```bash
python3 tools/verify_cae_results.py compare docs/p0-e06be/normal.e docs/p0-e06be/resumed.e --rtol 0 --atol 0
```

## 复现实验和适用范围

macOS 由本机作业入口通过测试用 SSH 启动器在 138 隔离目录运行 hc_moose-opt，单节点、两个 MPI 进程。使用[输入](model.i)、[网格](bar.msh)和[运行参数](runs.json)，命令行将 Steady 改为 Transient 并添加两个 CSV 请求。[故障脚本](../../tests/e06_mpi_solver.py) 在 Linux 测试目录用小管道截获第五步零号分片，写满 4096 字节后只中断自己启动的零号子进程，原样保留压缩流前缀。正式程序不注入故障。用 4 KiB 页的 Linux 图形测试机、同版求解器、MUMPS、匹配的 MPI 启动器和 Python 3，可在源码根目录执行以下定向巡览。

```bash
export GMP_E06_NATIVE=/path/to/hc_moose-opt
export GMP_E06_MESH_SOLVER="$PWD/tests/e06_mpi_solver.py"
export GMP_SCREENSHOT_DIR="$(mktemp -d)"
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_mesh_checkpoint ./build/gmp_ise
```

对照 [Abaqus 作业类型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anajobeditortype.htm)和[历史输出绘制](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-xypreadhistory.htm)。Recover 对应提前终止的 Explicit 作业。本次采用 [MOOSE Recover](https://mooseframework.inl.gov/moose/application_usage/restart_recover.html) 指定恢复步。变量位置使用本软件的输出文件名标识。

仅验证有可识别压缩前缀的单成员 gzip 分片、同一时间轴类型的多份时程及单次重算。缺少整片文件时禁止恢复。生产队列、跨节点、大网格耗时、连续多次中断、多步对齐、真实 ODB 和 Windows 双端仍待验。

# E05BE · 连续两次中断后恢复接触作业并回看日志

[逐步实录](index.html) · [瞬时切换工程](History.gmp.yaml) · [线性变化工程](Balance.gmp.yaml) · [网格](bar.msh) · [分析输入](model.i) · [运行参数和哈希](runs.json) · [求解日志摘要](solver.txt) · [自测记录](checks.txt)

## 对照范围

[Abaqus 摩擦属性变更](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEITNRefMap/simaitn-c-friction.htm)要求在目标分析步选用新接触属性。线性变化以步初的有效摩擦系数为起点，以当前接触压力下的新系数为目标。第二次切换要重新确定起点。

[Abaqus 作业类型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anajobeditortype.htm)区分 Recover (Explicit) 和 Restart。这里沿用作业编辑器的提交和并行化操作，底层读写 MOOSE 检查点。对照 Standard 时请按其 Restart 流程设置重启动数据，单独记录流程差异。不能用本次结果证明 Abaqus 数据库兼容性。

## 对照视频复测

使用工程副本，保留 .work 隐藏目录。压强按算例统一单位读取。两个接触属性均按 0、1000、2000 三个压力点线性插值。Steel 的系数为 0.1、0.18、0.3，Glide 为 0.04、0.08、0.12。

1. 第 1～5 步。打开 History 工程，确认 PairA 的主面为 Base，从面为 SecondaryA 和 SecondaryB。在 Push 使用 Steel，Reverse 改选 Glide，Restore 改回 Steel，Release 显示已传递。重做时从最后一次修改开始恢复传递，再顺序修改两格。
2. 第 6～12 步。启用连续求解和按步切换。分别编辑 Reverse、Restore，在“其他”页选线性变化。先取消检查，再确认并重开。预览同步时刻 4、8、11 和保存节点压力的时刻 4、8。第一次斜坡持续 4 秒，第二次持续 3 秒。
3. 第 13～17 步。另存重开，核对作业摘要两次变化。使用有 GmpContact 扩展的计算节点，设置 Outputs/checkpoint=true 和 Mesh/parallel_type=DISTRIBUTED。在并行化页选 2 个进程，先跑完整作业作对照。
4. 第 18～20 步。仅在隔离的测试目录使用下方中断夹具。第七个增量开始时中断零号进程，监控页显示失败。返回作业管理器，编辑 → 恢复分析，核对 0006 检查点和两个网格分片。确认后不能重写输入或改进程数。提交并确认续算，查看独立恢复日志。
5. 第 21～24 步。第一次恢复在第 11 个增量开始时再次中断。在“监控作业 → 历次日志”查看首次提交的第 7 增量中断记录。回到作业编辑器选择恢复分析，确认“第 2 次恢复”、最新检查点 0010 和两个分片。再次提交。完成后在历次日志切换首次提交和第一次恢复。当前日志应从增量 11 开始。此页是 GMP 的补充功能，当前错误和警告不混入以前的日志。
6. 第 25～38 步。恢复后打开结果，查看合并面法向压力、水平位移和两支座曲线。按实际计算时刻查值。第七个增量先试算到 7 秒，达到非线性迭代上限后自动缩步。收敛时刻包括 6.5、7.5、8 秒，曲线不应多出失败的 7 秒。
7. 第 39 步。通过 MCP 只读核对会话、两次属性修改、四步时间、两个 MPI 进程及两次恢复。示例工程在提交前保存，作业状态需在本次运行会话读取。

## 实测数据

| 时间（秒） | 左支座水平反力 | 核对内容 |
|---|---:|---|
| 4 | −454.960233 | 逐点保存 Steel 起始压力 |
| 6 | −194.757392 | 第一次中断前最后一个收敛点 |
| 6.5 | 113.280717 | 反向滑移，仍从 4 秒压力计算 |
| 7.5 | 70.136842 | 按实际时间计算第一段变化量 |
| 8 | 48.525446 | 达到 Glide，重新记录节点压力 |
| 9 | 91.210551 | 第二段完成三分之一，第二次中断前最后一个收敛点 |
| 10 | 143.998189 | 第二段完成三分之二 |
| 11 | 220.896508 | 完全恢复 Steel |
| 12 | 约为零 | 两侧卸载 |

[串行场](serial.e) · [串行反力](serial.csv) · [双进程完整场](normal.e) · [完整反力](normal.csv) · [首次中断反力](half.csv) · [再次中断反力](second.csv) · [恢复场](field.e) · [恢复反力](history.csv)

在解包根目录使用装有 NumPy 和 netCDF4 的 Python 运行 `python3 tests/verify_contact_recovery.py docs/p0-e05be`。脚本按三维坐标对齐 32 个节点，逐项对照 14 帧、10 个节点场和六列反力，检查原面组与合并面成员、整体平衡、八点摩擦极限和方向。场值与反力采用绝对容差 2×10⁻⁶，摩擦比容差 2×10⁻⁷。

本轮实测中，恢复结果与串行完整结果的节点场最大绝对差为 7.50×10⁻⁹，与双进程完整结果的最大绝对差为 5.79×10⁻⁹。两支座与加载边界的合力最大残差为 2.38×10⁻¹¹。两次恢复前分别比对对应检查点的 9 个文件，哈希一致。恢复进程分别从增量 7 和 11 继续。检查点 0010 对应第 9 秒，因第一次恢复期间发生缩步，不能把增量编号直接当作时间。

## 在 Linux 求解端复算

[扩展源码](../../solver/contact/GmpContact.C) · [构建脚本](../../solver/contact/build.sh) · [中断夹具](../../tests/e06_mpi_solver.py) · [结果检查](../../tests/verify_contact_recovery.py)

在构建 hc_moose-opt 时使用的 libMesh 环境内，从解包根目录执行。命令仅操作临时目录中的小算例。夹具通过测试标志只中断它自己启动的零号求解进程。不要将测试标志用于生产作业。

```bash
set -e
export MOOSE_DIR="$HOME/hcMooseApp/moose"
export GMP_E06_NATIVE="$HOME/hcMooseApp/hc_moose-opt"
work=$(mktemp -d)
bash solver/contact/build.sh "$work/lib"
export MOOSE_LIBRARY_PATH="$work/lib" OPENBLAS_NUM_THREADS=1
for sub in serial normal resumed; do
  mkdir "$work/$sub"
  cp docs/p0-e05be/{model.i,bar.msh} "$work/$sub/"
done
cp tests/e06_mpi_solver.py "$work/resumed/"
args=(-i model.i Outputs/checkpoint=true)
(cd "$work/serial" && "$GMP_E06_NATIVE" "${args[@]}")
args+=(Mesh/parallel_type=DISTRIBUTED)
(cd "$work/normal" && mpiexec -n 2 "$GMP_E06_NATIVE" "${args[@]}")
(
  cd "$work/resumed"
  code=0
  mpiexec -n 2 python3 e06_mpi_solver.py "${args[@]}" --gmp-stop-steps7-11 >half.log 2>&1 || code=$?
  test "$code" -ne 0
  grep -F 'SIGKILL rank 0 at step 7' half.log
  cp model_history_csv.csv ../half.csv
  code=0
  mpiexec -n 2 python3 e06_mpi_solver.py "${args[@]}" --gmp-stop-steps7-11 --recover model_out_cp/0006 >middle.log 2>&1 || code=$?
  test "$code" -ne 0
  grep -F 'SIGKILL rank 0 at step 11' middle.log
  cp model_history_csv.csv ../second.csv
  mpiexec -n 2 "$GMP_E06_NATIVE" "${args[@]}" --recover model_out_cp/0010
)
cp "$work/resumed/model.i" "$work/model.i"
for sub in serial normal; do
  cp "$work/$sub/model_history_csv.csv" "$work/$sub.csv"
  cp "$work/$sub/model_field_exodus.e" "$work/$sub.e"
done
cp "$work/resumed/model_history_csv.csv" "$work/history.csv"
cp "$work/resumed/model_field_exodus.e" "$work/field.e"
python3 tests/verify_contact_recovery.py "$work"
```

复算命令验证数值和中断截点。随包的 runs.json 与 solver.txt 用于核对原始运行的检查点哈希和进程记录。

本次使用 138 节点的 MOOSE 4bce02d91b，扩展仅临时加载。GmpContactUnion 复制已有面组的单元边界编号，保留原组。实测限同一网格、同一进程数、两次在增量开始时中断。不同求解器版本可能选择不同的自动缩步时刻，需先检查时间轴。尚未验证改变进程数、重分区、检查点写入时连续中断、LIMS 恢复、客户 Windows 及 Abaqus 实机。

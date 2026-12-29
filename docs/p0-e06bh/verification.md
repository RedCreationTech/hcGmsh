# E06BH · 检查点写入两次中断后核对分段时程的重算值

[逐步实录](index.html) · [瞬时切换工程](History.gmp.yaml) · [线性变化工程](Balance.gmp.yaml) · [网格](bar.msh) · [分析输入](model.i) · [运行参数和哈希](runs.json) · [求解日志摘要](solver.txt) · [自测记录](checks.txt)

重点看实录第 19～26 步和第 41～48 步。在非线性接触作业中，求解器可能先输出已收敛的反力，再写入恢复状态。状态头写入中断后，续算会重算这个时刻。即使工程和进程数完全相同，反力末位也可能不同。此前只比较整行字节会漏掉这些重复时刻。

[作业类型手册](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anajobeditortype.htm)将恢复选项放在作业编辑器的提交页。Abaqus 的 Recover 适用于 Explicit，Standard 对照时应使用单独的 Restart 流程。本例从 MOOSE 上一完整检查点继续计算。

[Abaqus 历史输出手册](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypreadhistory.htm)提供变量多选、步与帧选择、帧增量及总时间和步时间切换。本次对照这些操作。求解使用 MOOSE 同一作业续算，时钟延续原时间轴。真实 ODB 与 Abaqus Restart 的时间原点需另验。

## 对照视频复测

在作业参数中按下方命令加入 early 和 late 两个 CSV 输出，完整分析与恢复分析保持一致。四个分析步的总时间边界为 0、4、8、11、12 秒。

使用工程副本，保留 .work 隐藏目录。压强按算例统一单位读取。两个接触属性均按 0、1000、2000 三个压力点线性插值。Steel 的系数为 0.1、0.18、0.3，Glide 为 0.04、0.08、0.12。

1. 第 1～5 步。打开 History 工程，确认 PairA 的主面为 Base，从面为 SecondaryA 和 SecondaryB。在 Push 使用 Steel，Reverse 改选 Glide，Restore 改回 Steel，Release 显示已传递。重做时从最后一次修改开始恢复传递，再顺序修改两格。
2. 第 6～12 步。启用连续求解和按步切换。分别编辑 Reverse、Restore，在“其他”页选线性变化。先取消检查，再确认并重开。预览同步时刻 4、8、11 和保存节点压力的时刻 4、8。第一次斜坡持续 4 秒，第二次持续 3 秒。
3. 第 13～18 步。另存重开，核对作业摘要两次变化。使用有 GmpContact 扩展的计算节点，设置 Outputs/checkpoint=true 和 Mesh/parallel_type=DISTRIBUTED。在并行化页选 2 个进程，先跑完整作业作对照。
4. 第 19～21 步。仅在隔离的测试目录使用下方中断夹具。写第 7 个增量的状态头时中断零号进程，确认 0007 不完整，监控页显示失败。返回作业管理器，编辑 → 恢复分析，核对 0006 检查点和两个网格分片。确认后不能重写输入或改进程数。提交并确认续算，查看独立恢复日志。
5. 第 22～25 步。第一次恢复在写入第 11 个增量的状态头时再次中断，确认 0011 不完整。在“监控作业 → 历次日志”查看首次提交的第 7 增量中断记录。回到作业编辑器选择恢复分析，确认“第 2 次恢复”、最新检查点 0010 和两个分片。再次提交。完成后在历次日志切换首次提交和第一次恢复。当前日志应从增量 11 开始。此页是 GMP 的补充功能，当前错误和警告不混入以前的日志。
6. 第 26 步。选择“监控作业 → 数据”。主输出应列出 6.5 和 10 秒，早段只列出 6.5 秒，晚段只列出 10 秒。原始文件保留在作业目录中。本步只核对数据页。上方进度表把第 4 步显示为第 1 步，步时间一栏显示了总时间 12 秒，已另列修复项。求解日志有两条网格序列化警告，已逐节点比对实际写出的场值。
7. 第 27～40 步。恢复后打开结果，查看合并面法向压力、水平位移和两支座曲线。按实际计算时刻查值。第七个增量先试算到 7 秒，达到非线性迭代上限后自动缩步。收敛时刻包括 6.5、7.5、8 秒，曲线不应多出失败的 7 秒。

| 实录步骤 | 操作 | 实测及验收条件 |
|---|---|---|
| 41～42 | 在末帧分别选择早段与晚段请求 | 早段当前帧无样本，晚段共 4 点且能读取 12 秒值 |
| 43 | 打开历史输出，在“变量”多选 model_early.csv 和 model_late.csv 的水平反力，点“绘制” | 左侧时间为 0、1、2、3、4、5、6、6.5、7.5，右侧为 9、10、11、12 |
| 44 | 在“步 / 帧”仅勾选 Reverse，重新绘制 | 左侧保留 4、5、6、6.5、7.5，提示一个变量无样本 |
| 45 | 再勾选 Restore，时间基准改为步时间 | 左侧为 0、1、2、2.5、3.5，右侧为 1、2、3。Restore 起点为 8 秒，首个样本 9 秒对应步时间 1 秒 |
| 46 | 帧增量改为 2，重新绘制 | 左侧为 0、2、3.5，右侧为 1、3 |
| 47 | 取消晚段变量，仅勾选 Restore | 提示无样本，上一次绘图保留 |
| 48 | 独立 MCP 进程读取当前作业 | 四步时间、三个时程引用、两个进程、两次恢复。Jobs 中的 replayed_times 和监控数据页逐项一致。随附工程保存于提交前，运行状态请在求解会话读取 |

[恢复早段](early.csv) · [恢复晚段](late.csv) · [完整早段](normal-early.csv) · [完整晚段](normal-late.csv)。复核脚本同时核对每个文件的列名、时间轴和对应主输出中的反力。

## 重算值如何核对

| 原始输出 | 原始点数 | 续写处相同的时刻 | 在结果窗口显示的点数 |
|---|---:|---|---:|
| [主时程](raw-history_csv.csv) | 16 | 6.5、10 秒 | [14](history.csv) |
| [左支座早段](raw-early.csv) | 10 | 6.5 秒 | [9](early.csv) |
| [右支座晚段](raw-late.csv) | 5 | 10 秒 | [4](late.csv) |

例如，左支座在 6.5 秒的水平反力从 113.28071707097 重算为 113.28071707093。[早段副本](early.csv) 保留后一行。右支座在 10 秒的两次结果均为 176.84745844275，副本只保留一个点。

只有从写入中断的检查点回退后，才按文件记录续写前的字节位置。仅当该位置首行与前一行时间完全相等且重算行各列为有限数值时，结果副本采用重算行。不同位置的重复、倒序和列数变化会保留原文件交由读取器诊断。没有使用时间容差来合并邻近的采样点。定向 CTest 还列入了数值不同、数值相同、缺少位置记录及非有限值用例。

## 实测数据

| 时间（秒） | 左支座水平反力 | 核对内容 |
|---|---:|---|
| 4 | −454.960233 | 逐点保存 Steel 起始压力 |
| 6 | −194.757392 | 第一次恢复的起点 |
| 6.5 | 113.280717 | 反向滑移，采用第一次恢复后重算的反力 |
| 7.5 | 70.136842 | 按实际时间计算第一段变化量 |
| 8 | 48.525446 | 达到 Glide，重新记录节点压力 |
| 9 | 91.210551 | 第二段完成三分之一，第二次恢复的起点 |
| 10 | 143.998189 | 第二段完成三分之二，采用第二次恢复后重算的反力 |
| 11 | 220.896508 | 完全恢复 Steel |
| 12 | 约为零 | 两侧卸载 |

[串行场](serial.e) · [串行反力](serial.csv) · [双进程完整场](normal.e) · [完整反力](normal.csv) · [首次中断反力](half.csv) · [再次中断反力](second.csv) · [恢复场](field.e) · [恢复反力](history.csv)

在解包根目录使用装有 NumPy 和 netCDF4 的 Python 运行 `python3 tests/verify_contact_recovery.py docs/p0-e06bh`。脚本按三维坐标对齐 32 个节点，逐项对照 14 帧、10 个节点场和六列反力，检查原面组与合并面成员、整体平衡、八点摩擦极限和方向。场值与反力采用绝对容差 2×10⁻⁶，摩擦比容差 2×10⁻⁷。

本轮实测中，恢复结果与串行完整结果的节点场最大绝对差为 7.5e-09，与双进程完整结果的最大绝对差为 5.79e-09。两支座与加载边界的合力最大残差为 2.38e-11。两次恢复前分别比对对应检查点的 9 个文件，哈希一致。恢复进程分别从增量 7 和 11 继续。检查点 0010 对应第 9 秒，因第一次恢复期间发生缩步，不能把增量编号直接当作时间。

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
  cp docs/p0-e06bh/{model.i,bar.msh} "$work/$sub/"
done
cp tests/e06_mpi_solver.py "$work/resumed/"
args=(-i model.i Outputs/checkpoint=true)
(cd "$work/serial" && "$GMP_E06_NATIVE" "${args[@]}")
args+=(Mesh/parallel_type=DISTRIBUTED Outputs/early/sync_times=4 Outputs/late/sync_times=11
      Outputs/early/type=CSV Outputs/early/show=FixedA_reaction_x Outputs/early/end_time=7.5
      Outputs/late/type=CSV Outputs/late/show=FixedB_reaction_x Outputs/late/start_time=9)
(cd "$work/normal" && mpiexec -n 2 "$GMP_E06_NATIVE" "${args[@]}")
(
  cd "$work/resumed"
  code=0
  mpiexec -n 2 python3 e06_mpi_solver.py "${args[@]}" --gmp-stop-headers7-11 >half.log 2>&1 || code=$?
  test "$code" -ne 0
  grep -F 'SIGKILL rank 0 writing 0007 header' half.log
  cp model_history_csv.csv ../half.csv
  code=0
  mpiexec -n 2 python3 e06_mpi_solver.py "${args[@]}" --gmp-stop-headers7-11 --recover model_out_cp/0006 >middle.log 2>&1 || code=$?
  test "$code" -ne 0
  grep -F 'SIGKILL rank 0 writing 0011 header' middle.log
  cp model_history_csv.csv ../second.csv
  mpiexec -n 2 "$GMP_E06_NATIVE" "${args[@]}" --recover model_out_cp/0010
)
cp "$work/resumed/model.i" "$work/model.i"
for sub in serial normal; do
  cp "$work/$sub/model_history_csv.csv" "$work/$sub.csv"
  cp "$work/$sub/model_field_exodus.e" "$work/$sub.e"
done
cp "$work/resumed/model_history_csv.csv" "$work/raw-history_csv.csv"
cp "$work/resumed/model_field_exodus.e" "$work/field.e"
for range in early late; do
  cp "$work/resumed/model_${range}.csv" "$work/raw-$range.csv"
  cp "$work/normal/model_${range}.csv" "$work/normal-$range.csv"
done
# 检查独立复算生成的原始 CSV 和两次中断位置
python3 - "$work" <<'END'
from pathlib import Path
import sys
root = Path(sys.argv[1])
for name, expected in [('history_csv', [6.5, 10]), ('early', [6.5]), ('late', [10])]:
    lines = (root / ('raw-' + name + '.csv')).read_text().splitlines()[1:]
    times = [float(line.split(',')[0]) for line in lines]
    assert [a for a, b in zip(times, times[1:]) if a == b] == expected
    print(name, times)
END
```

以上命令用于独立重现两次中断和原始重复时间。应用生成的副本、场值和监控记录请用上方随包脚本和实录核对。随包的 runs.json 与 solver.txt 用于核对原始运行的检查点哈希和进程记录。

本次使用 138 节点的 MOOSE 4bce02d91b，扩展仅临时加载。GmpContactUnion 复制已有面组的单元边界编号，保留原组。实测限同一网格、同一进程数、两次写入状态头时中断。不同求解器版本可能选择不同的自动缩步时刻，需先检查时间轴。尚未验证改变进程数、重分区、跨节点、LIMS 恢复、客户 Windows 及 Abaqus 实机。

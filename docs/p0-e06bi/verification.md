# E06BI · 作业监控中的多步时间、缩步重试与续算增量

[实录与定位](index.html) · [自测记录](checks.txt) · [原始求解摘要](../p0-e06bh/solver.txt) · [输入文件](../p0-e06bh/model.i) · [网格](../p0-e06bh/bar.msh)

## 本轮复现

上一批第 26 步中，监控表把第 4 步末尾显示为第 1 步，步时间显示为 12 秒。现在表格读取提交时的四步时间范围。末行应为第 4 步第 1 个增量，总时间 12 秒，步时间 1 秒。

本次复用 E06BH 在 138 节点计算的日志，使用桌面程序回放。未再次提交作业。随附文本从求解器日志提取时间、迭代与残差、收敛、警告和测试中断记录，去掉终端颜色与无关内容。

- [完整计算](../../tests/fixtures/cae/monitor/full.txt)
- [首次提交](../../tests/fixtures/cae/monitor/initial.txt)
- [第一次恢复](../../tests/fixtures/cae/monitor/middle.txt)
- [第二次恢复](../../tests/fixtures/cae/monitor/final.txt)

## 对照操作

参照 [Abaqus 作业监控](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-anaconcmonitor.htm) 和 [接触分析的多次尝试示例](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEGSARefMap/simagsa-c-cntrunninganl.htm)。在作业管理器选中作业，点“监控…”。上方记录每次尝试，下面可检查日志。迭代列显示 MOOSE 的最后一个非线性迭代编号。将指针停在分析步和增量上，可分别查看步名和求解器原始增量号。

| 视频步骤 | 操作 | 预期与实测 |
|---|---|---|
| 1～2 | 选择 Balance-Full，打开监控 | 初始状态、13 个增量与一次未收敛尝试，共 15 行 |
| 3～4 | 选中总时间 4 和 5 秒的记录 | 4 秒仍属 Push 的第 4 个增量。5 秒已进入 Reverse 的第 1 个增量，步时间 1 秒 |
| 5～6 | 查看 Reverse 第 3 个增量的两次尝试 | 第一次在 7 秒未收敛，显示 1U，迭代编号 50。第二次改用 0.5 秒增量，总时间 6.5 秒，步时间 2.5 秒 |
| 7～8 | 对照 8 和 9 秒 | Reverse 第 5 个增量结束，随后 Restore 第 1 个增量结束 |
| 9～10 | 切换到 Balance-Recovered，再打开监控 | 上表仅有当前进程的 3 个增量。首行为 Restore 的第 2 个增量，总时间 10 秒、步时间 2 秒 |
| 11～12 | 查看最后两行 | 11 秒属于 Restore，步时间 3 秒。12 秒属于 Release，步时间 1 秒，迭代编号 48，残差 4.233594e-13 |
| 13 | 打开“历次日志”并切换记录 | 分别读到 0011 和 0007 中断标记，当前进度仍保留 3 行 |
| 14 | 通过独立 MCP 进程只读查询两个作业 | 四步时间快照一致，恢复次数分别为 0 和 2 |

上一完整步的收敛记录决定下一步增量的起始编号。续算缺少对应历史时，无法可靠推算的增量显示为“—”。快照损坏或时间超出范围时，保留求解器总时间，步号和步时间留空。没有时间快照的原有单步作业沿用求解器的增量和时间。历次日志与原始增量提示为 GMP-ISE 的补充功能。

## 定向复测

在仓库根目录使用本轮程序和夹具执行。

```bash
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_PART_RECORD=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_job_progress \
  GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
```

实测平台为 macOS 和 Qt 6。仍需客户 Windows、Abaqus 实机、超过当前读取上限的长日志及队列实时更新验证。

# E06BN 并排监控两份队列作业

## 用户复测

1. 在测试工程创建三个连续分析步，每步 2 秒，三个分析步均使用 0.25 秒固定增量。保存工程后向 LIMS 立即提交 Balance，保留监控窗口。见[提交第一份](index.html#E06BN-16)。
2. 将三个分析步的增量都改为 1 秒，再创建 Coarse，选择同一 LIMS 队列，立即提交。将两个监控窗口拉开，核对各自名称和服务器作业编号。见[提交第二份](index.html#E06BN-20)。
3. [断开 Balance 的监控](index.html#E06BN-21)。Coarse 的窗口、编号和连接应保持不变。重新连接 Balance 后仅关闭该窗口。管理器仍显示两个作业的状态，运行中的作业不可重复提交。
4. 重新选择 Balance 并点击「监控…」。再次点击时应激活同一窗口。完成后[比较两份进度表](index.html#E06BN-30)，保存并重开工程，用 MCP 核对两份作业。

5. [重开工程复查](index.html#E06BN-29)，同时打开两份监控，再关闭管理器。分别查找左侧日志的第 6 个增量和右侧的第 24 个增量，左侧保留原选区。重新载入工程后旧监控全部关闭。

## 本机结果

| 作业 | 编号 | 时间增量 | 进度和时程行数（含初始行） | 证据 |
|---|---|---|---|---|
| Balance | job_20261229_163447_nmpljv | 0.25 s | 25 | [输入](Balance.i) · [时程](Balance.csv) |
| Coarse | job_20261229_163507_ajjs0x | 1 s | 7 | [输入](Coarse.i) · [时程](Coarse.csv) |

两份作业均计算至 6 秒。逐行检查步号、步内增量和总时间。第 2、4、6 秒的支座反力依次为 (100, 0, 0)、(-120, 20, -30)、(0, 0, 0) N，各分量误差小于 0.001 N。

核对服务器输入快照、[网格](bar.msh)摘要，分别将三个下载文件与各自服务器原件逐字节比对，详见[求解时间与文件摘要](solver.json)。[定向测试与 MCP](checks.txt)覆盖独立只读自测、工具清单、两份作业的编号及状态。

## 重跑

本机 LIMS 连接测试计算节点时，在仓库根目录执行以下命令。会提交两份真实分析。服务端按可用资源安排执行，两个监控窗口同时更新不要求两份求解同时占用计算资源。

```sh
GMP_E06_LIMS=http://127.0.0.1:8200 GMP_TOUR_REAL_CLICKS=1 \
GMP_TOUR_STEP_FILTER=cae_ui_e06_multi_monitor \
GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
```

仅复查已有结果时，设置 GMP_E06_REVIEW 为本用例刚保存的 Balance.gmp.yaml 绝对路径，去掉 GMP_E06_LIMS 并改用新的输出目录。该模式不会提交计算任务。另已通过 cae_ui_e06_job_progress 定向回归，检查四步快照、缩步重试、续算和历次日志切换。

[Abaqus 作业监控手册](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-anaconcmonitor.htm)允许为多份作业分别显示监控窗口。断开与按原编号重连为 LIMS 扩展。本次范围是 macOS 同一模型、两份立即提交的队列作业。未覆盖本地多进程调度、多份延迟提交、并发终止、服务重启及 Windows 和 Abaqus 实机对照。

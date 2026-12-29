# E06BO 多份作业排期与独立终止

## 在桌面上复测

1. 在测试工程建三个连续分析步，每步 2 秒，固定增量 0.5 秒。将初始载荷、第二步的力和力矩、第三步卸载按[实录](index.html#E06BO-01)设置。保存工程。
2. 在作业管理器中创建 Balance，选择 LIMS 队列。在提交时间选「等待」，填写 1 小时 2 分 3 秒后提交。关闭监控，保留工程。按相同步骤创建 RunStop，选「指定时间」，设为约 20 秒后。再创建 Finish，选「等待」20 秒。手工操作可适当延长两份排期，确保来得及在到期前完成下一步。见[三份排期](index.html#E06BO-16)。
3. 三行应均为 Waiting。选 Balance 点击「终止…」，先选择「否」，三份仍等待。再次点击并确认，只有 Balance 变为 Terminated，且没有服务器编号。见[撤销等待](index.html#E06BO-20)。
4. 查看 RunStop 先到时提交，刚关闭的监控不应自动弹出。手动打开 RunStop 的监控，待它正在运行且 Finish 已进入队列，点击「终止…」，在[确认框](index.html#E06BO-24)核对名称和编号。终止后该作业不能打开结果，Finish 应继续运行。
5. 检查 Finish 的进度表和[三份终态](index.html#E06BO-27)。保存后重开，调用 MCP 的 cae_session_get、cae_model_read 读取 Jobs，逐行比对 status、scheduled_at 和 job_id。

## 本机与服务器证据

| 作业 | 计划 | 桌面状态 | 服务器编号 | 本机发起相对计划延迟 |
|---|---|---|---|---|
| Balance | 等待 3723 秒 | Terminated | 未提交 | 不适用 |
| RunStop | 指定时刻 | Terminated | job_20261229_170331_65z5w5 | 75 毫秒 |
| Finish | 等待 20 秒 | Completed | job_20261229_170339_jrjir1 | 143 毫秒 |

[请求记录](relay.json)与[服务端状态及文件摘要](solver.json)可按编号比对。两次提交都未早于计划，仅对运行中的 RunStop 发出一次取消。延迟为本次观测值，未计入服务器排队和启动耗时。独立核对两份输入和网格摘要，Finish 的求解日志、场输出和时程与服务端逐字节一致。

用[输入](model.i)、[网格](bar.msh)和[时程](history.csv)复核。0 至 6 秒共 13 行数据，2、4、6 秒的左端反力应分别为 (100, 0, 0)、(−120, 20, −30)、(0, 0, 0) N，各分量误差小于 0.001 N。另跑本地 cae_ui_r13_schedule，复核零时长校验、取消一分钟等待和到时启动失败。见[定向及 MCP 自测](checks.txt)。

## 自动复测条件与范围

在 macOS 源码仓库中构建 gmp_ise、gmp_mcp。先确认本机 8200 端口连接空闲的单槽测试队列，允许提交两份真实作业并终止第一份。选一个尚不存在的输出目录执行以下命令。

```sh
python3 -B tests/e06_multi_schedule.py ./build/e06bo-retest
```

用例只允许向本次第一个远端编号发出终止请求，且须两份均已提交、第一份仍在运行。若队列有其他负载、两份同时开始或第一份过早结束，用例可能无法观察到运行与排队并存。测试失败时根据本次服务记录核对终态。

[Abaqus 提交时间](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anajobeditorsubmittime.htm)中的 Wait 用于 Linux 后台，按小时和分钟设置，At 依赖队列配置。[终止操作](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-anajobmankillbtn.htm)应确认后检查选中作业的终态。GMP-ISE 的秒级输入和 LIMS 本机计时属于扩展，等待时须保持工程打开，模态窗口或网格操作会推迟提交。重开工程后中断的等待需要人工重新提交。本次未验证服务器持久排期、同一时刻到期、服务重启以及 Windows 与 Abaqus 实机表现。

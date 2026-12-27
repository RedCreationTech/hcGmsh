# E06N　模态、频率、Riks 弧长与基态帧

[逐项录像](index.html) · [合成工程](domains.gmp.yaml) · [合成场](domains.e) · [场数据提取表](domains.csv) · [定向测试与 MCP 回执](checks.txt)

## 复测流程

1. 将工程与场文件放在同一目录，打开工程。在作业管理器选 Response → 结果，选择节点场 S，展开步 / 帧下拉列表。应看到基态、三个模态、三个扫频帧和三个弧长帧。该工程只有归档作业，模型树的建模缺项不影响查看结果。无需联网或提交求解。
2. 关闭结果面板，进入结果 → 活动步 / 帧。展开 Modes。按[活动步和帧手册](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-resactive.htm)，核对时间列的模态、频率、弧长分类。模态和频率的周期栏为只读短横线。勾选“取消选择基态帧”，点更新选择，核对第一行基态取消。应用前视口仍有 10 帧，应用后有 9 帧。
3. 按频率筛选，下限 10、上限 30、增量 10，更新并应用。应保留 6 帧。在“当前选择”中将上下限均改为 20，再次更新并应用。应保留 3 帧。关闭对话框，打开结果 → 步 / 帧，在 Modes 中分别选第 2、3 阶，再切到 Sweep。三行同为 20 Hz，场值不同。
4. 按下节的 MCP 示例核对播放和定位。进入动画选项 → 时间历程，确认采用按帧播放。此样例没有物理时间轴，按时间同步不可用。
5. 重新打开活动步 / 帧。右键取消全部选择，再逐次单独选择一个步并应用。单独选择 Modes 时取消基态。对应场数据提取表的横坐标依次是模态号、频率和弧长。混合步或含基态时使用原始帧号。录像中可见选区变化，数值由巡览从场输出曲线读取。
6. 按[调整周期手册](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-resstepperiod.htm)，将 Riks 的周期从 0.8 改为 1.6。按回车后点应用，进入步 / 帧核对弧长和载荷比例因子。显示弧长等比放大，载荷比例因子可以下降。原文件和作业元数据应保持不变。
7. 切回交换并执行 MCP 只读自测。Abaqus 侧需使用带相应过程的授权 ODB，分别记录选择辅助、同频模态、基态、周期、载荷比例因子、步内帧号和同步选项。参见[双端第 79 项](../E01-Windows与Abaqus双端验收.md)。

| 原始帧 | 坐标 | S 实部最大值 |
|---|---|---|
| 0 | 基态 | 3 |
| 1、2、3 | 第 1、2、3 阶，分别为 10、20、20 Hz | 6、9、12 |
| 4、5、6 | 扫频 10、20、30 Hz | 15、18、21 |
| 7、8、9 | 弧长 0、0.25、0.8，调整后 0、0.5、1.6 | 24、27、30 |

## MCP 与独立复算

在第 3 步后向已连接的会话发送以下指令。

> 调用 control_gui_viewport，array 选 S，play_animation 为 true，step_delay_ms 为 640。随后依次以 time_step 为 2、3、4 单独定位。报告 animated_steps、viewport.current_time_step、viewport.active_frame_count 和 viewport.frame_details。不要写模型或提交作业。

应播放 3 帧，三次定位分别得到 2、3、5。前两次的 domain 为 modal，mode 为 2、3。第三次 domain 为 frequency，没有 mode。三次 frequency_hz 均为 20。选择调整后的弧长步时，请求 8 应返回 arc_length 为 0.5，load_factor 为 0.7。基态用 base_state 标记，不编造零频率。巡览以认证本地桥验证播放及定位，弧长和基态另在 GUI 侧核对桥回执，最后用独立 stdio 进程验证 MCP 握手、工具、会话和对象。

在仓库或解压根目录运行 `python3 -B tests/verify_frame_domains.py`。需要 Python 3.10 以上和 NetCDF 的 ncdump。脚本从场文件读取 10 帧各 36 个节点的实部，从工程读取物理坐标，逐行对照 8 组共 40 个输出点。

## 数据来源与边界

本例使用 Jobs 的 step_times 明确描述步类型。begin 与 end 对应 Exodus 中有序的帧索引坐标，非时间步的物理量来自各步自己的数组。modal 使用 frequencies 和 modes，frequency 使用 frequencies，arc 使用 arc_lengths 和 load_factors。线性摄动步用 base_state 标明首帧为基态，频率数组在该位置填 null。非时间步之间的区间边界须避开实际采样点，避免同一存储帧被赋予两组坐标。已识别的非时间步坐标缺项或冲突时，界面提示并回到原始帧号。

这是合成 Exodus 的显示与交互验收。求解器自动生成上述元数据、直接读取 ODB、真实线性摄动和 Riks 求解、跨步耦合、Windows 与 Abaqus 实机对照仍待验证。帧号横轴与禁用非时间同步是本地防止混用单位的处理，需双端核对。

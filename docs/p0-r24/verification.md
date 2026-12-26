# R24 文件、宏与调度验收

2026-12-26 · [优化清单](../CAE下一阶段Abaqus交互优化清单.md) · [剩余任务](../CAE交互改造剩余任务清单.md) · [本机视频](cae-ui-tour.mp4) · [测试摘要](checks.txt)

**本机定向测试通过，TASK-025 部分完成。** 使用 macOS 上的 GMP-ISE，沿用文件菜单、宏管理器、作业编辑器与监控窗口，没有新增旧版界面切换。录像为 Qt 自动化操作画面，MP4 按项目约定只保存在本机。对照资料为 Abaqus/CAE 2025，部分流程参考 2026 手册。尚无同版实机逐屏对照或 Windows 包复验。

## 文件与宏的验收步骤

1. 参照 [STEP 导入](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-dbsimportpartstep.htm)与[装配导入](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-impconceptsassembly.htm)，从文件菜单选择导入部件。先检查单体 STEP 尺寸 24 × 10 × 10，IGES 缩放 0.5 后为 12 × 5 × 5。用两个 5 × 6 × 7 的实体沿 X 相距 15 构造 Pair。核对 STEP 报告的毫米单位、2 体、12 面、包围盒 20 × 6 × 7 和复合层级 1。选择按实体拆分并输入 Panel，应新增 Panel-1、Panel-2。重名再次导入应整批拒绝。复合层级仅描述几何嵌套，尚不能还原装配实例与约束。
2. 打开[含分析定义的 INP](../../tests/fixtures/cae/r24-quadratic.inp)。按[输入文件导入说明](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-impinputfiles.htm)核对保留与丢失项。本批仅交换独立网格。预览应列出材料、弹性、截面、分析步和边界等未传递定义，勾选确认前不能导入。保存重开后对照[回写文件](Round.inp)。30 个节点，101 为 C3D10，202 为 C3D20。BASE 含 11～14，BODY 含 101 和 202，TIP 含 101。meshio 5.3.5 独立读取中间 MSH 与回写 INP 并比较坐标、连接顺序，再检查回写集合。集合随工程保存，单独复制 MSH 会丢失集合。网格内容变化后禁止沿用旧集合。未实现完整求解定义、跨实例集合或任意单元类型。
3. 参照[宏管理器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-dbsmanagemacros.htm)，在文件菜单创建宏，录制并停止。重新加载后核对[五项操作](A_Order.json)。创建 Trial，更新，改名 TrialB，删除，最后修改已有 Aluminium。第二条故意改成重名 Aluminium 时，预检应报 DUPLICATE_NAME，执行不可用，材料数和版本均不变。还原后执行应只留下原两种材料，Aluminium 弹性模量从 70000000000 变为 71000000000。示例的最后一项绑定录制工程的对象 ID，换工程须先查实际 ID。
4. 当前宏是同模型 JSON 操作数组，最多 64 项、256 KiB。仅录制通过模型事务提交且可经 MCP 写入的字段。纯创建批次支持版本未变时撤销。完整 Python 宏、视口操作、移动、跨工程自动定位与混合撤销仍待补齐。

## 调度与 MCP

按[作业运行方式](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anajobeditorrunmode.htm)核对立即、延迟和指定时间。先检查过去时间与云端非 HTTPS 地址被拦截。等待阶段取消，改为无效程序触发启动失败，再指定正确的本地参考求解器重试。切换到 LIMS，选择队列并检查服务，确认切换目标后清除旧探测状态。监控中核对提交地址和作业编号。探测仅表示服务响应，完成以服务端终态与输出为准。

| 作业 | 服务端编号 | 核验结果 |
|---|---|---|
| [Heat-Queue](Heat-Queue.csv) | `job_20261226_230517_v6fs7x` | succeeded。按原编号重新接入，下载场和历史结果。平均温度 313.15 K，右端位移 0.200 mm。历史 CSV 与独立下载的 88 字节逐字节相同。 |
| CancelTrial | `job_20261226_230528_fqq7hc` | canceled。测试转发器等待运行阶段再转交取消，一次提交、一次取消。第一份结果保留。 |

启动程序前可设置环境变量 `GMP_CAE_QUEUES`。示例中的云端地址只演示格式，实投时换成已授权的服务地址。

```json
{
  "C06": {"url": "http://127.0.0.1:8200"},
  "Cloud-Test": {"url": "https://example.invalid", "cloud": true}
}
```

对象形式按 cloud 区分，默认仅显示在 LIMS 列表。原有字符串地址配置仍可读取，按地址协议过滤。

两个队列入口均使用本机 LIMS。第二个入口是仅供本次测试的本地转发器。云端使用保留示例地址检查过滤与校验，未投递。独立多服务资源分配、云端授权、排队、断网及回传仍待实测。

两个场景都用独立 stdio 客户端复核只读会话。HTTP 核对 45 个工具、令牌拒绝、只读拒写、会话、预检、批内别名、幂等重放、旧版本拒绝、删除、撤权、关闭与重连。参见 [MCP 跨会话手册](../MCP跨AI会话使用手册.md)。作业提交与终止经作业界面完成。

## 定向复测

在仓库根目录执行。需要 Qt 构建环境、Python 的 meshio、NumPy、SciPy、netCDF4、Pillow 和 FFmpeg。调度脚本需要 8200 端口的授权测试 LIMS 与 hc_moose-opt，会提交两份真实作业并终止第二份。保留原巡览标识，扩展同两例，不运行全量巡览。

```bash
cmake --build build -j4 --target gmp_ise gmp_mcp gmp_native_session_test gmp_ise_phase0_test
ctest --test-dir build -R '^gmp_(native_session|project_store)$' --output-on-failure
t="$(mktemp -d)"
export GMP_PART_RECORD=1
mkdir "$t/transfer-case"
GMP_TOUR_REAL_CLICKS=1 GMP_SCREENSHOT_DIR="$t/transfer-case" GMP_TOUR_STEP_FILTER=cae_ui_r13_transfer ./build/gmp_ise
python3 tests/r24_schedule_tour.py "$t/schedule-case"
ln -s "$t/schedule-case/schedule" "$t/transfer-case/schedule"
python3 tools/encode_part_ui_tour.py "$t/transfer-case" --batch R24 --output "$t/cae-ui-tour.mp4"
```

## 关键帧

[双实体回读 · 36.04 秒](step.jpg)　[按实体拆分 · 41.38 秒](split.jpg)　[定义损失确认 · 53.22 秒](loss.jpg)　[回写与集合 · 59.23 秒](round.jpg)　[顺序录制 · 85.88 秒](macro.jpg)　[第二项重名 · 89.16 秒](conflict.jpg)　[按别名回放 · 90.57 秒](alias.jpg)　[HTTP 客户端 · 97.05 秒](http.jpg)　[队列检查 · 135.44 秒](queue.jpg)　[重连与回传 · 143.86 秒](results.jpg)　[终止作业 · 153.39 秒](stop.jpg)　[只读自测 · 94.51 秒](mcp.jpg)

## 本批录像索引

本机录制 159.10 秒，共 3182 帧，1368 × 804，20 fps。按字幕变更帧核对时间。时间从本批 MP4 的零秒算起，和旧总片分开计时。

| 编号 | 起止秒数 | 操作与检查 |
|---|---|---|
| R24-01 | [0.00–2.90](cae-ui-tour.mp4#t=0.00,2.90) | 文件 → 导出部件 · STEP 转换后回读并核对损失报告 |
| R24-02 | [2.90–10.45](cae-ui-tour.mp4#t=2.90,10.45) | 文件 → 导入部件 · STEP 校验、命名和确认 |
| R24-03 | [10.45–13.50](cae-ui-tour.mp4#t=10.45,13.50) | 文件 → 导出部件 · IGS 转换后回读并核对损失报告 |
| R24-04 | [13.50–20.70](cae-ui-tour.mp4#t=13.50,20.70) | 文件 → 导入部件 · IGS 校验、命名和确认 |
| R24-05 | [20.70–23.80](cae-ui-tour.mp4#t=20.70,23.80) | 文件 → 导出部件 · INP 转换后回读并核对损失报告 |
| R24-06 | [23.80–30.30](cae-ui-tour.mp4#t=23.80,30.30) | 文件 → 导入部件 · INP 校验、命名和确认 |
| R24-07 | [30.30–32.70](cae-ui-tour.mp4#t=30.30,32.70) | 重开工程，检查转换后的独立部件和网格文件 |
| R24-08 | [32.70–37.10](cae-ui-tour.mp4#t=32.70,37.10) | 导出含两个实体的 STEP，核对尺寸、复合层级与文件单位 |
| R24-09 | [37.10–48.80](cae-ui-tour.mp4#t=37.10,48.80) | 读取 STEP，选择每个实体创建独立部件，重名时整批不写入 |
| R24-10 | [48.80–54.90](cae-ui-tour.mp4#t=48.80,54.90) | 导入二次网格，核对三个集合与未传递定义，明确确认后写入 |
| R24-11 | [54.90–60.35](cae-ui-tour.mp4#t=54.90,60.35) | 重开工程并回写 INP，检查二次单元中间节点次序和集合成员 |
| R24-12 | [60.35–67.40](cae-ui-tour.mp4#t=60.35,67.40) | 文件 → 宏管理器，录制手工材料和截面定义 |
| R24-13 | [67.40–71.20](cae-ui-tour.mp4#t=67.40,71.20) | 在同一工程回放，拒绝只读写入和重名冲突 |
| R24-14 | [71.20–75.25](cae-ui-tour.mp4#t=71.20,75.25) | 修正引用和名称，预检两项，整批回放后撤销 |
| R24-15 | [75.25–77.80](cae-ui-tour.mp4#t=75.25,77.80) | 按对象 ID 更新、重命名，核对回放结果和引用传播 |
| R24-16 | [77.80–87.10](cae-ui-tour.mp4#t=77.80,87.10) | 录制创建、修改、重命名、删除和现有对象更新，保留操作顺序 |
| R24-17 | [87.10–89.50](cae-ui-tour.mp4#t=87.10,89.50) | 故意让第二条命令重名，检查第一条创建和版本均已回滚 |
| R24-18 | [89.50–91.90](cae-ui-tour.mp4#t=89.50,91.90) | 恢复操作顺序，按批内别名回放，检查临时材料未残留 |
| R24-19 | [91.90–95.15](cae-ui-tour.mp4#t=91.90,95.15) | 启用本机桥接，独立 stdio 进程复核工具、模型、版本与只读权限 |
| R24-20 | [95.15–97.55](cae-ui-tour.mp4#t=95.15,97.55) | 独立 HTTP MCP 进程，令牌拒绝与握手、工具及工程身份 |
| R24-21 | [97.55–99.95](cae-ui-tour.mp4#t=97.55,99.95) | HTTP 客户端写入预检、幂等与旧版本拒绝，删除测试材料并撤权 |
| R24-22 | [99.95–102.45](cae-ui-tour.mp4#t=99.95,102.45) | 关闭桥接拒绝访问，同端口重连并复核会话 |
| R24-23 | [102.45–108.85](cae-ui-tour.mp4#t=102.45,108.85) | 创建作业并选择云端队列，拦截非 HTTPS 地址与过期时间 |
| R24-24 | [108.85–112.45](cae-ui-tour.mp4#t=108.85,112.45) | 等待提交，核对快照并在启动前取消 |
| R24-25 | [112.45–117.90](cae-ui-tour.mp4#t=112.45,117.90) | 短时延迟后启动失败，保留输入和失败记录 |
| R24-26 | [117.90–129.95](cae-ui-tour.mp4#t=117.90,129.95) | 修复运行程序，指定时间启动本地参考计算并核对结果 |
| R24-27 | [129.95–132.55](cae-ui-tour.mp4#t=129.95,132.55) | 改用 LIMS 队列立即提交，取得作业编号后断开监控 |
| R24-28 | [132.55–135.95](cae-ui-tour.mp4#t=132.55,135.95) | 核对队列地址与服务健康状态，切换目标后清除旧检查结果 |
| R24-29 | [135.95–141.45](cae-ui-tour.mp4#t=135.95,141.45) | 向 C06 上传作业快照，取得编号后断开监控 |
| R24-30 | [141.45–144.10](cae-ui-tour.mp4#t=141.45,144.10) | 按原编号重新连接，下载场与历史结果，核对未重复提交 |
| R24-31 | [144.10–150.55](cae-ui-tour.mp4#t=144.10,150.55) | 切到同一 LIMS 的隔离测试入口，另建作业并核对目标 |
| R24-32 | [150.55–154.60](cae-ui-tour.mp4#t=150.55,154.60) | 确认终止独立作业，等待服务器终态，保留第一份结果 |
| R24-33 | [154.60–159.10](cae-ui-tour.mp4#t=154.60,159.10) | 启用本机桥接，独立 stdio 进程复核工具、模型、版本与只读权限 |

视频 SHA-256 为 `373c8dbe77ed204040c89d27997ba5d41bc6c5c6d20e0f79fff807b05fdd3eec`。

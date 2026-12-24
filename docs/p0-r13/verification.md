# R13 多格式交换、作业调度、宏与 MCP 验收

2026-12-24 · macOS 本机构建 · 两条定向巡览。请打开[本批录像](cae-ui-tour.mp4)对照下表，或使用 [R01～R13 总片索引](combined.md)。录像仅在录制机保留。其他环境可直接核对截图、[断言摘要](checks.txt)、[作业回执](job.json)和两份结果。

**验收范围**　按 Abaqus/CAE 的文件菜单、部件属性、运行方式、宏管理器和作业监控流程逐项实现。已实测单体 CAD、独立体网格、受限脚本、本机计时提交和一个 LIMS 队列。云端仅测地址拒绝。尚无同版本同语言 Abaqus 双机对照及客户签收，详细缺口见[剩余清单](../CAE交互改造剩余任务清单.md)。

## 本批录像索引

本机录制 101.70 秒，共 2034 帧，1368 × 804，20 fps。按字幕变更帧核对时间。时间从本批 MP4 的零秒算起，和旧总片分开计时。

| 编号 | 起止秒数 | 操作与检查 |
|---|---|---|
| R13-01 | [0.00–3.00](cae-ui-tour.mp4#t=0.00,3.00) | 文件 → 导出部件 · STEP 转换后回读并核对损失报告 |
| R13-02 | [3.00–10.60](cae-ui-tour.mp4#t=3.00,10.60) | 文件 → 导入部件 · STEP 校验、命名和确认 |
| R13-03 | [10.60–13.65](cae-ui-tour.mp4#t=10.60,13.65) | 文件 → 导出部件 · IGS 转换后回读并核对损失报告 |
| R13-04 | [13.65–20.80](cae-ui-tour.mp4#t=13.65,20.80) | 文件 → 导入部件 · IGS 校验、命名和确认 |
| R13-05 | [20.80–23.90](cae-ui-tour.mp4#t=20.80,23.90) | 文件 → 导出部件 · INP 转换后回读并核对损失报告 |
| R13-06 | [23.90–30.30](cae-ui-tour.mp4#t=23.90,30.30) | 文件 → 导入部件 · INP 校验、命名和确认 |
| R13-07 | [30.30–31.25](cae-ui-tour.mp4#t=30.30,31.25) | 重开工程，检查转换后的独立部件和网格文件 |
| R13-08 | [31.25–38.15](cae-ui-tour.mp4#t=31.25,38.15) | 文件 → 宏管理器，录制手工材料和截面定义 |
| R13-09 | [38.15–41.95](cae-ui-tour.mp4#t=38.15,41.95) | 在同一工程回放，拒绝只读写入和重名冲突 |
| R13-10 | [41.95–45.95](cae-ui-tour.mp4#t=41.95,45.95) | 修正引用和名称，预检两项，整批回放后撤销 |
| R13-11 | [45.95–48.55](cae-ui-tour.mp4#t=45.95,48.55) | 按对象 ID 更新、重命名，核对回放结果和引用传播 |
| R13-12 | [48.55–51.95](cae-ui-tour.mp4#t=48.55,51.95) | 启用本机桥接，独立 stdio 进程复核工具、模型、版本与只读权限 |
| R13-13 | [51.95–53.85](cae-ui-tour.mp4#t=51.95,53.85) | 独立 HTTP MCP 进程，令牌拒绝与握手、工具及工程身份 |
| R13-14 | [53.85–55.90](cae-ui-tour.mp4#t=53.85,55.90) | HTTP 客户端写入预检、幂等与旧版本拒绝，删除测试材料并撤权 |
| R13-15 | [55.90–58.40](cae-ui-tour.mp4#t=55.90,58.40) | 关闭桥接拒绝访问，同端口重连并复核会话 |
| R13-16 | [58.40–64.20](cae-ui-tour.mp4#t=58.40,64.20) | 创建作业并选择云端队列，拦截非 HTTPS 地址与过期时间 |
| R13-17 | [64.20–67.65](cae-ui-tour.mp4#t=64.20,67.65) | 等待提交，核对快照并在启动前取消 |
| R13-18 | [67.65–72.90](cae-ui-tour.mp4#t=67.65,72.90) | 短时延迟后启动失败，保留输入和失败记录 |
| R13-19 | [72.90–84.70](cae-ui-tour.mp4#t=72.90,84.70) | 修复运行程序，指定时间启动本地参考计算并核对结果 |
| R13-20 | [84.70–92.45](cae-ui-tour.mp4#t=84.70,92.45) | 改用 LIMS 队列立即提交，取得作业编号后断开监控 |
| R13-21 | [92.45–96.15](cae-ui-tour.mp4#t=92.45,96.15) | 按原编号重新连接，下载场与历史结果，核对未重复提交 |
| R13-22 | [96.15–101.70](cae-ui-tour.mp4#t=96.15,101.70) | 启用本机桥接，独立 stdio 进程复核工具、模型、版本与只读权限 |

视频 SHA-256 为 `984f42783e4b1e73f3d7e92caada93a2e88a2ccc00d5fb76463ac50b53865e99`。

## 对照操作与判定

### 01～07　文件 → 导出或导入 → 部件

菜单参考 Abaqus/CAE 的[文件操作](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dbsfilepopmenu.htm)。分别按 [STEP](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dbsimportpartstep.htm)、[IGES](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dbsimportpartiges.htm) 和[输入文件](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dbsimportpartinp.htm)核对选择文件、命名、属性及适用的缩放选项。转换结束后先看报告，再确认导入。另存报告后可与重开工程的对象对照。

| 文件 | 本次应看到 | 仍需核对 |
|---|---|---|
| [STEP](step.jpg) | 损坏文件拒绝。改选正常文件，回读 1 体、6 面，尺寸 24 × 10 × 10 mm | 统计一致不能证明曲面误差为零 |
| [IGES](scale.jpg) | 原尺寸回读后，导入倍率设为 0.5。变为 12 × 5 × 5 mm，体面数不变 | 装配层级、特征历史、材料和载荷不随几何传递 |
| [INP](mesh.jpg) | 与 ASCII MSH 2.2 之间交换 351 节点和 805 个 C3D4 单元，编号、坐标和连接关系一致。C3D20 被拒绝 | 导出跳过 360 个低维单元。集合、物理组、材料和边界条件需要另建。支持简单 C3D8，录像未覆盖 |

### 08～11　文件 → 宏管理器或运行脚本

按[宏管理器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dbsmanagemacros.htm)核对[创建宏](macro.jpg)、手工新增材料和引用它的截面、停止录制、重新加载、运行。核对工程 macros 目录中的[操作数组](ElasticPair.json)。只读时禁止写入。打开写权限后，让第二项与已有截面[重名](conflict.jpg)，检查第一项也未落库。改名为 Alloy 和 Core，修正材料引用后预检并执行，再[撤销整批创建](undo.jpg)。重放后按对象 ID 更新弹性模量和材料名称，检查截面引用同步变化。

录制提取新增对象的可写字段。运行脚本接受 1～64 项 JSON 操作，最大 256 KiB，支持创建、更新、重命名和删除。只有纯创建批次在版本未变化且有写权限时可撤销。未支持直接执行 Abaqus Python 或 .rpy，也未录制全部修改、视口操作和命令顺序。

### 16～21　作业 → 编辑、提交、监控与重新连接

参照[作业运行模式](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anajobeditorrunmode.htm)核对目标与时间。输入非 HTTPS 云端地址或过去时间应被拦截。选择等待 60 秒，检查[等待日志](waiting.jpg)及输入快照，在启动前终止。再用无效程序延迟 2 秒，确认失败记录仍可查看。改为本地参考程序并指定未来时间，确认自动启动和结果文件。

选择 [C06 队列](queue.jpg)立即提交，获得编号后断开监控，随后按[原编号重连](reconnect.jpg)。[完成后](result.jpg)核对原作业、场结果、历史输出和日志。本次录像作业为 `job_20261224_191304_otj8w5`，首次录制为 `job_20261224_190739_ybch53`。两次独立巡览各提交一次，重连沿用各自编号。复核了服务端和本地的输入、网格、场文件、历史文件及日志字节，见[文件大小及 SHA-256](job.json)。

[本地参考计算](reference.csv)与 [hc_moose-opt](remote.csv) 使用相同输入及网格。长度 1 m，线膨胀系数 10⁻⁵/K，温升 20 K，理论端部位移 0.200 mm。两份末行位移均在 10⁻¹⁰ m 绝对误差内。这里只比较端部位移，未比较全部场值。

本机等待和定时依赖应用持续运行。队列名映射到 LIMS 服务根地址，未测多服务资源分配。主动断开监控保留远端求解，意外断网、应用重启、服务端终止和检查点续算仍待验证。云端须提供兼容 LIMS 的独立 HTTPS 服务，未进行云端实投。

### 12～15、22　MCP 自测

在工具菜单启用本机桥接并运行[只读自测](mcp.jpg)。两个场景均启动独立 stdio 客户端链路，分别核对 10 个对象、版本 9 和 30 个对象、版本 1。[HTTP 联调](http.jpg)通过独立进程执行，界面截图只反映桥接状态。按[断言摘要](checks.txt)复核错误令牌、会话、45 个工具、只读拒绝、写前预检、创建、相同请求重试、旧版本拒绝、删除、撤权、关闭及重连。完成后关闭写权限。

## 复测方法

在仓库根目录构建 gmp_ise 和 gmp_mcp。参考程序需要 Python 环境中的 numpy、meshio 和 netCDF4。以下命令只运行这两个定向用例。未设置 GMP_R13_LIMS 时跳过真实远程提交。需要复现录像时，先将该变量设为获准测试的 LIMS 根地址，并把 GMP_CAE_QUEUES 设为以 C06 为键、同一地址为值的 JSON 对象。实际执行会创建一个远端作业。

```bash
cmake --build build -j4 --target gmp_ise gmp_mcp
export GMP_R13_SOLVER="$PWD/tests/r11_prism_solver.py"
for stage in transfer schedule; do
  out=$(mktemp -d)
  GMP_PART_RECORD=1 GMP_TOUR_REAL_CLICKS=1 GMP_SCREENSHOT_DIR="$out" \
    GMP_TOUR_STEP_FILTER="cae_ui_r13_$stage" ./build/gmp_ise || break
done
```

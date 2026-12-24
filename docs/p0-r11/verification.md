# R11 作业、监控、失败恢复与后处理验收

2026-12-24 · [新版清单](../CAE逐项对标开发与验收清单.md) · [剩余项](../CAE交互改造剩余任务清单.md) · [本机录像](cae-ui-tour.mp4)

**验收结论**　两次远端求解成功，项目重开后可分别打开场结果与时程。已测本地启动失败、人工终止、重新提交。远端取消、断线续接、检查点续算及 Abaqus 同版本实机逐项签收仍待验证。视频按 Git 忽略规则保留在本机，仓库提供截图、输入、网格、CSV 和结果摘要。

## 两次远端实算

| 模型与作业 | LIMS 作业编号 | 末帧平均温度 | 右端平均位移 | 输入与历史输出 |
|---|---|---|---|---|
| Model-A / Heat-20 | `job_20261224_170742_sxm26q` | 313.15 K | 0.200 mm | [输入](Heat-20.i) · [CSV](Heat-20.csv) |
| Model-B / Heat-40 | `job_20261224_170803_rq8hzu` | 333.15 K | 0.400 mm | [输入](Heat-40.i) · [CSV](Heat-40.csv) |

通过本机 LIMS 调度 C06 的 `hc_moose-opt`。两个模型使用相同的[参考网格](bar.msh)，每次提交均有独立目录。分别下载服务端输入、网格、求解日志、Exodus 和 CSV，与应用回传或保存的对应文件逐字节核对，10 项一致。[作业记录](runs.json)保留求解器标识、文件大小、SHA-256 和末行数值。仓库中的输入和 CSV 按工况改名，内容保持原样。

棱柱长 1 m，线膨胀系数 10⁻⁵ K⁻¹，初始参考温度 293.15 K。解析自由伸长为 αLΔT，实测和解析值的偏差均小于 10⁻¹⁰ m。两组都是稳态分析，CSV 的 0 和 1 是初始与最终输出标记，连线不代表真实瞬态响应。仅更改温度变量，未做多步连续加载。

## 本批录像索引

本机录制 79.10 秒，共 1582 帧，1368 × 804，20 fps。按字幕变更帧核对时间。时间从本批 MP4 的零秒算起，和旧总片分开计时。

| 编号 | 起止秒数 | 操作与检查 |
|---|---|---|
| R11-01 | [0.00–5.85](cae-ui-tour.mp4#t=0.00,5.85) | 创建 Heat-20，继续进入作业编辑器，检查本地启动失败 |
| R11-02 | [5.85–10.60](cae-ui-tour.mp4#t=5.85,10.60) | 编辑运行程序，监控本地进程，确认终止并保留日志 |
| R11-03 | [10.60–15.55](cae-ui-tour.mp4#t=10.60,15.55) | 重新提交本地参考算例，检查四面体解与端部解析位移 |
| R11-04 | [15.55–24.80](cae-ui-tour.mp4#t=15.55,24.80) | 改用 LIMS 队列，重新提交 20 K 作业，关闭并重开监控 |
| R11-05 | [24.80–27.35](cae-ui-tour.mp4#t=24.80,27.35) | 核对求解日志、输入文件和独立网格、场与历史输出 |
| R11-06 | [27.35–33.70](cae-ui-tour.mp4#t=27.35,33.70) | 复制模型，隔离原作业，将第二模型的温升改为 40 K |
| R11-07 | [33.70–47.80](cae-ui-tour.mp4#t=33.70,47.80) | 写入 Heat-40 输入，提交第二次远端分析，核对位移加倍 |
| R11-08 | [47.80–52.75](cae-ui-tour.mp4#t=47.80,52.75) | 独立启动 MCP，核对工具、工程会话、作业及模型版本 |
| R11-09 | [52.75–54.00](cae-ui-tour.mp4#t=52.75,54.00) | 重开工程，从作业管理器打开 Heat-40，核对场结果来源 |
| R11-10 | [54.00–57.45](cae-ui-tour.mp4#t=54.00,57.45) | 切换初始帧、末帧和位移等值线，查看末帧变形及右端位移时程 |
| R11-11 | [57.45–60.25](cae-ui-tour.mp4#t=57.45,60.25) | 叠加位移矢量箭头，关闭后恢复未变形轮廓 |
| R11-12 | [60.25–65.65](cae-ui-tour.mp4#t=60.25,65.65) | 在视口拾取节点、选取路径两点并绘制沿程 XY 曲线 |
| R11-13 | [65.65–68.15](cae-ui-tour.mp4#t=65.65,68.15) | 切换至 Model-A 的 Heat-20，检查数据库、场文件和时程同步 |
| R11-14 | [68.15–73.40](cae-ui-tour.mp4#t=68.15,73.40) | 跨模型比较，拒绝错误单位，再以米核对共同时间点与差值 |
| R11-15 | [73.40–79.10](cae-ui-tour.mp4#t=73.40,79.10) | 独立启动 MCP，核对工具、工程会话、作业及模型版本 |

视频 SHA-256 为 `7fc1ae55aa3282843f741f101c4fefb3c287af4f1a33f87dd7c82dc230752ea4`。

## 对照操作与判定

1. 按 [Abaqus 作业编辑器](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-anajobmaneditor.htm)及[提交方式](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anajobeditorrunmode.htm)核对。进入作业模块，打开作业管理器，创建、命名、选择模型、继续。编辑描述和提交目标。确定后为 Created。提交前检查模型和输出，保存独立快照。失败后编辑并重新提交。每次重提在历史行保留上一次的状态、命令设置和文件。
2. 按 [监控](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-anaconcmonitor.htm)和[终止](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-anajobmankillbtn.htm)核对。关闭监控后任务继续。重新打开应显示同一编号，完成后核对日志、非线性残差、输入和数据页。稳态求解没有的增量信息显示为横线。终止本地进程需确认，失败和终止不能打开本次结果。重新提交从当前模型重新计算。若已取得远端编号后轮询或下载中断，可在监控中重新连接原编号。未取得编号时先查服务端，避免重复提交。
3. 按[可视化](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-visconcepts.htm)及[路径 XY](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-pathconceptgeneratexy.htm)核对。点击结果，切换初始和末帧，主变量选位移，变形系数设为 150，核对矢量与图例。关闭变形后在探针页拾取节点，改选路径点，依次点两处并绘制 XY。横轴为所选点的累积距离，纵轴为当前场值或矢量模。清除后切换数据库，模型名、作业名、文件和曲线应同时变化。
4. 工况对比选不同模型、同一变量 `ux_right`。输入 mm 必须阻止计算，输入 m 后得到两行，末行 B − A 为 0.0002 m。跨模型需要一致的单位合同。界面只比较相同时刻，无插值或自动换算。内置单位映射覆盖本例的位移、温度与应力，其他变量仍须人工确认。
5. 两次从交换窗口启动独立 `gmp_mcp` 进程，核对握手、工具、会话、模型对象与版本。Model-B 读回 26 个对象，切回 Model-A 读回 31 个。温升变更使用隔离的原生 RPC，覆盖只读拒绝、预检不落库、授权写入、幂等回放、旧版本拒绝和撤权，再用界面回读 40 K。此处未通过外部 MCP 客户端写入。

## 关键画面

| 场景 | 画面 |
|---|---|
| 创建、失败与恢复 | [编辑器](editor.jpg) · [失败日志](failure.jpg) · [本地重提](local.jpg) |
| 远端作业 | [监控](monitor.jpg) · [快照](files.jpg) · [温升](temperature.jpg) · [第二次求解](second.jpg) |
| 后处理 | [矢量与位移](vectors.jpg) · [路径](path.jpg) · [对比](compare.jpg) · [MCP](mcp.jpg) |

## 复测方式

运行环境为 macOS、Qt 6、Gmsh、VTK 和已启动的 LIMS。确认 LIMS 的健康检查包含 hc_moose-opt。第一段会向所配置的 LIMS 提交两个真实算例。只重看结果可将 GMP_R11_PROJECT 指向包含 .work 目录的已有 R11 工程并单跑第二段。未设置相关环境变量时，普通巡览不触发远端提交。

```bash
cmake --build build -j4 --target gmp_ise gmp_mcp
work=$(mktemp -d /tmp/gmp-r11.XXXXXX)
python3 -m venv "$work/venv"
"$work/venv/bin/python" -m pip install numpy scipy meshio netCDF4
export PATH="$work/venv/bin:$PATH"
export GMP_R11_SOLVER="$PWD/tests/r11_prism_solver.py"
export GMP_R11_LIMS=http://127.0.0.1:8200
export GMP_TOUR_REAL_CLICKS=1 GMP_PART_RECORD=1 GMP_SCREENSHOT_DIR="$work"
GMP_TOUR_STEP_FILTER=cae_ui_r11_dispatch ./build/gmp_ise
export GMP_R11_PROJECT="$work/R11.gmp.yaml"
GMP_TOUR_STEP_FILTER=cae_ui_r11_post ./build/gmp_ise
python3 tools/encode_part_ui_tour.py "$work" --batch R11 --output "$work/cae-ui-tour.mp4"
```

两条定向巡览均通过。另对提交前校验顺序运行 `cae_p1c_jobs` 回归，拦截不完整模型，历史两组结果切换及结果树重开通过。未运行全量巡览。录像使用 Qt 合成点击、控件赋值和实际窗口采帧，按两个测试场景合并。时间索引适用于本次文件，重录时服务器排队时长会改变。

[本地参考程序](../../tests/r11_prism_solver.py)只服务于 M2 自由热膨胀测试。读取实际输入和 Gmsh 线性四面体网格，组装线弹性刚度矩阵、施加热应变和对称边界，求解后逐节点核对解析位移。20 K 结果为 0.0002 m，中间输出按线性比例生成。它未加入产品求解器列表。两组远端证据均来自实际 MOOSE 进程。

## 尚待签收

- 本批改造覆盖已列流程。编辑器提供本机进程、MPI 和 LIMS 队列，尚缺 Abaqus 的其他提交设置、资源页、原生作业文件标签及多队列调度。未验证云端、Windows 打包环境、远端取消或断网恢复。
- 使用 Exodus 和 CSV，尚无原生 ODB 和检查点重启动。路径按点连接，未实现任意截线插值。能量、接触压力、单元质量联动、大型场结果异步加载与取消、多视口并排及复杂单位换算待补。完整日志保存在作业目录，界面文本预览限前 1 MiB。
- 需使用同语言、同版本 Abaqus/CAE 实机逐项对照控件、布局、默认值、键鼠、取消与返回行为，再由客户签收。下一批 R12 处理通用体验，R13 处理互通、调度和自动化。

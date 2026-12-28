# E06BA · 作业类型与恢复分析

[分段实录](index.html) · [定向检查与 MCP](checks.txt) · [正常位移](normal.csv) · [续算位移](resumed.csv)

## 从作业编辑器恢复

1. 选择作业 → 编辑 → 作业名称，进入“提交”页。新作业默认完整分析。用本地热膨胀参考算例先完整计算一次，再以附加参数 `--interrupt` 重新提交。程序写完位移检查点后退出，监控显示 Failed。这个参数仅用于参考程序。
2. 返回管理器，编辑同一作业。空检查点不能启用“恢复分析”。还原检查点，选择恢复，核对原程序、进程数及检查点目录。取消应保持原设置。确定只保存恢复意图，管理器的“写入输入”应禁用。
3. 在隔离副本中向原快照输入追加一行，再提交，必须拒绝。还原文件后提交，先选否，再提交并确认。检查沿用原快照、生成独立日志，完成后可以再次写入。MCP 只读自测应保持模型版本不变。
4. 从仓库根目录运行 `python3 tools/verify_cae_results.py compare docs/p0-e06ba/normal.e docs/p0-e06ba/resumed.e --rtol 1e-9 --atol 0`。需要 NumPy 和 netCDF4。对照两份 CSV，20 K 温升的末端位移应为 0.0002 m。九帧是线性载荷系数，无法代表生产瞬态过程。
5. 在 macOS 源码构建中复跑时，确保 PATH 中的 python3 安装了 NumPy、SciPy、meshio 和 netCDF4。使用全新目录执行 `GMP_R11_SOLVER="$PWD/tests/r11_prism_solver.py" GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_recovery GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise`。

## 双端对照与边界

[Abaqus 作业类型](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anajobeditortype.htm)将 Recover 限定在提前终止的 Explicit 作业。请在许可环境使用可恢复的 Explicit 模型，记录 Job → Edit → Submission → Job Type → Recover → OK → Submit 以及恢复前后帧。另查 Standard 限制。Restart 使用先前保存的数据启动分析，需单独验证。

本机走 [MOOSE 的恢复参数](https://mooseframework.inl.gov/moose/application_usage/restart_recover.html)，使用参考程序保存和重读位移。生产复验需启用 [Checkpoint](https://mooseframework.inl.gov/moose/source/outputs/Checkpoint.html)，同版本求解器用两个独立目录分别完整计算和中断恢复，对照日志中的实际步号和结果文件。界面仅筛查非空候选项，具体检查点及其完整性由求解器判定。生产 MOOSE、远程队列续算、Windows、Abaqus 实机及 Restart 仍待验。

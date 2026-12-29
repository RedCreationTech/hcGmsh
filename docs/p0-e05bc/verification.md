# E05BC · 从上一步的接触压力开始线性改变摩擦

[逐步实录](index.html) · [瞬时对照工程](History.gmp.yaml) · [斜坡实算工程](Balance.gmp.yaml) · [网格](bar.msh) · [输入](model.i) · [十帧场值](field.e) · [支座反力](history.csv) · [求解摘要](solver.txt) · [自测记录](checks.txt)

对照 Abaqus/Standard 的[分析中改变摩擦属性](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEITNRefMap/simaitn-c-friction.htm)和[分析步默认变化方式](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEANLRefMap/simaanl-c-over.htm)。在相互作用编辑器更换接触属性，再用分析步的默认变化方式控制过渡。接触压力随增量变化，起始系数由上一分析步结束时每个点的压力决定。

## 操作与预期

把示例复制到可写目录，保留隐藏的 .work 子目录。两个工程均包含 Push、Reverse、Release，持续时间依次为 4、4、1 秒。先打开瞬时对照工程。

1. 第 1～4 步。在相互作用属性管理器编辑 Steel，核对系数列为 0.1、0.18、0.3，压力列为 0、1000、2000。PairA 的主面为 Base，两个从面为 SecondaryA 和 SecondaryB。示例已在 Reverse 切换至 Glide，可先恢复传递再编辑该格，选 Glide，检查 Release 仍显示已传递。
2. 第 5～7 步。分析步管理器启用连续求解和按步切换。编辑 Reverse → 其他，选“在分析步内线性变化”，取消后重开应保持瞬时。再选线性变化并确认，重开核对。
3. 第 8～10 步。预览连续输入，输出请求应同步到 4 和 8 秒。相互作用页查看 pressure_snapshots = '4'、四秒周期和扩展提示。重复生成只注册一次，去掉按步修改后应清除快照及两个时钟。
4. 第 11～15 步。另存并重开，核对作业摘要含 Glide、0.08 和 GmpContact。实录通过临时加载扩展的 Linux 节点计算。未配置扩展时可直接打开随附场文件和反力表复查。
5. 第 16～25 步。看左、右固定端的水平反力曲线和接触压力场，按下表复核滑移和卸载。第 26 步用 MCP 读取两个属性、同一接触对的步修改记录和 Reverse 的变化方式。

## 逐点复算

第 4 秒记录各点压力 p₄，由 Steel 线性插值得到 μ₄，超出表端点用端值。第 4～8 秒用 μ = μ₄ + (0.08 − μ₄) × (t − 4) / 4。压力为正时，切向乘子合力除以法向乘子为摩擦比，滑移点应达到 μ，粘着点允许低于 μ。卸载后检查乘子归零。

| 时间（秒） | 观察点 | 滑移点摩擦比 | 水平反力 |
|---|---|---|---:|
| 4 | 左支座 | 0.223177～0.300000 | −454.960233 |
| 5 | 左支座 | 0.187383～0.245000 | −373.212006 |
| 6 | 右支座 | 0.113131～0.117232 | 24.679309 |
| 7 | 右支座反向滑移 | 0.096565～0.098616 | 146.727844 |
| 8 | 左支座 | 0.080000 | 31.625184 |
| 9 | 两侧卸载 | 不计算 | 约为零 |

## 求解端临时加载和复测

[扩展源码](../../solver/contact/GmpContact.C) · [构建脚本](../../solver/contact/build.sh)。在 Linux 求解节点激活构建 hc_moose-opt 时使用的 libMesh 环境。以下命令从解包根目录执行，MOOSE_DIR 和求解器路径按本机设置。保留原始验收数据，计算写入临时目录。

```bash
export MOOSE_DIR="$HOME/hcMooseApp/moose"
work=$(mktemp -d)
bash solver/contact/build.sh "$work/lib"
cp docs/p0-e05bc/{model.i,bar.msh} "$work/"
(cd "$work" && MOOSE_LIBRARY_PATH="$work/lib" "$HOME/hcMooseApp/hc_moose-opt" -i model.i)
cp "$work/model_field_exodus.e" "$work/field.e"
cp "$work/model_history_csv.csv" "$work/history.csv"
PYTHONPATH=tests python3 -B -c 'import sys
from verify_continuous_main import Path, check_pressure_start
check_pressure_start(Path(sys.argv[1]), Path("docs/p0-e05az"))' "$work"
```

Python 需 NumPy 和 netCDF4。只检验随附结果时，将最后一条命令的参数改为 docs/p0-e05bc。检查 10 帧、8 个接触点、两支座三向反力和整体平衡，并和瞬时切换算例 E05AZ 比较前五帧与第八秒。在开发构建中可运行 `ctest --test-dir build -R '^gmp_native_input$' --output-on-failure` 核对输入投影。

**验证范围**为 138 节点、MOOSE 4bce02d91b、单进程三维拉格朗日接触。未改动计算服务。无扩展时输入检查会报告 GmpStepFriction 未注册。常数起点和瞬时变化可直接使用原生对象。连续两次换表仅验输入投影。压力表间实算、多进程、断点恢复、换面、Windows 与 Abaqus 实机对照仍待验证。

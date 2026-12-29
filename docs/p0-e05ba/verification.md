# E05BA · 在分析步内线性改变接触摩擦

[逐步实录](index.html) · [瞬时对照工程](History.gmp.yaml) · [斜坡实算工程](Balance.gmp.yaml) · [网格](bar.msh) · [求解输入](model.i) · [十帧场值](field.e) · [支座反力](history.csv) · [求解摘要](solver.txt) · [自测记录](checks.txt)

对照 Abaqus/Standard 的[分析步默认变化方式](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEANLRefMap/simaanl-c-over.htm)与[分析中改变摩擦属性](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEITNRefMap/simaitn-c-friction.htm)。在相互作用管理器更换接触属性，在分析步编辑器的“其他”页选择默认变化方式。手册把单独指定摩擦幅值列为输入文件功能，本轮沿用 CAE 的步级设置。

## 操作与预期

复制本目录并保留隐藏目录 .work。使用副本操作。两个工程均含 Push、Reverse、Release，持续时间为 4、4、1 秒。两者的属性和时间历史相同，Reverse 的默认变化方式不同。History 工程用来复核瞬时输入，实际连续计算使用 Balance 工程。

1. 第 1～3 步。打开 History.gmp.yaml，在相互作用管理器核对 PairA 的 Push 格。主面为 Base，从面为 SecondaryA 和 SecondaryB，Steel 的摩擦系数为 0.2。要重做修改，可先将 Reverse 格恢复传递，再编辑该格选 Glide，系数为 0.08。Release 应显示“已传递”。分析步管理器勾选连续求解和按步切换。
2. 第 4～6 步。选 Reverse，点编辑 → 其他。默认载荷随时间的变化为“瞬时”。选“在分析步内线性变化”，取消后重开应保持瞬时。再次选线性变化并确认，重开应保留选择。
3. 第 7～9 步。查看连续输入预览。输出请求应在第 4 和第 8 秒同步。相互作用中的 now 是本次增量的目标时刻，clock 为上次收敛时刻。卸载步继续使用 0.08。保存重开，检查从面和属性引用。
4. 第 10～13 步。创建完整分析作业，摘要应显示 Reverse 使用 Glide 并线性变化。提交后检查初始帧及九个收敛增量。
5. 第 14～23 步。切换法向压力、水平位移和支座反力，按下表核对各帧。粘着点的切向乘子模长与法向压力之比可以低于摩擦系数，达到滑移极限的点才应相等。
6. 第 24 步。独立启动 MCP，核对工程、作业、步标识与接触引用。Reverse 的 _cae_force_ramp 应为真。

| 秒 | 摩擦系数 | 检查对象 | 水平反力 |
|---|---|---|---|
| 4 | 0.20 | 左支座 | -369.513183 |
| 5 | 0.17 | 左支座 | -314.046799 |
| 6 | 0.14 | 右支座 | 70.122140 |
| 7 | 0.11 | 右支座 | 142.451156 |
| 8 | 0.08 | 左支座 | 31.625184 |
| 9 | 0.08 | 两侧卸载 | 约为零 |

## 独立复测

在仓库根目录使用安装了 NumPy 和 netCDF4 的 Python。按节点坐标区分两侧，计算每帧八处摩擦比值与反力平衡。第 8 秒两个算例同为全反向滑移且系数相同，故只比较该帧三向反力。E05AZ 的起始属性为压力表，不能用它衡量其他帧仅由斜坡造成的差异。

```bash
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
PYTHONPATH=tests python3 -B -c "from verify_continuous_main import Path, check_friction_ramp; check_friction_ramp(Path('docs/p0-e05ba'), Path('docs/p0-e05az'))"
```

## 边界

本轮实算覆盖持续有效的三维拉格朗日库仑接触，常数变为常数。常数到压力表已做输入投影测试，仍待数值验证。若起点是压力表，求解器需要上一分析步结束时每点的摩擦系数。当前函数接口只传当前压力和滑移速度，因此阻止此类线性变化，仍可选择瞬时。其他约束算法、停用再接触、改换接触面及 Windows 和 Abaqus 双端对照仍待验收。

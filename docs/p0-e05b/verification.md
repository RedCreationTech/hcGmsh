# E05B · 跨步载荷、边界条件与幅值时间

[逐步实录](index.html) · [MCP 与输入摘要](checks.txt) · [三步输入](model.i) · [参考解](reference.txt) · [配套网格](../../tests/fixtures/cae/bar.msh) · [清单](../CAE现有交互补齐清单.md)

## 界面复测

1. 创建 Loading，周期 2。创建表格幅值 Ramp，选择“分析步时间”，输入 (0,0)、(1,1)、(2,0.5)。为实体施加体力 12，引用 Ramp。复制为 Holding，周期 2。
2. 在载荷管理器编辑 Holding 列，仅此步将体力改成 24，幅值改为恒定。单步预览中 Loading 应保留 12 和 Ramp，Holding 为 24。修改、停用与恢复由状态格传递，参照 [Abaqus 跨步编辑](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-intstepmodify.htm)。
3. 在分析步管理器打开“连续求解”。仅合并时不同设置仍会拦截。再勾选“按管理器切换载荷与边界条件”，打开“逐步输入预览”并选“预览连续求解输入”。检查载荷页的两份定义、分析过程页的两个时间窗和总时长 4。管理器不新增载荷副本。重开后连续输入须保持一致。
4. [分析步时间与总时间](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEPRCRefMap/simaprc-c-amplitude.htm)只在按步切换模式中区分。新建表格默认按步计时，继承时保持定义步的末值，修改时从该步开始计时。总时间表格保持全程坐标。旧文件未记载时间基准时按总时间处理。解析表达式仍按总时间使用。
5. [MOOSE TimePeriod](https://mooseframework.inl.gov/source/controls/TimePeriod.html) 在初始化和增量结束时决定下一增量的活动对象，步边界加入同步时间。模型使用同一个 Transient 执行器，不重置位移场。未切换的全分量压力可沿用，按步修改全分量压力动作、切换分析过程、修改增量策略或未映射的相互作用会拦截。以上选项是本端求解器设置，未获双端逐屏签收。

## 独立三步计算

界面实录以体力示范。另用相同生成路径导出附带的热膨胀杆件输入，在仓库根目录执行以下命令。目录须为空，Python 环境需要 NumPy、SciPy 和 meshio。

```sh
mkdir -p /tmp/e05-case
cp tests/fixtures/cae/bar.msh /tmp/e05-case/
./build/gmp_native_input_test --write-e05 /tmp/e05-case/model.i
python3 tests/e05_step_response.py /tmp/e05-case/model.i
```

参考程序从生成文件读取时间窗、幅值、材料及边界，在 805 个线性四面体上逐增量解三维弹性方程。逐节点核对轴向位移，逐单元核对应力，再查端面合力。热膨胀系数 1e-5/K，温升 20 K，杆长 1 m，弹性模量 30 GPa。

| 时间 | 右端状态 | 右端位移 mm | 平均轴向应力 MPa |
|---|---|---:|---:|
| 1、2 | 线性加载 | 0.2、0.4 | 0、6 |
| 3、4 | 改为指定位移 | 0.1、0.1 | −3、−3 |
| 5、6 | 停用，恢复自由热伸长 | 0.2、0.2 | 0、0 |

## 节点 138 实算与结果复验

LIMS 转发到 node138，作业 `job_20261227_091143_ng3w2k` 的终态为 succeeded。hc_moose-opt 版本 2a51c4ece4，MOOSE 4bce02d91b。求解日志显示 6 次收敛。下载 [时程 CSV](history.csv)、[场结果 Exodus](field.e) 和 [核验程序](../../tests/e05_step_response.py)。在仓库根目录执行以下命令，需要额外安装 netCDF4。

```sh
python3 tests/e05_step_response.py /tmp/e05-case/model.i --csv docs/p0-e05b/history.csv --exodus docs/p0-e05b/field.e
```

核对六个非初始帧的右端位移与平均轴向应力，并逐帧检查 351 个节点的三向位移、805 个单元的三个正应力分量。位移最大绝对误差 1.419e−14 m，正应力最大绝对误差 0.02278 Pa，限值分别为 1e−10 m 和 0.1 Pa。端面合力在本机独立解中核对，远端未输出反力。此次未检验非线性内部状态、接触和转动自由度。

| 文件 | SHA-256 |
|---|---|
| model.i | `7be885eb378167bacd3c7fd03587f22b79d9d8bd8b5f90085d0a87e1e9f5833b` |
| bar.msh | `8b567f564b3c3f7131acd1987e3e3e312fcb0000f3c5ea19f3af92649aa54aed` |
| history.csv | `f44bed12a8a291b626a6e8203b53c8f4d5141a8fb83acc7fe31a069ac749ff6e` |
| field.e | `ecfaac2f1b081d8aefd2ba05b961a84f0076112bfb4e2854851ea1635d1591b7` |

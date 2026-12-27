# E05C · 节点拾取、集中力与力矩平衡

[操作实录](index.html) · [GUI 与 MCP 回执](checks.txt) · [验算输出](balance.txt) · [清单](../CAE现有交互补齐清单.md)

## 界面验收

1. 载荷模块中选择创建载荷，选分析步、机械、集中力。选实体，在视口单击节点，中键完成。核对当前节点编号，可在编辑页改正编号。输入 9000 应被拒绝，改为 5，CF3 填 −12，未填分量为零。
2. 按 [Abaqus 集中力编辑器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorsconcforce.htm) 核对 CF1、CF2、CF3。再建 Corner，节点 7，输入 120、无效文本、30，确认有提示。改为 120、−20、30，保存重开后复核三个分量。单个载荷在管理器中占一行。
3. 按 [Abaqus 力矩编辑器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorsmoment.htm) 核对 CM1、CM2、CM3。当前三维实体只有平移自由度，需指定第二节点以形成力偶。用节点 5、6 和 CM3=20 检查不垂直拦截，改为节点 5、1，应生成方向相反的两个 20 N 力。旧工程的单方向定义重开时映射到对应分量。
4. 载荷使用全局坐标和恒定分量。尚不支持局部坐标系、分析场、跟随转动、任意节点集或真实转动自由度。等效力偶的局部应力和直接作用于转动自由度的力矩有区别。按 [MOOSE 点源参数](https://mooseframework.inl.gov/source/dirackernels/ConstantPointSource.html) 启用找不到点时报告错误。重复生成与删除后核对 DiracKernels 和时间控制数量。

## 138 实算

为单独检查平衡，下列算例与上方界面用例分开运行。使用 [杆件网格](../../tests/fixtures/cae/bar.msh) 和 [输入](model.i)，左端三向固定，右端加载。作业 `job_20261227_091642_wn6urh` 经 LIMS 路由至 node138，hc_moose-opt 版本 2a51c4ece4，终态 succeeded。下载 [CSV](history.csv)、[Exodus](field.e) 和 [核验程序](../../tests/e05_point_balance.py)。

| 时间 | 施加的载荷 | 固定端反力 N | 固定端关于原点的反力矩 N·m |
|---|---|---|---|
| 1、2 | 节点 7，力 (120, −20, 30) N | (−120, 20, −30) | (−2.5, 24, 26) |
| 3、4 | 节点 7 和 5，CM3=0.5 N·m | (0, 0, 0) | (0, 0, −0.5) |
| 5、6 | 卸载 | (0, 0, 0) | (0, 0, 0) |

第二步力臂沿 Y 方向长 0.05 m，两端 X 向力分别为 −10 和 10 N。逐节点核对载荷残量，用固定端节点坐标与反力的叉积求和，同时核对 CSV 中的反力与卸载后全场位移。最大合力不平衡为 5.515e−10 N，最大力矩不平衡为 7.29e−9 N·m，两项限值均取 1e−6。

在仓库根目录运行下列命令，需要 Python、NumPy、netCDF4。第一条使用已下载数据，无需启动远端作业。后二条可选，用新目录复核生成输入。

```sh
python3 tests/e05_point_balance.py docs/p0-e05c/history.csv docs/p0-e05c/field.e
./build/gmp_native_input_test --write-e05c /tmp/e05c-new.i
cmp /tmp/e05c-new.i docs/p0-e05c/model.i
```

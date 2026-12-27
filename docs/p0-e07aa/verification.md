# E07AA　联动视口的公共变量与场输出同步

[20 段实录](index.html) · [变量清单](common.csv) · [视口读数](linked.csv) · [曲线样本](history.csv) · [测试记录](checks.txt)

## 对照数据

打开[两模型归档工程](../p0-e06d/linked.gmp.yaml)。本例只读取三个已经完成的作业。两份作业都叫 Run，请同时核对模型名。场变量按 VTK 节点数组列出，`disp_` 是三分量位移，`resid_` 是三分量残差。表中温度为末帧值。

| 视口 | 模型 / 作业 | 节点场变量 | 历史变量 |
|---|---|---|---|
| 1 | Thermal / Run | [位移、温度 313.15 K](../p0-e05b/field.e) | [T_mean、sxx_mean、ux_right](../p0-e05b/history.csv) |
| 2 | Mechanical / Run | [位移、温度 293.15 K、残差](../p0-e05c/field.e) | [前三项及三个方向的左侧反力](../p0-e05c/history.csv) |
| 3 | Mechanical / Push | [位移、残差](../p0-e07d/field.e) | [左右反力和端点位移](../p0-e07d/history.csv)，没有与前两库同名的历史列 |

三个库都有位移场，但历史变量交集为空。排除视口三后，两个 Run 有三个同名历史变量。**公共列表只筛选名称，绘制和保存始终读取当前作业的数值。**

## 逐段验收

| 片段 | 操作 | 预期结果 |
|---|---|---|
| [01～03](index.html#E07AA-01) | 作业管理器打开 Thermal / Run，在垂直平铺中依次加入 Mechanical / Run、Push。激活视口二，结果 → 场输出 | 三个视口末帧分别为 F6、F6、F4。主变量列表中有温度、位移和残差。未联动时公共变量复选框不可用 |
| [04～05](index.html#E07AA-04) | 视口 → 联动视口管理器。启用联动，仅勾选场输出。工具栏打开场输出，点温度后勾选仅显示联动视口的公共变量。切到变形变量和符号变量，限定单元形心 | 三库公共节点场只剩位移。筛选本身不改变绘图。单元形心没有可用符号，应用和确定禁用，改回节点后恢复 |
| [06～07](index.html#E07AA-06) | 主变量关闭筛选，选 T 并应用。再勾选筛选，在管理器里尝试排除第三个视口后取消。最后取消场输出对话框 | 前两库分别显示各自温度，第三库仍显示位移。管理器取消后仍按三库筛选。场输出取消保留先前已应用的温度 |
| [08～09](index.html#E07AA-08) | 保持场输出窗口打开，排除再纳入视口三。应用位移。关闭场输出联动，仅将视口二改为 T。重新联动并再次确定 T | 排除后共有温度和位移，纳入后只剩位移。即使视口二已经显示 T，再次确认也会让视口一显示本库温度。视口三保持原图 |
| [10～11](index.html#E07AA-10) | 结果 → 历史输出。选 left_reaction_x 后勾选公共变量，再排除第三个视口 | 三库交集为空，清除隐藏选择，禁止绘制和另存为。排除后恢复三个公共变量，反力不会被保留 |
| [12～13](index.html#E07AA-12) | 点击名称过滤器旁的问号，输入 `*_mean`，改为 `left*`，再清空。关闭场输出同步但保留视口联动 | 列表依次有两项、零项、三项。关闭场输出同步不改变历史变量交集 |
| [14～15](index.html#E07AA-14) | 巡览暂时移走视口一的历史副本，在视口二将 ux_right 另存为。随后用临时表头模拟视口一的同名实部和虚部，重选公共变量 | 文件不可用时停止保存，提示视口一。复数列与实数列不匹配，列表仅保留 T_mean 和 sxx_mean。故障注入只操作临时目录 |
| [16～17](index.html#E07AA-16) | 恢复历史副本，选择 ux_right，另存为 Right。重新纳入视口三后关闭筛选 | Right 有七点。第 2 秒约为 1.598×10⁻⁶ m，来自 Mechanical / Run。三库交集再次为空，关闭筛选后当前作业有六项 |
| [18～19](index.html#E07AA-18) | 排除视口三，工具 → XY 数据 → 创建 → 结果数据库历史输出。开启公共变量，依次多选 ux_right 和 T_mean 并绘制 | 视口二绘制两条临时曲线，顺序与选择一致，另存的 Right 保留。每条曲线均有七个时刻。两变量量纲不同，按曲线样本核对 |
| [20](index.html#E07AA-20) | 交换 → MCP 只读自测 | 作业编号与归档一致，跨模型后旧会话失效。当前 Mechanical 模型的两个作业可回读，模型修订号未因筛选而改变 |

## 可重复验证

从仓库根目录运行。解压总包后，安装 Python 3 及 NetCDF 的 `ncdump` 即可单独运行最后一行。[复算脚本](../../tests/verify_common_outputs.py)复用[归档读取函数](../../tests/verify_linked_fields.py)，按三个源文件重建节点变量和历史列交集。比较 21 组列表、21 组视口末帧读数及 21 个保存或临时曲线样本。位移极值在两个 Run 中读 X 分量，在 Push 中读 Z 分量。体内节点与所有场分量未逐点比对。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e07_common_outputs GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
python3 -B tests/verify_common_outputs.py
```

## 手册依据与待验范围

Abaqus/CAE 2025 的[历史输出读取](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypreadhistory.htm)给出两个入口、名称过滤、联动公共列表和当前视口绘制流程。[联动视口](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-cnvlinkoptions.htm)说明场输出只同步到具有该变量的数据库。场输出对话框的公共变量开关是本项目扩展，仍需实机确认对应位置。

本轮在 macOS 使用归档 Exodus 和 CSV。历史公共项按完整列名、时间或频率轴、实数或复数表示比较。名称相同不保证物理单位相同，未执行跨单位换算。真实 ODB 的位置描述、截面点、跨单位时间同步及 Windows 与 Abaqus 双端一致性仍待核验。

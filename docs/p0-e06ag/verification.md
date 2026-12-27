# E06AG　结果显示组和会话保存

[16 段实录](index.html) · [运行记录](checks.txt) · [显示组定义](groups.xml) · [逐点读数](groups.csv) · [转换结果](odb.e)

在可视化模块中，先决定要保存的是当前画面还是列表所选对象，再决定是否需要下次启动时复用。显示组仅控制可见范围，原始输出数据库保持只读。

## 按录像复测

在本机使用[双实例模拟数据](../p0-e06o/demo.odb.mock.json)和[模拟读取器](../../tests/odb_fixture_launcher.py)，归档作业使用[样例工程](../p0-e06n/domains.gmp.yaml)与[配套场](../p0-e06n/domains.e)。录像由 macOS 定向巡览驱动，含 Qt 控件点击、程序选帧、工程重开和 MCP 回读。模拟文件不能直接在 Abaqus 中打开。样例工程只包含归档作业，未配齐可提交的前处理模型。录像左侧的“工作流阻塞”提示针对该工程，本次仅检查已有结果。

| 片段 | 操作 | 预期结果 |
|---|---|---|
| [01～02](index.html#E06AG-01) | 文件 → 打开，选只读模拟库。选 Load 步 0.5 和 TEMP，工具 → 显示组 → 创建。选部件实例，输入 W* | 两个实例共 16 点。列表中只列出 West-1，过滤列表不会隐藏画面中的 East-1 |
| [03～04](index.html#E06AG-03) | 选 West-1，替换，另存为 West。清空过滤，改选 East-1，选择另存为 East | 画面仍为西侧 8 点。West 存当前视口，East 存列表选择 |
| [05～06](index.html#E06AG-05) | 添加东侧，与东侧相交，切至 Load 末帧。全部 → 异或。再添加东侧并移除西侧 | 依次看到双侧、东侧、换帧后的东侧、西侧，最终为东侧。以东侧首点为例，TEMP 从 292 到 294，U3 从 0.025 到 0.05 |
| [07～09](index.html#E06AG-07) | 工具 → 显示组 → 管理器。绘制 West，添加 East，在下方移除 East。复制 West，重命名为 Pair，编辑并添加 East-1，确定。再次编辑并移除 West-1，取消 | 移除绘制实例仍保留定义。Pair 包含两侧。第二次编辑预览只有东侧，取消后恢复 16 点 |
| [10](index.html#E06AG-10) | 绘制 West，新建视口后在新视口绘制 East，来回切换并关闭新视口 | 新视口初始继承 West，两视口随后各自保留一侧，关闭后原视口仍为 West |
| [11～13](index.html#E06AG-11) | 文件 → 保存会话对象 → 文件（XML），勾选对象下的显示组。尝试加载同名组并取消，再加载截断的 XML。删除所有组后从完整 XML 加载并绘制 East | XML 包含 West、East、Pair。冲突和损坏均保留原图及定义。删除后显示两侧。加载后可单独绘制东侧 |
| [14～15](index.html#E06AG-14) | 保存会话对象 → 模型数据库，另执行文件 → 保存。清空会话组，重开工程，文件 → 加载会话对象 → 模型数据库。打开实例顺序相反的模拟库，绘制 West、Pair | 重开后显式加载和绘制。West-1 已移到右侧，West 仍命中该实例，Pair 显示两侧 |
| [16](index.html#E06AG-16) | MCP 回读与交换面板只读自测 | 重开后重新取得会话，归档作业 example_domains 的标识和参数一致。只读操作未改变会话修订号，当前帧为 Load 0.5 |

## 可重复的检查

在已构建的仓库根目录执行下列命令。独立复算也可在解压后的总包根目录运行最后一行。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_groups GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
python3 -B tests/verify_result_groups.py
```

[复算脚本](../../tests/verify_result_groups.py)用样例步幅、实例序号和局部节点次序重建坐标与场值。对照 22 个状态的 224 条节点记录，检查无重复或缺点，逐点比较 TEMP、U3，并解析 XML 确认三组的成员。此处没有提交求解。

## 手册依据及差距

- 依据 Abaqus [创建和编辑显示组](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dgphlpcreate.htm)、[布尔运算](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgpcreateboolean.htm)和[管理器绘制](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-dgphlpplot.htm)。本轮以部件实例为单位，按名称匹配，多个组显示并集。运算为空时提示并保留原图。后续需补充节点、单元、集合、表面及视口拾取、分组独立显示样式。普通 Exodus 的单元块入口尚需另测。
- 依据[保存会话对象](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dbssessionobjectssave.htm)与[文件菜单](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dbsfilepopmenu.htm)。本轮仅保存组定义，不自动恢复已绘制状态。工程指 GMP 工程，XML 使用 GMP 自有格式，不支持与 Abaqus 会话 XML 互换，未开放 ODB 写入。
- Windows 与 Abaqus 双端需使用有许可的真实 ODB，按同一组实例名、同一步帧核对成员、场值及跨会话加载。记录版本、缩放、重排前后画面和关闭后文件占用。模拟库通过仅证明所列本机路径。

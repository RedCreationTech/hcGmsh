# E06AI　节点、节点集和单元混合显示

[18 段实录](index.html) · [运行记录](checks.txt) · [逐点读数](nodes.csv) · [显示组定义](groups.xml) · [转换场文件](odb.e)

在可视化模块选择 **工具 → 显示组 → 创建 → 节点**，右侧可按实例输入节点标签，也可以按节点集或所有节点进行操作。要保留某几个节点，请先单独添加这些节点，再移除单元。

视频使用[双实例模拟库](nodes.odb.mock.json)与[模拟读取接口](../../tests/odb_fixture_launcher.py)。West-1 和 East-1 各有四个六面体、20 个相连节点和一个独立节点 901。两实例使用相同的编号。工程只含[归档作业](../p0-e06n/domains.gmp.yaml)和[配套场](../p0-e06n/domains.e)，左侧工作流阻塞提示针对前处理工程，本次只读查看已有结果。

## 对照实录验收

| 片段 | 操作 | 应看到的结果 |
|---|---|---|
| [01～04](index.html#E06AI-01) | 文件 → 打开只读模拟库。选 TEMP，Load 步 0.5。节点 → 所有节点，先相交，再替换 | 相交时显示原有单元连接的 40 点。替换后包含两侧上方的独立节点，共 42 点 |
| [05～06](index.html#E06AI-05) | 节点标签选择 West-1，输入 101:119:6,901 并替换，另存为 West。试零增量和不存在的编号。改为 East-1 同号五点，选择另存为 East | 当前画面始终是 West-1 的 101、107、113、119、901。无效输入保留原图。East 仅保存选择 |
| [07](index.html#E06AI-07) | 添加东侧五点，切到 Load 末帧，再移除西侧五点 | 共 10 点。东侧 901 的 TEMP 从 332 到 374，U3 从 0.525 到 1.05。移除后仍有东侧五点 |
| [08～10](index.html#E06AI-08) | 节点集用 *MID 过滤，替换为 West-1.MID。清空过滤，换成装配集 TIPS，与所有节点做异或。最后选 ANCHOR 替换 | 西侧中间截面四点，两侧端部合计四点，反选后 38 点。单实例装配集 ANCHOR 只显示西侧 901，TEMP 为 332 |
| [11](index.html#E06AI-11) | 单元标签选择 West-1 的 41，替换后再与所有节点相交 | 先显示单个六面体，再显示这个单元的八个角点 |
| [12～13](index.html#E06AI-12) | 重选该单元。节点标签输入 125:134:3,901 并添加。另存为 Mixed，再移除 41 号单元 | 六个外露面与五个点同时存在。单元压力为 22，独立绘制的顶点不赋单元压力。移除单元后五个点都保留 |
| [14～15](index.html#E06AI-14) | 管理器绘制 West，编辑为所有节点后取消。新建视口绘制 East，再切回 | 预览 42 点，取消回到五点。新视口继承 West，改为 East 后原视口仍为 West |
| [16～17](index.html#E06AI-16) | 文件 → 保存会话对象到 XML。删除显示组再加载，绘制 Mixed。打开实例、单元及节点存储顺序均反转的模拟库，先后绘制 West、East | Mixed 恢复单元与五点。West 位于右侧，East 位于左侧，组成员仍由实例名和原始编号决定 |
| [18](index.html#E06AI-18) | MCP 回读步帧和作业，交换面板执行只读自测 | Load 步 0.5，握手、工具清单、会话及归档作业核对通过。原始模拟文件及模型修订号不变 |

## 可重复检查

在已构建的仓库根目录运行。解压后的总包也可直接运行最后一行。录像由 macOS 定向巡览驱动，含 Qt 控件点击、设值、切帧和接口回读。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_nodes GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
python3 -B tests/verify_node_groups.py
```

[独立复算](../../tests/verify_node_groups.py)按物理位置重建节点，分别核对 26 个状态下 269 条明确选入的节点记录和 64 条单元网格点记录。逐点核对坐标、温度 TEMP 和位移 U3，检查 XML 三组的成员。混合场景中同一空间位置可能同时有单元角点和单独选择的顶点，两种记录分开核对。巡览逐状态检查可见图例和主变量。

## 手册依据与边界

对照 Abaqus [显示组选择方式](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgphlpselect.htm)、[布尔运算及相连节点规则](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgpcreateboolean.htm)和[显示组创建与编辑](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dgphlpcreate.htm)。本轮实现节点标签、实例和装配节点集、所有节点与混合显示。XML 使用 GMP 格式，按当前成员保存。模拟库未调用 Abaqus 或提交求解。

真实 ODB 和 Windows 双端需另验。重点核对客户实例、独立节点、不同单元拓扑共享节点、重叠和遮挡、大库耗时、混合布尔运算边界及空集处理。按结果值选择、视口交互拾取、表面和独立绘制样式仍待补齐。

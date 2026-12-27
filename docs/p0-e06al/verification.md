# E06AL　从结果视口拾取显示组

[17 段操作演示](index.html) · [运行记录](checks.txt) · [逐点读数](values.csv) · [显示组 XML](groups.xml) · [转换场](odb.e)

可视化模块有两条入口。需要直接改变视口时，点 **显示组** 工具栏的 **替换所选** 或 **移除所选**，在底部提示区选择 **单元、节点或部件实例**。需要先编辑选择时，打开 **工具 → 显示组 → 创建**，选 **单元** 或 **节点**，方法选 **从视口拾取**。

左键点选一个对象，拖动可穿透框选。Shift 添加，Ctrl 移除。鼠标中键或 **完成** 确认，Esc 或 **取消** 放弃当前操作。从对话框进入时，完成后返回选择列表，仍可编辑、添加、删除或另存为。工具栏入口在完成后直接更新当前视口。

本例用[模拟读取接口](../../tests/odb_fixture_launcher.py)打开[双实例样例](../p0-e06ai/nodes.odb.mock.json)。两个实例都包含单元 31、41、51、61，沿 X 方向排列。每侧 20 个相连节点外另有独立节点 901。正面沿 Z 轴从正向看向模型，背面看向相反方向。用[归档工程](../p0-e06n/domains.gmp.yaml)和[配套场](../p0-e06n/domains.e)核对作业，左侧工作流提示针对前处理工程。

## 对照实录验收

| 片段 | 操作 | 应看到的结果 |
|---|---|---|
| [01～02](index.html#E06AL-01) | 只读打开模拟库，选择 Load 步 0.5 和 TEMP | 两个实例共八格，40 个相连点。用于拾取的内部编号没有出现在主变量列表 |
| [03～04](index.html#E06AL-03) | 替换所选 → 单元。先点空白，再点西侧 41，Shift 点东侧 41，Ctrl 点西侧 41，完成 | 空白不提交，选择数依次为 1、2、1。最终只显示 East-1 的 41 号单元 |
| [05～06](index.html#E06AL-05) | 撤销。替换所选 → 部件实例，选西侧并按中键完成。移除所选 → 单元，点 41，先取消，再重复并确认 | 实例有四格。取消不改变画面，确认后剩 31、51、61。原内部面变为可见外表面 |
| [07](index.html#E06AL-07) | 创建显示组 → 单元 → 从视口拾取。点缺口右边的单元，完成、替换并另存为 Subset | 列表为 West-1 · 51。裁剪后的显示顺序不改变原始编号 |
| [08～09](index.html#E06AL-08) | 全部显示。穿透框选西侧中间两格，完成。添加选择，点东侧首格，完成。列表中删除西侧 41 | 列表保留 East-1 · 31 和 West-1 · 51 |
| [10～11](index.html#E06AL-10) | 编辑选择，点西侧末格后按 Esc。再次编辑，Shift 添加西侧末格并完成。选择另存为 Trio，再替换和切帧 | 取消恢复两项。保存选择后仍显示八格。替换后为东侧 31 和西侧 51、61，换帧保持三格，场值更新 |
| [12～13](index.html#E06AL-12) | 拾取尚未确认时切到末帧。恢复全部显示，改从背面选东侧前端角点。回正面后，用节点拾取选两实例的对应角点 | 切帧取消临时选择，仍显示三格。背面是东侧 101，TEMP 为 292。正面是两侧 107，TEMP 分别为 293 和 296 |
| [14～15](index.html#E06AL-14) | 移除所选 → 节点，点东侧 107 并完成，撤销。所有节点 → 替换，再穿透框选西侧中间一列，替换后保存为 Mid | 先剩西侧 107，撤销后恢复两点。所有节点共 42 点，框内为 125、128、131、134 和 901。前后投影可重合，核对列表中的五个编号 |
| [16](index.html#E06AL-16) | 保存会话对象到 XML，删除全部组再加载。分别绘制 Subset、Trio、Tips 和 Mid | 依次为一个单元、三个单元、两个节点和五个节点。组成员均按实例名和原始标签保存 |
| [17](index.html#E06AL-17) | MCP 回读当前帧和归档作业，在交换面板执行只读自测 | Load 步 0.5，握手、工具清单、会话和归档对象一致，源文件和模型修订号保持不变 |

## 可重复检查

在已构建的仓库根目录运行。Qt 巡览会设定相机方向及比例，用世界坐标投影生成点击和拖动事件，不靠屏幕固定坐标判定结果。解压总包后可直接运行最后一行。[独立复算脚本](../../tests/verify_picked_groups.py)从样例的单元连接规律和步幅重建坐标、TEMP 与 U3，检查 21 个状态、344 条点读数和四组 XML 成员。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_picking GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
python3 -B tests/verify_picked_groups.py
```

## 手册依据与边界

对照 Abaqus [显示组的选择方法](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgphlpselect.htm)、[工具栏替换与移除所选](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgpcreateboolean.htm)、[创建与编辑显示组](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dgphlpcreate.htm)和[组合选择](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-piccombination.htm)。

本轮针对只读 ODB 转换后的场视口。单击优先使用可见面的命中位置，节点容差上限为 10 个 Qt 逻辑像素。穿透框选按当前渲染网格的节点投影或面中心投影收集对象，同一单元的多个面只记一次。框选不包含尚未提取到渲染表面的内部实体。确认选择、删除列表项和切帧取消均按本轮实现验收。尚未提交真实求解，复杂遮挡与重叠候选、表面集、高阶曲面、变形图、多屏缩放、大库性能及 Windows 与 Abaqus 双端一致性需另验。

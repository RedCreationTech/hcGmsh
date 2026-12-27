# E06AH　按标签、类型、指派和集合筛选结果单元

[18 段操作实录](index.html) · [定向测试记录](checks.txt) · [复算数据](elements.csv) · [显示组](groups.xml) · [场文件](odb.e)

打开场结果，在可视化模块选择 **工具 → 显示组 → 创建 → 单元**。选单元标签时，先确认部件实例。相同编号可以同时出现在不同实例中。选中列表后，使用“替换”更新画面，或用“选择另存为”保存选择并保留当前画面。

本机录像使用 [模拟 ODB](elements.odb.mock.json) 和 [模拟接口](../../tests/odb_fixture_launcher.py)。每个实例有四个共享面的六面体，按位置编号为 31、41、51、61。它们使用相同的 Exodus 拓扑，原始类型交替为 C3D8R、C3D8。前处理工程仅含[归档作业](../p0-e06n/domains.gmp.yaml)与[参考场](../p0-e06n/domains.e)，左侧工作流阻塞提示不影响打开已有场结果。本轮不提交求解。

## 对照实录验收

| 片段 | 操作 | 预期结果 |
|---|---|---|
| [01～03](index.html#E06AH-01) | 打开只读模拟库，选 Load 步 0.5 和 PRESS。在单元标签中选 West-1，输入 41 并替换 | 两侧共 40 点、36 个外露面。替换后只剩西侧第二格，8 点、6 面，PRESS 为 11。两侧切面均可见 |
| [04～05](index.html#E06AH-04) | 输入 31:61:0，再改为 31:61:20。保存当前图为 Odd。改选 East-1，输入 41,51，选择另存为 Core | 零增量提示错误并保留原图。步长 20 只选西侧 31 和 51。保存 Core 后西侧仍显示两个分离的单元 |
| [06～07](index.html#E06AH-06) | 添加东侧两格，切到 Load 末帧。与 West-1 相交，再用全部做异或 | 东侧相邻两格共有 10 个外露面，PRESS 从 21、22 变为 42、44。相交后只剩 Odd，反选后西侧 41、61 和整个东侧可见 |
| [08～10](index.html#E06AH-08) | 单元类型用 *8R 过滤并选 C3D8R。材料指派选 Steel，再按截面指派选 Head | 两侧依次显示 31 和 51、31 和 61、仅 31。Steel 同时属于 Head、Tail 两个截面。已抑制的 Unused 和 Obsolete 均不列出 |
| [11～13](index.html#E06AH-11) | 先用实例集 West-1.ENDS，再用装配集 CENTRE，另存为 Middle。所有单元 → 替换，再按标签范围 41:51 移除 West-1 中间两格 | 实例集只有西侧首尾，装配集包含两侧中段。全部恢复后移除仅影响西侧，东侧仍有四格 |
| [14](index.html#E06AH-14) | 管理器绘制 Core，新建视口，绘制 Middle，切回原视口 | 新视口先继承 Core，改为 Middle 后有 24 点、20 面。原视口仍有 12 点、10 面 |
| [15～17](index.html#E06AH-15) | 保存会话对象到 XML。删除、加载，再打开实例次序和块内单元次序都反转的模拟库。绘制 Core、Odd 和 Middle | Core 跟随 East-1 到左侧。Odd 跟随 West-1 到右侧并命中第 1、3 格，可排除按存储行号误选第 2、4 格。Middle 显示两侧中段 |
| [18](index.html#E06AH-18) | MCP 回读当前帧和归档作业，进入交换面板执行只读自测 | Load 步 0.5，原库文件、归档作业和会话修订号保持不变，握手和工具清单可用 |

## 复测和证据

在已构建的仓库根目录运行。解压总包后，也可直接在解压目录运行最后一行。实录由 macOS 定向巡览驱动，含 Qt 点击、设置控件值、切帧与接口回读。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_elements GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
python3 -B tests/verify_element_groups.py
```

[独立复算脚本](../../tests/verify_element_groups.py)按物理位置重建选中单元的顶点及六个面，成对消去公共面，再逐点对照温度 TEMP、位移 U3，逐面核对中心坐标和单元压力 PRESS。23 个状态共 504 条节点记录和 408 条外露面记录，另核验 XML 的三组成员。每个状态还检查主变量控件和视口的当前数组都为 C:PRESS，并确认可见的图例标题为 PRESS。

## 手册依据和未验范围

- 对照 Abaqus 的[显示组选择方法](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgphlpselect.htm)和[创建及编辑显示组](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dgphlpcreate.htm)，实施单元标签、类型、材料、截面、单元集和所有单元。按当前成员保存实例名与单元编号，后续材料或集合变化不会自动修改已保存的组。
- 读取实例的[截面指派](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKERRefMap/simaker-c-sectionassignmentpyc.htm)，按截面的[单一材料名称](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKERRefMap/simaker-c-homogeneoussolidsectionpyc.htm)汇总。本例仅验单材料实体、无重叠的有效指派。复合铺层、重叠指派及真实大库性能待核。
- XML 为 GMP 自有格式。真实 ODB 需有许可的 Abaqus 读取端。Windows 与 Abaqus 实机应使用同一编号与指派的客户模型验证，另记录视口拾取、节点与表面、独立样式、关闭文件后占用情况。本轮不能代替双端验收。

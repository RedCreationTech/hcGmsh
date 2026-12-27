# E06AK　组合显示组与分视口撤销重做

[22 段实录](index.html) · [运行记录](checks.txt) · [逐点读数](values.csv) · [三个显示组](groups.xml) · [转换场](odb.e) · [单元节点贡献](contributions.bin)

在可视化模块打开 **工具 → 显示组 → 创建**。从 **节点** 或 **单元** 选择 **结果值**，与已有标签、实例或已保存的显示组组合。使用上方 **显示组** 工具栏的 **反转、全部显示、撤销、重做** 来切换视口内容。这里的撤销只影响显示组，模型和作业保持不变。

实录使用[模拟 odbAccess](../../tests/odb_fixture_launcher.py)和[双实例样例](../p0-e06ai/nodes.odb.mock.json)。每侧有四个相连六面体，单元编号依次为 31、41、51、61。每侧 20 个相连节点编号从 101 到 158，间距为 3，另有独立节点 901。[示例工程](../p0-e06n/domains.gmp.yaml)和[配套场](../p0-e06n/domains.e)用于核对作业，前处理提示不影响现有场的只读查看。

## 对照实录验收

| 片段 | 操作 | 预期读数与画面 |
|---|---|---|
| [01～03](index.html#E06AK-01) | 打开模拟库。选择 TEMP 和 Load 步 0.5。节点 → 结果值 → 范围内，输入 310、312，替换并另存为 Band | 两实例共四点，含西侧独立节点。首次操作前撤销和重做均不可用 |
| [04～05](index.html#E06AK-04) | 选 West-1 节点标签 101:901 并相交，移除 TEMP 小于 311 的节点，再与西侧 901 异或。另存为 Chain | 先为 158 和 901，再只剩 901。与自身异或后变为空组 |
| [06～07](index.html#E06AK-06) | 切到 Load 步 1.0。工具栏依次撤销两次，再重做两次 | 此帧 Chain 含 131 和 901。撤销后只剩 131，再撤销后为 128 和 131。重做逐步返回 |
| [08～09](index.html#E06AK-08) | 显示组 → Band → 添加，另存为 Union。撤销，回 0.5 后重做。删除 Band，再画 Union 并换到末帧 | 0.5 时西侧 158、901，东侧 128、131。末帧西侧 128、131、901，东侧 113。两次都是四点 |
| [10](index.html#E06AK-10) | 撤销后全部显示，检查重做已禁用。反转全部后撤销 | 新操作清除旧的重做分支。全模型变为空组，再恢复八个单元 |
| [11～12](index.html#E06AK-11) | 回到 0.5，以 TEMP 大于 328 替换单元并反转。切至末帧再撤销 | 初始命中东侧 61。反转后显示其余七格。末帧反转结果为西侧 31、41、51 和东侧 31。撤销后为西侧 61 和东侧 41、51、61 |
| [13～15](index.html#E06AK-13) | 回到 0.5。按 PRESS 选 10.49 到 10.51 的单元，再与 TEMP 为 296 到 300 的节点相交，保存 Joint。结果 → 选项 → 计算，取消使用区域边界，阈值 75% | 默认分区时为空。跨截面后共享面平均为 10.5，选中西侧 31 和 41，取其相连节点与温度带相交，得到 116、119、122、125、128 |
| [16](index.html#E06AK-16) | 先全部显示，在管理器绘制 Joint。关闭平均后再启用 | 五点变为空组，重新启用后再次出现。相连节点取自条件命中的单元 |
| [17～18](index.html#E06AK-17) | 保存 XML，删除所有组，再加载并依次绘制 Chain、Union、Joint。切回 0.5，撤销再重做 | 末帧依次为两点、四点、空组。回 0.5 后 Joint 有五点，撤销回到四点，重做恢复五点 |
| [19](index.html#E06AK-19) | 反转 Joint 两次 | 先显示其余 37 点，包含两个独立节点，再恢复五点 |
| [20～21](index.html#E06AK-20) | 新建视口并全部显示。切回原视口撤销，回新视口撤销，关闭新视口后重做 | 新视口起初继承五点，撤销历史独立。原视口为 37 点时新视口仍显示八个单元。两边分别撤销或重做后均能回到五点 |
| [22](index.html#E06AK-22) | 回读当前帧和归档作业，在交换面板执行 MCP 只读自测 | Load 步 0.5，握手、工具清单、会话和归档对象一致，源文件及模型修订号不变 |

## 怎样复核

以每个实例内从 1 开始的节点序号 j 计算温度。0.5 帧西侧为 290 + j，东侧为 290 + 2j。末帧温升翻倍。Chain 先在温度带中保留西侧节点，再移除低于 311 的点，最后与独立节点 901 取异或。两帧都执行这三个步骤。Union 将 Chain 和 Band 的定义合并，删除 Band 后仍可计算。

在已构建的仓库根目录运行。实录由 Qt 点击、控件设值、切帧和数据回读驱动。解压离线包后可以单独运行最后一行，用[复算程序](../../tests/verify_boolean_groups.py)核对归档的 42 个状态、485 条坐标与场读数、六帧共 384 个单元节点值和三个 XML 组。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_boolean GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
python3 -B tests/verify_boolean_groups.py
```

## 手册依据与边界

操作依据为 Abaqus [显示组布尔运算与工具栏](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgpcreateboolean.htm)、[结果值筛选](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgphlpselect.htm)和[显示组创建与编辑](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dgphlpcreate.htm)。在 E06AJ 基础上，移除、相交和异或也会按当前帧重新计算。GMP XML 保存条件和运算顺序，不保存撤销栈或平均选项。撤销重做恢复显示内容，不撤回管理器里的删除、改名等库操作。

本轮采用模拟结果，未运行商业 Abaqus 或提交求解。纯节点组按全部节点反转，纯单元组按全部单元反转。工具栏直接拾取替换和移除、混合对象的层级与空集行为、真实 ODB 的复杂分区和大库性能、Windows 与 Abaqus 同步录像仍待核验。当前筛选沿用 E06AJ 的实数标量、原始分量及矢量合量范围。

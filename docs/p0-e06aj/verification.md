# E06AJ　按结果值筛选节点和单元

[18 段实录](index.html) · [运行记录](checks.txt) · [逐点读数](values.csv) · [显示组定义](groups.xml) · [转换场文件](odb.e) · [单元节点贡献值](contributions.bin)

在可视化模块进入 **工具 → 显示组 → 创建**。选 **节点** 或 **单元**，方法选 **结果值**。右上角的 **场输出** 决定比较哪个变量，视口仍可按其他变量着色。填入上下限后点 **替换**。若没有命中，视口显示空组。若上下限颠倒，则提示修正并保留原图。

实录由[模拟接口](../../tests/odb_fixture_launcher.py)读取[双实例样例](../p0-e06ai/nodes.odb.mock.json)。每个实例有四个相连的六面体、20 个相连节点和一个独立节点。样例工程只含[归档作业](../p0-e06n/domains.gmp.yaml)和[配套场](../p0-e06n/domains.e)。左侧工作流提示针对前处理工程，本次只读查看结果。

## 对照实录验收

| 片段 | 操作 | 应看到的结果 |
|---|---|---|
| [01～03](index.html#E06AJ-01) | 只读打开模拟库。选 TEMP 和 Load 步 0.5，先只显示 West-1。节点 → 结果值 → 范围内，输入 310 和 312，替换 | 共四点。西侧温度为 310 和 311，先前隐藏的东侧为 310 和 312 |
| [04～05](index.html#E06AJ-04) | 最小值改为 315，替换。改回 310 并将当前组另存为 Band。切至 Load 步 1.0 后返回 | 反向区间保留四点。换帧重算为三点，返回恢复四点 |
| [06～07](index.html#E06AJ-06) | 选范围外，再分别测试大于 330、小于 293 | 排除两个端点后有 38 点。严格大于时仅东侧独立节点，严格小于时有三点 |
| [08～09](index.html#E06AJ-08) | 场输出选 U3，范围内 0.25 到 0.275。再选 U 合量，分别大于 0.5 和 1 | 先显示四点，再为一点，最后为空。非空时图例保留 TEMP |
| [10～11](index.html#E06AJ-10) | 单元 → 结果值，TEMP 上下限均为 291。再选 PRESS，范围内 10.49 到 10.51。保存当前组 Shared | 一个节点命中 291，选中整个 31 号单元。换成 PRESS 后，默认使用截面边界，得到可保存的空组 |
| [12～14](index.html#E06AJ-12) | 结果 → 选项 → 计算。取消使用区域边界，阈值 75%。关闭平均，再启用并分别设为 1% 和 100% | 依次为两个单元、空组、空组、两个单元。两单元共 12 个角点和 10 个外露面 |
| [15～16](index.html#E06AJ-15) | 切至下一帧再返回。将相同 PRESS 条件用于节点 | 下一帧为空，返回恢复单元和图例。选节点时只保留共享面的四点 |
| [17](index.html#E06AJ-17) | 保存会话对象至 XML，绘制 Shared 后删除两组。重新加载，管理器分别绘制 Band、Shared | 删除后恢复两个实例。重载后按当前平均设置分别得到四点和两个单元 |
| [18](index.html#E06AJ-18) | 回读帧和作业，交换面板执行 MCP 只读自测 | Load 步 0.5，原始模拟文件、归档作业和模型修订号不变 |

## 怎样复算

西侧单元 31、41 在共享面贡献 10.25 和 10.75，分别归属 Head 和 Body。跨截面时，相对差值为 0.5 ÷ (23.25 − 9.75)，约 3.70%。阈值 75% 时两侧取平均 10.5。阈值 1% 时分别比较，两个值均在区间外。模拟数据用于验证读取与筛选，不能据此推断真实单元的外推精度。

在已构建仓库的根目录运行。巡览含 Qt 点击、控件设值和切帧。解压总包后也可以单独运行最后一行，按空间位置和载荷[复算](../../tests/verify_value_groups.py)归档的 24 个状态、198 条点读数、六帧共 384 个单元节点值及两条 XML 规则。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_values GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
python3 -B tests/verify_value_groups.py
```

## 手册依据与边界

对照 Abaqus [结果值选择](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgphlpselect.htm)、[平均计算](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-resconceptaverage.htm)、[结果选项](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-resaverage.htm)及 [FieldOutput.getSubset](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKERRefMap/simaker-c-fieldoutputpyc.htm)。本轮按完整帧筛选，不受当前显示组遮挡。范围内包含端点。普通阈值采用相对差值严格小于阈值，0% 关闭平均，100% 全部平均。保留区域边界时按实例内截面指派分区。计算页设置仅作用于显示组筛选。

当前支持各帧均完整的实数标量、原始分量和矢量合量。积分点场须可只读取得完整的 ELEMENT_NODAL 贡献值，否则保留原有绘图并从筛选列表排除。仅有形心值的场按单元常值处理。直接替换和添加的结果值规则随帧重算，移除、相交和异或取操作时的成员。GMP XML 保存规则，重载沿用当前会话平均选项。

本次未提交求解。真实 ODB、Windows 与 Abaqus 双端需另验，重点核对阈值相等、空组、跨帧行为、复杂分区、特征边及大库的转换耗时和临时磁盘占用。表面输出、复数、张量不变量和变换坐标下的筛选仍待补齐。

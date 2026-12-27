# E06AO　按复数结果值筛选节点和单元

[分段实录](index.html) · [模拟输入](complex.odb.mock.json) · [转换结果](odb.e) · [单元节点贡献](contributions.bin) · [视口读数](values.csv) · [保存的显示组](groups.xml) · [自测回执](checks.txt)

## 从一个单元核对计算顺序

打开双实例模拟库，在 Load 步 0.5 帧保留温度云图。在工具 → 显示组 → 创建中选单元或节点，方法选结果值，点场输出选择 S 的 Mises。切换结果 → 选项 → 复数形式后点应用，已显示的组应立即重算。

西侧单元 31 的实部正应力为 (5, 2, 2)，虚部为 (0, 4, 0)，剪切为零。两部分的 Mises 分别为 3 和 4，因此幅值为 5。指定角度 θ 时先对每个分量计算实部乘 cos θ 减虚部乘 sin θ，再求 Mises。其平方为 9 cos² θ + 16 sin² θ + 12 sin θ cos θ。在 45° 处为 18.5，整个周期的两个极值为 (25 ± √193) / 2。以下筛选区间均取目标值上下各 0.0001。

| 片段 | 操作 | 可见结果 |
|---|---|---|
| [01～04](index.html#E06AO-01) | 只读打开，选择单元，按 Mises 5 替换并保存为 Wave，从实部切到幅值 | 空组变为西侧单元 31，外表面六个面，温度图例保留 |
| [05～06](index.html#E06AO-05) | 尝试对不变量应用相位角，再改用虚部。改选节点，筛选 Mises 4 | 不适用时提示并保留原组。虚部下原组清空，新组有八点 |
| [07～08](index.html#E06AO-07) | 指定 −90° 和 45°，再按 4.301163 筛选并切帧 | −90° 等同虚部。45° 换区间后八点命中，下一帧清空，返回恢复 |
| [09～10](index.html#E06AO-09) | 分别选最小、最大、最大绝对包络 | Mises 约为 2.356645、4.409787、4.409787，各命中八点 |
| [11～13](index.html#E06AO-11) | 选择二维 V 合量、节点 E 的 Mises、E12 和相位角 | V 包络峰值 4，幅值 5。首点 E12 为 8 + 6i，幅值 10，Mises 幅值 5√3，相位约 36.869898°。相位角下合量和不变量不可选 |
| [14～15](index.html#E06AO-14) | 重新选幅值，计算页取消区域边界并选择平均后计算，按 Mises 6.910137 筛选，再改回平均前 | 共享面四点变为空。两侧局部轴相差 90°，转换后平均实部与虚部的 Mises 平方分别为 19.75 和 28 |
| [16～19](index.html#E06AO-16) | 保存 XML、删除、载入、绘制 Wave，切换实部和幅值，执行 MCP 自测 | Wave 使用当前会话的复数形式。归档作业与模型修订号保持不变 |

## 复测和适用范围

在解压后的总包根目录执行 `python3 tests/verify_complex_groups.py`，需要 Python 3 和 ncdump。脚本检查六帧单元节点实虚部、局部轴、二维矢量补零、节点工程剪切、XML、逐帧选中点坐标、温度和位移。源码仓库可用以下命令复跑。

```bash
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_complex_groups GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
```

依据 [Abaqus 复数结果计算顺序](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-resconceptcomplex.htm) 和 [复数形式与相位限制](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-rescomplexform.htm)。本次使用模拟 odbAccess，起始工程仅有归档作业，未提交求解。GMP 的提示、XML 和数值包络搜索为本地实现。真实稳态动力学 ODB、Windows 与 Abaqus 实机、谐波动画逐角联动、壳截面、复杂分区、包络近重根与大库性能仍待核。

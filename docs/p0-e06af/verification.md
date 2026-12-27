# E06AF　符号图限值与数值标签

[分段实录](index.html) · [合成工程](../p0-e06s/tensors.gmp.yaml) · [场文件](../p0-e06s/tensors.e) · [逐支读数](limits.csv) · [独立复算](../../tests/verify_symbol_limits.py) · [自测回执](checks.txt)

## 操作与判据

1. [准备张量图](index.html#E06AF-01)　将工程和场文件放在同一目录，打开工程。作业管理器 → Response → 结果，选总帧 1，变形系数 1。绘图 → 符号 → 在变形形状上，场输出中选单元形心 S。先查看主分量，再将通用选项的不透明度设为 0.14，在工具栏切到全部直接分量。27 个单元各有三对箭头。
2. [设置限值](index.html#E06AF-07)　选项 → 符号。颜色与样式 → 张量，尺寸设为 14。限值 → 张量，上下限默认为自动计算。最大值指定为 4，最小值指定为 2，点应用。只保留 2.2、2.4 和 4，图例为 2 至 4。共 54 支箭头。
3. [标签和输入校验](index.html#E06AF-08)　标签 → 张量，勾选显示数值，检查黄色、科学计数法和两位小数。改用定点小数与一位小数，通过设置字体选择 Arial、粗体、11 磅，点应用。把最小值误填为 5，点确定应提示范围有误，图例和标签仍用已应用值。取消，图面不变。
4. [帧变化与受压分量](index.html#E06AF-11)　切到总帧 0，结果减半，保留 2.2 和 2.4，共 36 支。回总帧 1，改用自动下限和指定上限 −8。检查 −9.6、−8.8 和 −8 三类负值及向内的箭头。自动下限包括数据最小值。
5. [矢量和视口](index.html#E06AF-13)　切换 disp 合量，矢量先用独立的自动范围、无标签。指定下限 0.15、上限 0.25，开启标签、工程计数法、青色。表面 56 个节点中 12 个值为 0.2，显示 200.00e-3。新建视口，核对两图一致。联动管理器全选后取消绘图选项联动，右图改回自动范围并关闭标签，左图不变。
6. [MCP 只读自测](index.html#E06AF-17)　核对模型版本、归档作业，再从交换面板检查握手、工具清单和会话。符号设置只影响显示，不改写结果，也不提交求解。

## 如何复算

解压本轮附件或总包后，从根目录运行 `python3 tests/verify_symbol_limits.py`。只需 Python 标准库。脚本从初始位置和帧号还原 E06S 解析立方体的位移与直接应力，核对 14 个视口状态、1,632 条箭头记录、650 次可见和 354 条非空数值标签。CSV 的 pixels 为当前视口标签图层中含绿色通道的非透明像素数，用于核实图层有内容，不能据此判断逐字位置。源码定向巡览为 `cae_ui_e06_symbol_limits`，配套 CTest 为 `gmp_native_input`。

## 手册依据和范围

- [符号选项](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-symnavigating.htm)分颜色与样式、限值和标签三页，每页均可选择矢量或张量。[限值](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-symvectortensorlimits.htm)要求大于指定最小值且不超过指定最大值。限值在方向投影和分量计算后使用，零长度符号不绘制。
- [标签](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-symvectortensorlabels.htm)和 [SymbolOptions 默认值](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKERRefMap/simaker-c-symboloptionspyc.htm)用于核对三种格式、颜色、字体和默认显示状态。字体缺失时由系统替代。设置在当前会话内保留，新视口从来源视口复制。
- 本轮为 macOS 合成 Exodus 和 Qt 定向巡览。标签绘于视口前景，投影相近时文字可能重叠，可在颜色与样式中调低符号密度。实际 ODB、复杂遮挡、高分屏、Windows 和 Abaqus 双端的标签位置、字形、限值和图例仍待核对。未实现跨会话保存用户默认值。

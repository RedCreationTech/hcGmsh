# E06L　频率扫描与复数历史输出

[分章实录](index.html) · [合成工程](sweep.gmp.yaml) · [配对列](sweep.csv) · [逐点读数](numeric.csv) · [定向测试及 MCP](checks.txt)

## 复现步骤

1. 将 sweep.gmp.yaml 和 sweep.csv 放在同一目录，打开工程。进入作业管理器，选择 Response → 结果。示例只有九个频率的合成历史数据，没有场文件或远程计算。模型树中建模项缺失不影响本例。
2. 在历史输出变量中选择 U1，点绘制，再另存为 Real，关闭历史输出。初始显示实部，横坐标 10～90 Hz，纵坐标 mm。该频率轴不参与时间历程动画。
3. 在结果 → 选项 → 复数形式的数值形式中选择下表各项，点应用。观察当前临时曲线，在 20 Hz、40 Hz 和 60 Hz 检查读数。已保存的 Real 不应变化。
4. 应用最大绝对值包络后选中实部但点取消。通过工具 → XY 数据 → 创建 → 结果数据库历史输出 → 继续重新打开同一作业。确认显示形式仍为最大绝对值包络，选择 U1 并另存为 Peak。
5. 再次打开结果选项，选择实部并确定。临时曲线回到实部。另存普通标量 Force，核对 20 N。用 XY 管理器同时绘制 Real 与 Peak，确认 Peak 仍为正包络，临时曲线不占用已保存列表。
6. 在 Abaqus 端，使用有许可证且含复数分量的稳态 ODB，按相同菜单与顺序投影。若输入值不同，按该文件的实部与虚部重新计算预期。请按[双端第 77 项](../E01-Windows与Abaqus双端验收.md)记录版本、角度与单位、保存结果及截图。

| 显示形式 | 20 Hz | 40 Hz | 60 Hz |
|---|---|---|---|
| 幅值 | 5 | 5 | 5 |
| 相位角 | 53.1301° | 126.8699° | −126.8699° |
| 实部 | 3 | −3 | −3 |
| 虚部 | 4 | 4 | −4 |
| 指定角度 −90° | 4 | 4 | −4 |
| 指定角度 45° | −0.7071 | −4.9497 | 0.7071 |
| 最小值包络 | −5 | −5 | −5 |
| 最大值、最大绝对值包络 | 5 | 5 | 5 |

## 对照依据及范围

- 按 [Abaqus 复数结果说明](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-resconceptcomplex.htm)以实部乘 cos θ 减虚部乘 sin θ。角度以度为单位，0° 对应实部，−90° 对应虚部。相位角用 atan2 区分象限，零幅值时本机约定显示 0°。
- [结果选项](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-rescomplexform.htm)按会话生效。[历史输出另存规则](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypreadhistory.htm)要求仅保存当前形式。需要后续运算时，分别另存所需形式，再进入对 XY 数据进行运算。
- 本机约定 CSV 首列为 time 或 frequency，复数标量或单个分量用同名 .real 和 .imag 两列。按列名配对，允许交错。缺列、重复、非有限值或不递增的横坐标须报错。示例 U2 与 Force 用于检查配对和普通列兼容。仅在当前会话中保留临时曲线的配对数据。
- 定向 CTest 为 gmp_native_input，界面巡览过滤词为 cae_ui_e06_numeric。解压后可在包根目录执行 `python3 tests/verify_xy_numeric.py`，需 ffmpeg。MCP 仅回读示例作业与模型版本。原生 ODB 读取、复数场投影和探针、谐波动画、跨会话偏好及 Windows 与 Abaqus 实机对照仍待验。

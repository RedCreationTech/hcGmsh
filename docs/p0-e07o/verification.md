# E07O　Johnson-Cook 硬化与应变率

[分段实录](index.html) · [双实例输入文件](../../tests/fixtures/cae/e07-johnson-cook.inp) · [编辑后的属性关键字](johnson-preview.inp) · [定向测试和 MCP 记录](checks.txt) · [剩余任务](../CAE现有交互补齐清单.md)

## 上机复测

按 Abaqus/CAE 的 [Johnson-Cook 硬化](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-prpmechanicalplasticplasticjohnsoncook.htm)和[应变率子选项](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-prpmechanicalplasticplasticrate.htm)核对。先在工程副本上操作。表中数值仅供界面验收。

1. 文件 → 导入 → 模型，打开 e07-johnson-cook.inp。报告应显示 Steel 的 Johnson-Cook 硬化和应变率。源应力单位选 MPa。进入属性模块，编辑 Steel。
2. 在编辑材料 → 机械 → 塑性 → 塑性中确认硬化方式为 Johnson-Cook。切换为组合，再切回。应恢复六列参数，隐藏背应力、温度依赖和场变量设置。
3. 将熔化温度改成 20，与转变温度相同，确认时应提示温度错误。恢复为 1500。
4. 子选项 → 应变率相关，查看 Johnson-Cook 类型。把 C 改为 0.04，取消并重开，仍应为 0.025。确定后移除应变率相关，再次打开应为空。取消子窗口和材料窗口，重新编辑应恢复原值。
5. 将 B 改为 520000000 Pa。子选项中把参考应变率设为 0，确认应提示必须为正。改为 2，C 改为 0.03。依次确认子选项和材料。
6. 指派 → 属性关键字，核对下表及 LEFT.BODY、RIGHT.BODY 两条实体截面指派。保存、重开，再进两层编辑器检查。交换 → MCP 只读自测，按 [MCP 手册](../MCP跨AI会话使用手册.md)的 AC 节核对参数。

| 参数 | 导入后 | 修改并重开后 |
|---|---|---|
| A、B（Pa） | 350000000、500000000 | 350000000、520000000 |
| n、m | 0.3、1.1 | 0.3、1.1 |
| 熔化温度、转变温度 | 1500、20 | 1500、20 |
| C、参考应变率 | 0.025、1 | 0.03、2 |

## 验收边界

按 [PLASTIC](https://docs.software.vt.edu/abaqusv2026/English/SIMACAEKEYRefMap/simakey-r-plastic.htm) 和 [RATE DEPENDENT](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-ratedependent.htm) 核对字段。材料常数中只有 A、B 随应力单位换算。m 为空或为 0 时可省略两项温度。定向单测另验省略温度、不启用应变率、D 指数、重复卡、非法数值与回读。

本批应变率子选项只支持 Johnson-Cook 硬化配同名速率模型。幂律、屈服比、其他硬化方式的速率子选项以及损伤模型待补。MOOSE 输入生成应明确拒绝此材料，未提交计算。Windows 缩放、Abaqus 实机操作与数值对照按 [E01 第 52 项](../E01-Windows与Abaqus双端验收.md)另验。

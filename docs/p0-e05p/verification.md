# E05P　三维实体表面压力与总力

[逐步实录](index.html) · [测试回执](checks.txt) · [压力输入片段](pressure.i) · [杆件网格](../../tests/fixtures/cae/bar.msh) · [双端第 66 项](../E01-Windows与Abaqus双端验收.md)

在载荷模块创建全分量压力。按 [Abaqus 压力编辑器](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-lbiloadeditorspressure.htm)的分布选项，均布时输入单位面积压力，总力时输入作用在所选表面的带符号力。总力除以未变形面积得到初始压力。若表面随变形改变，合力可能改变。使用一致单位，程序不自动换算长度或力的单位。

## 对照录像

1. 打开杆件网格 bar.msh，在分析步管理器创建静力通用步 Loading。切到载荷模块，创建 Press，选择力学 → 压力 · 全分量。选择 right 面并完成。
2. 确认分布默认为均布。切换到总力并输入 10，检查面积和压力，点确定。
3. 在载荷管理器中选 Press 行与 Loading 列交叉处的已创建状态格，点编辑。点上一步重新选择 ysym，检查总力 10 保留，压力随受力面积改变。
4. 输入 abc 并点确定，应提示填写有限数值。改为 −15。保存项目后重新打开，复查总力、压力和所选区域。临时切回均布、输入 75 后取消，原值应保留。
5. 转到分析步管理器，打开逐步输入预览。核对载荷与边界页的 Pressure → Press。返回载荷管理器，切换到均布并确认 75，再切回总力 −15。按 [MCP 手册 AQ 节](../MCP跨AI会话使用手册.md)复查。

| 区域 | 分布 | 输入 | 未变形面积 | 传给求解器的 factor |
|---|---|---:|---:|---:|
| right | 总力 | 10 | 0.0025 | 4000 |
| ysym | 总力 | 10 | 0.05 | 200 |
| ysym | 总力 | −15 | 0.05 | −300 |
| ysym | 均布 | 75 | 无需换算 | 75 |

[压力输入片段](pressure.i)只包含本例的 BCs 块。对照 [MOOSE Pressure](https://mooseframework.inl.gov/source/bcs/Pressure.html)，若另选幅值函数，压力系数与函数值相乘。本例采用恒定幅值。

## 定向复测

在验收包或仓库根目录执行以下命令。脚本从杆件四面体面片重算相邻单元数量，用三角形叉积独立核对面积，再与回执及导出的系数比对。

```sh
python3 -B tests/verify_pressure_total.py
```

开发目录定向运行以下两项。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e05_pressure GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
```

## 验收边界

总力模式检查三维 MSH 文件指纹、面单元和体单元的节点对应关系，并对未变形面单元积分。每个面单元必须只邻接一个实体单元。网格替换后须重新确认区域。用 [E03M 网格](../p0-e03m/mixed.msh)交叉验证方块完整外表面积为 7560，壳面与共享内部面组合组不允许换算。当前有向压力和接触的输入预览与同步仍拦截。

本机核对直边四面体和六面体，未提交作业。真实反力、变形后合力、曲边与混阶网格、二维厚度、轴对称权重、有向接触及压力、其他分布类型和双端实机对照仍待验证。

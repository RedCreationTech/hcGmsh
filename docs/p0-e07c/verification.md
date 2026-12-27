# E07C · 导入 INP 模型与实体截面指派

[分段实录](index.html) · [测试记录](checks.txt) · [双实例 INP](../../tests/fixtures/cae/e07-instances.inp) · [剩余任务](../CAE现有交互补齐清单.md)

## 操作与验收

1. 保存当前工程。从“文件 → 导入 → 模型…”选择 e07-instances.inp。检查模型名默认取自文件名。预览显示 8 个节点、2 个体单元、0 个未指派单元，两个实例的 Body 都指向 Steel。确认警示列出未恢复的分析定义。点击取消，模型库和当前会话不变。
2. 重新选择文件。源杨氏模量单位留空时无法确认。选择 MPa，将模型名改为已有名称，点击确定，应拒绝覆盖。恢复 e07-instances 并确定。上下文栏显示新模型，原模型仍可切回。
3. 在属性模块打开截面指派管理器。逐行定位 LEFT.BODY、RIGHT.BODY，检查 Block-Body 截面和 Steel 材料。两个实例都使用源单元 7，展开后分别为单元 1 和 2，对应三维物理组 1、2。钢材模量为 210000000000 Pa。
4. 单击右侧区域所在行的状态图标进行抑制。材料作用域及截面应只剩 LEFT.BODY。再次单击恢复。求解输入的 Steel 材料段应出现 `block = 'LEFT.BODY RIGHT.BODY'`。这是求解前的区域核验，测试不提交缺少分析定义的算例。
5. 右侧指派恢复后，检查已生成的求解输入标为 Stale，独立网格仍为 Ready。点选右侧记录并选择“编辑区域…”，先点左侧实体，再点右侧实体，黄色高亮跟随选中区域。中键完成，核对截面后确认。
6. 保存重开，复核指派和网格物理组编号。切回原模型，确认网格内容、求解输入路径和原有材料未被覆盖。再切回新模型。在“交换… → MCP 只读自测”核对工具、对象和会话。导入前的会话不能读取新模型。

## 为什么工作流显示 4 个错误

此样例使用 DamSafetyApp-opt 档案。导入后，模型树会列出尚缺的 Physics、Steps、Outputs、BC。原文件中的 Static 和 Boundary 只保留在快照中，尚未转为本端的分析步与边界，文件也未定义完整的本端物理过程与输出。测试核对这四项提交阻断，并检查网格、材料、截面均通过预检。用户需要补齐物理过程、步、输出和边界后再重新检查求解条件。

## 手册对照与范围

对照 [Abaqus 导入模型的操作](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-impinputfilereader.htm)、[INP 可导入的对象](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-impinputfiles.htm) 和 [实体截面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEKEYRefMap/simakey-r-solidsection.htm)。本端增加源单位与转换范围确认。坐标数值保持原样，求解前核对长度单位。选择“导入部件”仍会在当前模型中追加部件或网格，详见 [E07B](../p0-e07b/verification.md)。

限 16 MiB 以内、读取器支持的 C3D4、C3D8、C3D10、C3D20 体网格。实例展开为独立网格部件，保留集合成员和原文件快照。缺失集合、截面重叠或不支持的材料定义会阻止本次模型导入。无截面单元单列为未指派区域。几何特征、可独立移动的装配实例、非线性材料、方向、分析步、载荷、边界和接触尚未完整恢复。原始 INP 快照保留源文本，不反映编辑后的模型。

定向检查使用 `cae_ui_e07_model_import` 和 `ctest --test-dir build -R '^gmp_native_input$' --output-on-failure`。Windows 双端实机操作仍待验证。

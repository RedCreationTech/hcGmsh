# E07U　双视口独立绘图

[分章实录](index.html) · [视口状态记录](xy-views.csv) · [定向测试](checks.txt) · [原始点对](../p0-e07t/xy-pairs.csv) · [待办](../CAE现有交互补齐清单.md)

每个视口单独选择要画的曲线，坐标范围由该视口内的数据决定。曲线本身属于当前会话。重新绘制只影响当前视口，修改或删除曲线会影响所有引用它的图。

## 操作与预期

对照 Abaqus/CAE 2025 [在新视口中绘制第二张图，第 8～10 步](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEGSARefMap/simagsa-t-vismodxyplotcustom.htm)、[选择视口](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-cnvselectview.htm)和[最大化、还原与删除](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-cnvresize.htm)。

1. 从[硬化表试件](../../tests/fixtures/cae/e07-xy.inp)开始，源应力单位选 MPa。按 [E07T 前五步](../p0-e07t/verification.md)创建 Steel-A，复制、改名并编辑 Steel-B。关闭管理器，保持 Steel-A 单独显示。
2. 视口 → 创建，再选垂直平铺。左右都应显示 Steel-A，右侧视口 2 是当前视口。工具 → XY 数据 → 绘制 → Steel-B。核对左侧首末点为 250、340 MPa，右侧为 220、310 MPa。图上单位为 Pa，两图自动缩放，曲线外形相似，请读纵轴。
3. 点击左侧标题栏，再开管理器。应只选中 Steel-A。全选并绘制后关闭，左侧有两条曲线，右侧只有 Steel-B。
4. 视口 → 水平平铺。上方点最大化，下方暂时隐藏。点还原后应恢复上下布局、原来的曲线组合和当前视口。
5. 垂直平铺，点击右侧图面。在管理器中把 Steel-B 改名为 Steel-C。左侧显示 A 和 C，右侧显示 C。点击右侧返回模型视图，左侧应保持叠图。
6. 在右侧重绘并删除 Steel-C。右侧应恢复模型视图，左侧仍有 A。点击左侧标题栏，执行视口 → 删除当前视口。最后一个视口不能删除。管理器内应仍有 A。
7. 交换 → MCP 只读自测。按 [MCP 手册 AI 节](../MCP跨AI会话使用手册.md)核对模型源数据。双端实机分别按[第 58 项](../E01-Windows与Abaqus双端验收.md)记录差异。

## 复核方法与限制

在仓库根目录运行以下定向用例。界面巡览通过 Qt 点击、表格设值和控件回读检查两侧实际位置、内容及可见性。CSV 中 current 是当前视口编号，active 和 peer 分别记录当前和另一视口的曲线，空白表示模型视图。peer_visible 为 0 表示最大化时隐藏了另一视口。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e07_dual GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
```

当前画布支持两个视口，创建时自动左右平铺，最大化后还原按钮在视口标题栏。浮动、级联、最小化、更多视口和手动调轴等仍有差距。图与曲线仅在会话内使用。本次检查不覆盖双端原生窗口行为或求解结果，未提交求解作业。材料未配置完整求解流程，工作流提示与绘图测试分开记录。

本机实录含 15 段，约 83 秒。[从创建视口开始](index.html#E07U-08)。[状态记录](xy-views.csv)含 12 个检查位置。MCP 只读自测核对了握手、工具清单、会话和 8 个对象。R23 远端巡览切换对比对象前也需先还原再删除参考视口。本次仅更新该段操作并编译，未重跑远端作业。

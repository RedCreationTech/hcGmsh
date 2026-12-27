# E07Z　四视口绘图与模型联动

[逐步实录](index.html) · [窗口和曲线记录](multi.csv) · [定向自测](checks.txt) · [双端第 68 项](../E01-Windows与Abaqus双端验收.md)

## 操作与验收

1. 导入 [e07-xy.inp](../../tests/fixtures/cae/e07-xy.inp)，应力单位选 MPa。按 [E07U](../p0-e07u/verification.md) 前两步准备 Steel-A 和 Steel-B，分别在视口 1、2 绘制。两条曲线首点为 250 和 220 MPa，材料本身仍为 Steel。
2. 在视口 2 执行视口 → 创建。检查新视口 3 继承 Steel-B。在 XY 数据管理器全选两条曲线并绘制，关闭管理器，选择垂直平铺。按编号从左至右检查单图 A、单图 B、叠图 A+B。
3. 点击中间视口 2 的标题栏，再次创建视口。视口 4 应继承 B。用工具 → XY 数据 → 绘制改为 A，再水平平铺。四行从上到下应为 A、B、A+B、A。行高较小时保留曲线和刻度，放大查看完整的图例与轴标题。
4. 最小化视口 2。在视口菜单选中视口 3，执行级联。检查视口 1 和 4 按编号错开，当前视口 3 置前。短标题 2 不参与重排。使用视口菜单选择 2，再点击短标题上的还原按钮。
5. 在管理器中将 Steel-B 改名为 Steel-C。垂直平铺，检查只有 2 和 3 的曲线名称更新。删除当前视口 2，保留 1、3、4。从 1 执行下一视口应到 3。最大化还原后连续两次选择上一视口，应依次到达 1、4。
6. 从 4 的管理器删除 Steel-A。1 和 4 返回模型显示，3 保留 Steel-C。按 [MCP 手册 AS 节](../MCP跨AI会话使用手册.md)核对材料与指派。
7. 保存并重新打开工程。视口 4 应仍为当前，1、3、4 均显示模型。执行下一视口切换到 1。依次选 3、4、1，分别点适配窗口。打开联动视口管理器，启用联动并取消勾选 3。旋转视口 1，4 跟随旋转，3 保持原方向。

## 依据和范围

对照 Abaqus/CAE 的[选择视口](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-cnvselectview.htm)、[平铺](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-cnvtileview.htm)和[级联](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-cnvcascadeview.htm)。

表中 id 为窗口编号，current 是当前编号，x、y 从画布左上角算起，minimized 为 1 表示短标题。Qt 用例检查图面绘制区域里的曲线像素、窗口顺序、按钮遮挡、工程重开后的三份网格包围盒角点的屏幕投影和相机方向。自动化采用 Qt 点击、控件设值、工程保存加载和相机调用。MCP 独立进程只检查模型数据。

当前实测为同一模型四个视口，删除一个后重开。窗口编号、当前项和模型视图随工程保存，XY 曲线和短标题坐标属于会话。跨模型多作业切换、浮动布局的跨会话恢复、更多窗口的资源上限与双端显示差异待验。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e07_multi GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
```

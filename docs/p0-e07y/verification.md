# E07Y　视口级联、最小化与还原

[分段实录](index.html) · [窗口位置](window-positions.csv) · [测试记录](checks.txt) · [双端第 67 项](../E01-Windows与Abaqus双端验收.md)

## 两张曲线图怎样找回

1. 导入 [e07-xy.inp](../../tests/fixtures/cae/e07-xy.inp)，源应力选 MPa。按 [E07U](../p0-e07u/verification.md) 前两步绘制 Steel-A 和 Steel-B。两条曲线形状相近，视口 1 的首点是 250 MPa，视口 2 是 220 MPa。
2. 执行视口 → 级联。两图等大，视口 1 从左上角开始，当前视口 2 向右下错开一个标题栏的距离。点击露出的视口 1 标题。两幅图的位置应保持原样，视口 1 置前。
3. 单击当前视口右上角的最小化按钮。短标题应出现在画布左下。把它向右上拖动，点还原，检查原图回到原位置。再次最小化应记住拖动后的短标题位置。此时执行级联或水平平铺，只有视口 2 扩展到整个画布。
4. 从短标题最大化视口 1，再点还原。核对 Steel-A 和原始级联位置。垂直平铺后，从右侧视口 2 的标题栏最小化它。
5. 若短标题被遮住，用视口菜单末尾的“视口 2”把它调到前面。按 Ctrl+Tab 切换，再用视口 → 下一视口回到视口 2，点还原。菜单中的勾标识当前编号。Linux 另可用 Ctrl+F6。
6. 垂直平铺后依次最小化两图。还原视口 1，选“上一视口”切换到视口 2 并删除。检查最后的视口能最小化和还原，删除按钮不可用。
7. 交换 → MCP 只读自测，按 [MCP 手册 AR 节](../MCP跨AI会话使用手册.md)复核原始材料、指派与模型版本。

## 验证范围

对照 Abaqus/CAE 手册的[级联](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-cnvcascadeview.htm)、[平铺](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-cnvtileview.htm)、[选择视口](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-cnvselectview.htm)和[标题栏按钮](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-cnvresize.htm)。

窗口位置表中每组两行，名称末尾数字为视口编号，当前视口在前。坐标从画布左上角计算，单位为 Qt 逻辑像素。max 组中另一视口已隐藏，表中仍记录它的矩形。比较 cascade、restore、unmax 三组的视口 1，再比较 exclude、tile 的短标题。不同分辨率下对照相对关系。

界面用例用 Qt 点击、表格设值、拖动和按键事件，检查标题、曲线绑定、前后遮挡和按钮中心的可点击性。独立 MCP 进程仅核对模型数据。当前限两个视口，级联及短标题位置保留在当前布局会话中。macOS 的最大化按钮仍位于视口标题栏。菜单栏按钮迁移、三视口以上、跨系统快捷键和双端显示差异仍待验。

```sh
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e07_cascade GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
```

# E07AE　AI 编辑双孔板与桌面修改尺寸

[逐步实录](index.html) · [测试输入](plate.json) · [回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

使用临时空白工程，单位为毫米。用户在桌面开启本机桥与模型编辑，AI 通过独立的同版 `gmp_mcp` 连接。先核对 `cae_session_get` 返回的工程、模型、版本和权限。示例文件按步骤拆分，每个数组是一次编辑的 `operations`，不能将整份文件直接提交。写入另需会话、工程、预期版本与唯一请求号。每次提交前刷新版本。示例编号仅对本次新草图成立。

## 逐项验收

| 录像 | 操作和预期 |
|---|---|
| [01 绘图](index.html#E07AE-01) | `cae_sketch_draw` 使用 `draw`。按返回的草图编号调用 `cae_model_read`，确认矩形四边和两个圆共六个图元、三个闭环。 |
| [02 修正右孔](index.html#E07AE-02) | `cae_sketch_edit` 使用 `align`。将右孔从 (17,5) R4 改到 (20,0) R5，核对六个编号不变。 |
| [03 加约束](index.html#E07AE-03) | 使用 `constrain`。固定两个圆心，两孔等半径，左孔驱动、右孔参考，验证孔距 40 和两边夹角 90°。 |
| [04 预演](index.html#E07AE-04) | 用 `resize` 并设 `dry_run=true`，返回两孔 R8。另行读取仍为 R5，版本不变。 |
| [05 应用](index.html#E07AE-05) | 新请求正式执行 `resize`，两孔均为 R8，核对孔距和视口。 |
| [06 拒绝冲突](index.html#E07AE-06) | 仅在副本执行 `conflict`。同时要求等半径两孔为 R7 和 R6，返回 `SKETCH_SOLVE_FAILED`，版本及两个 R8 均不变。 |
| [07 交换驱动](index.html#E07AE-07) | 按下方第一组操作改左孔为参考、右孔驱动至 R6。两孔均缩小。 |
| [08 交接](index.html#E07AE-08) | 第二组操作移除并重建水平约束，恢复 R8。保存重开后对比结构化数据，双击草图。手工编辑期间 MCP 写入应返回 `EDITOR_BUSY`。 |
| [09 参考尺寸](index.html#E07AE-09) | 选工具箱“修改尺寸”图标，点左孔带括号的半径标注。参考值只读。取消参考，输入 6 并应用，检查品红冲突提示，取消后两孔不变。 |
| [10 驱动尺寸](index.html#E07AE-10) | 继续点右孔半径，输入 6 并应用，左孔参考值跟随。中键结束修改尺寸，仍在草图编辑器。 |
| [11 撤销](index.html#E07AE-11) | 撤销并核对草图恢复至修改前的 R8，退出编辑。 |
| [12 拉伸](index.html#E07AE-12) | 将草图编号与 `extrude` 合并调用 `cae_part_extrude`。实体体积应为 (100 × 50 − 2π × 8²) × 5 ≈ 22989.380702 mm³。关联后再编辑应返回 `SKETCH_IN_USE`。 |

第 07、08 步分别取下列两个数组作为 `operations`，每次使用最新的模型版本。

```json
[
  [
    {"op":"dimension","constraint_id":4,"driving":false},
    {"op":"dimension","constraint_id":5,"driving":true,"value":6}
  ],
  [
    {"op":"remove_constraint","constraint_id":7},
    {"op":"constrain","type":"horizontal","entity1":1},
    {"op":"dimension","constraint_id":5,"value":8}
  ]
]
```

## 复测与边界

```sh
cmake --build build -j3 --target gmp_ise gmp_mcp gmp_native_session_test
ctest --test-dir build --output-on-failure -R '^gmp_native_session$'
GMP_SCREENSHOT_DIR="$(mktemp -d)" GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_sketch_edit_contract ./build/gmp_ise
```

对照 Abaqus/CAE [修改尺寸](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-skeeditdimensions.htm) 和[标注尺寸](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-skedimtech.htm)。在 Abaqus 手工创建同尺寸草图，记录等半径、参考、冲突、连续选择和退出手势的差异。Windows 使用同批两个 EXE，核对 50 项工具和 11 项原生能力。两端实机对照见 E01 第 150 项，待执行。

本轮只测 macOS 原生会话和双孔板路径。录制前半段由 MCP 调用桌面建模命令，后半段由 Qt 事件操作桌面控件。附加预演覆盖重合、平行、垂直、等长、线长、角度和三类相切，未遍历所有几何组合。尚不支持通过本接口重建关联特征、在任意面上绘制、切削或添加样条相切约束。参数管理器与尺寸方程待实现。显示网格不代表分析网格或求解结果。

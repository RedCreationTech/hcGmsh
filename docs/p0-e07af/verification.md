# E07AF　MCP 修改关联草图与特征重建

[逐步实录](index.html) · [示例数据](shared.json) · [定向回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

本例用同一张 XY 草图拉伸两块板。下板再用桌面工具沿 X 方向的中面切分。改宽时，要保留两块板、三个特征和下板两个体域的身份。故意让第二条历史失败，检查第一条历史是否也撤销。

在空白副本打开本机桥并允许编辑。每次写入带上会话、工程、预期版本和唯一请求号。示例中的图元编号适用于此新草图。修改其他工程时先按对象编号读取草图并核实引用。实录由独立 MCP 进程调用真实桌面建模命令，切分用 Qt 控件点击。

## 验收顺序

| 录像 | 操作和预期 |
|---|---|
| [01 矩形](index.html#E07AF-01) | 用 `draw` 调 `cae_sketch_draw`，以原点为中心，尺寸 100 × 50 mm。独立草图请求重建应返回 `SKETCH_NOT_LINKED`。 |
| [02 两次拉伸](index.html#E07AF-02) | 分别将 `parts` 中两项与相同 `sketch_id` 交给 `cae_part_extrude`。Upper 沿正 Z 拉伸 5 mm，Lower 沿负 Z 拉伸 3 mm。 |
| [03 推荐中面](index.html#E07AF-03) | 选 Lower，在部件模块打开切分，选择体、切割平面、推荐中面。预览切面位于 X = 0。 |
| [04 体域](index.html#E07AF-04) | 创建切分并保存，记录原草图、两部件、两拉伸和切分的编号，以及下板两个体域名。 |
| [05 默认保护](index.html#E07AF-05) | `cae_sketch_edit` 省略 `regenerate` 时返回 `SKETCH_IN_USE`，传字符串形式的 true 也应拒绝。只替换第一条边造成开口时，重建失败并指出第一个基本特征。 |
| [06 预演](index.html#E07AF-06) | 将 `widen` 数组传给 `operations`，同时设 `regenerate=true` 和 `dry_run=true`。核对两部件体积、三特征顺序及下板共享界面。模型版本、未保存标志、视口网格和文件清单不变。 |
| [07 取消](index.html#E07AF-07) | 正式重建过程中点取消。收到 `REGENERATION_CANCELLED`，同样检查原状态。 |
| [08 一起提交](index.html#E07AF-08) | 换新请求号正式加宽至 120 mm。两板体积分别 30000 和 18000 mm³，模型仅增加一个版本。相同请求重发返回 `replayed=true`。 |
| [09 下板失败](index.html#E07AF-09) | 换请求号继续用旧版本应被拒绝。刷新版本后，仅在副本用 `miss` 把轮廓平移至 X = 10～130 mm。原切面落在实体外，核对 `failed_feature_id` 指向下板切分。 |
| [10 回滚核对](index.html#E07AF-10) | 重新读取两个实体的 BREP 体积，保持 30000 和 18000 mm³。核对体域名、共节点界面、原预览网格、工程版本与目录文件，无本次失败遗留文件。 |
| [11 修正](index.html#E07AF-11) | 用 `recover` 将轮廓居中、改宽为 110 mm。核对上下板体积为 27500 和 16500 mm³。 |
| [12 重开](index.html#E07AF-12) | 保存重开，刷新会话和工程标识，按原编号读回草图、部件及其末特征，复核体积、下板体域名和共享界面。 |

## 复测和双端差异

```sh
cmake --build build -j3 --target gmp_ise gmp_mcp gmp_native_session_test
ctest --test-dir build --output-on-failure -R '^gmp_native_session$'
GMP_SCREENSHOT_DIR="$(mktemp -d)" GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_sketch_rebuild_contract ./build/gmp_ise
```

依据 Abaqus/CAE [重新生成的概念](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-c-ftsconcregenerateregeneration.htm)和[重新生成部件或装配](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsregenbtn.htm)。在 Abaqus 建立等效下板并通过固定基准平面 X = 0 切分，编辑基本特征轮廓，执行 Feature → Regenerate。失败时选 Undo Changes，比较切分前后体积和恢复状态。另记 Keep Changes 的抑制行为。共享草图跨部件一次提交是 GMP-ISE 的 MCP 功能，单独在 Windows 核对。

仅在 macOS 核验上述实体拉伸和中面切分路径。MCP 失败时整批撤销，未开放保留失败更改和自动抑制。直接引用被抑制、历史待处理、实体区域无法唯一匹配时应先在桌面处理。旋转、扫掠、复杂加工、装配及求解依赖均需独立复测。双端实测见 E01 第 151 项，待验。

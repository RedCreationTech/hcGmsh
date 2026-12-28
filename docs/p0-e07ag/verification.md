# E07AG　重建失败时保留更改与自动恢复

[逐步实录](index.html) · [共享矩形数据](../p0-e07af/shared.json) · [回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

按 Abaqus/CAE [重新生成部件或装配](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsregenbtn.htm) 和[抑制特征](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsfeaturesuppressbtn.htm)的操作流程验收。先撤销失败的修改，再保留指定更改并抑制失败特征。修正原因后检查自动恢复。MCP 通过回执和特征编号选择处理范围，桌面交互通过特征树、右键操作和确认框验收。

## 复测顺序

使用工程副本。尺寸单位为毫米。MCP 连接同版桌面，确认可写工程和模型版本。写入参数规则及错误码见手册。复用 E07AF 的数据文件，其中 `draw` 是矩形草图，`parts` 是两次拉伸，`miss` 和 `recover` 分别是移出切面和居中修正的编辑数组。

| 录像 | 操作及预期 |
|---|---|
| [01 新建轮廓](index.html#E07AG-01) | 用 `cae_sketch_draw` 绘制以原点为中心的 100 × 50 矩形。 |
| [02 创建两板](index.html#E07AG-02) | 两次 `cae_part_extrude` 引用同一张草图。Upper 高 5，Lower 反向拉伸 3。 |
| [03 预览](index.html#E07AG-03) | 选择下板。切分 → 体 → 切割平面 → 推荐中面。 |
| [04 首次切分](index.html#E07AG-04) | 确认 X = 0 切分。核对两个体域，记录基本特征和切分编号。 |
| [05 后继切分](index.html#E07AG-05) | 依次选择左、右体域，中键完成各次选择，推荐中面并创建切分。核对四个体域和三级切分的父项关系。 |
| [06 手工抑制](index.html#E07AG-06) | 手工抑制第三道切分并确认，核对暂停图标，记录剩余三个体域名。第三项应为已抑制，且无失败标记。保存原工程。 |
| [07 默认撤销](index.html#E07AG-07) | 以 `regenerate:true` 尝试 `miss`，轮廓移到 X = 10～130，原切面失效。核对回执仅要求抑制第一、二项，草图、历史、网格、目录、未保存标志和版本不变。 |
| [08 范围检查](index.html#E07AG-08) | 依次尝试漏掉子项、重复编号、多选手工抑制项和未启用重建。仅替换第一条边会导致基本轮廓开口，禁止抑制基本特征。原工程保持不变。 |
| [09 保留预演](index.html#E07AG-09) | `keep_changes_for` 使用完整的两项编号，先执行 `dry_run:true`。核对首项直接失败、第二项随父项抑制、下板预计剩一个体域。原工程仍有三个。 |
| [10 正式保留](index.html#E07AG-10) | 新请求号正式提交，版本只增加一次。上下板重心 X = 70，体积分别 30000 和 18000 mm³。下板仅基本拉伸生效。前两项带警告图标，显示重建失败并带原因，第三项保留手工抑制。 |
| [11 保存重开](index.html#E07AG-11) | 重开后按原编号核对两板实体、失败原因和抑制状态。模型树悬停可看失败项及依赖项说明。 |
| [12 自动恢复](index.html#E07AG-12) | 以 `recover` 改回居中宽 110。旧抑制清单应被拒绝。去掉清单，先预演再提交。前两项自动恢复、第三项保持抑制。保存重开后核对三个原体域、至少两个共享界面、重心 X = 0，体积为 27500 和 16500 mm³。 |

## 定向命令

```sh
cmake --build build -j3 --target gmp_ise gmp_mcp gmp_native_session_test
ctest --test-dir build --output-on-failure -R '^gmp_native_session$'
GMP_SCREENSHOT_DIR="$(mktemp -d)" GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_sketch_keep_contract ./build/gmp_ise
```

## 双端待验

Windows 端在 `tools/list` 核对 `cae_sketch_edit` 的 `keep_changes_for` 字符串数组。Abaqus 端以基准平面建立等效切分，手工抑制最后一项。编辑基本轮廓，分别走 Feature → Regenerate → Undo Changes 和 Keep Changes。记录依赖项抑制、修复后自动恢复及手工抑制状态。跨两部件的单事务和 MCP 字段仅在 GMP-ISE 端核对。见 E01 第 152 项。

本机覆盖共享拉伸和三级平面切分。实录使用独立 MCP 客户端、Qt 点击及桌面特征命令，回执记录程序断言。未涵盖全部布尔、切削、装配依赖或多分支组合。默认不保留失败更改。仅对可识别的几何依赖失败提供可抑制清单。

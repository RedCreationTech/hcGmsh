# E03J　装配壳面与内部面选侧

[逐步播放](index.html) · [测试与 MCP 回执](checks.txt) · [双端第 62 项](../E01-Windows与Abaqus双端验收.md) · [剩余清单](../CAE现有交互补齐清单.md)

对照 Abaqus/CAE [创建表面](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-sethelpcreatesurf.htm)和[指定区域的一侧](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-picconcside.htm)。棕色和紫色用于本次选择。重新编辑单侧表面时，棕色代表之前保存的那一侧。

## 实体内部面

1. 创建三维实体，在草图中画对角点为 (0, −15) 和 (40, 15) 的矩形，拉伸 48 mm。保存切分前副本。装配一个独立实例，种子尺寸设为 6 mm。沿 Z=24 mm 切成两个实体。
2. 工具 → 表面 → 创建，输入 Interface，选几何并继续。筛选内部面，在视口中点选切面，按中键。周围几何应半透明，提示区显示棕色和紫色，不提供两侧。
3. 点上一步，检查选面保留。按中键，再点紫色。双击树中的 Interface，按中键，再点棕色，核对保存方向未变。再编辑一次，改选紫色，方向应反转。
4. 保存重开，构建装配。Interface 应只含一张面，这张面应同时毗邻两个实体。在交换工具中运行 MCP 只读自测。

## 壳面与模型实例

1. 打开切分前副本。形状 → 壳 → 从实体，点选实体并用中键完成。创建独立实例，按相同步骤创建 Skin，筛选壳面。
2. 点选顶面，按 Shift 加选右侧面，按中键。点翻转一个面，再点右侧面，只有右侧面的颜色应改变。点棕色保存。
3. 双击 Skin，按中键后取消，核对原定义不变。再次编辑，选棕色，检查两张面的方向均保留。
4. 创建 DoubleSkin，选择相同两张面，翻转顶面，点两侧。保存并重开，核对两面均定义为双侧。执行 [MCP 手册 AM 节](../MCP跨AI会话使用手册.md)中的只读检查。
5. 在 Middle 中引用源模型并上移 11 mm。在 Top 中引用 Middle，上移 13 mm 并绕 Z 轴旋转 90°。保存重开，构建装配并生成二维网格。核对下表。

| 表面 | 源模型顶面 | 源模型右侧面 | 顶层物理组 |
|---|---|---|---|
| Skin | Front | Back | Middle-1.Model-1-1.Skin |
| DoubleSkin | Both | Both | Middle-1.Model-1-1.DoubleSkin |

两个组各含两张自由壳面，每个节点都应在 Z=72 或 Y=40 的平面上，两张面都应有公共边以外的节点。源模型两张面的质心分别为 (20, 0, 48) 和 (40, 0, 24)。Front 和 Back 相对源面的三角形方向定义，不能从当前观察方向或屏幕颜色直接推断。

## 复测与适用范围

```sh
ctest --test-dir build -R '^gmp_project_store$' --output-on-failure
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=part_ui_e03_surface_sides GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
```

巡览使用 Qt 鼠标事件、菜单动作、控件设值和项目副本。独立 MCP 进程核对内部面模型、壳面源模型与顶层会话。对象方向由模型接口回读，嵌套路径和节点坐标由装配与 Gmsh 接口复查。定向单测另查同一子模型的两次引用和方向缺失时的拒绝行为。

物理组只携带面成员。桌面输入同步遇到引用有向表面的接触或压力时会报告不支持，片尾用临时模型对象触发两次拦截并移除。没有向求解节点提交作业。双侧在 Abaqus 中也受接触公式与分析类型限制。曲面、镜像后的颜色、混合拓扑、单元面、求解器方向传递以及 Windows 与 Abaqus 双端实机差异仍待复核。

解压离线验收包后，可在包根目录运行 `python3 -B tests/verify_surface_sides.py`。脚本需要 FFmpeg，按章节时间轴抽查切面重编前后的颜色，以及翻转右侧面时顶面颜色是否保持不变。

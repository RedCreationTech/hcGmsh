# GMP-ISE 工程约定（AGENTS.md）

> 适用于本仓库的协作约定。随流程演进同步维护。

## CAE 验收成片的定期发布

每轮本地保留带中文字幕和晓晓 1.2 倍速配音的正式 MP4，更新验收总包。按 [B 站发布规则](docs/CAE验收视频字幕与配音.md#b-站发布与本地留存) 执行，每 3 小时由本机已有同步任务检查。新增功能归入已有专题时，只在原 BV 末尾追加分 P，不拆稿、不拼接、不新建同名专题。只有核实线上没有对应专题时才首次建稿。回执不明、原分 P 有变或平台限制时暂停核对。仅改规则或测试队列时使用离线测试与只读检查，禁止用真实投稿作测试。

## 构建与测试命令

```bash
# 构建（Qt 6/C++17，需 Gmsh、OpenCASCADE、Eigen3、Boost、VTK）
cmake --build build -j4

# 单元测试
ctest --test-dir build --output-on-failure

# 全量真实点击 GUI 巡览（当前基线 121 步）
mkdir -p /tmp/gmp-ui-tour
GMP_TOUR_REAL_CLICKS=1 GMP_SCREENSHOT_DIR=/tmp/gmp-ui-tour ./build/gmp_ise

# 定向巡览：只跑名称包含过滤词的步骤（1~2 个用例）
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=<步骤名片段> \
  GMP_SCREENSHOT_DIR=/tmp/gmp-ui-tour ./build/gmp_ise
```

## 测试策略（2026-09-27 用户修订）

1. **日常修改**：每次代码修改后，只运行与本次修改直接相关的 1~2 个定向用例：
   - 优先用 `GMP_TOUR_STEP_FILTER` 定向运行对应巡览步骤；
   - 涉及数据合同/schema 时运行 `ctest`。
2. **用例缺失即补**：若本轮修改没有可直接定向的测试用例，应当先新增一个最小定向用例（巡览步骤或 ctest），再执行它——不允许"改了但没有测"就交付。
3. **全量巡检**（真实点击全量巡览 + CTest）**只在用户明确要求时执行**；用户未要求不得擅自全量跑。`git commit` 前也以定向用例为准。
4. 全量巡览基线只增不减：新增用例在既有基线上递增，不得删减既有断言换取通过。

## 巡览步骤过滤速查

| 场景 | GMP_TOUR_STEP_FILTER 值 |
|---|---|
| 工具栏场景（S1~S6） | `GMP_TOUR_TOOLBAR_SCENARIOS=1` + `s1`…`s6` |
| 最大化展开 | `GMP_TOUR_MAXIMIZE_ONLY=1` 或 `maximize` |
| 工作窗合同 | `i04_work_window_contracts` |
| 作业监控 | `remote_job_monitor` |
| 拉伸成孔 | `sketch_nested` |
| 回放工具组 | `playback_controls` |
| 应用档案选择器 | `app_profile_selector_contract` |
| 网格清单摘要（需先生成网格，含 fixture） | `mesh_manifest_summary`（单独跑缺 fixture 会失败，用全量） |
| CDP 材料表单 | `cdp_material_form` |
| G1 各向同性材料表单（夹具自建快照隔离） | `g1_isotropic_material_form_contract` |
| Exodus 网格导入 | `exodus_import` |
| Section 指派语义（W-01b） | `section_assignment_contract` |
| 物理组新建选择集（W-01c） | `selection_from_group_contract` |
| BC/Function 类型扩展（W-03c） | `bc_function_dirichlet_contract` |
| Step→Executioner 映射（W-03e） | `step_executioner_contract` |
| Physics action 生成（W-03b） | `physics_action_contract` |
| 场/历史输出套餐（W-03d） | `outputs_package_contract` |
| 新建项目 MOOSE 上下文隔离 | `project_context_isolation_contract` |
| 项目重开物理组清单/引用校验恢复（2026-09-17-019） | `project_reopen_group_contract` |
| 另存为副本网格路径迁移（2026-09-17-024） | `project_save_as_mesh_migration_contract` |
| 保存可便携化：外部文件收编项目工作目录 + 相对路径落盘/加载解析（2026-12-18） | `project_portable_relative_paths_contract` |
| M2 混凝土自由热膨胀原生网格、表单与输入（配套定向 CTest 为 `gmp_native_input`） | `native_prism_contract` |
| M1 原生 MCP 与人工建模交接（配套定向 CTest 为 `gmp_native_session`） | `native_model_session_contract` |
| 树↔文档投影一致性（TASK-V02-014，含真实 G1 等价判据） | `model_tree_projection_contract` |
| V01 演示菜单合同（载入 V01 单轴拉伸，真实菜单 action） | `v01_demo_menu_contract` |
| 模块弹窗样式采集（42 张逐 TAB 截图，需 GMP_UI_AUDIT=1） | `audit_`（如 `audit_form`、`audit_mesh`） |
| 用户手册窗口合同（F1/目录加载 + 详情页无横向滚动条断言：ch1/ch2 idealWidth ≤ 视口） | `user_manual` |
| 手册标题栏双击 zoom 合同（Qt::Window 窗；Qt 合成双击 + 原生 NSWindow -zoom: swizzle 两路断言 isMaximized 可往返且 flags/标题栏完好，见 src/MacWindowZoomFix.mm） | `user_manual_titlebar_dblclick` |
| Abaqus inp→gmsh 参考转换器（tools/inp2msh.py；定向 ctest 非巡览步骤，含夹具与手算断言，`ctest -R` 过滤） | `inp2msh_mini` |

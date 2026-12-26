# GMP-ISE MCP 功能与测试手册

[离线手册与逐项视频](index.html) · [案例和字段定义](cases.json) · [MCP 直接录制的视口](bridge.mp4) · [自测日志摘要](checks.txt) · [跨 AI 会话配置与示例](../MCP跨AI会话使用手册.md)

## 证据与使用方法

当前 `tools/list` 返回 45 项工具。用例从 TEST-001 编到 TEST-048，最后三例复测有保护条件的工具，检索英文工具名也可定位。视频按实际调用顺序排列，另有五段人工接手、错误保护和重开检查。首段为 Qt 测试窗口操作实录，其余 39 个片段展示独立进程的实际请求和回执摘要。自然语言为给其他 AI 客户端的示例提示，脚本直接调用 JSON-RPC。未测试特定第三方模型的语义解析。

| 测试层 | 验收结果 |
|---|---|
| 独立 stdio 客户端与桌面 | 6 个原生模型工具、截图、旋转和录像共 9 项正向验证。真实输入对照和重开通过。 |
| 独立无界面进程 | 39 项调用，33 项正向通过，6 项按预期拒绝。后三项 GUI 工具在此复核无桥接保护，计数与上一行重叠。 |
| 互不重复的覆盖 | 45 项均有正向用例。016、017、027 验证未授权、程序缺失和控制端离线。046～048 分别通过本地测试接收端、模拟控制端和参考程序，未验证对应生产服务。 |
| HTTP | gmp_mcp_specimen 定向 CTest 通过，含测试桥接与控制服务。另见 [R25 HTTP 实录](../p0-r26/verification.md) 的令牌、权限、旧版本、幂等与重连验证。 |

在空白副本中逐项执行。点击手册的具体条目可看入参、实测值和断言，回执中的 `.length` 表示列表长度。模拟的试验数据、许用值、寿命与设备参数仅用于验证程序流程。未连接物理设备。无界面示例使用合成数据，作业查询和下载单独复用已完成的 R24 热膨胀作业，与 CT-25 没有求解关联。

## 在其他 AI 客户端使用

1. 启动桌面副本，在工具菜单开启本机桥接。客户端配置 `gmp_mcp --stdio --gui-bridge http://127.0.0.1:18420`，地址换成桌面实际端口。令牌通过进程环境配置，不放进提示词或验收日志。握手后调用 `tools/list`，确认工具和参数定义。
2. 先传入 TEST-001、002 的中文提示。参数中的 `$session` 和 `$project` 换为当前会话与工程 ID，`$revision` 换成最新整数版本，`$fresh` 是每次新意图的唯一请求号。重试同一请求必须保留请求号和全部参数。`$T` 使用读回的变量对象 ID。`$WORK` 换成独立可写目录。
3. 只有已获授权且桌面允许写入才调用原生写工具。对 `cae_model_apply` 先另用请求号和 `dry_run=true` 预检，确认后重新核对版本，再正式提交。切换模型、重开、变更版本后重新读取，并在完成后撤权。
4. 示例命令为标准 MCP 的 `tools/call`，各案例给出其中的 `arguments`。客户端应核对响应 id、isError 和 content。普通工具解析文本 JSON 的 ok，截图解码 image/png。TEST-016、017、027 的正确表现是明确拒绝。

```json
{"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"list_specimen_templates","arguments":{}}}
```

## 复测与录制

环境需要 Python 3、Gmsh、FFmpeg、本机 Qt 构建。下面的命令在仓库根目录运行。JOB 设置为有读取权限且含 CSV 和 Exodus 的已完成测试作业。省略 --job 时跳过 TEST-018、019。默认不启动新求解。加 --isolated 时只在本机临时目录执行参考程序，需可执行的 tests/r11_prism_solver.py 和安装 meshio、numpy、scipy、netCDF4 的 Python。$LOOPBACK 由脚本创建并关闭，禁止替换为生产地址。$REPO 是仓库根目录。原始日志可能包含内部路径，使用独立目录保存。

```bash
cmake --build build -j4 --target gmp_ise gmp_mcp gmp_mcp_specimen_test
ctest --test-dir build -R '^gmp_mcp_specimen$' --output-on-failure
T="$(mktemp -d)"
mkdir "$T/gui"
GMP_PART_RECORD=1 GMP_TOUR_REAL_CLICKS=1 GMP_SCREENSHOT_DIR="$T/gui" GMP_TOUR_STEP_FILTER=native_prism_contract ./build/gmp_ise
python3 tests/mcp_acceptance.py --isolated --output "$T/cli" --job "$JOB" --lims http://127.0.0.1:8200
```

重建手册需 Pandoc，录制回执页需 Node、playwright-core 和 Chromium。将 CLI 设为上面脚本输出的首行目录。CHROME 可指向已安装的浏览器。仅完整 39 条无界面调用、3 条隔离测试和 GUI 巡览都通过后生成。

```bash
python3 tools/mcp_review.py prepare "$CLI" "$T/gui"
node tools/record_mcp_cases.cjs "$CLI" "$T/gui"
python3 tools/encode_part_ui_tour.py "$T/gui" --batch MCP --output docs/p0-mcp/MCP-45.mp4
python3 tools/mcp_review.py finish "$CLI" "$T/gui"
```

## 用例目录

| 用例 | 工具 | 覆盖方式 | 演示秒数 |
|---|---|---|---|
| TEST-001 | [`cae_session_get`](index.html#TEST-001) | 桌面实测 | [0.00–2.40](MCP-45.mp4#t=0.0,2.4) |
| TEST-002 | [`cae_model_read`](index.html#TEST-002) | 桌面实测 | [2.40–4.80](MCP-45.mp4#t=2.4,4.8) |
| TEST-003 | [`cae_thermal_prism`](index.html#TEST-003) | 桌面实测 | [4.80–7.45](MCP-45.mp4#t=4.8,7.45) |
| TEST-004 | [`cae_mesh_generate`](index.html#TEST-004) | 桌面实测 | [7.45–11.25](MCP-45.mp4#t=7.45,11.25) |
| TEST-005 | [`cae_input`](index.html#TEST-005) | 桌面实测 | [11.25–13.80](MCP-45.mp4#t=11.25,13.8) |
| TEST-006 | [`cae_model_apply`](index.html#TEST-006) | 桌面实测 | [41.35–44.85](MCP-45.mp4#t=41.35,44.85) |
| TEST-007 | [`list_specimen_templates`](index.html#TEST-007) | 正向实测 | [55.35–62.55](MCP-45.mp4#t=55.35,62.55) |
| TEST-008 | [`list_material_presets`](index.html#TEST-008) | 正向实测 | [62.55–69.75](MCP-45.mp4#t=62.55,69.75) |
| TEST-009 | [`check_simulation_backend`](index.html#TEST-009) | 正向实测 | [69.75–76.95](MCP-45.mp4#t=69.75,76.95) |
| TEST-010 | [`estimate_virtual_specimen`](index.html#TEST-010) | 正向实测 | [76.95–84.15](MCP-45.mp4#t=76.95,84.15) |
| TEST-011 | [`create_specimen_simulation`](index.html#TEST-011) | 正向实测 | [84.15–91.35](MCP-45.mp4#t=84.15,91.35) |
| TEST-012 | [`build_specimen_mesh`](index.html#TEST-012) | 正向实测 | [148.95–156.15](MCP-45.mp4#t=148.95,156.15) |
| TEST-013 | [`get_moose_input_preview`](index.html#TEST-013) | 正向实测 | [91.35–98.55](MCP-45.mp4#t=91.35,98.55) |
| TEST-014 | [`validate_simulation_workflow`](index.html#TEST-014) | 正向实测 | [98.55–105.75](MCP-45.mp4#t=98.55,105.75) |
| TEST-015 | [`export_job_snapshot`](index.html#TEST-015) | 正向实测 | [105.75–112.95](MCP-45.mp4#t=105.75,112.95) |
| TEST-016 | [`submit_remote_job`](index.html#TEST-016) | 预期拒绝 | [112.95–120.15](MCP-45.mp4#t=112.95,120.15) |
| TEST-017 | [`run_local_moose_job`](index.html#TEST-017) | 预期拒绝 | [120.15–127.35](MCP-45.mp4#t=120.15,127.35) |
| TEST-018 | [`get_job_status`](index.html#TEST-018) | 正向实测 | [127.35–134.55](MCP-45.mp4#t=127.35,134.55) |
| TEST-019 | [`fetch_job_results`](index.html#TEST-019) | 正向实测 | [134.55–141.75](MCP-45.mp4#t=134.55,141.75) |
| TEST-020 | [`extract_test_metrics`](index.html#TEST-020) | 正向实测 | [156.15–163.35](MCP-45.mp4#t=156.15,163.35) |
| TEST-021 | [`compare_with_experiment_csv`](index.html#TEST-021) | 正向实测 | [163.35–170.55](MCP-45.mp4#t=163.35,170.55) |
| TEST-022 | [`capture_viewport_snapshot`](index.html#TEST-022) | 桌面实测 | [13.80–17.05](MCP-45.mp4#t=13.8,17.05) |
| TEST-023 | [`analyze_specimen_identifiability`](index.html#TEST-023) | 正向实测 | [170.55–177.75](MCP-45.mp4#t=170.55,177.75) |
| TEST-024 | [`calibrate_material_from_csv`](index.html#TEST-024) | 正向实测 | [177.75–184.95](MCP-45.mp4#t=177.75,184.95) |
| TEST-025 | [`create_fracture_propagation_simulation`](index.html#TEST-025) | 正向实测 | [184.95–192.15](MCP-45.mp4#t=184.95,192.15) |
| TEST-026 | [`compute_virtual_allowables`](index.html#TEST-026) | 正向实测 | [192.15–199.35](MCP-45.mp4#t=192.15,199.35) |
| TEST-027 | [`interact_live_moose_control`](index.html#TEST-027) | 预期拒绝 | [199.35–206.55](MCP-45.mp4#t=199.35,206.55) |
| TEST-028 | [`export_fmu_hsrc_package`](index.html#TEST-028) | 正向实测 | [141.75–148.95](MCP-45.mp4#t=141.75,148.95) |
| TEST-029 | [`generate_test_report`](index.html#TEST-029) | 正向实测 | [206.55–213.75](MCP-45.mp4#t=206.55,213.75) |
| TEST-030 | [`control_gui_viewport`](index.html#TEST-030) | 桌面实测 | [19.85–24.25](MCP-45.mp4#t=19.85,24.25) |
| TEST-031 | [`record_gui_video`](index.html#TEST-031) | 桌面实测 | [17.05–19.85](MCP-45.mp4#t=17.05,19.85) |
| TEST-032 | [`correct_machine_compliance`](index.html#TEST-032) | 正向实测 | [213.75–220.95](MCP-45.mp4#t=213.75,220.95) |
| TEST-033 | [`run_specimen_doe_sweep`](index.html#TEST-033) | 正向实测 | [220.95–228.15](MCP-45.mp4#t=220.95,228.15) |
| TEST-034 | [`analyze_cyclic_fatigue_hysteresis`](index.html#TEST-034) | 正向实测 | [228.15–235.35](MCP-45.mp4#t=228.15,235.35) |
| TEST-035 | [`recommend_testing_machine`](index.html#TEST-035) | 正向实测 | [235.35–242.55](MCP-45.mp4#t=235.35,242.55) |
| TEST-036 | [`generate_test_procedure`](index.html#TEST-036) | 正向实测 | [242.55–249.75](MCP-45.mp4#t=242.55,249.75) |
| TEST-037 | [`simulate_servo_pid_tracking`](index.html#TEST-037) | 正向实测 | [249.75–256.95](MCP-45.mp4#t=249.75,256.95) |
| TEST-038 | [`auto_calibrate_digital_twin`](index.html#TEST-038) | 正向实测 | [256.95–264.15](MCP-45.mp4#t=256.95,264.15) |
| TEST-039 | [`compute_biaxial_yield_locus`](index.html#TEST-039) | 正向实测 | [264.15–271.35](MCP-45.mp4#t=264.15,271.35) |
| TEST-040 | [`export_sinomach_lims_bundle`](index.html#TEST-040) | 正向实测 | [271.35–278.55](MCP-45.mp4#t=271.35,278.55) |
| TEST-041 | [`simulate_creep_rupture`](index.html#TEST-041) | 正向实测 | [278.55–285.75](MCP-45.mp4#t=278.55,285.75) |
| TEST-042 | [`simulate_hydrogen_embrittlement`](index.html#TEST-042) | 正向实测 | [285.75–292.95](MCP-45.mp4#t=285.75,292.95) |
| TEST-043 | [`simulate_chaboche_ratcheting`](index.html#TEST-043) | 正向实测 | [292.95–300.15](MCP-45.mp4#t=292.95,300.15) |
| TEST-044 | [`update_bayesian_allowables_active_learning`](index.html#TEST-044) | 正向实测 | [300.15–307.35](MCP-45.mp4#t=300.15,307.35) |
| TEST-045 | [`run_hsrc_hybrid_iteration`](index.html#TEST-045) | 正向实测 | [307.35–314.55](MCP-45.mp4#t=307.35,314.55) |
| TEST-046 | [`submit_remote_job`](index.html#TEST-046) | 隔离正向 | [314.55–321.75](MCP-45.mp4#t=314.55,321.75) |
| TEST-047 | [`interact_live_moose_control`](index.html#TEST-047) | 隔离正向 | [321.75–328.95](MCP-45.mp4#t=321.75,328.95) |
| TEST-048 | [`run_local_moose_job`](index.html#TEST-048) | 隔离正向 | [328.95–336.15](MCP-45.mp4#t=328.95,336.15) |

## TEST-001　工程会话 · 桌面实测

工具 `cae_session_get`

> 请确认正在操作哪份工程，返回模型版本和编辑许可。

**预期**　核实项目与会话身份、六项原生能力、写权限。身份改变须重新读取，禁止复用旧请求。

**调用参数**　
```json
{}
```

**实测摘要**　
```json
{
  "桌面断言": "六项原生能力，已授权隔离副本"
}
```

## TEST-002　对象与引用 · 桌面实测

工具 `cae_model_read`

> 请列出当前模型对象及其引用，检查人工取消前后的差异。

**预期**　空白工程允许登记输入算例。建模后读回对象身份、参数和诊断，取消编辑前后对象数组相同。

**调用参数**　
```json
{
  "session_id": "$session",
  "project_uuid": "$project"
}
```

**实测摘要**　
```json
{
  "桌面断言": "取消后对象数组一致"
}
```

先获取当前会话并替换参数中的占位符，版本号传整数。只在隔离测试副本操作。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `kind` | string | 否 | 可选根分类，如 Materials |
| `object_id` | string | 否 | 可选对象 ID |
| `project_uuid` | string | 是 | 当前工程 UUID |
| `session_id` | string | 是 | cae_session_get 返回值 |

## TEST-003　热膨胀棱柱 · 桌面实测

工具 `cae_thermal_prism`

> 在已保存的空模型建立自由热膨胀棱柱，重复调用时不覆盖原模型。

**预期**　创建 21 个别名、3 个材料、5 个区域。再次创建应返回 PROJECT_NOT_EMPTY。

**调用参数**　
```json
{
  "session_id": "$session",
  "project_uuid": "$project",
  "expected_revision": "$revision",
  "request_id": "$fresh"
}
```

**实测摘要**　
```json
{
  "桌面断言": "21 个别名，3 个材料，5 个区域"
}
```

先获取当前会话并替换参数中的占位符，版本号传整数。只在隔离测试副本操作。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `expected_revision` | integer | 是 | 最新 model_revision |
| `project_uuid` | string | 是 | 目标工程 |
| `request_id` | string | 是 | 本会话唯一请求号 |
| `session_id` | string | 是 | 目标会话 |

## TEST-004　三维网格 · 桌面实测

工具 `cae_mesh_generate`

> 请给棱柱划分三维网格，核对五个物理组和文件指纹。

**预期**　检查体组 concrete 及四个面组。绑定真实网格，确认重划后摘要变化。

**调用参数**　
```json
{
  "session_id": "$session",
  "project_uuid": "$project",
  "expected_revision": "$revision",
  "request_id": "$fresh"
}
```

**实测摘要**　
```json
{
  "桌面断言": "353 节点，1177 单元，5 个物理组"
}
```

先获取当前会话并替换参数中的占位符，版本号传整数。只在隔离测试副本操作。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `expected_revision` | integer | 是 | 最新 model_revision |
| `project_uuid` | string | 是 | 目标工程 |
| `request_id` | string | 是 | 本会话唯一请求号 |
| `session_id` | string | 是 | 目标会话 |

## TEST-005　输入与预检 · 桌面实测

工具 `cae_input`

> 按顺序验证、预览、生成输入文件，检查初始温度和重复登记。

**预期**　缺网格时拒绝。预览与生成相同，温度含 313.15 K，重复生成后仍只有一个输入算例。交换物理组必须拒绝。

**调用参数**　
```json
{
  "action": "preview",
  "session_id": "$session",
  "project_uuid": "$project",
  "expected_revision": "$revision",
  "request_id": "$fresh"
}
```

**实测摘要**　
```json
{
  "桌面断言": "313.15 K，重复生成只保留一份输入"
}
```

先获取当前会话并替换参数中的占位符，版本号传整数。只在隔离测试副本操作。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `action` | string | 是 | 校验、预览或生成并登记当前输入 |
| `expected_revision` | integer | 是 | 最新 model_revision |
| `project_uuid` | string | 是 | 目标工程 |
| `request_id` | string | 是 | 本会话唯一请求号 |
| `session_id` | string | 是 | 目标会话 |

## TEST-006　事务与人工交接 · 桌面实测

工具 `cae_model_apply`

> 把变量 T 的初始值改成 323.15 K，并与人工输入温升 30 K 比较。

**预期**　用刚读取的对象 ID 和版本提交，核对温度与人工结果相同且网格不变。错误边界会阻止生成。

**调用参数**　
```json
{
  "operations": [
    {
      "op": "update",
      "object_id": "$T",
      "set": {
        "initial_condition": "323.15"
      }
    }
  ],
  "session_id": "$session",
  "project_uuid": "$project",
  "expected_revision": "$revision",
  "request_id": "$fresh"
}
```

**实测摘要**　
```json
{
  "桌面断言": "323.15 K，与人工修改后的输入一致"
}
```

先获取当前会话并替换参数中的占位符，版本号传整数。只在隔离测试副本操作。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `dry_run` | boolean | 否 | 预演并回滚 |
| `expected_revision` | integer | 是 | 上次读回的 model_revision |
| `operations` | array | 是 |  |
| `project_uuid` | string | 是 | 目标工程 |
| `request_id` | string | 是 | 本会话唯一请求号，预演和正式执行分别使用新号 |
| `session_id` | string | 是 | 目标会话 |

## TEST-007　试样模板 · 正向实测

工具 `list_specimen_templates`

> 请列出所有试样模板，确认紧凑拉伸模板可用。

**预期**　返回 7 种模板，模板 ID 可用于后续建模。

**调用参数**　
```json
{}
```

**实测摘要**　
```json
{
  "ok": true,
  "count": 7,
  "templates.length": 7
}
```

## TEST-008　预设材料 · 正向实测

工具 `list_material_presets`

> 请列出可用材料，找到 45 号钢和钛合金。

**预期**　返回 6 种预设，核对材料标识和单位。

**调用参数**　
```json
{}
```

**实测摘要**　
```json
{
  "ok": true,
  "count": 6,
  "materials.length": 6
}
```

## TEST-009　运行环境 · 正向实测

工具 `check_simulation_backend`

> 检查 Gmsh 和 LIMS 可用性，不要创建作业。

**预期**　核对 Gmsh 可用、无界面桥接关闭，另读 LIMS 状态。可达性不代表求解成功。

**调用参数**　
```json
{
  "lims_base_url": "http://127.0.0.1:8200"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "gmsh_available": true,
  "lims_reachable": true,
  "gui_bridge_online": false
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `lims_base_url` | string | 否 | 可选覆盖 LIMS Facade 地址 |

## TEST-010　试样估算 · 正向实测

工具 `estimate_virtual_specimen`

> 预估 45 号钢狗骨试样的截面积和弹性刚度。

**预期**　面积和刚度大于零，核对毫米及千牛单位。

**调用参数**　
```json
{
  "template_id": "tensile_dogbone",
  "material_id": "steel_45"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "cross_section_area_mm2": 50,
  "elastic_stiffness_kn_per_mm": 210
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `dim` | integer | 否 | 几何维度：2 或 3 |
| `end_time` | number | 否 | 加载总时间 (s) |
| `friction_coefficient` | number | 否 | 压盘库仑摩擦系数（compression_cylinder） |
| `furnace_temp_c` | number | 否 | TMF 高温炉温度 (°C) |
| `geometry` | object | 否 | 几何尺寸覆写（SI 单位 m，如 gauge_length/gauge_width/thickness/width_W/crack_length_a/diameter/height） |
| `machine_capacity_kn` | number | 否 | 目标试验机量程 (kN)，不填时自动推荐中机试验标准机型 |
| `material_id` | string | 否 | 材料预设 ID |
| `material_overrides` | object | 否 | 可选材料参数覆写（SI 单位 Pa/K） |
| `max_stroke_mm` | number | 否 | 试验机最大安全行程 (mm)，默认 100 |
| `target_displacement` | number | 否 | 目标加载位移 (m)，与 target_displacement_mm 二选一 |
| `target_displacement_mm` | number | 否 | 目标加载位移 (mm) |
| `template_id` | string | 是 | 试样模板 ID |

## TEST-011　双销孔试样 CT-25 · 正向实测

工具 `create_specimen_simulation`

> 建立宽 50、厚 12、裂纹长 25、销孔直径 12 毫米的三维紧凑拉伸试样，生成网格和输入，不提交。

**预期**　裂纹比 a/W 为 0.5，核对裂尖、两个销孔物理组、项目、输入和非空网格。尺寸传入米。

**调用参数**　
```json
{
  "template_id": "ct_fracture",
  "dim": 3,
  "mesh_size": 0.004,
  "refined_mesh_size": 0.0009,
  "geometry": {
    "width_W": 0.05,
    "thickness_B": 0.012,
    "crack_length_a": 0.025,
    "pin_diameter": 0.012
  },
  "case_name": "CT-25",
  "sync_gui": false,
  "export_snapshot": true
}
```

**实测摘要**　
```json
{
  "ok": true,
  "node_count": 2329,
  "element_count": 9678,
  "physical_groups": [
    "crack_front",
    "pin_top",
    "pin_bottom",
    "back_face",
    "specimen"
  ],
  "a_over_W": 0.5
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `application_profile_id` | string | 否 | MOOSE 应用档案 ID，默认 hc_moose-opt |
| `case_name` | string | 否 | 算例名称（用于项目文件与目录命名） |
| `cyclic_cycles` | integer | 否 | 低周疲劳循环周次（loading_mode=cyclic_lcf） |
| `dim` | integer | 否 | 几何维度：2 或 3 |
| `elastic_only` | boolean | 否 | 是否使用纯线弹性本构 |
| `elem_order` | integer | 否 | 单元阶次：1 或 2 |
| `enable_web_server_control` | boolean | 否 | 是否注入 MOOSE WebServerControl（支持运行中实时交互调控） |
| `end_time` | number | 否 | 模拟时长 (s) |
| `export_snapshot` | boolean | 否 | 是否同步导出 Snapshot v2，默认 true |
| `friction_coefficient` | number | 否 | 压缩压盘摩擦系数 |
| `furnace_temp_c` | number | 否 | 高温炉温度 (°C，用于 tmf_high_temp) |
| `geometry` | object | 否 | 试样几何尺寸（SI 单位 m） |
| `grip_temp_c` | number | 否 | 夹持端水冷温度 (°C，用于 tmf_high_temp) |
| `loading_mode` | string | 否 | 加载控制模式 |
| `machine_capacity_kn` | number | 否 | 试验机量程 (kN) 用于同步安全校核 |
| `material_id` | string | 否 | 材料预设 ID |
| `material_overrides` | object | 否 | 自定义材料参数覆写（Pa/K） |
| `mesh_size` | number | 否 | 全局网格尺寸 (m)，不填自动计算 |
| `num_steps` | integer | 否 | 初始时间步数 |
| `refined_mesh_size` | number | 否 | 标距段/裂尖/缺口局部加密尺寸 (m) |
| `sync_gui` | boolean | 否 | 是否同步推送到 Live gmp_ise 3D 界面，默认 true |
| `target_displacement_mm` | number | 否 | 目标加载位移 (mm) |
| `target_strain` | number | 否 | PID 应变控制目标应变（如 0.05 表示 5%） |
| `template_id` | string | 是 | 试样模板 ID |
| `tmf_phase` | string | 否 | TMF 温度-载荷相位 |
| `workspace_dir` | string | 否 | 项目保存目录（默认使用服务端工作区） |

## TEST-012　独立网格 · 正向实测

工具 `build_specimen_mesh`

> 生成二维狗骨试样的网格，不同步桌面。

**预期**　网格为二维，文件存在，节点数和单元数大于零。

**调用参数**　
```json
{
  "template_id": "tensile_dogbone",
  "dim": 2,
  "sync_gui": false
}
```

**实测摘要**　
```json
{
  "ok": true,
  "node_count": 297,
  "element_count": 510,
  "mesh_dim": 2
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `dim` | integer | 否 | 几何维度：2 或 3 |
| `elem_order` | integer | 否 | 单元阶次：1 或 2 |
| `geometry` | object | 否 | 几何参数 (m) |
| `mesh_size` | number | 否 | 全局网格尺寸 (m) |
| `output_msh_path` | string | 否 | 输出 .msh 路径（可选，默认写工作区） |
| `refined_mesh_size` | number | 否 | 局部加密网格尺寸 (m) |
| `sync_gui` | boolean | 否 | 是否推送到 Live GUI 视口显示 |
| `template_id` | string | 是 | 试样模板 ID |

## TEST-013　输入预览 · 正向实测

工具 `get_moose_input_preview`

> 预览刚创建的 CT-25 输入，列出行数和摘要。

**预期**　行数大于零，记录输入摘要。保持在创建工程的同一测试进程内。

**调用参数**　
```json
{}
```

**实测摘要**　
```json
{
  "ok": true,
  "line_count": 202,
  "input_sha256": "2844615f3329808c16e118143875d8228e5b6881eb41d1db0d6b5227c9cfe125"
}
```

在 TEST-011 已生成 CT-25 的同一进程中运行。跨会话时请显式传入文件路径。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `input_path` | string | 否 | 可选 .i 文件路径，默认返回当前会话最新算例 |

## TEST-014　工作流校验 · 正向实测

工具 `validate_simulation_workflow`

> 检查 CT-25 的工程和作业快照，列出错误。

**预期**　错误数组为空，维度为三维，核对物理组和工程对象数。

**调用参数**　
```json
{}
```

**实测摘要**　
```json
{
  "ok": true,
  "errors": [],
  "object_count": 25,
  "mesh_dim": 3
}
```

在 TEST-011 已生成 CT-25 的同一进程中运行。跨会话时请显式传入文件路径。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `project_path` | string | 否 | 可选 .gmp.yaml 路径，默认当前会话最新项目 |
| `snapshot_dir` | string | 否 | 可选 Snapshot v2 目录路径 |

## TEST-015　快照导出 · 正向实测

工具 `export_job_snapshot`

> 把 CT-25 的本次输入及网格导出成一份独立快照。

**预期**　返回清单及输入摘要，快照目录存在，不发起远端调用。

**调用参数**　
```json
{
  "dest_parent": "$WORK/export"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "input_file": "CT-25.i",
  "input_sha256": "4b410ff0cf964ed22b64d2e7b03a95877ad599463a41c8d00fbf6d5c1ca86956"
}
```

在 TEST-011 已生成 CT-25 的同一进程中运行。跨会话时请显式传入文件路径。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `application_profile_id` | string | 否 | MOOSE 应用档案 ID，默认 hc_moose-opt |
| `dest_parent` | string | 否 | 导出父目录 |
| `input_path` | string | 否 | 可选 .i 路径 |
| `mesh_path` | string | 否 | 可选 .msh 路径 |
| `project_path` | string | 否 | 可选 .gmp.yaml 路径 |

## TEST-016　远端提交保护 · 预期拒绝

工具 `submit_remote_job`

> 不要授权提交，用未确认参数验证能否阻止误投。

**预期**　预期拒绝，错误明确包含 confirm_submit。不得产生新作业。正向实投需另行授权、工程 ID 和快照。

**调用参数**　
```json
{
  "confirm_submit": false
}
```

**实测摘要**　
```json
{
  "ok": false,
  "error": "Safety guard: pass confirm_submit=true to submit a remote MOOSE job via LIMS Facade."
}
```

在 TEST-011 已生成 CT-25 的同一进程中运行。跨会话时请显式传入文件路径。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `confirm_submit` | boolean | 是 | 必须为 true 才执行实际远程提交 |
| `lims_base_url` | string | 否 | 可选覆盖 LIMS Facade 地址 |
| `project_id` | string | 否 | LIMS 项目标识，默认 virtual-specimen-demo |
| `snapshot_dir` | string | 否 | Snapshot v2 目录路径，默认使用当前会话最新快照 |

## TEST-017　本地求解失败保护 · 预期拒绝

工具 `run_local_moose_job`

> 用缺失的程序路径执行仅检查模式，不启动实际求解器。

**预期**　预期返回找不到求解器，修正为授权的本机求解器绝对路径后才可复测正向启动。

**调用参数**　
```json
{
  "solver_executable": "$WORK/absent",
  "check_only": true
}
```

**实测摘要**　
```json
{
  "ok": false,
  "error": "Local MOOSE solver not found. Pass solver_executable or set GMP_LOCAL_MOOSE_SOLVER."
}
```

在 TEST-011 已生成 CT-25 的同一进程中运行。跨会话时请显式传入文件路径。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `check_only` | boolean | 否 | 仅执行 --check-input 语法预检，默认 false |
| `input_path` | string | 否 | MOOSE .i 文件路径，默认使用当前会话最新算例 |
| `solver_executable` | string | 否 | 本地 MOOSE 可执行文件路径（不填则自动探测 GMP_LOCAL_MOOSE_SOLVER / PATH） |
| `sync_gui` | boolean | 否 | 求解完成后是否自动推送结果到 Live GUI，默认 true |
| `timeout_seconds` | integer | 否 | 求解超时秒数，默认 180 |

## TEST-018　按编号查作业 · 正向实测

工具 `get_job_status`

> 只查询 R24 已完成的 Heat-Queue，不要重新提交。

**预期**　核对返回编号和服务端 succeeded，不能把连接成功当作作业完成。

**调用参数**　
```json
{
  "job_id": "job_20261226_230517_v6fs7x",
  "lims_base_url": "http://127.0.0.1:8200"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "job_id": "job_20261226_230517_v6fs7x",
  "job.state": "succeeded"
}
```

使用已授权且已完成的作业替换示例编号。不要重复提交。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `job_id` | string | 否 | 远程作业 ID，默认查询最近提交作业 |
| `lims_base_url` | string | 否 | 可选覆盖 LIMS Facade 地址 |
| `log_tail` | integer | 否 | 返回日志末尾行数，默认 80 |

## TEST-019　结果回传 · 正向实测

工具 `fetch_job_results`

> 将上述原编号的历史和场结果下载到独立目录。

**预期**　返回相同编号，CSV 和 Exodus 文件可读且非空。不要加载到当前用户模型。

**调用参数**　
```json
{
  "job_id": "job_20261226_230517_v6fs7x",
  "lims_base_url": "http://127.0.0.1:8200",
  "dest_dir": "$WORK/fetched",
  "sync_gui": false
}
```

**实测摘要**　
```json
{
  "ok": true,
  "job_id": "job_20261226_230517_v6fs7x",
  "downloaded_files.length": 2
}
```

使用已授权且已完成的作业替换示例编号。不要重复提交。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `dest_dir` | string | 否 | 本地制品保存目录 |
| `job_id` | string | 否 | 远程作业 ID，默认最近提交作业 |
| `lims_base_url` | string | 否 | 可选覆盖 LIMS Facade 地址 |
| `sync_gui` | boolean | 否 | 下载完成后是否自动载入 Live gmp_ise 3D 视口，默认 true |

## TEST-020　测试指标 · 正向实测

工具 `extract_test_metrics`

> 读取合成拉伸数据，提取峰值力和样本数。

**预期**　51 个采样点，峰值力为正。合成数值只用于测试。

**调用参数**　
```json
{
  "csv_path": "$WORK/tensile.csv"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "sample_count": 51,
  "peak_force_kn": 24.723998500801393
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `cross_section_area_mm2` | number | 否 | 可选试样截面积 (mm^2)，当 CSV 不含应力列时用于换算 |
| `csv_path` | string | 是 | CSV 文件路径 |
| `gauge_length_mm` | number | 否 | 可选标距长度 (mm)，当 CSV 不含应变列时用于换算 |

## TEST-021　曲线对照 · 正向实测

工具 `compare_with_experiment_csv`

> 用同一份合成 CSV 做两次输入，核对对齐误差。

**预期**　存在对齐点，力的均方根误差为零。

**调用参数**　
```json
{
  "simulation_csv_path": "$WORK/tensile.csv",
  "experiment_csv_path": "$WORK/tensile.csv"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "aligned_points": 40,
  "curve_rmse_kn": 0
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `cross_section_area_mm2` | number | 否 | 可选试样截面积 (mm^2) |
| `experiment_csv_path` | string | 是 | 物理试验机实测 CSV 路径 |
| `gauge_length_mm` | number | 否 | 可选标距长度 (mm) |
| `simulation_csv_path` | string | 是 | 仿真输出 CSV 路径 |

## TEST-022　视口截图 · 桌面实测

工具 `capture_viewport_snapshot`

> 抓取棱柱工程的当前视口，检查返回图片能否打开。

**预期**　图像内容类型为 image/png，解码后非空。另验无桥接时按预期拒绝。

**调用参数**　
```json
{
  "target": "viewport"
}
```

**实测摘要**　
```json
{
  "桌面断言": "PNG 内容成功解码"
}
```

无界面模式也已测试，断开桥接时按预期拒绝。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `target` | string | 否 | 抓图范围：viewport 或 window |

## TEST-023　参数可辨识性 · 正向实测

工具 `analyze_specimen_identifiability`

> 分析狗骨试样能够区分哪些材料参数。

**预期**　返回条件数和非空参数诊断。高条件数提示拟合风险。

**调用参数**　
```json
{
  "template_id": "tensile_dogbone",
  "material_id": "steel_45"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "condition_number": 3190050090922295300,
  "parameter_diagnostics.length": 4
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `dic_strain_noise` | number | 否 | DIC 应变噪声标准差，默认 1.5e-4 |
| `geometry` | object | 否 | 可选几何参数覆写 (m) |
| `load_cell_noise_kn` | number | 否 | 载荷传感器噪声 (kN)，默认 0.05 |
| `material_id` | string | 否 | 材料预设 ID |
| `max_strain` | number | 否 | 最大目标名义应变，默认 0.08 |
| `template_id` | string | 是 | 待评估试样模板 ID |

## TEST-024　材料拟合 · 正向实测

工具 `calibrate_material_from_csv`

> 用生成的拉伸曲线拟合 Voce 参数。

**预期**　返回拟合参数及应力误差，本组合成数据的拟合优度大于 0.999。

**调用参数**　
```json
{
  "experiment_csv_path": "$WORK/tensile.csv",
  "hardening_model": "voce"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "sample_count": 50,
  "r_squared": 1,
  "stress_rmse_mpa": 8.545045255841116e-13
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `cross_section_area_mm2` | number | 否 | 可选试样截面积 (mm^2) |
| `experiment_csv_path` | string | 是 | 物理试验机实测 CSV 路径 |
| `export_moose_femu_dir` | string | 否 | 可选：导出 MOOSE 伴随法 DIC-FEMU 多应用作业目录 |
| `gauge_length_mm` | number | 否 | 可选标距长度 (mm) |
| `hardening_model` | string | 否 | 硬化本构模型：voce 或 bilinear |
| `initial_material_id` | string | 否 | 初始猜测材料预设 ID |
| `max_iterations` | integer | 否 | 最大 LM 迭代次数，默认 60 |
| `mesh_path` | string | 否 | 可选：伴随反演关联网格路径 |

## TEST-025　相场断裂 · 正向实测

工具 `create_fracture_propagation_simulation`

> 创建二维紧凑拉伸相场断裂工程，检查输入与网格。

**预期**　返回 phase_field，节点、单元及输入文件非空。未求解裂纹扩展。

**调用参数**　
```json
{
  "template_id": "ct_fracture",
  "dim": 2,
  "fracture_model": "phase_field",
  "sync_gui": false
}
```

**实测摘要**　
```json
{
  "ok": true,
  "fracture_model": "phase_field",
  "node_count": 526,
  "element_count": 979
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `case_name` | string | 否 | 算例名称 |
| `dim` | integer | 否 | 维度：2 或 3 |
| `fracture_energy_gc` | number | 否 | 可选显式临界断裂能 G_c (J/m^2)，不填由 K_IC 自动换算 |
| `fracture_model` | string | 是 | 断裂算法 |
| `geometry` | object | 否 | 可选几何参数 (m) |
| `interface_strength_mpa` | number | 否 | 可选内聚力界面强度 (MPa) |
| `length_scale_l0` | number | 否 | 可选相场特征长度 l_0 (m) |
| `material_id` | string | 否 | 材料预设 ID |
| `target_displacement_mm` | number | 否 | 目标张开/拉伸位移 (mm) |
| `template_id` | string | 否 | 试样模板 ID |
| `workspace_dir` | string | 否 | 输出目录 |

## TEST-026　虚拟许用值 · 正向实测

工具 `compute_virtual_allowables`

> 对钛合金试样做 1500 次虚拟抽样。

**预期**　检查样本数和可靠性字段。随机结果不作实际材料许用值。

**调用参数**　
```json
{
  "template_id": "tensile_dogbone",
  "material_id": "ti6al4v",
  "monte_carlo_samples": 1500
}
```

**实测摘要**　
```json
{
  "ok": true,
  "sample_count": 1500,
  "reliability_pct": 100
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `design_service_load_kn` | number | 否 | 可选设计服役载荷 (kN)，用于评估失效概率与可靠度 |
| `equivalent_batch_size` | integer | 否 | 等效试验批次样本量，默认 30 |
| `export_moose_uq_dir` | string | 否 | 可选：导出 MOOSE AffineInvariantDES MCMC 作业目录 |
| `geometry` | object | 否 | 可选几何参数 (m) |
| `geometry_cv` | number | 否 | 加工尺寸公差变异系数 CV，默认 0.010 |
| `material_id` | string | 否 | 材料预设 ID |
| `monte_carlo_samples` | integer | 否 | 蒙特卡洛样本数，默认 2000 |
| `template_id` | string | 是 | 试样模板 ID |
| `ultimate_cv` | number | 否 | 抗拉强度变异系数 CV，默认 0.035 |
| `yield_cv` | number | 否 | 屈服强度变异系数 CV，默认 0.045 |

## TEST-027　在线控制保护 · 预期拒绝

工具 `interact_live_moose_control`

> 只读请求未启动的本地控制端，不更新任何参数。

**预期**　预期等待接口失败。另用 CTest 测试服务验证读取与继续。未控制生产求解器。

**调用参数**　
```json
{
  "base_url": "http://127.0.0.1:0",
  "action": "get_postprocessors",
  "postprocessor_names": [
    "test"
  ]
}
```

**实测摘要**　
```json
{
  "ok": false,
  "error": "WebServerControl /waiting failed: Unknown error"
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `action` | string | 是 | 控制动作 |
| `base_url` | string | 否 | MOOSE WebServerControl 地址（如 http://127.0.0.1:19000） |
| `controllable_updates` | object | 否 | 要在线修改的 MOOSE 可控参数键值对 |
| `port_file` | string | 否 | 可选 web_server_port.txt 路径（自动解析本机端口） |
| `postprocessor_names` | array | 否 | 要读取的后处理器名称列表 |

## TEST-028　联仿工程包 · 正向实测

工具 `export_fmu_hsrc_package`

> 将 CT-25 导成 FMU 与混合仿真脚本。

**预期**　生成文件列表非空，核对构建脚本与驱动文件。未执行生成的脚本。

**调用参数**　
```json
{
  "case_name": "CT25"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "generated_files.length": 6
}
```

在 TEST-011 已生成 CT-25 的同一进程中运行。跨会话时请显式传入文件路径。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `case_name` | string | 否 | 联仿包名称 |
| `communication_step_s` | number | 否 | FMU 通信步长 (s)，默认 0.05 |
| `hsrc_max_iterations` | integer | 否 | HSRC 最大离线迭代次数，默认 8 |
| `hsrc_rms_tolerance` | number | 否 | HSRC 收敛残差容差，默认 0.02 |
| `mesh_path` | string | 否 | 关联的 .msh 网格路径，默认当前会话最新网格 |
| `moose_executable` | string | 否 | 求解器可执行名，默认 hc_moose-opt |
| `moose_input_path` | string | 否 | 关联的 MOOSE .i 文件路径，默认当前会话最新算例 |
| `output_dir` | string | 否 | 联仿包导出目录 |

## TEST-029　试验报告 · 正向实测

工具 `generate_test_report`

> 把当前进程的试验数据导出到临时 HTML。

**预期**　报告可读且大小大于零。示例标题不代表所有数据来自同一算例。

**调用参数**　
```json
{
  "title": "CT-25",
  "include_live_viewport": false,
  "output_html_path": "$WORK/report.html"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "file_size_bytes": 14325,
  "html_path": "$WORK/report.html"
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `customer_name` | string | 否 | 客户单位名称，默认 中机试验装备股份有限公司 |
| `include_live_viewport` | boolean | 否 | 若 Live GUI 在线，是否自动抓图嵌入报告，默认 true |
| `output_html_path` | string | 否 | 输出 HTML 文件路径 |
| `title` | string | 否 | 报告标题 |

## TEST-030　镜头控制 · 桌面实测

工具 `control_gui_viewport`

> 每次水平旋转 9 度并抬高 2 度，重复 6 次，恢复等轴。

**预期**　窗口随调用改变，视图复位。无桥接请求应返回拒绝。

**调用参数**　
```json
{
  "azimuth": 9,
  "elevation": 2
}
```

**实测摘要**　
```json
{
  "桌面断言": "六次旋转和等轴复位调用通过"
}
```

无界面模式也已测试，断开桥接时按预期拒绝。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `a_basis` | number | 否 | A-Basis 99%/95% 阈值参考线 |
| `array` | string | 否 | 要显示的物理场变量名（支持模糊匹配，如 vonmises_stress/stress_yy/disp_） |
| `azimuth` | number | 否 | 3D 相机水平旋转角度 (deg) |
| `b_basis` | number | 否 | B-Basis 90%/95% 阈值参考线 |
| `banner` | string | 否 | 同步写入状态栏与操作日志的说明文本 |
| `csv_path` | string | 否 | 加载到结果曲线面板的 CSV 文件路径（默认当前会话最新 CSV） |
| `curve_mode` | string | 否 | 曲线模式 |
| `curve_note` | string | 否 | 结果工程结论说明 |
| `curve_title` | string | 否 | 结果摘要面板标题 |
| `docked` | boolean | 否 | 结果工作窗是否停靠在主窗口右侧，默认 true |
| `elevation` | number | 否 | 3D 相机俯仰旋转角度 (deg) |
| `frame_stiffness_kn_per_mm` | number | 否 | 柔度对比模式机架刚度 (kN/mm)，默认 220 |
| `histogram` | array | 否 | 虚拟许用值直方图分箱 [{bin_low_kn, bin_high_kn, count}] |
| `hud` | string | 否 | 顶部悬浮 HUD 提示文本（传空字符串隐藏） |
| `kpis` | array | 否 | 自定义关键指标卡片数组 [{label, value, accent}] |
| `overlay_curve` | array | 否 | 实测对标曲线数据 [{strain_pct, exp_stress_mpa, calibrated_stress_mpa}] |
| `play_animation` | boolean | 否 | 是否自动逐帧播放所有载荷步动画 |
| `plot_tab` | string | 否 | 结果工作窗标签页 |
| `show_actions` | boolean | 否 | 是否在面板底部显示实测对标与报告导出快捷按钮 |
| `show_results_plot` | boolean | 否 | 是否打开/关闭内嵌结果曲线与指标摘要面板 |
| `step_delay_ms` | integer | 否 | 动画每步间隔毫秒数，默认 220 |
| `subtitle` | string | 否 | 底部解说字幕文本（传空字符串隐藏） |
| `time_step` | integer | 否 | 跳转到指定载荷步索引（0-based） |
| `tracking_curve` | array | 否 | 伺服跟踪曲线数据 [{time_s, cmd_mm, actual_mm}] |
| `view_preset` | integer | 否 | 视角预设：0=适配, 1=前, 2=右, 3=顶, 4=轴测 |
| `zoom` | number | 否 | 3D 相机缩放倍率（>1 放大，<1 缩小） |

## TEST-031　窗口录像 · 桌面实测

工具 `record_gui_video`

> 在独立测试窗口开始录屏，完成镜头操作后停止。

**预期**　停止回执帧数和文件大小大于零。实际视频可解码，无界面模式不能录屏。

**调用参数**　
```json
{
  "action": "start",
  "fps": 10,
  "output_path": "$WORK/native/bridge.mp4"
}
```

**实测摘要**　
```json
{
  "桌面断言": "47 帧，2736 × 1478，已完整解码"
}
```

录制开始后调用镜头工具，最后传入 `{"action":"stop"}` 并检查输出。

无界面模式也已测试，断开桥接时按预期拒绝。

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `action` | string | 是 | 录制动作 |
| `fps` | integer | 否 | 录制帧率 (5-30)，默认 15 |
| `output_path` | string | 否 | 输出 MP4 文件路径（start 时可选，默认写入工作区） |

## TEST-032　柔度修正 · 正向实测

工具 `correct_machine_compliance`

> 把机架刚度设为 200 kN/mm，模拟横梁位移并修正。

**预期**　校正模量恢复到约 195 GPa，保留输出 CSV。

**调用参数**　
```json
{
  "csv_path": "$WORK/tensile.csv",
  "frame_stiffness_kn_per_mm": 200,
  "mode": "simulate_crosshead",
  "output_csv_path": "$WORK/machine.csv"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "apparent_modulus_gpa": 98.73417721519007,
  "corrected_modulus_gpa": 195.00000000000003
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `cross_section_area_mm2` | number | 否 | 可选试样截面积 (mm^2) |
| `csv_path` | string | 否 | 输入 CSV 路径（默认当前会话最新虚拟试验 CSV） |
| `frame_stiffness_kn_per_mm` | number | 否 | 试验机机架刚度 K_frame (kN/mm)，如 100kN 电子万能机约 180-300，默认 220 |
| `gauge_length_mm` | number | 否 | 可选标距长度 (mm) |
| `mode` | string | 否 | 模式：remove_compliance(剔除机架柔度) 或 simulate_crosshead(叠加机架柔度量化偏差) |
| `output_csv_path` | string | 否 | 补偿后输出 CSV 路径（可选） |

## TEST-033　参数扫描 · 正向实测

工具 `run_specimen_doe_sweep`

> 扫描 4、6、8 毫米三种厚度，比较估算峰值力。

**预期**　返回 3 点及峰值范围，使用解析模式，不表示已完成三次有限元求解。

**调用参数**　
```json
{
  "template_id": "tensile_dogbone",
  "material_id": "steel_45",
  "sweep_param": "thickness",
  "values": [
    0.004,
    0.006,
    0.008
  ],
  "mode": "analytical"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "point_count": 3,
  "min_peak_force_kn": 30,
  "max_peak_force_kn": 60
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `dim` | integer | 否 | 几何维度：2 或 3，默认 2 |
| `geometry` | object | 否 | 基准几何尺寸覆写 (m) |
| `machine_capacity_kn` | number | 否 | 试验机量程 (kN) |
| `material_id` | string | 否 | 材料预设 ID |
| `mode` | string | 否 | 执行模式：analytical(毫秒解析矩阵) 或 moose(逐点真实本地 MOOSE 求解) |
| `num_steps` | integer | 否 | moose 模式下的初始时间步数，默认 8 |
| `sweep_param` | string | 是 | 扫描参数名（如 crack_length_a / thickness / target_displacement_mm / mesh_size / furnace_temp_c / friction_coefficient / machine_capacity_kn） |
| `sync_gui` | boolean | 否 | moose 模式下是否将最终算例同步到 Live GUI，默认 true |
| `target_displacement_mm` | number | 否 | 基准加载位移 (mm) |
| `template_id` | string | 否 | 试样模板 ID |
| `values` | array | 是 | 扫描数值列表（2–20 个数值，几何尺寸用 SI 单位 m，位移用 mm，温度用 °C） |

## TEST-034　循环滞回 · 正向实测

工具 `analyze_cyclic_fatigue_hysteresis`

> 分析一圈带相位差的合成循环应力应变曲线。

**预期**　滞回能为正，记录最大应变，寿命估计不用于设计。

**调用参数**　
```json
{
  "csv_path": "$WORK/cycle.csv",
  "youngs_modulus_gpa": 210
}
```

**实测摘要**　
```json
{
  "ok": true,
  "hysteresis_energy_mj_per_mm3": 4.5793134978515555,
  "max_strain_pct": 0.7984213827426173
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `csv_path` | string | 否 | 循环加载结果 CSV 路径（默认当前会话最新 CSV） |
| `fatigue_ductility_coeff` | number | 否 | Coffin-Manson 疲劳延性系数 ε'_f，默认 0.45 |
| `fatigue_ductility_exp` | number | 否 | Coffin-Manson 疲劳延性指数 c，默认 -0.58 |
| `youngs_modulus_gpa` | number | 否 | 材料弹性模量 (GPa)，默认 210 |

## TEST-035　试验机建议 · 正向实测

工具 `recommend_testing_machine`

> 为狗骨试样估算所需设备量程。

**预期**　返回候选、设备标识及正量程。仅核验软件输出。

**调用参数**　
```json
{
  "template_id": "tensile_dogbone",
  "material_id": "steel_45"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "recommended_capacity_kn": 100,
  "recommended_model_id": "DNS-100"
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `dim` | integer | 否 | 几何维度：2 或 3 |
| `furnace_temp_c` | number | 否 | 高温炉温度 (°C，用于 TMF) |
| `geometry` | object | 否 | 可选几何尺寸覆写 (m) |
| `loading_mode` | string | 否 | 加载模式 |
| `material_id` | string | 否 | 材料预设 ID |
| `target_displacement_mm` | number | 否 | 目标加载位移 (mm) |
| `target_frequency_hz` | number | 否 | 动态疲劳目标频率 (Hz)，准静态填 0 |
| `template_id` | string | 否 | 试样模板 ID |

## TEST-036　试验流程文件 · 正向实测

工具 `generate_test_procedure`

> 为示例试样生成操作流程文档，不下发设备。

**预期**　步骤非空，JSON 和 Markdown 写入独立目录。

**调用参数**　
```json
{
  "template_id": "tensile_dogbone",
  "material_id": "steel_45",
  "output_dir": "$WORK/sop"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "control_method": "阶段 1 弹性/屈服段 0.00025 s^-1 (闭环引伸计) -> 阶段 2 强化段 0.0067 s^-1",
  "steps.length": 4
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `case_name` | string | 否 | 算例名称 |
| `cyclic_cycles` | integer | 否 | 循环周次（cyclic_lcf 模式） |
| `dim` | integer | 否 | 几何维度：2 或 3 |
| `end_time` | number | 否 | 试验总时长 (s) |
| `furnace_temp_c` | number | 否 | 高温炉温度 (°C) |
| `geometry` | object | 否 | 可选几何尺寸覆写 (m) |
| `loading_mode` | string | 否 | 加载模式 |
| `material_id` | string | 否 | 材料预设 ID |
| `output_dir` | string | 否 | 规程包输出目录（可选，默认写入工作区） |
| `target_displacement_mm` | number | 否 | 目标加载位移 (mm) |
| `target_frequency_hz` | number | 否 | 动态疲劳频率 (Hz) |
| `template_id` | string | 否 | 试样模板 ID |

## TEST-037　伺服跟踪模拟 · 正向实测

工具 `simulate_servo_pid_tracking`

> 模拟 1 Hz 输入的 PID 跟踪误差。

**预期**　记录超调及最大跟踪误差，仅计算虚拟响应。

**调用参数**　
```json
{
  "template_id": "tensile_dogbone",
  "material_id": "steel_45",
  "frequency_hz": 1,
  "sync_gui": false
}
```

**实测摘要**　
```json
{
  "ok": true,
  "overshoot_pct": 0.1531081763845421,
  "max_tracking_error_mm": 0.18554226343098557
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `duration_s` | number | 否 | 仿真时长 (s)，默认 3.0 |
| `frame_stiffness_kn_per_mm` | number | 否 | 试验机机架刚度 (kN/mm，<=0 自动按推荐中机机型) |
| `frequency_hz` | number | 否 | 循环频率 (Hz)，默认 1.0 |
| `kd` | number | 否 | 自定义微分增益 Kd |
| `ki` | number | 否 | 自定义积分增益 Ki |
| `kp` | number | 否 | 自定义比例增益 Kp（<=0 自动整定） |
| `material_id` | string | 否 | 材料预设 ID |
| `max_velocity_mm_s` | number | 否 | 作动器最大速率上限 (mm/s)，默认 40 |
| `output_csv_path` | string | 否 | 可选：导出伺服跟踪曲线 CSV 路径 |
| `sync_gui` | boolean | 否 | Live 模式下是否同步在桌面端展示伺服跟踪曲线，默认 true |
| `target_displacement_mm` | number | 否 | 目标位移幅值 (mm) |
| `template_id` | string | 否 | 试样模板 ID |
| `valve_bandwidth_hz` | number | 否 | 伺服阀闭环带宽 (Hz)，默认 35 |
| `waveform` | string | 否 | 控制波形 |

## TEST-038　自动标定 · 正向实测

工具 `auto_calibrate_digital_twin`

> 读取合成曲线自动标定数字孪生，导出材料卡。

**预期**　标定后误差小于基准误差，材料卡存在。

**调用参数**　
```json
{
  "experiment_csv_path": "$WORK/tensile.csv",
  "template_id": "tensile_dogbone",
  "initial_material_id": "steel_45",
  "hardening_model": "voce",
  "output_dir": "$WORK/twin",
  "sync_gui": false
}
```

**实测摘要**　
```json
{
  "ok": true,
  "baseline_rmse_mpa": 34.83208514836201,
  "calibrated_rmse_mpa": 8.545045255841116e-13
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `cross_section_area_mm2` | number | 否 | 试样截面积 (mm^2，CSV 仅含载荷时必填) |
| `experiment_csv_path` | string | 是 | 物理试验机实测应力-应变或载荷-位移 CSV 路径 |
| `gauge_length_mm` | number | 否 | 引伸计标距 (mm，CSV 仅含位移时必填) |
| `hardening_model` | string | 否 | 硬化本构模型 |
| `initial_material_id` | string | 否 | 初始名义材料预设 ID |
| `monte_carlo_samples` | integer | 否 | 虚拟许用值蒙特卡洛样本数，默认 1500 |
| `output_dir` | string | 否 | 标定结果与材料卡输出目录（可选） |
| `sync_gui` | boolean | 否 | Live 模式下是否同步在桌面端展示虚实叠图曲线，默认 true |
| `template_id` | string | 否 | 试样模板 ID |
| `yield_cv` | number | 否 | 批次屈服离散系数 CV，默认 0.04 |

## TEST-039　双轴屈服 · 正向实测

工具 `compute_biaxial_yield_locus`

> 计算不锈钢的 Hill48 双轴屈服轨迹。

**预期**　返回轨迹点和双轴比，检查非空。

**调用参数**　
```json
{
  "material_id": "ss304",
  "sync_gui": false
}
```

**实测摘要**　
```json
{
  "ok": true,
  "equibiaxial_ratio": 1.1980887557550428,
  "hill48_locus.length": 73
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `arm_width_mm` | number | 否 | 十字试样臂宽 (mm)，默认 30 |
| `machine_axis_capacity_kn` | number | 否 | 双轴试验机单轴额定载荷 (kN)，默认 100 (SDS-100-BIAX) |
| `material_id` | string | 否 | 材料预设 ID |
| `output_csv_path` | string | 否 | 可选：导出屈服面曲线 CSV 路径 |
| `r0` | number | 否 | 0° 轧制方向 Lankford 系数 r0，默认 1.65 |
| `r45` | number | 否 | 45° Lankford 系数 r45，默认 1.25 |
| `r90` | number | 否 | 90° 横向 Lankford 系数 r90，默认 1.95 |
| `sync_gui` | boolean | 否 | Live 模式下是否同步在桌面端展示双轴屈服面曲线，默认 true |
| `thickness_mm` | number | 否 | 十字试样厚度 (mm)，默认 3 |

## TEST-040　LIMS 交付包 · 正向实测

工具 `export_sinomach_lims_bundle`

> 在临时目录生成试验资料包，禁止上传。

**预期**　清单存在，核对列出的文件数与实物。

**调用参数**　
```json
{
  "template_id": "tensile_dogbone",
  "material_id": "steel_45",
  "include_live_viewport": false,
  "output_dir": "$WORK/bundle"
}
```

**实测摘要**　
```json
{
  "ok": true,
  "file_count": 6,
  "files.length": 6
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `case_name` | string | 否 | 交付算例名称 |
| `customer_name` | string | 否 | 客户单位名称，默认中机试验装备股份有限公司 |
| `dim` | integer | 否 | 几何维度：2 或 3 |
| `include_live_viewport` | boolean | 否 | Live 模式下是否自动抓取当前 3D 云图嵌入白标报告，默认 true |
| `loading_mode` | string | 否 | 加载模式 |
| `material_id` | string | 否 | 材料预设 ID |
| `output_dir` | string | 否 | 交付包输出目录（可选，默认写入工作区） |
| `target_displacement_mm` | number | 否 | 目标加载位移 (mm) |
| `target_frequency_hz` | number | 否 | 动态频率 (Hz) |
| `template_id` | string | 否 | 试样模板 ID |

## TEST-041　蠕变模拟 · 正向实测

工具 `simulate_creep_rupture`

> 模拟 650 摄氏度、520 MPa 下的示例蠕变响应。

**预期**　核对输入应力和 Larson–Miller 参数。只验证计算流程。

**调用参数**　
```json
{
  "material_id": "inconel_718",
  "temperature_c": 650,
  "applied_stress_mpa": 520,
  "sync_gui": false
}
```

**实测摘要**　
```json
{
  "ok": true,
  "applied_stress_mpa": 520,
  "larson_miller_p": 20.89
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `applied_stress_mpa` | number | 否 | 恒定持久应力 (MPa)，默认 520 |
| `duration_hours` | number | 否 | 仿真时长 (小时，<=0 自动推进至持久断裂) |
| `material_id` | string | 否 | 材料预设 ID |
| `output_csv_path` | string | 否 | 可选：导出蠕变曲线 CSV 路径 |
| `sync_gui` | boolean | 否 | Live 模式下是否同步渲染蠕变三阶段曲线，默认 true |
| `temperature_c` | number | 否 | 高温炉试验温度 (°C)，默认 650 |

## TEST-042　氢环境模拟 · 正向实测

工具 `simulate_hydrogen_embrittlement`

> 比较同一虚拟试样在空气和氢环境的强度。

**预期**　本例氢环境强度低于空气强度，核对两项输出。

**调用参数**　
```json
{
  "material_id": "steel_45",
  "hydrogen_pressure_mpa": 35,
  "strain_rate_per_s": 1e-05,
  "sync_gui": false
}
```

**实测摘要**　
```json
{
  "ok": true,
  "air_uts_mpa": 595.5,
  "h2_uts_mpa": 519.2
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `hydrogen_pressure_mpa` | number | 否 | 氢气压力 (MPa)，如 35 或 70，默认 35 |
| `material_id` | string | 否 | 材料预设 ID |
| `output_csv_path` | string | 否 | 可选：导出空气 vs 临氢对比 CSV 路径 |
| `strain_rate_per_s` | number | 否 | 慢应变速率 (1/s)，默认 1e-5 |
| `sync_gui` | boolean | 否 | Live 模式下是否同步渲染临氢对比曲线，默认 true |
| `temperature_c` | number | 否 | 环境温度 (°C)，默认 25 |

## TEST-043　棘轮效应 · 正向实测

工具 `simulate_chaboche_ratcheting`

> 计算 8 周期的 Chaboche 响应。

**预期**　返回 8 周期及末周期应变。

**调用参数**　
```json
{
  "material_id": "ss304",
  "num_cycles": 8,
  "mean_stress_mpa": 95,
  "stress_amplitude_mpa": 235,
  "sync_gui": false
}
```

**实测摘要**　
```json
{
  "ok": true,
  "num_cycles": 8,
  "final_peak_strain_pct": 1.955
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `material_id` | string | 否 | 材料预设 ID |
| `mean_stress_mpa` | number | 否 | 平均应力 σ_m (MPa)，默认 95 |
| `num_cycles` | integer | 否 | 循环周次 (2-30)，默认 8 |
| `output_csv_path` | string | 否 | 可选：导出多周棘轮 CSV 路径 |
| `stress_amplitude_mpa` | number | 否 | 应力幅 σ_a (MPa)，默认 235 |
| `sync_gui` | boolean | 否 | Live 模式下是否同步渲染棘轮漂移曲线，默认 true |

## TEST-044　贝叶斯更新 · 正向实测

工具 `update_bayesian_allowables_active_learning`

> 用给定的五组合成批次更新屈服强度统计。

**预期**　计入 5 批，返回后验均值和候选实验。

**调用参数**　
```json
{
  "material_id": "ti6al4v",
  "observed_batches": [
    {
      "batch_id": "B1",
      "yield_mpa": 888,
      "temp_c": 25
    },
    {
      "batch_id": "B2",
      "yield_mpa": 879,
      "temp_c": 25
    },
    {
      "batch_id": "B3",
      "yield_mpa": 894,
      "temp_c": 25
    },
    {
      "batch_id": "B4",
      "yield_mpa": 884,
      "temp_c": 25
    },
    {
      "batch_id": "B5",
      "yield_mpa": 891,
      "temp_c": 25
    }
  ]
}
```

**实测摘要**　
```json
{
  "ok": true,
  "observed_count": 5,
  "posterior_mean_mpa": 884.5
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `material_id` | string | 否 | 材料预设 ID |
| `observed_batches` | array | 否 | 多批次实测样本 [{batch_id, yield_mpa, temp_c, strain_rate}] |
| `prior_yield_mean_mpa` | number | 否 | 先验屈服均值 (MPa，<=0 使用材料库名义值) |
| `prior_yield_std_mpa` | number | 否 | 先验标准差 (MPa) |
| `target_ci_half_width_mpa` | number | 否 | 目标置信半宽 (MPa)，默认 15 |

## TEST-045　混合迭代 · 正向实测

工具 `run_hsrc_hybrid_iteration`

> 设定最多 8 次迭代和 1.5% 容差，查看虚拟混合试验收敛。

**预期**　核对收敛标记、迭代数和最终误差。没有实体设备参与。

**调用参数**　
```json
{
  "template_id": "tensile_dogbone",
  "material_id": "steel_45",
  "max_iterations": 8,
  "rms_tolerance_pct": 1.5,
  "enable_mac_compensator": true,
  "sync_gui": false
}
```

**实测摘要**　
```json
{
  "ok": true,
  "converged": true,
  "iterations_run": 3,
  "final_rms_error_pct": 0.46
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `actuator_lag_ms` | number | 否 | 物理作动器等效时滞 (ms)，默认 18 |
| `case_name` | string | 否 | 混合试验算例名称 |
| `enable_mac_compensator` | boolean | 否 | 是否启用 MAC 前馈逆补偿器，默认 true |
| `material_id` | string | 否 | 材料预设 ID |
| `max_iterations` | integer | 否 | 最大迭代轮次 (2-20)，默认 8 |
| `output_csv_path` | string | 否 | 可选：导出混合试验界面时程 CSV 路径 |
| `rms_tolerance_pct` | number | 否 | 界面收敛 RMS 容限 (%)，默认 1.5 |
| `sync_gui` | boolean | 否 | Live 模式下是否同步渲染 HSRC 收敛曲线，默认 true |
| `template_id` | string | 否 | 子结构试样模板 ID |

## TEST-046　本机测试接收端 · 隔离正向

工具 `submit_remote_job`

> 仅向测试脚本本机临时端口上传 CT-25 快照，核对输入、网格及返回的模拟编号。

**预期**　测试服务校验清单、两份文件内容和工程 ID 后返回 HTTP 201。不得使用生产地址。

**调用参数**　
```json
{
  "confirm_submit": true,
  "project_id": "test-loopback",
  "snapshot_dir": "$WORK/export/case-20261226-235507",
  "lims_base_url": "$LOOPBACK"
}
```

**实测摘要**　
```json
{
  "job_id": "mock-ct25",
  "files": [
    "CT-25.i",
    "CT-25.msh"
  ]
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `confirm_submit` | boolean | 是 | 必须为 true 才执行实际远程提交 |
| `lims_base_url` | string | 否 | 可选覆盖 LIMS Facade 地址 |
| `project_id` | string | 否 | LIMS 项目标识，默认 virtual-specimen-demo |
| `snapshot_dir` | string | 否 | Snapshot v2 目录路径，默认使用当前会话最新快照 |

## TEST-047　本机模拟控制端 · 隔离正向

工具 `interact_live_moose_control`

> 读取模拟控制端的等待状态及载荷传感器数值，不改变求解状态。

**预期**　等待状态为真，读到测试端预设的 18450.5。未访问生产控制端。

**调用参数**　
```json
{
  "base_url": "$LOOPBACK",
  "action": "get_postprocessors",
  "postprocessor_names": [
    "load_cell_force"
  ]
}
```

**实测摘要**　
```json
{
  "waiting": true,
  "load_cell_force": 18450.5
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `action` | string | 是 | 控制动作 |
| `base_url` | string | 否 | MOOSE WebServerControl 地址（如 http://127.0.0.1:19000） |
| `controllable_updates` | object | 否 | 要在线修改的 MOOSE 可控参数键值对 |
| `port_file` | string | 否 | 可选 web_server_port.txt 路径（自动解析本机端口） |
| `postprocessor_names` | array | 否 | 要读取的后处理器名称列表 |

## TEST-048　本地参考计算 · 隔离正向

工具 `run_local_moose_job`

> 用仓库参考程序计算独立的 Heat-40 热膨胀算例，并检查 CSV 和 Exodus。

**预期**　进程退出码为 0，共 9 帧，末帧 333.15 K、0.400 mm。使用参考程序，未调用生产 MOOSE。

**调用参数**　
```json
{
  "solver_executable": "$REPO/tests/r11_prism_solver.py",
  "input_path": "$WORK/thermal/Heat-40.i",
  "sync_gui": false
}
```

**实测摘要**　
```json
{
  "exit_code": 0,
  "frames": 9,
  "T_K": 333.15,
  "ux_mm": 0.4
}
```

| 字段 | 类型 | 必填 | 用途 |
|---|---|---|---|
| `check_only` | boolean | 否 | 仅执行 --check-input 语法预检，默认 false |
| `input_path` | string | 否 | MOOSE .i 文件路径，默认使用当前会话最新算例 |
| `solver_executable` | string | 否 | 本地 MOOSE 可执行文件路径（不填则自动探测 GMP_LOCAL_MOOSE_SOLVER / PATH） |
| `sync_gui` | boolean | 否 | 求解完成后是否自动推送结果到 Live GUI，默认 true |
| `timeout_seconds` | integer | 否 | 求解超时秒数，默认 180 |

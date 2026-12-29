#include "gmp/McpServer.h"
#include "McpProjectFiles.h"

#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUuid>

#include "gmp/AdvancedSpecimenEngines.h"
#include "gmp/ApplicationProfile.h"
#include "gmp/MooseSnapshot.h"
#include "gmp/ProjectStore.h"
#include "gmp/SimClient.h"
#include "gmp/SnapshotService.h"
#include "gmp/SpecimenMeshBuilder.h"

namespace gmp {

namespace {

QJsonObject jsonrpc_result(const QJsonValue& id, const QJsonObject& result) {
  QJsonObject resp;
  resp.insert("jsonrpc", "2.0");
  resp.insert("id", id);
  resp.insert("result", result);
  return resp;
}

QJsonObject jsonrpc_error(const QJsonValue& id, int code,
                          const QString& message) {
  QJsonObject err;
  err.insert("code", code);
  err.insert("message", message);
  QJsonObject resp;
  resp.insert("jsonrpc", "2.0");
  resp.insert("id", id);
  resp.insert("error", err);
  return resp;
}

QJsonObject make_tool_def(const QString& name, const QString& description,
                          const QJsonObject& properties,
                          const QStringList& required = {}) {
  QJsonObject schema;
  schema.insert("type", "object");
  schema.insert("properties", properties);
  if (!required.isEmpty()) {
    schema.insert("required", QJsonArray::fromStringList(required));
  }
  QJsonObject tool;
  tool.insert("name", name);
  tool.insert("description", description);
  tool.insert("inputSchema", schema);
  return tool;
}

QJsonObject prop_str(const QString& desc, const QStringList& enum_vals = {}) {
  QJsonObject o;
  o.insert("type", "string");
  o.insert("description", desc);
  if (!enum_vals.isEmpty()) {
    o.insert("enum", QJsonArray::fromStringList(enum_vals));
  }
  return o;
}

QJsonObject prop_num(const QString& desc) {
  QJsonObject o;
  o.insert("type", "number");
  o.insert("description", desc);
  return o;
}

QJsonObject prop_int(const QString& desc) {
  QJsonObject o;
  o.insert("type", "integer");
  o.insert("description", desc);
  return o;
}

QJsonObject prop_bool(const QString& desc) {
  QJsonObject o;
  o.insert("type", "boolean");
  o.insert("description", desc);
  return o;
}

QJsonObject prop_obj(const QString& desc) {
  QJsonObject o;
  o.insert("type", "object");
  o.insert("description", desc);
  return o;
}

QJsonObject prop_arr(const QString& desc) {
  QJsonObject o;
  o.insert("type", "array");
  o.insert("description", desc);
  return o;
}

VirtualTestConfig parse_test_config(const QJsonObject& args,
                                    const QString& default_workspace) {
  VirtualTestConfig cfg;
  cfg.case_name = args.value("case_name").toString(cfg.case_name);
  cfg.template_id = args.value("template_id").toString(cfg.template_id);
  if (args.contains("dim")) cfg.dim = args.value("dim").toInt(cfg.dim);
  if (args.value("geometry").isObject()) {
    cfg.geometry = args.value("geometry").toObject().toVariantMap();
  }
  if (args.contains("mesh_size")) {
    cfg.mesh_size = args.value("mesh_size").toDouble(0.0);
  }
  if (args.contains("refined_mesh_size")) {
    cfg.refined_mesh_size = args.value("refined_mesh_size").toDouble(0.0);
  }
  if (args.contains("elem_order")) {
    cfg.elem_order = args.value("elem_order").toInt(1);
  }
  cfg.material_id = args.value("material_id").toString(cfg.material_id);
  if (args.value("material_overrides").isObject()) {
    cfg.material_overrides =
        args.value("material_overrides").toObject().toVariantMap();
  }
  cfg.loading_mode = args.value("loading_mode").toString(cfg.loading_mode);
  if (args.contains("target_displacement")) {
    cfg.target_displacement =
        args.value("target_displacement").toDouble(cfg.target_displacement);
  } else if (args.contains("target_displacement_mm")) {
    cfg.target_displacement =
        args.value("target_displacement_mm").toDouble() * 1e-3;
  }
  if (args.contains("target_strain")) {
    cfg.target_strain = args.value("target_strain").toDouble(cfg.target_strain);
  }
  if (args.contains("end_time")) {
    cfg.end_time = args.value("end_time").toDouble(cfg.end_time);
  }
  if (args.contains("num_steps")) {
    cfg.num_steps = args.value("num_steps").toInt(cfg.num_steps);
  }
  if (args.contains("cyclic_cycles")) {
    cfg.cyclic_cycles = args.value("cyclic_cycles").toInt(cfg.cyclic_cycles);
  }
  if (args.contains("friction_coefficient")) {
    cfg.friction_coefficient =
        args.value("friction_coefficient").toDouble(cfg.friction_coefficient);
  }
  if (args.contains("elastic_only")) {
    cfg.elastic_only = args.value("elastic_only").toBool(cfg.elastic_only);
  }
  if (args.contains("furnace_temp_k")) {
    cfg.furnace_temp_k =
        args.value("furnace_temp_k").toDouble(cfg.furnace_temp_k);
  } else if (args.contains("furnace_temp_c")) {
    cfg.furnace_temp_k = args.value("furnace_temp_c").toDouble() + 273.15;
  }
  if (args.contains("grip_temp_k")) {
    cfg.grip_temp_k = args.value("grip_temp_k").toDouble(cfg.grip_temp_k);
  } else if (args.contains("grip_temp_c")) {
    cfg.grip_temp_k = args.value("grip_temp_c").toDouble() + 273.15;
  }
  cfg.tmf_phase = args.value("tmf_phase").toString(cfg.tmf_phase);
  if (args.contains("machine_capacity_kn")) {
    cfg.machine_capacity_kn =
        args.value("machine_capacity_kn").toDouble(cfg.machine_capacity_kn);
  }
  if (args.contains("max_stroke_mm")) {
    cfg.max_stroke_mm = args.value("max_stroke_mm").toDouble(cfg.max_stroke_mm);
  }
  if (args.contains("enable_web_server_control")) {
    cfg.enable_web_server_control =
        args.value("enable_web_server_control").toBool(false);
  }
  cfg.workspace_dir = args.value("workspace_dir").toString().trimmed();
  if (cfg.workspace_dir.isEmpty()) {
    cfg.workspace_dir = default_workspace;
  }
  cfg.application_profile_id = args.value("application_profile_id")
                                   .toString(cfg.application_profile_id);
  if (args.contains("export_snapshot")) {
    cfg.export_snapshot = args.value("export_snapshot").toBool(true);
  }
  return cfg;
}

void write_http_response(QTcpSocket* socket, int status,
                         const QByteArray& reason,
                         const QByteArray& content_type,
                         const QByteArray& body,
                         const QString& session_id = QString()) {
  QByteArray resp;
  resp += "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n";
  resp += "Content-Type: " + content_type + "\r\n";
  resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
  resp += "Access-Control-Allow-Origin: *\r\n";
  resp += "Access-Control-Allow-Headers: Content-Type, Authorization, Mcp-Session-Id\r\n";
  resp += "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
  if (!session_id.isEmpty()) {
    resp += "Mcp-Session-Id: " + session_id.toUtf8() + "\r\n";
  }
  resp += "Connection: close\r\n\r\n";
  resp += body;
  socket->write(resp);
  socket->flush();
  socket->disconnectFromHost();
}

}  // namespace

McpServer::McpServer(const McpServerConfig& config, QObject* parent)
    : QObject(parent), config_(config) {
  session_id_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
  if (config_.default_workspace.trimmed().isEmpty()) {
    config_.default_workspace =
        QDir::current().filePath(QStringLiteral("out/mcp_specimens"));
  }
  if (config_.lims_base_url.trimmed().isEmpty()) {
    const QString env =
        QString::fromLocal8Bit(qgetenv("GMP_LIMS_BASE_URL")).trimmed();
    config_.lims_base_url =
        env.isEmpty() ? QStringLiteral("http://127.0.0.1:8200") : env;
  }
}

QJsonObject McpServer::handle_request(const QJsonObject& request,
                                      bool* has_response) {
  const bool is_notification = !request.contains("id") || request.value("id").isNull();
  if (has_response) *has_response = !is_notification;
  const QJsonValue id = request.value("id");
  const QString method = request.value("method").toString();
  const QJsonObject params = request.value("params").toObject();

  if (method == QLatin1String("notifications/initialized") ||
      method == QLatin1String("notifications/cancelled")) {
    if (has_response) *has_response = false;
    return QJsonObject();
  }
  if (method == QLatin1String("ping")) {
    return jsonrpc_result(id, QJsonObject());
  }
  if (method == QLatin1String("initialize")) {
    return jsonrpc_result(id, handle_initialize(params));
  }
  if (method == QLatin1String("tools/list")) {
    return jsonrpc_result(id, handle_tools_list());
  }
  if (method == QLatin1String("tools/call")) {
    return jsonrpc_result(id, handle_tools_call(params));
  }
  if (method == QLatin1String("resources/list")) {
    return jsonrpc_result(id, handle_resources_list());
  }
  if (method == QLatin1String("resources/read")) {
    return jsonrpc_result(id, handle_resources_read(params));
  }
  if (method == QLatin1String("prompts/list")) {
    return jsonrpc_result(id, handle_prompts_list());
  }
  if (method == QLatin1String("prompts/get")) {
    return jsonrpc_result(id, handle_prompts_get(params));
  }
  if (is_notification) {
    return QJsonObject();
  }
  return jsonrpc_error(id, -32601, QStringLiteral("Method not found: %1").arg(method));
}

QJsonObject McpServer::handle_initialize(const QJsonObject& params) {
  const QString client_ver = params.value("protocolVersion").toString();
  const QString negotiated =
      (client_ver == QLatin1String("2024-11-05") ||
       client_ver == QLatin1String("2025-03-26"))
          ? client_ver
          : QStringLiteral("2025-03-26");

  QJsonObject capabilities;
  capabilities.insert("tools", QJsonObject{{"listChanged", false}});
  capabilities.insert("resources", QJsonObject{{"listChanged", false}});
  capabilities.insert("prompts", QJsonObject{{"listChanged", false}});

  QJsonObject server_info;
  server_info.insert("name", "hcGmsh-virtual-specimen-mcp");
  server_info.insert("version", "1.0.0");

  QJsonObject res;
  res.insert("protocolVersion", negotiated);
  res.insert("capabilities", capabilities);
  res.insert("serverInfo", server_info);
  res.insert("instructions",
             QString::fromUtf8(
                 "GMP-ISE (hcGmsh) 虚拟试样与材料试验仿真 MCP 服务。"
                 "支持对标并超越 MTS 虚拟试样的 5 类国标/ASTM/MT2.0 标准试样建模、"
                 "毫秒级试验机量程预检、高保真 MOOSE 输入生成、LIMS 远程求解闭环与 "
                 "Live 3D GUI 实时联动演示。"));
  return res;
}

QJsonObject McpServer::handle_tools_list() {
  const QStringList template_ids = {"tensile_dogbone", "ct_fracture",
                                    "senb_bending", "cruciform_biaxial",
                                    "compression_cylinder",
                                    "mt20_notched_plate", "tmf_high_temp"};
  const QStringList material_ids = {"steel_45",   "steel_q235", "ss304",
                                    "al_6061_t6", "ti6al4v",    "inconel_718"};
  const QStringList load_modes = {"displacement_ramp", "cyclic_lcf",
                                  "pid_strain_control"};

  QJsonArray tools;
  tools.append(make_tool_def(
      "cae_session_get", "读取已连接桌面工程的会话、版本与原生编辑权限（M2）。", {}));
  tools.append(make_tool_def(
      "cae_model_read", "读取活动 CAE 文档中的对象、稳定 ID、SI 参数及桌面工作流诊断。按 object_id 读草图时另返回 sketch 图元、约束和尺寸（毫米、度）。"
      "按 kind=InteractionProperties 读取命名接触属性。Interactions 的 contact_property_id 指向其 object_id，contact_property_name、model、formulation 和 friction_coefficient（压力相关时为 friction_pressures 与 friction_coefficients 两个等长空格分隔列，按压力递增） 按创建步展开。失效引用返回 contact_property_error。"
      "独立壳及 M3D 膜网格（含混合实体网格）按 kind=Parts 读取 shell_normal_reversed，键为单元编号，与导入方向相反时值为 true。按 kind=Mesh 核对 inp_shell_types、inp_sets 和 inp_mesh_hash。混合集合保留实体编号，inp_shell_types 只列壳与膜。"
      "按 kind=Sections 核对均质截面的 type、block、material、thickness（网格长度单位）和壳的 integration_points（辛普森）。源应力及密度单位见 Mesh 的 inp_stress_unit、inp_density_unit。"
      "复合壳的材料按 plies 数组逐层读取，自底面起，含 material、thickness、angle、integration_points、name。symmetric 表示追加反序镜像，thickness 顶层值为全厚，section_integration 表示积分规则，layup 为铺层名。"
      "Sections.orientation 是整体铺层方向，plies[i].orientation 是可选的独立命名方向。system=RECTANGULAR 时 points 是 A、B、原点 C 的九个坐标，CYLINDRICAL 和 SPHERICAL 时是 A、B 的六个坐标，极轴从 A 指向 B，球面 A 为球心，normal_axis 为 1、2 或 3，rotation 为度，命名层的 angle 与其相同，不重复相加。"
      "plies 每行的 element_angle 是可选的角度离散场，quantity=ANGLE，以度为单位。单元编号字符串先查 overrides，否则取 default（等于 angle）。可为零或负数，与自动对称互斥。"
      "plies 每行可含独立的 element_thickness，先按单元取各层厚度，若指定截面总厚度场再按比例缩放。逐层分布与 symmetric=true 互斥。"
      "壳或膜截面的 element_thickness 包含 name、default、overrides，按单元编号字符串查覆盖值，未列出时使用默认厚度。"
      "壳或膜截面存在 nodal_thickness 时，按节点编号读取实际总厚度。复合壳的 thickness 是基准总厚，铺层按比例缩放。"
      "壳截面 integration_method 为 BEFORE_ANALYSIS 时读取 idealization，忽略厚度积分规则和点数。未指定 integration_method 的壳在分析过程中积分。"
      "按 kind=Datums 查询部件基准。Csys 的 point 是部件坐标原点（毫米），x_axis 和 direction 是定义基的第一、第三轴。coordinate_system 为 RECTANGULAR（旧记录默认）、CYLINDRICAL 或 SPHERICAL，定义基不代表空间各点的材料方向。",
      {{"session_id", prop_str("cae_session_get 返回值")},
       {"project_uuid", prop_str("当前工程 UUID")},
       {"kind", prop_str("可选根分类，如 Materials")},
       {"object_id", prop_str("可选对象 ID")}}, {"session_id", "project_uuid"}));
  QJsonObject target{{"session_id", prop_str("目标会话")}, {"project_uuid", prop_str("目标工程")},
                     {"expected_revision", prop_int("最新 model_revision")},
                     {"request_id", prop_str("本会话唯一请求号")}};
  tools.append(make_tool_def("cae_thermal_prism",
      "在已命名的空工程选择 HC 档案并创建混凝土自由热膨胀原生对象（20 K）。", target, target.keys()));
  tools.append(make_tool_def("cae_mesh_generate",
      "按活动棱柱部件和实例生成、校验并登记 TET4 网格。", target, target.keys()));
  target.insert("action", prop_str("校验、预览或生成并登记当前输入", {"validate", "preview", "generate"}));
  tools.append(make_tool_def("cae_input",
      "自由热膨胀工程共享 CAE 结构化输入工作流。不会提交或保存项目。", target, target.keys()));
  const QJsonObject operation{
      {"type", "object"}, {"required", QJsonArray{"op"}},
      {"properties", QJsonObject{
          {"op", prop_str("操作", {"create", "update", "rename", "delete"})},
          {"kind", prop_str("create 的根分类，见 writable_fields")},
          {"name", prop_str("create 或 rename 的名称")},
          {"object_id", prop_str("已存在对象的稳定 ID")},
          {"alias", prop_str("create 的可选批内别名")},
          {"target_alias", prop_str("引用本批此前创建的别名，与 object_id 互斥")},
          {"set", prop_obj("create 或 update 的属性，采用求解单位")}}}};
  tools.append(make_tool_def(
      "cae_model_apply",
      "在当前桌面工程按顺序原子编辑 CAE 属性。需先启用工具菜单的 MCP 编辑权限。"
      "dry_run 仅预演，失败回滚。不会保存、求解或提交作业。",
      {{"session_id", prop_str("目标会话")}, {"project_uuid", prop_str("目标工程")},
       {"expected_revision", prop_int("上次读回的 model_revision")},
       {"request_id", prop_str("本会话唯一请求号，预演和正式执行分别使用新号")},
       {"dry_run", prop_bool("预演并回滚")},
       {"operations", QJsonObject{{"type", "array"}, {"minItems", 1},
                                  {"maxItems", 64}, {"items", operation}}}},
      {"session_id", "project_uuid", "expected_revision", "request_id", "operations"}));
  tools.append(make_tool_def(
      "list_specimen_templates",
      "列出全部支持的国标/ASTM/MT2.0 参数化标准试样模板及其默认尺寸、物理组与展示能力。",
      {}));
  tools.append(make_tool_def(
      "list_material_presets",
      "列出内置工程材料卡（45#钢、Q235B、304不锈钢、6061-T6、TC4钛合金、GH4169高温合金）的弹塑性、断裂韧性与热物性参数。",
      {}));
  tools.append(make_tool_def(
      "check_simulation_backend",
      "检查 Gmsh 网格引擎、MOOSE 应用档案、Live GUI Bridge 连接状态及 LIMS 远端计算节点连通性。",
      {{"lims_base_url", prop_str("可选覆盖 LIMS Facade 地址")}}));
  tools.append(make_tool_def(
      "estimate_virtual_specimen",
      "毫秒级解析试算（对标并超越 MTS TestSuite Virtual Specimen）：预估屈服载荷、峰值载荷、弹性刚度、CT 断裂载荷 FQ、试验机量程占比与防过载/防撞机安全结论，并输出 25 点即时预演曲线。",
      {
          {"template_id", prop_str("试样模板 ID", template_ids)},
          {"dim", prop_int("几何维度：2 或 3")},
          {"geometry", prop_obj("几何尺寸覆写（SI 单位 m，如 gauge_length/gauge_width/thickness/width_W/crack_length_a/diameter/height）")},
          {"material_id", prop_str("材料预设 ID", material_ids)},
          {"material_overrides", prop_obj("可选材料参数覆写（SI 单位 Pa/K）")},
          {"target_displacement_mm", prop_num("目标加载位移 (mm)")},
          {"target_displacement", prop_num("目标加载位移 (m)，与 target_displacement_mm 二选一")},
          {"end_time", prop_num("加载总时间 (s)")},
          {"furnace_temp_c", prop_num("TMF 高温炉温度 (°C)")},
          {"machine_capacity_kn", prop_num("目标试验机量程 (kN)，不填时自动推荐中机试验标准机型")},
          {"max_stroke_mm", prop_num("试验机最大安全行程 (mm)，默认 100")},
          {"friction_coefficient", prop_num("压盘库仑摩擦系数（compression_cylinder）")},
      },
      {"template_id"}));
  tools.append(make_tool_def(
      "create_specimen_simulation",
      "一键建立高保真虚拟试样仿真：参数化生成 OpenCASCADE/Gmsh 网格与物理组、写入 .gmp.yaml 项目与 MOOSE .i（含有限变形、弹塑性/接触/断裂积分/热力耦合、虚拟 Load Cell 与虚拟引伸计）、导出 Snapshot v2；若 Live GUI Bridge 在线，自动在 3D 界面实时加载展示。",
      {
          {"case_name", prop_str("算例名称（用于项目文件与目录命名）")},
          {"template_id", prop_str("试样模板 ID", template_ids)},
          {"dim", prop_int("几何维度：2 或 3")},
          {"geometry", prop_obj("试样几何尺寸（SI 单位 m）")},
          {"mesh_size", prop_num("全局网格尺寸 (m)，不填自动计算")},
          {"refined_mesh_size", prop_num("标距段/裂尖/缺口局部加密尺寸 (m)")},
          {"elem_order", prop_int("单元阶次：1 或 2")},
          {"material_id", prop_str("材料预设 ID", material_ids)},
          {"material_overrides", prop_obj("自定义材料参数覆写（Pa/K）")},
          {"loading_mode", prop_str("加载控制模式", load_modes)},
          {"target_displacement_mm", prop_num("目标加载位移 (mm)")},
          {"target_strain", prop_num("PID 应变控制目标应变（如 0.05 表示 5%）")},
          {"end_time", prop_num("模拟时长 (s)")},
          {"num_steps", prop_int("初始时间步数")},
          {"cyclic_cycles", prop_int("低周疲劳循环周次（loading_mode=cyclic_lcf）")},
          {"friction_coefficient", prop_num("压缩压盘摩擦系数")},
          {"elastic_only", prop_bool("是否使用纯线弹性本构")},
          {"furnace_temp_c", prop_num("高温炉温度 (°C，用于 tmf_high_temp)")},
          {"grip_temp_c", prop_num("夹持端水冷温度 (°C，用于 tmf_high_temp)")},
          {"tmf_phase", prop_str("TMF 温度-载荷相位", {"isothermal", "in_phase", "out_of_phase"})},
          {"machine_capacity_kn", prop_num("试验机量程 (kN) 用于同步安全校核")},
          {"enable_web_server_control", prop_bool("是否注入 MOOSE WebServerControl（支持运行中实时交互调控）")},
          {"workspace_dir", prop_str("项目保存目录（默认使用服务端工作区）")},
          {"application_profile_id", prop_str("MOOSE 应用档案 ID，默认 hc_moose-opt")},
          {"export_snapshot", prop_bool("是否同步导出 Snapshot v2，默认 true")},
          {"sync_gui", prop_bool("是否同步推送到 Live gmp_ise 3D 界面，默认 true")},
      },
      {"template_id"}));
  tools.append(make_tool_def(
      "build_specimen_mesh",
      "仅参数化生成标准试样 OpenCASCADE/Gmsh MSH 2.2 网格并返回 PhysicalGroupManifest 与节点/单元统计。",
      {
          {"template_id", prop_str("试样模板 ID", template_ids)},
          {"dim", prop_int("几何维度：2 或 3")},
          {"geometry", prop_obj("几何参数 (m)")},
          {"mesh_size", prop_num("全局网格尺寸 (m)")},
          {"refined_mesh_size", prop_num("局部加密网格尺寸 (m)")},
          {"elem_order", prop_int("单元阶次：1 或 2")},
          {"output_msh_path", prop_str("输出 .msh 路径（可选，默认写工作区）")},
          {"sync_gui", prop_bool("是否推送到 Live GUI 视口显示")},
      },
      {"template_id"}));
  tools.append(make_tool_def(
      "get_moose_input_preview",
      "读取指定或最近一次生成的 MOOSE .i 输入文本与溯源报告。",
      {{"input_path", prop_str("可选 .i 文件路径，默认返回当前会话最新算例")}}));
  tools.append(make_tool_def(
      "validate_simulation_workflow",
      "校核指定项目文件（.gmp.yaml）或快照目录的物理组清单、档案版本与输入引用完整性。",
      {
          {"project_path", prop_str("可选 .gmp.yaml 路径，默认当前会话最新项目")},
          {"snapshot_dir", prop_str("可选 Snapshot v2 目录路径")},
      }));
  tools.append(make_tool_def(
      "export_job_snapshot",
      "从指定或当前会话的 .i 与 .msh 重新导出不可变 Snapshot v2 目录（含 SHA-256 与物理组追溯）。",
      {
          {"project_path", prop_str("可选 .gmp.yaml 路径")},
          {"input_path", prop_str("可选 .i 路径")},
          {"mesh_path", prop_str("可选 .msh 路径")},
          {"dest_parent", prop_str("导出父目录")},
          {"application_profile_id", prop_str("MOOSE 应用档案 ID，默认 hc_moose-opt")},
      }));
  tools.append(make_tool_def(
      "submit_remote_job",
      "经既有 LIMS Facade（SimClient）将 Snapshot v2 提交到远程 C06 / MOOSE 计算节点执行。需显式 confirm_submit=true 防止误触发远程算力。",
      {
          {"snapshot_dir", prop_str("Snapshot v2 目录路径，默认使用当前会话最新快照")},
          {"project_id", prop_str("LIMS 项目标识，默认 virtual-specimen-demo")},
          {"lims_base_url", prop_str("可选覆盖 LIMS Facade 地址")},
          {"confirm_submit", prop_bool("必须为 true 才执行实际远程提交")},
      },
      {"confirm_submit"}));
  tools.append(make_tool_def(
      "run_local_moose_job",
      "在本地直接调用已安装的 MOOSE 求解器执行试样仿真（或 --check-input 预检），实时返回收敛日志、耗时与产出的 Exodus (.e) / 虚拟传感器 CSV / 虚拟 DIC CSV；若 Live GUI 在线则自动载入结果。",
      {
          {"input_path", prop_str("MOOSE .i 文件路径，默认使用当前会话最新算例")},
          {"solver_executable", prop_str("本地 MOOSE 可执行文件路径（不填则自动探测 GMP_LOCAL_MOOSE_SOLVER / PATH）")},
          {"check_only", prop_bool("仅执行 --check-input 语法预检，默认 false")},
          {"timeout_seconds", prop_int("求解超时秒数，默认 180")},
          {"sync_gui", prop_bool("求解完成后是否自动推送结果到 Live GUI，默认 true")},
      }));
  tools.append(make_tool_def(
      "get_job_status",
      "通过 LIMS Facade 查询远程 MOOSE 作业状态、实时进度、资源占用与求解日志尾。",
      {
          {"job_id", prop_str("远程作业 ID，默认查询最近提交作业")},
          {"lims_base_url", prop_str("可选覆盖 LIMS Facade 地址")},
          {"log_tail", prop_int("返回日志末尾行数，默认 80")},
      }));
  tools.append(make_tool_def(
      "fetch_job_results",
      "从 LIMS Facade 下载远程作业的 Exodus (.e) 与虚拟传感器 CSV 制品，Live GUI 在线时自动载入 3D 视口与 2D 曲线。",
      {
          {"job_id", prop_str("远程作业 ID，默认最近提交作业")},
          {"dest_dir", prop_str("本地制品保存目录")},
          {"lims_base_url", prop_str("可选覆盖 LIMS Facade 地址")},
          {"sync_gui", prop_bool("下载完成后是否自动载入 Live gmp_ise 3D 视口，默认 true")},
      }));
  tools.append(make_tool_def(
      "extract_test_metrics",
      "从 MOOSE 虚拟试验 CSV（或物理试验机 CSV）自动提取弹性模量 E、规定塑性延伸强度 Rp0.2、抗拉强度 Rm、峰值载荷 Fmax 及 CT 断裂 J/KI 指标。",
      {
          {"csv_path", prop_str("CSV 文件路径")},
          {"cross_section_area_mm2", prop_num("可选试样截面积 (mm^2)，当 CSV 不含应力列时用于换算")},
          {"gauge_length_mm", prop_num("可选标距长度 (mm)，当 CSV 不含应变列时用于换算")},
      },
      {"csv_path"}));
  tools.append(make_tool_def(
      "compare_with_experiment_csv",
      "将虚拟试样仿真 CSV 与物理试验机实测 CSV 对齐比对，量化刚度误差、屈服强度误差、峰值载荷误差与全曲线 RMSE/NRMSE。",
      {
          {"simulation_csv_path", prop_str("仿真输出 CSV 路径")},
          {"experiment_csv_path", prop_str("物理试验机实测 CSV 路径")},
          {"cross_section_area_mm2", prop_num("可选试样截面积 (mm^2)")},
          {"gauge_length_mm", prop_num("可选标距长度 (mm)")},
      },
      {"simulation_csv_path", "experiment_csv_path"}));
  tools.append(make_tool_def(
      "capture_viewport_snapshot",
      "（Live GUI 模式）实时抓取运行中 gmp_ise 主窗口或 3D 视口截图并返回 PNG 图像，供演示与 AI 视觉诊断。",
      {{"target", prop_str("抓图范围：viewport 或 window", {"viewport", "window"})}}));
  tools.append(make_tool_def(
      "analyze_specimen_identifiability",
      "MT2.0 试验前参数可辨识度灵敏度诊断：基于 DIC 与载荷传感器噪声构造 Fisher 信息矩阵，计算特征值、条件数与 Cramér-Rao 不确定度下界，指导最优异形试样选型。",
      {
          {"template_id", prop_str("待评估试样模板 ID", template_ids)},
          {"material_id", prop_str("材料预设 ID", material_ids)},
          {"geometry", prop_obj("可选几何参数覆写 (m)")},
          {"max_strain", prop_num("最大目标名义应变，默认 0.08")},
          {"dic_strain_noise", prop_num("DIC 应变噪声标准差，默认 1.5e-4")},
          {"load_cell_noise_kn", prop_num("载荷传感器噪声 (kN)，默认 0.05")},
      },
      {"template_id"}));
  tools.append(make_tool_def(
      "calibrate_material_from_csv",
      "MT2.0 本构参数反演标定：基于 Levenberg-Marquardt 非线性最小二乘从试验机实测 CSV 秒级辨识双线性/Voce 弹塑性参数（E, σy, H / Q, b），并可同步导出 MOOSE Optimization 伴随法 DIC-FEMU 远端反演作业包。",
      {
          {"experiment_csv_path", prop_str("物理试验机实测 CSV 路径")},
          {"initial_material_id", prop_str("初始猜测材料预设 ID", material_ids)},
          {"hardening_model", prop_str("硬化本构模型：voce 或 bilinear", {"voce", "bilinear"})},
          {"cross_section_area_mm2", prop_num("可选试样截面积 (mm^2)")},
          {"gauge_length_mm", prop_num("可选标距长度 (mm)")},
          {"max_iterations", prop_int("最大 LM 迭代次数，默认 60")},
          {"export_moose_femu_dir", prop_str("可选：导出 MOOSE 伴随法 DIC-FEMU 多应用作业目录")},
          {"mesh_path", prop_str("可选：伴随反演关联网格路径")},
      },
      {"experiment_csv_path"}));
  tools.append(make_tool_def(
      "create_fracture_propagation_simulation",
      "建立高级三维/二维裂纹扩展虚拟试验：支持相场断裂（Phase-Field + VariableOldValueBounds + PETSc vinewtonrsls 不可逆求解）与内聚力界面脱粘（CohesiveZone + BreakMeshByBlockGenerator），自动换算 Griffith 临界断裂能 G_c 与特征长度 l_0。",
      {
          {"case_name", prop_str("算例名称")},
          {"template_id", prop_str("试样模板 ID", {"ct_fracture", "senb_bending", "mt20_notched_plate", "tensile_dogbone"})},
          {"fracture_model", prop_str("断裂算法", {"phase_field", "cohesive_zone"})},
          {"dim", prop_int("维度：2 或 3")},
          {"geometry", prop_obj("可选几何参数 (m)")},
          {"material_id", prop_str("材料预设 ID", material_ids)},
          {"target_displacement_mm", prop_num("目标张开/拉伸位移 (mm)")},
          {"fracture_energy_gc", prop_num("可选显式临界断裂能 G_c (J/m^2)，不填由 K_IC 自动换算")},
          {"length_scale_l0", prop_num("可选相场特征长度 l_0 (m)")},
          {"interface_strength_mpa", prop_num("可选内聚力界面强度 (MPa)")},
          {"workspace_dir", prop_str("输出目录")},
      },
      {"fracture_model"}));
  tools.append(make_tool_def(
      "compute_virtual_allowables",
      "面向航空/复材大客户的虚拟许用值（Virtual Allowables）统计分析：基于蒙特卡洛抽样与 CMH-17/MMPDS 单侧容限因子计算 A-basis (99%/95%) 与 B-basis (90%/95%) 许用值、服役载荷可靠度，并可导出 MOOSE stochastic_tools（AffineInvariantDES MCMC）远端作业包。",
      {
          {"template_id", prop_str("试样模板 ID", template_ids)},
          {"material_id", prop_str("材料预设 ID", material_ids)},
          {"geometry", prop_obj("可选几何参数 (m)")},
          {"yield_cv", prop_num("屈服强度变异系数 CV，默认 0.045")},
          {"ultimate_cv", prop_num("抗拉强度变异系数 CV，默认 0.035")},
          {"geometry_cv", prop_num("加工尺寸公差变异系数 CV，默认 0.010")},
          {"design_service_load_kn", prop_num("可选设计服役载荷 (kN)，用于评估失效概率与可靠度")},
          {"monte_carlo_samples", prop_int("蒙特卡洛样本数，默认 2000")},
          {"equivalent_batch_size", prop_int("等效试验批次样本量，默认 30")},
          {"export_moose_uq_dir", prop_str("可选：导出 MOOSE AffineInvariantDES MCMC 作业目录")},
      },
      {"template_id"}));
  tools.append(make_tool_def(
      "interact_live_moose_control",
      "活着的虚拟试验机在线闭环控制：对接运行中的 MOOSE WebServerControl REST 接口，实时查询等待态、读取虚拟载荷/引伸计后处理器、在线修改加载速率/保载指令并步进或终止。",
      {
          {"base_url", prop_str("MOOSE WebServerControl 地址（如 http://127.0.0.1:19000）")},
          {"port_file", prop_str("可选 web_server_port.txt 路径（自动解析本机端口）")},
          {"action", prop_str("控制动作", {"status", "get_postprocessors", "set_and_continue", "continue", "terminate"})},
          {"postprocessor_names", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", "要读取的后处理器名称列表"}}},
          {"controllable_updates", prop_obj("要在线修改的 MOOSE 可控参数键值对")},
      },
      {"action"}));
  tools.append(make_tool_def(
      "export_fmu_hsrc_package",
      "导出 Track 2 虚拟台架联仿包：生成标准 FMI 2.0 Co-Simulation（Moose2FMU）封装与对标 MTS HSRC 的非实时离线迭代混合试验调度脚本，可直接对接 Simulink/Amesim/ADAMS 及中机试验电液伺服控制器。",
      {
          {"case_name", prop_str("联仿包名称")},
          {"moose_input_path", prop_str("关联的 MOOSE .i 文件路径，默认当前会话最新算例")},
          {"mesh_path", prop_str("关联的 .msh 网格路径，默认当前会话最新网格")},
          {"output_dir", prop_str("联仿包导出目录")},
          {"moose_executable", prop_str("求解器可执行名，默认 hc_moose-opt")},
          {"communication_step_s", prop_num("FMU 通信步长 (s)，默认 0.05")},
          {"hsrc_max_iterations", prop_int("HSRC 最大离线迭代次数，默认 8")},
          {"hsrc_rms_tolerance", prop_num("HSRC 收敛残差容差，默认 0.02")},
      }));
  tools.append(make_tool_def(
      "generate_test_report",
      "一键生成面向中机试验客户的交互式 HTML/SVG 仿真与实测对标报告（零外部依赖、支持打印 PDF）：自动汇总当前会话的试样建模、量程预检、虚拟传感器/实测叠图 SVG、MT2.0 标定表、虚拟许用值分布与 Contract v2 SHA-256 溯源。",
      {
          {"title", prop_str("报告标题")},
          {"customer_name", prop_str("客户单位名称，默认 中机试验装备股份有限公司")},
          {"output_html_path", prop_str("输出 HTML 文件路径")},
          {"include_live_viewport", prop_bool("若 Live GUI 在线，是否自动抓图嵌入报告，默认 true")},
      }));
  tools.append(make_tool_def(
      "control_gui_viewport",
      "实时编排 Live Qt6/VTK GMP-ISE 桌面界面：切换物理场变量（如 vonmises_stress/stress_yy/disp_）、跳转或自动播放载荷步动画、3D 相机平滑旋转（azimuth/elevation/zoom）、更新顶部 HUD 字幕与底部日志，以及打开/停靠 Qt6 内置 CSV 曲线绘图窗。",
      {
          {"array", prop_str("要显示的物理场变量名（支持模糊匹配，如 vonmises_stress/stress_yy/disp_）")},
          {"odb_file", prop_str("只读打开本机输出数据库的绝对路径（.odb），需 Abaqus Python 3。可配合 array 和 time_step 使用。")},
          {"time_step", prop_int("原始帧号（从 0 开始），停用帧顺延，无后续时取最后活动帧。有步信息时，viewport.frame_details 返回步名、步内帧号及模态、频率或弧长等坐标")},
          {"play_animation", prop_bool("是否按当前活动帧顺序播放动画")},
          {"step_delay_ms", prop_int("动画每步间隔毫秒数，默认 220")},
          {"view_preset", prop_int("视角预设：0=适配, 1=前, 2=右, 3=顶, 4=轴测")},
          {"azimuth", prop_num("3D 相机水平旋转角度 (deg)")},
          {"elevation", prop_num("3D 相机俯仰旋转角度 (deg)")},
          {"zoom", prop_num("3D 相机缩放倍率（>1 放大，<1 缩小）")},
          {"hud", prop_str("顶部悬浮 HUD 提示文本（传空字符串隐藏）")},
          {"subtitle", prop_str("底部解说字幕文本（传空字符串隐藏）")},
          {"banner", prop_str("同步写入状态栏与操作日志的说明文本")},
          {"show_results_plot", prop_bool("是否打开/关闭内嵌结果曲线与指标摘要面板")},
          {"csv_path", prop_str("加载到结果曲线面板的 CSV 文件路径（默认当前会话最新 CSV）")},
          {"curve_mode", prop_str("曲线模式", {"load_disp", "stress_strain", "compliance", "hysteresis", "servo_tracking", "exp_overlay", "allowables_hist", "yield_locus", "creep_curve", "ssrt_hydrogen", "chaboche_ratchet", "hsrc_convergence"})},
          {"curve_title", prop_str("结果摘要面板标题")},
          {"curve_note", prop_str("结果工程结论说明")},
          {"frame_stiffness_kn_per_mm", prop_num("柔度对比模式机架刚度 (kN/mm)，默认 220")},
          {"kpis", prop_arr("自定义关键指标卡片数组 [{label, value, accent}]")},
          {"tracking_curve", prop_arr("伺服跟踪曲线数据 [{time_s, cmd_mm, actual_mm}]")},
          {"overlay_curve", prop_arr("实测对标曲线数据 [{strain_pct, exp_stress_mpa, calibrated_stress_mpa}]")},
          {"histogram", prop_arr("虚拟许用值直方图分箱 [{bin_low_kn, bin_high_kn, count}]")},
          {"a_basis", prop_num("A-Basis 99%/95% 阈值参考线")},
          {"b_basis", prop_num("B-Basis 90%/95% 阈值参考线")},
          {"show_actions", prop_bool("是否在面板底部显示实测对标与报告导出快捷按钮")},
          {"plot_tab", prop_str("结果工作窗标签页", {"results", "plot", "table"})},
          {"docked", prop_bool("结果工作窗是否停靠在主窗口右侧，默认 true")},
      }));
  tools.append(make_tool_def(
      "record_gui_video",
      "控制 Live Qt6 GMP-ISE 内置的连续实拍 MP4 录屏引擎（基于 ffmpeg 管道，无需系统录屏权限）：支持开始/结束 5–30 fps 实时录制整个桌面软件窗口，供自动化客户演示与归档。",
      {
          {"action", prop_str("录制动作", {"start", "stop"})},
          {"output_path", prop_str("输出 MP4 文件路径（start 时可选，默认写入工作区）")},
          {"fps", prop_int("录制帧率 (5-30)，默认 15")},
      },
      {"action"}));
  tools.append(make_tool_def(
      "correct_machine_compliance",
      "试验机机架柔度（Load-Frame Compliance）补偿与无引伸计误差分析：基于横梁位移 δ_crosshead = δ_specimen + F / K_frame，剔除机架弹性变形以还原真实弹性模量，或模拟横梁实测偏差，并输出补偿后的 CSV 文件。",
      {
          {"csv_path", prop_str("输入 CSV 路径（默认当前会话最新虚拟试验 CSV）")},
          {"frame_stiffness_kn_per_mm", prop_num("试验机机架刚度 K_frame (kN/mm)，如 100kN 电子万能机约 180-300，默认 220")},
          {"mode", prop_str("模式：remove_compliance(剔除机架柔度) 或 simulate_crosshead(叠加机架柔度量化偏差)", {"remove_compliance", "simulate_crosshead"})},
          {"cross_section_area_mm2", prop_num("可选试样截面积 (mm^2)")},
          {"gauge_length_mm", prop_num("可选标距长度 (mm)")},
          {"output_csv_path", prop_str("补偿后输出 CSV 路径（可选）")},
      }));
  tools.append(make_tool_def(
      "run_specimen_doe_sweep",
      "参数化虚拟试验矩阵（DOE）与网格收敛性扫描：对选定参数（如 crack_length_a / thickness / target_displacement_mm / mesh_size / furnace_temp_c / friction_coefficient）自动批量执行秒级解析扫描或本地 MOOSE 实算，输出敏感度梯度、安全包络与网格收敛误差。",
      {
          {"template_id", prop_str("试样模板 ID", {"tensile_dogbone", "ct_fracture", "senb_bending", "cruciform_biaxial", "compression_cylinder", "mt20_notched_plate", "tmf_high_temp"})},
          {"material_id", prop_str("材料预设 ID", {"steel_45", "steel_q235", "ss304", "al_6061_t6", "ti6al4v", "inconel_718"})},
          {"dim", prop_int("几何维度：2 或 3，默认 2")},
          {"sweep_param", prop_str("扫描参数名（如 crack_length_a / thickness / target_displacement_mm / mesh_size / furnace_temp_c / friction_coefficient / machine_capacity_kn）")},
          {"values", prop_arr("扫描数值列表（2–20 个数值，几何尺寸用 SI 单位 m，位移用 mm，温度用 °C）")},
          {"mode", prop_str("执行模式：analytical(毫秒解析矩阵) 或 moose(逐点真实本地 MOOSE 求解)", {"analytical", "moose"})},
          {"target_displacement_mm", prop_num("基准加载位移 (mm)")},
          {"machine_capacity_kn", prop_num("试验机量程 (kN)")},
          {"num_steps", prop_int("moose 模式下的初始时间步数，默认 8")},
          {"geometry", prop_obj("基准几何尺寸覆写 (m)")},
          {"sync_gui", prop_bool("moose 模式下是否将最终算例同步到 Live GUI，默认 true")},
      },
      {"sweep_param", "values"}));
  tools.append(make_tool_def(
      "analyze_cyclic_fatigue_hysteresis",
      "解析低周疲劳（LCF）拉-压循环滞回环 CSV：提取拉/压峰值载荷、应力幅与平均应力、应力比 R、塑性应变幅、每循环塑性耗散能 W_p (mJ/mm^3)，并基于 Coffin-Manson 方程估算低周疲劳寿命 N_f。",
      {
          {"csv_path", prop_str("循环加载结果 CSV 路径（默认当前会话最新 CSV）")},
          {"youngs_modulus_gpa", prop_num("材料弹性模量 (GPa)，默认 210")},
          {"fatigue_ductility_coeff", prop_num("Coffin-Manson 疲劳延性系数 ε'_f，默认 0.45")},
          {"fatigue_ductility_exp", prop_num("Coffin-Manson 疲劳延性指数 c，默认 -0.58")},
      }));
  tools.append(make_tool_def(
      "recommend_testing_machine",
      "中机试验（SINOMACH）试验机主机与传感器智能选型：结合试样模板、材料、载荷/行程、动态疲劳频率与高温炉需求，基于 JJG 139 / ISO 7500-1 黄金量程带自动推荐最优中机试验机型（DNS/SDS/RDL/WAW 系列）、夹具、引伸计/DIC 方案，并预测无引伸计横梁柔度误差。",
      {
          {"template_id", prop_str("试样模板 ID", {"tensile_dogbone", "ct_fracture", "senb_bending", "cruciform_biaxial", "compression_cylinder", "mt20_notched_plate", "tmf_high_temp"})},
          {"material_id", prop_str("材料预设 ID", {"steel_45", "steel_q235", "ss304", "al_6061_t6", "ti6al4v", "inconel_718"})},
          {"dim", prop_int("几何维度：2 或 3")},
          {"loading_mode", prop_str("加载模式", {"displacement_ramp", "cyclic_lcf", "pid_strain_control"})},
          {"target_displacement_mm", prop_num("目标加载位移 (mm)")},
          {"furnace_temp_c", prop_num("高温炉温度 (°C，用于 TMF)")},
          {"target_frequency_hz", prop_num("动态疲劳目标频率 (Hz)，准静态填 0")},
          {"geometry", prop_obj("可选几何尺寸覆写 (m)")},
      }));
  tools.append(make_tool_def(
      "generate_test_procedure",
      "生成符合 GB/T 228.1 / ASTM E399 / E606 / E2368 / MT2.0 的标准试验规程包：包含中机试验室 SOP 作业指导书 (.md)、防撞机安全限位与联锁参数 (.json) 及可直接导入控制器的作动器目标波形表 (_actuator_waveform.csv)。",
      {
          {"case_name", prop_str("算例名称")},
          {"template_id", prop_str("试样模板 ID", {"tensile_dogbone", "ct_fracture", "senb_bending", "cruciform_biaxial", "compression_cylinder", "mt20_notched_plate", "tmf_high_temp"})},
          {"material_id", prop_str("材料预设 ID", {"steel_45", "steel_q235", "ss304", "al_6061_t6", "ti6al4v", "inconel_718"})},
          {"dim", prop_int("几何维度：2 或 3")},
          {"loading_mode", prop_str("加载模式", {"displacement_ramp", "cyclic_lcf", "pid_strain_control"})},
          {"target_displacement_mm", prop_num("目标加载位移 (mm)")},
          {"end_time", prop_num("试验总时长 (s)")},
          {"cyclic_cycles", prop_int("循环周次（cyclic_lcf 模式）")},
          {"furnace_temp_c", prop_num("高温炉温度 (°C)")},
          {"target_frequency_hz", prop_num("动态疲劳频率 (Hz)")},
          {"geometry", prop_obj("可选几何尺寸覆写 (m)")},
          {"output_dir", prop_str("规程包输出目录（可选，默认写入工作区）")},
      }));
  tools.append(make_tool_def(
      "simulate_servo_pid_tracking",
      "电液伺服 / 电子万能试验机 PID 闭环跟踪与作动器饱和仿真：耦合中机试验机架刚度、试样非线性屈服刚度突变与伺服阀动态带宽，评估目标波形跟踪 RMS 误差、超调量、相位滞后与伺服阀流量饱和占比，并自动给出推荐 PID 整定参数（Live 模式下可直接推送至右侧曲线面板）。",
      {
          {"template_id", prop_str("试样模板 ID", {"tensile_dogbone", "ct_fracture", "senb_bending", "cruciform_biaxial", "compression_cylinder", "mt20_notched_plate", "tmf_high_temp"})},
          {"material_id", prop_str("材料预设 ID", {"steel_45", "steel_q235", "ss304", "al_6061_t6", "ti6al4v", "inconel_718"})},
          {"target_displacement_mm", prop_num("目标位移幅值 (mm)")},
          {"waveform", prop_str("控制波形", {"ramp", "sine_lcf", "triangle_lcf"})},
          {"frequency_hz", prop_num("循环频率 (Hz)，默认 1.0")},
          {"duration_s", prop_num("仿真时长 (s)，默认 3.0")},
          {"kp", prop_num("自定义比例增益 Kp（<=0 自动整定）")},
          {"ki", prop_num("自定义积分增益 Ki")},
          {"kd", prop_num("自定义微分增益 Kd")},
          {"valve_bandwidth_hz", prop_num("伺服阀闭环带宽 (Hz)，默认 35")},
          {"max_velocity_mm_s", prop_num("作动器最大速率上限 (mm/s)，默认 40")},
          {"frame_stiffness_kn_per_mm", prop_num("试验机机架刚度 (kN/mm，<=0 自动按推荐中机机型)")},
          {"output_csv_path", prop_str("可选：导出伺服跟踪曲线 CSV 路径")},
          {"sync_gui", prop_bool("Live 模式下是否同步在桌面端展示伺服跟踪曲线，默认 true")},
      }));
  tools.append(make_tool_def(
      "auto_calibrate_digital_twin",
      "端到端数字孪生实测自动标定闭环：一键基于物理试验机实测 CSV 执行 Voce/双线性弹塑性本构反演、量化标定前后误差降幅 (RMSE / R^2)、计算参数可辨识度与贝叶斯 A/B-Basis 虚拟许用值，导出标定材料卡 JSON 与对标 CSV（Live 模式下自动展示虚实叠图曲线）。",
      {
          {"experiment_csv_path", prop_str("物理试验机实测应力-应变或载荷-位移 CSV 路径")},
          {"template_id", prop_str("试样模板 ID", {"tensile_dogbone", "ct_fracture", "senb_bending", "cruciform_biaxial", "compression_cylinder", "mt20_notched_plate", "tmf_high_temp"})},
          {"initial_material_id", prop_str("初始名义材料预设 ID", {"steel_45", "steel_q235", "ss304", "al_6061_t6", "ti6al4v", "inconel_718"})},
          {"hardening_model", prop_str("硬化本构模型", {"voce", "bilinear"})},
          {"cross_section_area_mm2", prop_num("试样截面积 (mm^2，CSV 仅含载荷时必填)")},
          {"gauge_length_mm", prop_num("引伸计标距 (mm，CSV 仅含位移时必填)")},
          {"yield_cv", prop_num("批次屈服离散系数 CV，默认 0.04")},
          {"monte_carlo_samples", prop_int("虚拟许用值蒙特卡洛样本数，默认 1500")},
          {"output_dir", prop_str("标定结果与材料卡输出目录（可选）")},
          {"sync_gui", prop_bool("Live 模式下是否同步在桌面端展示虚实叠图曲线，默认 true")},
      },
      {"experiment_csv_path"}));
  tools.append(make_tool_def(
      "compute_biaxial_yield_locus",
      "ISO 16842 平面双轴各向异性屈服面分析：基于轧制板材 Lankford 系数 (r0, r45, r90) 计算 Hill48 各向异性屈服轨迹并与 von Mises 等效屈服面对比，输出 5 条标准十字试样试验路径（单轴 X/Y、平面应变、等双轴、纯剪）的作动器安全载荷与应力三轴度，支持同步渲染四象限屈服面曲线。",
      {
          {"material_id", prop_str("材料预设 ID", {"steel_45", "steel_q235", "ss304", "al_6061_t6", "ti6al4v", "inconel_718"})},
          {"arm_width_mm", prop_num("十字试样臂宽 (mm)，默认 30")},
          {"thickness_mm", prop_num("十字试样厚度 (mm)，默认 3")},
          {"r0", prop_num("0° 轧制方向 Lankford 系数 r0，默认 1.65")},
          {"r45", prop_num("45° Lankford 系数 r45，默认 1.25")},
          {"r90", prop_num("90° 横向 Lankford 系数 r90，默认 1.95")},
          {"machine_axis_capacity_kn", prop_num("双轴试验机单轴额定载荷 (kN)，默认 100 (SDS-100-BIAX)")},
          {"output_csv_path", prop_str("可选：导出屈服面曲线 CSV 路径")},
          {"sync_gui", prop_bool("Live 模式下是否同步在桌面端展示双轴屈服面曲线，默认 true")},
      }));
  tools.append(make_tool_def(
      "export_sinomach_lims_bundle",
      "一键导出中机试验 LIMS / 上位机一体化白标交付包：汇总标准试验规程 SOP (.md/.json)、控制器目标波形 (.csv)、伺服 PID 整定参数 (.json)、标定材料卡 (.json)、8 矢量图白标高管分析报告 (.html) 以及含全部文件 SHA-256 校验码的 lims_manifest.json。",
      {
          {"case_name", prop_str("交付算例名称")},
          {"customer_name", prop_str("客户单位名称，默认中机试验装备股份有限公司")},
          {"template_id", prop_str("试样模板 ID", {"tensile_dogbone", "ct_fracture", "senb_bending", "cruciform_biaxial", "compression_cylinder", "mt20_notched_plate", "tmf_high_temp"})},
          {"material_id", prop_str("材料预设 ID", {"steel_45", "steel_q235", "ss304", "al_6061_t6", "ti6al4v", "inconel_718"})},
          {"dim", prop_int("几何维度：2 或 3")},
          {"loading_mode", prop_str("加载模式", {"displacement_ramp", "cyclic_lcf", "pid_strain_control"})},
          {"target_displacement_mm", prop_num("目标加载位移 (mm)")},
          {"target_frequency_hz", prop_num("动态频率 (Hz)")},
          {"output_dir", prop_str("交付包输出目录（可选，默认写入工作区）")},
          {"include_live_viewport", prop_bool("Live 模式下是否自动抓取当前 3D 云图嵌入白标报告，默认 true")},
      }));
  tools.append(make_tool_def(
      "simulate_creep_rupture",
      "高温持久蠕变三阶段演化与 Larson-Miller 寿命外推（GB/T 2039 / ASTM E139）：结合 Arrhenius-Norton 稳态速率、Andrade 初始瞬态与 Kachanov-Rabotnov 第三阶段加速损伤，输出持久断裂寿命、Larson-Miller 参数 P_LM、1万/10万小时许用应力与中机 RDL-100-HT 选型。",
      {
          {"material_id", prop_str("材料预设 ID", {"inconel_718", "ti6al4v", "ss304", "steel_45", "steel_q235", "al_6061_t6"})},
          {"temperature_c", prop_num("高温炉试验温度 (°C)，默认 650")},
          {"applied_stress_mpa", prop_num("恒定持久应力 (MPa)，默认 520")},
          {"duration_hours", prop_num("仿真时长 (小时，<=0 自动推进至持久断裂)")},
          {"output_csv_path", prop_str("可选：导出蠕变曲线 CSV 路径")},
          {"sync_gui", prop_bool("Live 模式下是否同步渲染蠕变三阶段曲线，默认 true")},
      }));
  tools.append(make_tool_def(
      "simulate_hydrogen_embrittlement",
      "临氢环境慢应变速率拉伸（GB/T 34542 / ASTM G129 SSRT）氢脆敏感评估：基于 Sieverts 晶格溶氢与应变率扩散渗透模型，对比空气基准与高压氢气环境应力-应变曲线，量化伸长率损失指数 HEI、晶格氢浓度与风险等级，匹配中机 SSRT-50-H2 高压釜系统。",
      {
          {"material_id", prop_str("材料预设 ID", {"steel_45", "ss304", "inconel_718", "ti6al4v", "steel_q235", "al_6061_t6"})},
          {"hydrogen_pressure_mpa", prop_num("氢气压力 (MPa)，如 35 或 70，默认 35")},
          {"temperature_c", prop_num("环境温度 (°C)，默认 25")},
          {"strain_rate_per_s", prop_num("慢应变速率 (1/s)，默认 1e-5")},
          {"output_csv_path", prop_str("可选：导出空气 vs 临氢对比 CSV 路径")},
          {"sync_gui", prop_bool("Live 模式下是否同步渲染临氢对比曲线，默认 true")},
      }));
  tools.append(make_tool_def(
      "simulate_chaboche_ratcheting",
      "Chaboche 三背应力循环随动硬化与非对称应力循环棘轮效应仿真：精准复现 Bauschinger 软化、多周次塑性棘轮应变累积与安定机制判定（弹性安定 / 塑性安定 / 渐进棘轮），输出完整多周次滞回漂移曲线。",
      {
          {"material_id", prop_str("材料预设 ID", {"ss304", "steel_45", "inconel_718", "ti6al4v", "al_6061_t6"})},
          {"mean_stress_mpa", prop_num("平均应力 σ_m (MPa)，默认 95")},
          {"stress_amplitude_mpa", prop_num("应力幅 σ_a (MPa)，默认 235")},
          {"num_cycles", prop_int("循环周次 (2-30)，默认 8")},
          {"output_csv_path", prop_str("可选：导出多周棘轮 CSV 路径")},
          {"sync_gui", prop_bool("Live 模式下是否同步渲染棘轮漂移曲线，默认 true")},
      }));
  tools.append(make_tool_def(
      "update_bayesian_allowables_active_learning",
      "多批次实测驱动的贝叶斯虚拟许用值后验更新与主动学习补测推荐：融合先验分布与多批次实测屈服数据，量化不确定度压缩与 A/B-Basis 许用值提升幅度，并按期望信息增益（EIG）排序推荐最具性价比的下一根物理补测工况。",
      {
          {"material_id", prop_str("材料预设 ID", {"ti6al4v", "inconel_718", "steel_45", "ss304", "al_6061_t6"})},
          {"prior_yield_mean_mpa", prop_num("先验屈服均值 (MPa，<=0 使用材料库名义值)")},
          {"prior_yield_std_mpa", prop_num("先验标准差 (MPa)")},
          {"observed_batches", prop_arr("多批次实测样本 [{batch_id, yield_mpa, temp_c, strain_rate}]")},
          {"target_ci_half_width_mpa", prop_num("目标置信半宽 (MPa)，默认 15")},
      }));
  tools.append(make_tool_def(
      "run_hsrc_hybrid_iteration",
      "HSRC 离线迭代混合试验闭环 + 轻量化前馈逆补偿器（对标 MTS HSRC / MAC）：耦合数值子结构与含滞后/交叉耦合的虚拟物理作动器台架，执行多轮离线迭代收敛并量化界面位移与支反力 RMS 误差降幅。",
      {
          {"case_name", prop_str("混合试验算例名称")},
          {"template_id", prop_str("子结构试样模板 ID", {"tensile_dogbone", "cruciform_biaxial", "mt20_notched_plate", "compression_cylinder"})},
          {"material_id", prop_str("材料预设 ID", {"steel_45", "ss304", "al_6061_t6", "ti6al4v"})},
          {"max_iterations", prop_int("最大迭代轮次 (2-20)，默认 8")},
          {"rms_tolerance_pct", prop_num("界面收敛 RMS 容限 (%)，默认 1.5")},
          {"actuator_lag_ms", prop_num("物理作动器等效时滞 (ms)，默认 18")},
          {"enable_mac_compensator", prop_bool("是否启用 MAC 前馈逆补偿器，默认 true")},
          {"output_csv_path", prop_str("可选：导出混合试验界面时程 CSV 路径")},
          {"sync_gui", prop_bool("Live 模式下是否同步渲染 HSRC 收敛曲线，默认 true")},
      }));

  target.remove("action");
  target.insert("project_path", prop_str("新文件的绝对路径，须以 .gmp.yaml 结尾，不覆盖已有工程"));
  tools.append(make_tool_def("cae_project_save_as",
      "将当前桌面工程（可为空白、未命名）另存为新文件，并切换保存路径。需桌面写权限及会话版本。不会生成网格或提交作业。",
      target, target.keys()));
  target.insert("sync_gui", prop_bool("默认 false，仅创建文件。true 需同时提供会话、工程、请求号及版本，在桌面打开新工程。"));
  tools.append(make_tool_def("cae_project_create",
      "新建无模板、无网格、无对象的原生空白工程。仅传 project_path 即可无桌面运行。已有文件不会被覆盖。",
      target, {"project_path"}));

  target.remove("sync_gui");
  target.remove("project_path");
  const QJsonObject point{{"type", "array"}, {"items", prop_num("毫米")},
                          {"minItems", 2}, {"maxItems", 2}};
  const QJsonObject entity{
      {"type", "object"}, {"additionalProperties", false}, {"required", QJsonArray{"type"}},
      {"properties", QJsonObject{
          {"type", prop_str("图元类型", {"line", "axis", "construction_line", "polyline", "rectangle", "circle", "arc", "spline"})},
          {"points", QJsonObject{{"type", "array"}, {"items", point}, {"minItems", 2}, {"maxItems", 512},
                                 {"description", "line 两端点，axis 旋转轴两点（从首点指向次点，每张草图最多一条，不计入轮廓），rectangle 两对角点，polyline 顶点，spline 为 3n+1 个三次贝塞尔控制点"}}},
          {"origin", point},
          {"angle_deg", prop_num("仅 construction_line，和 origin 一起指定过点与方向，正 X 为零度，逆时针为正。或仅用 points 两点定义")},
          {"closed", prop_bool("仅 polyline，是否连接末点到首点")},
          {"center", point}, {"radius", prop_num("圆或圆弧半径，毫米")},
          {"start_deg", prop_num("圆弧起始角，正 X 为零度")},
          {"end_deg", prop_num("圆弧终止角，逆时针")}}}};
  auto draw = target;
  draw.insert("name", prop_str("新草图名，与 sketch_id 二选一"));
  draw.insert("sketch_id", prop_str("向未被引用的独立草图追加图元，传已有草图 ID"));
  draw.insert("entities", QJsonObject{{"type", "array"}, {"items", entity}, {"minItems", 1}, {"maxItems", 512}});
  draw.insert("dry_run", prop_bool("只检查图元和闭环，不更改工程"));
  tools.append(make_tool_def("cae_sketch_draw",
      "在当前桌面工程的 XY 平面绘制可编辑草图并预览，坐标单位 mm。提供 name 新建或 sketch_id 追加。"
      "需开启 MCP 编辑权限。返回 sketch_id、entity_count 和 closed_loops。construction_line 可画多条，返回 construction_line_ids。仅一条时返回 axis_entity_id。不会另建工程、保存或提交作业。",
      draw, target.keys() + QStringList{"entities"}));
  target.insert("sketch_id", prop_str("闭合原生草图的对象 ID"));
  target.insert("name", prop_str("新三维可变形实体部件名称"));
  target.insert("depth", prop_num("沿 Z 的非零拉伸深度，毫米，负值反向"));
  tools.append(make_tool_def("cae_part_extrude",
      "在当前桌面工程沿 Z 拉伸 XY 草图，创建关联的原生 Extrude 特征和实体部件并预览。"
      "复用桌面内置几何和网格库，无需外部 gmsh 命令。需开启 MCP 编辑权限。不会保存工程或提交作业。",
      target, target.keys()));

  target.remove("depth");
  const auto profileFields = target;
  target.remove("name");
  target.insert("sketch_id", prop_str("XY 草图 ID。已有特征引用时需显式允许重建"));
  const auto requiredEdit = target.keys() + QStringList{"operations"};
  target.insert("dry_run", prop_bool("仅预演求解，不写回草图"));
  target.insert("regenerate", prop_bool("已关联草图须显式传 true，按历史重建全部引用部件。配合 dry_run 预验影响范围、体积和后继特征，失败不提交。"));
  target.insert("keep_changes_for", QJsonObject{
      {"type", "array"}, {"items", QJsonObject{{"type", "string"}, {"minLength", 1}}},
      {"minItems", 1}, {"uniqueItems", true},
      {"description", "仅用于 regenerate=true。先核对失败回执中各部件的 failures 和完整的 required_suppression_ids，"
                      "若要保留更改，传入完全相同的特征编号集合。先预演。修正时省略该字段自动恢复。"}});
  const QJsonObject editStep{
      {"type", "object"}, {"additionalProperties", false}, {"required", QJsonArray{"op"}},
      {"properties", QJsonObject{
          {"op", prop_str("操作", {"replace", "constrain", "dimension", "remove_constraint"})},
          {"entity_id", prop_int("replace 使用原图元编号，保留编号和分组")},
          {"geometry", entity},
          {"constraint_id", prop_int("修改尺寸或移除约束时传入")},
          {"type", prop_str("constrain 的约束类型", {"horizontal", "vertical", "parallel", "perpendicular",
              "equal_length", "equal_radius", "coincident", "fixed", "distance", "angle", "radius",
              "tangent_line_circle", "tangent_internal", "tangent_external"})},
          {"entity1", prop_int("第一图元编号")},
          {"entity2", prop_int("第二图元编号，线圆相切时圆在第二位")},
          {"role1", prop_str("固定点、重合或两点距离", {"start", "end", "center"})},
          {"role2", prop_str("重合或两点距离的第二点", {"start", "end", "center"})},
          {"value", prop_num("驱动尺寸的目标值，毫米或度。参考尺寸不传")},
          {"driving", prop_bool("true 驱动尺寸，false 参考尺寸，仅测量")}}}};
  target.insert("operations", QJsonObject{{"type", "array"}, {"items", editStep}, {"minItems", 1}, {"maxItems", 64}});
  tools.append(make_tool_def("cae_sketch_edit",
      "按 object_id 用 cae_model_read 读 sketch 中的编号。对同一草图按顺序替换无约束的同类单个图元、添加或移除约束、修改驱动尺寸、切换参考尺寸。"
      "replace 仅接受 line、axis、construction_line、circle、arc 或 spline。最后统一求解，重建失败默认整批回滚。需桌面写权限，返回求解后的 sketch。已关联时须传 regenerate=true，检查 regeneration 中的部件、特征、体域名称 cell_groups 和分体积 cell_volumes。附加壳还返回 shell_regions 和区域变化映射 shell_region_map。合并须同组且指派历史、材料方向一致，冲突不写入。",
      target, requiredEdit));

  QJsonObject faces{{"session_id", target["session_id"]}, {"project_uuid", target["project_uuid"]},
                    {"part_id", prop_str("当前模型中有原生几何的部件 ID")}};
  const auto faceKeys = faces.keys();
  faces.insert("offset", prop_int("跳过的面数，默认 0"));
  faces.insert("limit", prop_int("每页 1 至 100 个面，默认 50"));
  const QJsonObject probePoint{{"type", "array"}, {"items", prop_num("部件坐标，毫米")},
                               {"minItems", 3}, {"maxItems", 3}};
  faces.insert("material_probe", QJsonObject{
      {"type", "object"}, {"additionalProperties", false},
      {"required", QJsonArray{"cell_group", "points"}},
      {"properties", QJsonObject{
          {"cell_group", prop_str("已指定材料方向的体域名")},
          {"points", QJsonObject{{"type", "array"}, {"items", probePoint},
                                 {"minItems", 1}, {"maxItems", 32}}}}}});
  tools.append(make_tool_def("cae_part_faces",
      "只读列出实体或有面域的纯壳部件的面，返回面编号、类型、面积、平面外法向、草图原点和局部坐标轴、直边及体域名。cell_volumes 按体域名给出体积（立方毫米）。"
      "实体有材料方向时，cell_orientations 按体组给出 datum_id（空为全局）、rotation_axis、angle（度）及 coordinate_system。全局和直角系直接返回旋转后的 direction_1、direction_2、direction_3。引用失效时读取 material_error。另核对 effective_section_id。"
      "柱面和球面用 material_samples 给出最多五个内部参考点的局部三轴。可选 material_probe 指定一个 cell_group 和 1 至 32 个 points（三维部件坐标，毫米），在该组的 probe_samples 中按序返回结果。极轴、球心或非内部点给出逐点 material_error。均为几何方向，不是求解器结果。"
      "独立壳面返回 shell_normal_reversed，平面另有生效的 shell_normal。normal 始终为几何法向，材料方向随单元法向反转。"
      "纯壳和混合部件还返回 shell_area、shell_groups，独立壳面带有 shell_group 和独立的 shell_region，有未抑制指派时返回最后一条的 effective_section_id，需复核截面对象仍存在。绑定部件基准时返回 material_datum_id、material_coordinate_system。柱面或球面基准在各 material_samples 点给出旋转前 reference_axis，不返回统一向量。material_pole_contacts 按壳片列出极轴奇点（type=point，point）和重合段（type=segment，point 至 end），各含 material_error，正常点仍可查询。固定方向的 material_axis 是部件坐标下附加旋转前的单位参考向量，material_angle 单位为度，绑定草图时另有 material_frame_feature_id。按坐标系轴定义时 material_normal_axis 为 1、2 或 3，平面另给出旋转投影后的 material_direction_1 和 material_direction_2。曲面有材料方向时 material_samples 最多返回五个面内采样点，每项含部件坐标 point、法向 normal 和局部 direction_1、direction_2，不代表积分点结果。方向无法计算的面返回 material_error，请复核后再使用。纯壳仅供查询，不能作为实体加工目标。切分后的多片可共用同一组，shell_face_count 是独立面数。所有编号仅适用于此部件当前版本。使用 next_offset 翻页，完整读取后选择草图面。",
      faces, faceKeys));

  QJsonObject machine;
  for (const auto &key : faceKeys)
    machine.insert(key, faces[key]);
  for (const auto &key : {"expected_revision", "request_id"})
    machine.insert(key, target[key]);
  machine.insert("face_id", prop_int("由 cae_part_faces 返回的平面编号"));
  machine.insert("operation", prop_str("切削、加料、求交或附加旋转壳", {"cut", "add", "intersect", "shell"}));
  machine.insert("end_condition", prop_str("终止条件或绕局部构造线旋转", {"blind", "through_all", "up_to_face", "next_face", "revolve"}));
  const auto machineKeys = machine.keys();
  machine.insert("entities", draw["entities"]);
  machine.insert("profile_id", prop_str("复制现有原生 XY 草图作局部轮廓，与 entities 二选一"));
  machine.insert("depth", prop_num("blind 必填，正值毫米"));
  machine.insert("target_face_id", prop_int("up_to_face 必填，当前部件的另一面"));
  machine.insert("flip", prop_bool("反向。默认切削及求交向内，实体加料向外"));
  machine.insert("origin", QJsonObject{{"type", "array"}, {"items", prop_num("毫米")},
                 {"minItems", 3}, {"maxItems", 3}, {"description", "草图原点的部件三维坐标，须位于所选平面"}});
  machine.insert("edge_id", prop_int("草图面上的定向直边编号，省略时使用该面返回的默认坐标轴"));
  machine.insert("orientation", prop_str("定向边位置，默认右侧", {"right", "left", "top", "bottom"}));
  machine.insert("target_groups", QJsonObject{{"type", "array"}, {"items", prop_str("目标体域名")},
                 {"minItems", 1}, {"uniqueItems", true}, {"description", "多体部件必填"}});
  machine.insert("dry_run", prop_bool("预演实体运算和网格，不改工程。应先预演再正式提交"));
  machine.insert("angle_deg", prop_num("revolve 必填。有符号角度，按构造线右手定则。不可同时传 flip 或 depth"));
  machine.insert("axis_entity_id", prop_int("revolve 使用局部轮廓的构造线编号，多条时必填"));
  machine.insert("pitch", prop_num("revolve 可选，每圈沿轴平移的正距离，毫米"));
  machine.insert("flip_pitch", prop_bool("仅带 pitch 时可用，独立反转轴向平移"));
  machine.insert("normal_to_path", prop_bool("仅带 pitch 时可用，沿路径法向扫掠"));
  machine.insert("allow_shell_split", prop_bool("切削时允许一个壳面分为多片，沿用同一物理组。默认拒绝分割。"));
  machine.insert("keep_internal", prop_bool("旋转加料或旋转壳保留内部边界"));
  tools.append(make_tool_def("cae_part_machine",
      "在部件平面上使用局部 XY 轮廓创建原生切削、加料、求交或旋转壳及可编辑草图。revolve 需要构造线，shell 仅用于 revolve，可用开放截面。混合单体可切削或合并加料，核对 shell_area 与 shell_groups。独立壳面返回 shell_regions，shell_region_map 仅列出本次变动的原区域及其后继区域列表。"
      "先用 cae_part_faces 选面，按同版 model_revision 提交。需桌面写权限。"
      "返回坐标系、直接父特征编号 parent_feature_ids、总体积、体域数及 cell_volumes 分体积（立方毫米）。正式提交同时返回 sketch_id 和 feature_id。",
      machine, machineKeys));

  auto turn = profileFields;
  turn.insert("sketch_id", prop_str("XY 草图 ID。实体须闭合，壳可使用开放截面"));
  turn.insert("name", prop_str("新三维可变形部件名称"));
  turn.insert("angle_deg", prop_num("绕草图 axis 构造线（默认正 Y 轴）的有符号转角，绝对值至少 0.000001 度，普通旋转最多 360 度，带 pitch 最多 36000 度"));
  const auto requiredTurn = turn.keys();
  turn.insert("shape", prop_str("旋转实体 Solid（默认）或无厚度旋转壳 Shell", {"Solid", "Shell"}));
  turn.insert("pitch", prop_num("可选，每转沿轴平移量（0.000001 至 1e9 毫米）。省略时无平移。"));
  turn.insert("flip_pitch", prop_bool("仅带 pitch 时使用。反转平移方向，独立于转角符号。"));
  turn.insert("normal_to_path", prop_bool("仅带 pitch 时使用。截面垂直于螺旋路径，默认平行于轴。"));
  turn.insert("axis_entity_id", prop_int("草图中 axis 或 construction_line 的 entity_id。多条时必选，只有一条时自动采用。"));
  tools.append(make_tool_def("cae_part_revolve",
      "用当前工程的 XY 草图创建旋转实体或旋转壳。截面不可跨越 axis 构造线，按右手定则旋转，负角反向。"
      "保留原生草图关联，返回 part_id 和 feature_id，带螺距时另返回有符号总平移 axial_travel（毫米）。需桌面写权限。",
      turn, requiredTurn));
  auto sweep = profileFields;
  sweep.insert("path_id", prop_str("单条连续开放 XY 路径草图的对象 ID，与截面草图不同"));
  tools.append(make_tool_def("cae_part_sweep",
      "沿 path_id 指定的路径扫掠 sketch_id 闭合截面。截面垂直于起点切线，局部 X 指向全局正 Z。"
      "引用两张原生草图，返回 part_id 和 feature_id。需桌面写权限。",
      sweep, sweep.keys()));

  QJsonObject res;
  res.insert("tools", tools);
  return res;
}

QJsonObject McpServer::handle_tools_call(const QJsonObject& params) {
  const QString name = params.value("name").toString();
  const QJsonObject args = params.value("arguments").toObject();
  bool is_error = false;
  const QJsonObject payload = call_tool(name, args, &is_error);

  QJsonArray content;
  if (name == QLatin1String("capture_viewport_snapshot") && !is_error &&
      payload.contains("image_base64")) {
    QJsonObject meta = payload;
    const QString b64 = meta.take("image_base64").toString();
    content.append(QJsonObject{
        {"type", "text"},
        {"text", QString::fromUtf8(QJsonDocument(meta).toJson(QJsonDocument::Indented))},
    });
    content.append(QJsonObject{
        {"type", "image"},
        {"data", b64},
        {"mimeType", "image/png"},
    });
  } else {
    content.append(QJsonObject{
        {"type", "text"},
        {"text", QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Indented))},
    });
  }

  QJsonObject out;
  out.insert("content", content);
  out.insert("isError", is_error);
  return out;
}

QJsonObject McpServer::handle_resources_list() {
  QJsonArray resources;
  resources.append(QJsonObject{
      {"uri", "hcgmsh://catalog/specimens"},
      {"name", "Standard Specimen Templates Catalog"},
      {"description", "全部 7 类国标/ASTM/ISO/MT2.0 参数化标准试样模板定义"},
      {"mimeType", "application/json"},
  });
  resources.append(QJsonObject{
      {"uri", "hcgmsh://catalog/materials"},
      {"name", "Engineering Material Presets Catalog"},
      {"description", "内置 6 种工程金属/高温合金材料卡"},
      {"mimeType", "application/json"},
  });
  resources.append(QJsonObject{
      {"uri", "hcgmsh://session/latest-input"},
      {"name", "Latest Generated MOOSE Input (.i)"},
      {"description", "当前会话最近一次生成的 MOOSE 试样仿真输入文本"},
      {"mimeType", "text/plain"},
  });
  resources.append(QJsonObject{
      {"uri", "hcgmsh://session/latest-report"},
      {"name", "Latest Generation Report"},
      {"description", "当前会话最近一次生成的试样仿真溯源报告"},
      {"mimeType", "text/plain"},
  });
  return QJsonObject{{"resources", resources}};
}

QJsonObject McpServer::handle_resources_read(const QJsonObject& params) {
  const QString uri = params.value("uri").toString();
  QJsonArray contents;
  if (uri == QLatin1String("hcgmsh://catalog/specimens")) {
    contents.append(QJsonObject{
        {"uri", uri},
        {"mimeType", "application/json"},
        {"text", QString::fromUtf8(
                     QJsonDocument(tool_list_specimen_templates())
                         .toJson(QJsonDocument::Indented))},
    });
  } else if (uri == QLatin1String("hcgmsh://catalog/materials")) {
    contents.append(QJsonObject{
        {"uri", uri},
        {"mimeType", "application/json"},
        {"text", QString::fromUtf8(
                     QJsonDocument(tool_list_material_presets())
                         .toJson(QJsonDocument::Indented))},
    });
  } else if (uri == QLatin1String("hcgmsh://session/latest-input")) {
    contents.append(QJsonObject{
        {"uri", uri},
        {"mimeType", "text/plain"},
        {"text", latest_input_text_.isEmpty()
                     ? QStringLiteral("# No specimen simulation generated yet in this session.")
                     : latest_input_text_},
    });
  } else if (uri == QLatin1String("hcgmsh://session/latest-report")) {
    contents.append(QJsonObject{
        {"uri", uri},
        {"mimeType", "text/plain"},
        {"text", latest_report_.isEmpty()
                     ? QStringLiteral("No specimen report generated yet in this session.")
                     : latest_report_},
    });
  }
  return QJsonObject{{"contents", contents}};
}

QJsonObject McpServer::handle_prompts_list() {
  QJsonArray prompts;
  prompts.append(QJsonObject{
      {"name", "demo_tensile_gbt228"},
      {"description", "中机试验演示：45#钢 GB/T 228.1 狗骨拉伸大变形颈缩 + 100kN 试验机量程预检"},
  });
  prompts.append(QJsonObject{
      {"name", "demo_ct_fracture"},
      {"description", "中机试验演示：6061-T6 CT 紧凑拉伸断裂韧性试样（J 积分与 K_I 提取）"},
  });
  prompts.append(QJsonObject{
      {"name", "demo_compression_barreling"},
      {"description", "中机试验演示：GB/T 7314 圆柱压缩压盘 Mortar 库仑摩擦鼓胀仿真"},
  });
  prompts.append(QJsonObject{
      {"name", "demo_mt20_heterogeneous"},
      {"description", "中机试验演示：MT2.0 非对称双缺口+中心孔异形试样与虚拟 DIC 采样"},
  });
  prompts.append(QJsonObject{
      {"name", "demo_tmf_high_temp"},
      {"description", "中机试验演示：GH4169 高温合金 600°C 热机械疲劳（TMF）虚拟试验"},
  });
  return QJsonObject{{"prompts", prompts}};
}

QJsonObject McpServer::handle_prompts_get(const QJsonObject& params) {
  const QString name = params.value("name").toString();
  QString text;
  if (name == QLatin1String("demo_ct_fracture")) {
    text = QString::fromUtf8(
        "请为中机试验客户演示 CT 紧凑拉伸断裂仿真：使用 6061-T6 铝合金（W=50mm, B=25mm, a=25mm），"
        "先调用 estimate_virtual_specimen 预估 ASTM E399 载荷 FQ 并匹配试验机量程，再调用 "
        "create_specimen_simulation 生成裂尖加密网格与 MOOSE DomainIntegral（J/K_I）输入并同步到 3D 界面。");
  } else if (name == QLatin1String("demo_compression_barreling")) {
    text = QString::fromUtf8(
        "请为中机试验客户演示圆柱压缩鼓胀仿真：选用 45# 钢（直径 20mm、高度 30mm，含上下压盘，库仑摩擦系数 0.15），"
        "先做量程预检，再通过 create_specimen_simulation 建立带 Mortar 摩擦接触的三维压缩仿真模型。");
  } else if (name == QLatin1String("demo_mt20_heterogeneous")) {
    text = QString::fromUtf8(
        "请演示 Material Testing 2.0 异形试样仿真：使用 304 不锈钢建立非对称双缺口+中心孔试样（mt20_notched_plate），"
        "展示单次加载激发复杂多轴非均匀应变场及虚拟 DIC 剖面采样，突出相对传统单轴虚拟试样的技术代差。");
  } else if (name == QLatin1String("demo_tmf_high_temp")) {
    text = QString::fromUtf8(
        "请演示高温热机械疲劳（TMF）虚拟试验：选用 GH4169（inconel_718）高温合金，"
        "炉温 600°C、夹持端水冷 50°C、反相循环（out_of_phase），调用 estimate_virtual_specimen 和 "
        "create_specimen_simulation 建立完整热-结构耦合仿真。");
  } else {
    text = QString::fromUtf8(
        "请为中机试验客户演示 GB/T 228.1 标准狗骨拉伸虚拟试验：使用 45# 钢（标距 50mm、宽 12.5mm、厚 4mm），"
        "先调用 estimate_virtual_specimen 评估 100kN 万能试验机量程安全裕度，再调用 create_specimen_simulation "
        "生成三维大变形弹塑性颈缩模型（含虚拟 Load Cell、虚拟引伸计与虚拟 DIC 采样）并在 3D 视口展示。");
  }
  QJsonArray msgs;
  msgs.append(QJsonObject{
      {"role", "user"},
      {"content", QJsonObject{{"type", "text"}, {"text", text}}},
  });
  return QJsonObject{{"description", name}, {"messages", msgs}};
}

QJsonObject McpServer::call_tool(const QString& name, const QJsonObject& args,
                                 bool* is_error) {
  if (is_error) *is_error = false;
  if (name == "cae_project_create" && !args.value("sync_gui").toBool()) {
    QJsonObject result;
    if ((args.contains("sync_gui") && !args.value("sync_gui").isBool()) ||
        args.size() != 1 + int(args.contains("sync_gui")) || !args.contains("project_path")) {
      result = {{"ok", false}, {"code", "INVALID_ARGUMENT"},
                {"error", "无桌面创建只接收 project_path 和可选的 sync_gui=false"}};
    } else {
      result = mcp_project::publish(args["project_path"].toString(), mcp_project::blank());
      if (result["ok"].toBool()) {
        latest_project_path_ = result["project_path"].toString();
        result["gui_synced"] = false;
      }
    }
    if (is_error) *is_error = !result.value("ok").toBool();
    return result;
  }
  const bool projectFile = name == "cae_project_create" || name == "cae_project_save_as";
  const bool baseSolid = name == "cae_part_extrude" || name == "cae_part_revolve" ||
                         name == "cae_part_sweep";
  if (projectFile || name == "cae_part_faces" || name == "cae_part_machine" ||
      name == "cae_sketch_draw" || name == "cae_sketch_edit" || baseSolid || name == "cae_session_get" || name == "cae_model_read" || name == "cae_model_apply" ||
      name == "cae_thermal_prism" || name == "cae_mesh_generate" || name == "cae_input") {
    QJsonObject result;
    QString error;
    const bool rebuild = name == "cae_sketch_edit" && args["regenerate"].toBool();
    if (!call_gui_bridge(name, args, &result, &error,
                         (projectFile || name == "cae_mesh_generate" ||
                          baseSolid || name == "cae_part_machine" || rebuild) ? 120000 : 10000)) {
      result = {{"ok", false}, {"code", "GUI_REQUIRED"}, {"error", error}};
    }
    if (projectFile && result["ok"].toBool())
      latest_project_path_ = result["project_path"].toString();
    if (is_error) *is_error = !result.value("ok").toBool();
    return result;
  }
  if (name == QLatin1String("list_specimen_templates")) {
    return tool_list_specimen_templates();
  }
  if (name == QLatin1String("list_material_presets")) {
    return tool_list_material_presets();
  }
  if (name == QLatin1String("check_simulation_backend")) {
    return tool_check_simulation_backend(args);
  }
  if (name == QLatin1String("estimate_virtual_specimen")) {
    return tool_estimate_virtual_specimen(args);
  }
  if (name == QLatin1String("create_specimen_simulation")) {
    return tool_create_specimen_simulation(args, is_error);
  }
  if (name == QLatin1String("build_specimen_mesh")) {
    return tool_build_specimen_mesh(args, is_error);
  }
  if (name == QLatin1String("get_moose_input_preview")) {
    return tool_get_moose_input_preview(args, is_error);
  }
  if (name == QLatin1String("validate_simulation_workflow")) {
    return tool_validate_simulation_workflow(args, is_error);
  }
  if (name == QLatin1String("export_job_snapshot")) {
    return tool_export_job_snapshot(args, is_error);
  }
  if (name == QLatin1String("submit_remote_job")) {
    return tool_submit_remote_job(args, is_error);
  }
  if (name == QLatin1String("run_local_moose_job")) {
    return tool_run_local_moose_job(args, is_error);
  }
  if (name == QLatin1String("get_job_status")) {
    return tool_get_job_status(args, is_error);
  }
  if (name == QLatin1String("fetch_job_results")) {
    return tool_fetch_job_results(args, is_error);
  }
  if (name == QLatin1String("extract_test_metrics")) {
    return tool_extract_test_metrics(args, is_error);
  }
  if (name == QLatin1String("compare_with_experiment_csv")) {
    return tool_compare_with_experiment_csv(args, is_error);
  }
  if (name == QLatin1String("capture_viewport_snapshot")) {
    return tool_capture_viewport_snapshot(args, is_error);
  }
  if (name == QLatin1String("analyze_specimen_identifiability")) {
    return tool_analyze_specimen_identifiability(args, is_error);
  }
  if (name == QLatin1String("calibrate_material_from_csv")) {
    return tool_calibrate_material_from_csv(args, is_error);
  }
  if (name == QLatin1String("create_fracture_propagation_simulation")) {
    return tool_create_fracture_propagation_simulation(args, is_error);
  }
  if (name == QLatin1String("compute_virtual_allowables")) {
    return tool_compute_virtual_allowables(args, is_error);
  }
  if (name == QLatin1String("interact_live_moose_control")) {
    return tool_interact_live_moose_control(args, is_error);
  }
  if (name == QLatin1String("export_fmu_hsrc_package")) {
    return tool_export_fmu_hsrc_package(args, is_error);
  }
  if (name == QLatin1String("generate_test_report")) {
    return tool_generate_test_report(args, is_error);
  }
  if (name == QLatin1String("control_gui_viewport")) {
    return tool_control_gui_viewport(args, is_error);
  }
  if (name == QLatin1String("record_gui_video")) {
    return tool_record_gui_video(args, is_error);
  }
  if (name == QLatin1String("correct_machine_compliance")) {
    return tool_correct_machine_compliance(args, is_error);
  }
  if (name == QLatin1String("run_specimen_doe_sweep")) {
    return tool_run_specimen_doe_sweep(args, is_error);
  }
  if (name == QLatin1String("analyze_cyclic_fatigue_hysteresis")) {
    return tool_analyze_cyclic_fatigue_hysteresis(args, is_error);
  }
  if (name == QLatin1String("recommend_testing_machine")) {
    return tool_recommend_testing_machine(args, is_error);
  }
  if (name == QLatin1String("generate_test_procedure")) {
    return tool_generate_test_procedure(args, is_error);
  }
  if (name == QLatin1String("simulate_servo_pid_tracking")) {
    return tool_simulate_servo_pid_tracking(args, is_error);
  }
  if (name == QLatin1String("auto_calibrate_digital_twin")) {
    return tool_auto_calibrate_digital_twin(args, is_error);
  }
  if (name == QLatin1String("compute_biaxial_yield_locus")) {
    return tool_compute_biaxial_yield_locus(args, is_error);
  }
  if (name == QLatin1String("export_sinomach_lims_bundle")) {
    return tool_export_sinomach_lims_bundle(args, is_error);
  }
  if (name == QLatin1String("simulate_creep_rupture")) {
    return tool_simulate_creep_rupture(args, is_error);
  }
  if (name == QLatin1String("simulate_hydrogen_embrittlement")) {
    return tool_simulate_hydrogen_embrittlement(args, is_error);
  }
  if (name == QLatin1String("simulate_chaboche_ratcheting")) {
    return tool_simulate_chaboche_ratcheting(args, is_error);
  }
  if (name == QLatin1String("update_bayesian_allowables_active_learning")) {
    return tool_update_bayesian_allowables_active_learning(args, is_error);
  }
  if (name == QLatin1String("run_hsrc_hybrid_iteration")) {
    return tool_run_hsrc_hybrid_iteration(args, is_error);
  }
  if (is_error) *is_error = true;
  return QJsonObject{{"ok", false},
                     {"error", QStringLiteral("Unknown tool: %1").arg(name)}};
}

QJsonObject McpServer::tool_list_specimen_templates() {
  QJsonArray arr;
  for (const auto& t : SpecimenMeshBuilder::templates()) {
    arr.append(SpecimenMeshBuilder::template_to_json(t));
  }
  return QJsonObject{{"ok", true}, {"count", arr.size()}, {"templates", arr}};
}

QJsonObject McpServer::tool_list_material_presets() {
  QJsonArray arr;
  for (const auto& m : VirtualSpecimenService::material_presets()) {
    arr.append(VirtualSpecimenService::material_to_json(m));
  }
  return QJsonObject{{"ok", true}, {"count", arr.size()}, {"materials", arr}};
}

QJsonObject McpServer::tool_check_simulation_backend(const QJsonObject& args) {
  QJsonObject out;
  out.insert("ok", true);
  const QString gmsh = SpecimenMeshBuilder::find_gmsh_executable();
  out.insert("gmsh_available", !gmsh.isEmpty());
  out.insert("gmsh_executable", gmsh);
  out.insert("default_workspace", config_.default_workspace);

  ApplicationProfileRegistry reg;
  reg.reload();
  QJsonArray profs;
  for (const auto& p : reg.profiles()) {
    profs.append(QJsonObject{
        {"id", p.id},
        {"display_name", p.display_name},
        {"solver_program", p.solver_program},
        {"solver_id", p.solver_id},
        {"status", p.status},
    });
  }
  out.insert("application_profiles", profs);

  QJsonObject gui_health;
  const bool gui_ok = probe_gui_bridge(&gui_health);
  out.insert("gui_bridge_url", config_.gui_bridge_url);
  out.insert("gui_bridge_online", gui_ok);
  if (gui_ok) out.insert("gui_bridge_health", gui_health);

  const QString lims_url =
      args.value("lims_base_url").toString(config_.lims_base_url);
  out.insert("lims_base_url", lims_url);
  bool lims_ok = false;
  QString lims_err;
  {
    QNetworkAccessManager nam;
    nam.setTransferTimeout(2500);
    QUrl url(lims_url);
    url.setPath(QStringLiteral("/api/sim/jobs"));
    url.setQuery(QStringLiteral("limit=1"));
    QNetworkReply* reply = nam.get(QNetworkRequest(url));
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    loop.exec();
    if (reply->isFinished() && reply->error() == QNetworkReply::NoError) {
      lims_ok = true;
    } else {
      lims_err = reply->errorString();
    }
    reply->deleteLater();
  }
  out.insert("lims_reachable", lims_ok);
  if (!lims_ok) out.insert("lims_error", lims_err);
  return out;
}

QJsonObject McpServer::tool_estimate_virtual_specimen(const QJsonObject& args) {
  const VirtualTestConfig cfg =
      parse_test_config(args, config_.default_workspace);
  const QJsonObject json = VirtualSpecimenService::estimate(cfg).to_json();
  if (json.value("ok").toBool()) latest_estimate_json_ = json;
  return json;
}

QJsonObject McpServer::tool_create_specimen_simulation(const QJsonObject& args,
                                                       bool* is_error) {
  const VirtualTestConfig cfg =
      parse_test_config(args, config_.default_workspace);
  const VirtualSpecimenBuildOutcome outcome =
      VirtualSpecimenService::create_simulation(cfg);
  if (!outcome.ok) {
    if (is_error) *is_error = true;
    return outcome.to_json();
  }

  latest_project_path_ = outcome.project_path;
  latest_mesh_path_ = outcome.mesh_path;
  latest_input_path_ = outcome.input_path;
  latest_input_text_ = outcome.input_text;
  latest_report_ = outcome.generation_report;
  latest_snapshot_dir_ = outcome.snapshot_dir;

  QJsonObject json = outcome.to_json();
  const bool sync_gui = args.value("sync_gui").toBool(true);
  bool gui_synced = false;
  QString gui_note;
  if (sync_gui && !config_.gui_bridge_url.isEmpty()) {
    QJsonObject bridge_res;
    QString bridge_err;
    if (call_gui_bridge(
            QStringLiteral("load_project"),
            QJsonObject{
                {"project_path", outcome.project_path},
                {"mesh_path", outcome.mesh_path},
                {"banner",
                 QString::fromUtf8("MCP 远程控制：已建立 %1 试样仿真（%2 节点 / %3 单元）")
                     .arg(cfg.template_id)
                     .arg(outcome.mesh_outcome.manifest.node_count)
                     .arg(outcome.mesh_outcome.manifest.element_count)},
            },
            &bridge_res, &bridge_err)) {
      gui_synced = bridge_res.value("ok").toBool(true);
      gui_note = QStringLiteral("Live gmp_ise GUI updated.");
    } else {
      gui_note = QStringLiteral("Headless mode (GUI bridge unreachable: %1)")
                     .arg(bridge_err);
    }
  } else {
    gui_note = QStringLiteral("Headless mode.");
  }
  json.insert("gui_synced", gui_synced);
  json.insert("gui_sync_note", gui_note);
  latest_build_json_ = json;
  latest_estimate_json_ = outcome.estimate.to_json();
  return json;
}

QJsonObject McpServer::tool_build_specimen_mesh(const QJsonObject& args,
                                                bool* is_error) {
  SpecimenMeshSpec spec;
  spec.template_id = args.value("template_id").toString("tensile_dogbone");
  spec.dim = args.value("dim").toInt(0);
  if (args.value("geometry").isObject()) {
    spec.geometry = args.value("geometry").toObject().toVariantMap();
  }
  spec.mesh_size = args.value("mesh_size").toDouble(0.0);
  spec.refined_mesh_size = args.value("refined_mesh_size").toDouble(0.0);
  spec.elem_order = args.value("elem_order").toInt(1);
  spec.output_msh_path = args.value("output_msh_path").toString().trimmed();
  if (spec.output_msh_path.isEmpty()) {
    QDir().mkpath(config_.default_workspace);
    spec.output_msh_path = QDir(config_.default_workspace)
                               .filePath(spec.template_id + QStringLiteral(".msh"));
  }
  spec.geo_output_path =
      QFileInfo(spec.output_msh_path).absolutePath() + "/" +
      QFileInfo(spec.output_msh_path).completeBaseName() + ".geo";

  const SpecimenMeshOutcome res = SpecimenMeshBuilder::build(spec);
  if (!res.ok) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false}, {"error", res.error}};
  }
  latest_mesh_path_ = res.mesh_path;

  QJsonObject out;
  out.insert("ok", true);
  out.insert("mesh_path", res.mesh_path);
  out.insert("geo_path", res.geo_path);
  out.insert("mesh_dim", res.mesh_dim);
  out.insert("loading_axis", res.loading_axis);
  out.insert("node_count", res.manifest.node_count);
  out.insert("element_count", res.manifest.element_count);
  out.insert("element_type", res.manifest.element_type);
  out.insert("mesh_sha256", res.manifest.mesh_sha256);
  out.insert("physical_groups",
             QJsonArray::fromStringList(res.manifest.group_names()));
  out.insert("resolved_geometry",
             QJsonObject::fromVariantMap(res.resolved_geometry));

  if (args.value("sync_gui").toBool(true) && !config_.gui_bridge_url.isEmpty()) {
    QJsonObject br;
    const bool synced = call_gui_bridge(
        QStringLiteral("load_mesh"),
        QJsonObject{{"mesh_path", res.mesh_path},
                    {"banner", QString::fromUtf8("MCP 网格已生成：%1").arg(spec.template_id)}},
        &br);
    out.insert("gui_synced", synced);
  }
  return out;
}

QJsonObject McpServer::tool_get_moose_input_preview(const QJsonObject& args,
                                                    bool* is_error) {
  const QString path =
      args.value("input_path").toString(latest_input_path_).trimmed();
  if (path.isEmpty()) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false},
                       {"error", "No input_path provided and no recent simulation exists."}};
  }
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false},
                       {"error", QStringLiteral("Cannot open input file: %1").arg(path)}};
  }
  const QString text = QString::fromUtf8(f.readAll());
  return QJsonObject{
      {"ok", true},
      {"input_path", path},
      {"input_sha256", sha256_hex(text.toUtf8())},
      {"line_count", text.count('\n') + 1},
      {"input_text", text},
      {"generation_report", latest_report_},
  };
}

QJsonObject McpServer::tool_validate_simulation_workflow(
    const QJsonObject& args, bool* is_error) {
  QStringList errors;
  QStringList warnings;
  QJsonObject out;

  const QString project_path =
      args.value("project_path").toString(latest_project_path_).trimmed();
  if (!project_path.isEmpty()) {
    ProjectStore store;
    ProjectData data;
    core::ProjectDocument doc;
    QString err;
    if (!store.load_file(project_path, &data, &err, &doc)) {
      errors << QStringLiteral("Project load failed: %1").arg(err);
    } else {
      out.insert("project_path", project_path);
      out.insert("object_count", doc.count());
      out.insert("mesh_dim", data.mesh_snapshot.mesh_dim);
      out.insert("physical_groups",
                 QJsonArray::fromStringList(data.mesh_snapshot.group_names()));
      const auto issues = data.mesh_snapshot.validate();
      for (const auto& issue : issues) {
        if (issue.severity == QLatin1String("error")) {
          errors << issue.message;
        } else {
          warnings << issue.message;
        }
      }
      ApplicationProfileRegistry reg;
      reg.reload();
      const QString prof_id = data.application_profile.value("id").toString();
      const ApplicationProfile prof = reg.profile(prof_id);
      const QString pre =
          SnapshotService::preflight_error(prof, data.mesh_snapshot);
      if (!pre.isEmpty()) errors << pre;
    }
  }

  const QString snap_dir =
      args.value("snapshot_dir").toString(latest_snapshot_dir_).trimmed();
  if (!snap_dir.isEmpty()) {
    const QString manifest_path = QDir(snap_dir).filePath("manifest.json");
    QFile mf(manifest_path);
    if (!mf.open(QIODevice::ReadOnly)) {
      errors << QStringLiteral("Snapshot manifest missing: %1").arg(manifest_path);
    } else {
      const QJsonDocument mdoc = QJsonDocument::fromJson(mf.readAll());
      if (!mdoc.isObject()) {
        errors << QStringLiteral("Snapshot manifest JSON invalid.");
      } else {
        out.insert("snapshot_dir", snap_dir);
        out.insert("snapshot_contract",
                   mdoc.object().value("contract_version").toString());
      }
    }
  }

  if (project_path.isEmpty() && snap_dir.isEmpty()) {
    errors << QStringLiteral("Specify project_path or snapshot_dir.");
  }

  const bool valid = errors.isEmpty();
  if (!valid && is_error) *is_error = true;
  out.insert("ok", valid);
  out.insert("errors", QJsonArray::fromStringList(errors));
  out.insert("warnings", QJsonArray::fromStringList(warnings));
  return out;
}

QJsonObject McpServer::tool_export_job_snapshot(const QJsonObject& args,
                                                bool* is_error) {
  const QString input_path =
      args.value("input_path").toString(latest_input_path_).trimmed();
  const QString mesh_path =
      args.value("mesh_path").toString(latest_mesh_path_).trimmed();
  const QString project_path =
      args.value("project_path").toString(latest_project_path_).trimmed();
  const QString prof_id =
      args.value("application_profile_id").toString("hc_moose-opt");

  if (input_path.isEmpty() || mesh_path.isEmpty()) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false},
                       {"error", "input_path and mesh_path are required."}};
  }
  QFile in_file(input_path);
  if (!in_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false},
                       {"error", "Cannot read input_path: " + input_path}};
  }
  QString input_text = QString::fromUtf8(in_file.readAll());

  PhysicalGroupManifest manifest;
  QString parse_err;
  if (!SpecimenMeshBuilder::parse_msh2_manifest(mesh_path, &manifest, &parse_err)) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false}, {"error", parse_err}};
  }

  ApplicationProfileRegistry reg;
  reg.reload();
  ApplicationProfile profile = reg.profile(prof_id);
  if (!profile.valid) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false},
                       {"error", "Invalid application profile: " + prof_id}};
  }

  QMap<QString, QString> file_sources;
  QMap<QString, QString> file_roles;
  const QString norm_err = SnapshotService::normalize_refs(
      mesh_path, {}, &input_text, &file_sources, &file_roles);
  if (!norm_err.isEmpty()) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false}, {"error", norm_err}};
  }

  SnapshotExportRequest req;
  req.dest_parent =
      args.value("dest_parent").toString(QFileInfo(input_path).absolutePath());
  req.input_text = input_text;
  req.input_path_text = input_path;
  req.mesh_path_text = mesh_path;
  req.input_mode = QStringLiteral("expert");
  req.project_path = project_path;
  req.profile = profile;
  req.file_sources = file_sources;
  req.file_roles = file_roles;
  req.physical_groups = manifest;
  req.generator_version = QStringLiteral("gmp-mcp-specimen-1.0");

  const SnapshotExportOutcome snap = SnapshotService::export_snapshot(req);
  if (!snap.ok) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false}, {"error", snap.error}};
  }
  latest_snapshot_dir_ = snap.result.dir;
  return QJsonObject{
      {"ok", true},
      {"snapshot_dir", snap.result.dir},
      {"input_file", snap.result.input_file},
      {"input_sha256", snap.result.input_sha256},
      {"manifest", snap.result.manifest},
  };
}

QJsonObject McpServer::tool_submit_remote_job(const QJsonObject& args,
                                              bool* is_error) {
  if (!args.value("confirm_submit").toBool(false)) {
    if (is_error) *is_error = true;
    return QJsonObject{
        {"ok", false},
        {"error",
         "Safety guard: pass confirm_submit=true to submit a remote MOOSE job via LIMS Facade."},
    };
  }
  const QString snap_dir =
      args.value("snapshot_dir").toString(latest_snapshot_dir_).trimmed();
  if (snap_dir.isEmpty()) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false}, {"error", "snapshot_dir is required."}};
  }
  const QString project_id =
      args.value("project_id").toString("virtual-specimen-demo");
  const QString lims_url =
      args.value("lims_base_url").toString(config_.lims_base_url);

  SimClient client;
  client.set_base_url(lims_url);

  bool finished = false;
  bool ok = false;
  QJsonObject body;
  QString err;
  QEventLoop loop;
  QObject::connect(&client, &SimClient::submit_finished, &loop,
                   [&](bool s_ok, const QJsonObject& s_body, const QString& s_err) {
                     finished = true;
                     ok = s_ok;
                     body = s_body;
                     err = s_err;
                     loop.quit();
                   });
  QTimer::singleShot(30000, &loop, &QEventLoop::quit);
  client.submit_snapshot(snap_dir, project_id);
  if (!finished) loop.exec();

  if (!finished || !ok) {
    if (is_error) *is_error = true;
    return QJsonObject{
        {"ok", false},
        {"lims_base_url", lims_url},
        {"snapshot_dir", snap_dir},
        {"error", finished ? err : QStringLiteral("Submit timed out after 30s.")},
    };
  }
  const QString job_id = body.value("job_id").toString();
  if (!job_id.isEmpty()) latest_job_id_ = job_id;
  return QJsonObject{
      {"ok", true},
      {"lims_base_url", lims_url},
      {"job_id", job_id},
      {"response", body},
  };
}

QJsonObject McpServer::tool_run_local_moose_job(const QJsonObject& args,
                                                bool* is_error) {
  const QString input_path =
      args.value("input_path").toString(latest_input_path_).trimmed();
  if (input_path.isEmpty() || !QFileInfo::exists(input_path)) {
    if (is_error) *is_error = true;
    return QJsonObject{
        {"ok", false},
        {"error", "input_path missing or does not exist: " + input_path},
    };
  }

  QString solver = args.value("solver_executable").toString().trimmed();
  if (solver.isEmpty()) {
    solver = QString::fromLocal8Bit(qgetenv("GMP_LOCAL_MOOSE_SOLVER")).trimmed();
  }
  if (solver.isEmpty()) {
    for (const QString& name :
         {"hc_moose-opt", "combined-opt", "solid_mechanics-opt", "gravity_dam-opt"}) {
      const QString found = QStandardPaths::findExecutable(name);
      if (!found.isEmpty()) {
        solver = found;
        break;
      }
    }
  }
  if (solver.isEmpty() || !QFileInfo::exists(solver)) {
    if (is_error) *is_error = true;
    return QJsonObject{
        {"ok", false},
        {"error",
         "Local MOOSE solver not found. Pass solver_executable or set GMP_LOCAL_MOOSE_SOLVER."},
    };
  }

  const bool check_only = args.value("check_only").toBool(false);
  const int timeout_ms =
      std::clamp(args.value("timeout_seconds").toInt(180), 5, 1800) * 1000;
  const QFileInfo in_fi(input_path);
  const QString work_dir = in_fi.absolutePath();

  QStringList proc_args;
  proc_args << "-i" << in_fi.fileName();
  if (check_only) proc_args << "--check-input";

  QProcess proc;
  proc.setWorkingDirectory(work_dir);
  proc.setProcessChannelMode(QProcess::MergedChannels);
  QElapsedTimer timer;
  timer.start();
  proc.start(solver, proc_args);
  if (!proc.waitForStarted(10000)) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false},
                       {"error", "Failed to start MOOSE solver: " + proc.errorString()}};
  }
  if (!proc.waitForFinished(timeout_ms)) {
    proc.kill();
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false},
                       {"error", "MOOSE solve timed out."}};
  }

  const double elapsed_s = static_cast<double>(timer.elapsed()) / 1000.0;
  const QString full_log = QString::fromUtf8(proc.readAll());
  const bool ok =
      (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0);
  if (!ok && is_error) *is_error = true;

  QString exodus_file;
  QString csv_file;
  QString dic_csv_file;
  QStringList output_files;
  const QDir wdir(work_dir);
  for (const QFileInfo& fi :
       wdir.entryInfoList({"*.e", "*.exo", "*.csv"}, QDir::Files, QDir::Time)) {
    output_files << fi.absoluteFilePath();
    const QString fn = fi.fileName().toLower();
    if ((fn.endsWith(".e") || fn.endsWith(".exo")) && exodus_file.isEmpty()) {
      exodus_file = fi.absoluteFilePath();
    } else if (fn.endsWith(".csv")) {
      if (fn.contains("dic")) {
        if (dic_csv_file.isEmpty()) dic_csv_file = fi.absoluteFilePath();
      } else if (fn == QLatin1String("specimen_out.csv") ||
                 (!fn.contains("vpp") && !fn.contains("_00"))) {
        if (csv_file.isEmpty() || fn == QLatin1String("specimen_out.csv")) {
          csv_file = fi.absoluteFilePath();
        }
      }
    }
  }
  if (!csv_file.isEmpty()) latest_result_csv_ = csv_file;

  const QStringList log_lines = full_log.split('\n');
  const QString log_tail =
      log_lines.mid(std::max<qsizetype>(0, log_lines.size() - 40)).join('\n');

  QJsonObject out;
  out.insert("ok", ok);
  out.insert("exit_code", proc.exitCode());
  out.insert("elapsed_seconds", elapsed_s);
  out.insert("solver_executable", solver);
  out.insert("input_path", input_path);
  out.insert("check_only", check_only);
  out.insert("exodus_file", exodus_file);
  out.insert("csv_file", csv_file);
  out.insert("dic_csv_file", dic_csv_file);
  out.insert("output_files", QJsonArray::fromStringList(output_files));
  out.insert("log_tail", log_tail);

  if (ok && !check_only && args.value("sync_gui").toBool(true) &&
      !config_.gui_bridge_url.isEmpty() &&
      (!exodus_file.isEmpty() || !csv_file.isEmpty())) {
    QJsonObject br;
    const bool synced = call_gui_bridge(
        QStringLiteral("load_results"),
        QJsonObject{
            {"result_dir", work_dir},
            {"exodus_file", exodus_file},
            {"csv_file", csv_file},
            {"banner", QString::fromUtf8("MCP 本地物理场求解完成（%1 s）")
                           .arg(elapsed_s, 0, 'f', 1)},
        },
        &br);
    out.insert("gui_synced", synced);
  }
  return out;
}

QJsonObject McpServer::tool_get_job_status(const QJsonObject& args,
                                           bool* is_error) {
  const QString job_id = args.value("job_id").toString(latest_job_id_).trimmed();
  if (job_id.isEmpty()) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false}, {"error", "job_id is required."}};
  }
  const QString lims_url =
      args.value("lims_base_url").toString(config_.lims_base_url);
  const int log_tail = args.value("log_tail").toInt(80);

  SimClient client;
  client.set_base_url(lims_url);

  QJsonObject job_body, exec_body;
  QString log_text, err;
  bool job_ok = false;

  {
    QEventLoop loop;
    bool done = false;
    QObject::connect(&client, &SimClient::job_fetched, &loop,
                     [&](bool ok, const QJsonObject& b, const QString& e) {
                       done = true;
                       job_ok = ok;
                       job_body = b;
                       err = e;
                       loop.quit();
                     });
    QTimer::singleShot(10000, &loop, &QEventLoop::quit);
    client.fetch_job(job_id);
    if (!done) loop.exec();
  }
  if (!job_ok) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false},
                       {"job_id", job_id},
                       {"lims_base_url", lims_url},
                       {"error", err.isEmpty() ? "Job query timed out." : err}};
  }
  {
    QEventLoop loop;
    bool done = false;
    QObject::connect(&client, &SimClient::execution_status_fetched, &loop,
                     [&](bool ok, const QJsonObject& b, const QString&) {
                       done = true;
                       if (ok) exec_body = b;
                       loop.quit();
                     });
    QTimer::singleShot(6000, &loop, &QEventLoop::quit);
    client.fetch_execution_status(job_id);
    if (!done) loop.exec();
  }
  if (log_tail > 0) {
    QEventLoop loop;
    bool done = false;
    QObject::connect(&client, &SimClient::job_log_fetched, &loop,
                     [&](bool ok, const QString& txt, const QString&) {
                       done = true;
                       if (ok) log_text = txt;
                       loop.quit();
                     });
    QTimer::singleShot(6000, &loop, &QEventLoop::quit);
    client.fetch_job_log(job_id, log_tail);
    if (!done) loop.exec();
  }

  return QJsonObject{
      {"ok", true},
      {"job_id", job_id},
      {"job", job_body},
      {"execution_status", exec_body},
      {"log_tail", log_text},
  };
}

QJsonObject McpServer::tool_fetch_job_results(const QJsonObject& args,
                                              bool* is_error) {
  const QString job_id = args.value("job_id").toString(latest_job_id_).trimmed();
  if (job_id.isEmpty()) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false}, {"error", "job_id is required."}};
  }
  const QString lims_url =
      args.value("lims_base_url").toString(config_.lims_base_url);
  const QString dest_dir =
      args.value("dest_dir")
          .toString(QDir(config_.default_workspace).filePath("results/" + job_id));
  QDir().mkpath(dest_dir);

  SimClient client;
  client.set_base_url(lims_url);

  QJsonObject files_body;
  bool files_ok = false;
  QString err;
  {
    QEventLoop loop;
    bool done = false;
    QObject::connect(&client, &SimClient::job_files_fetched, &loop,
                     [&](bool ok, const QJsonObject& b, const QString& e) {
                       done = true;
                       files_ok = ok;
                       files_body = b;
                       err = e;
                       loop.quit();
                     });
    QTimer::singleShot(10000, &loop, &QEventLoop::quit);
    client.fetch_job_files(job_id);
    if (!done) loop.exec();
  }
  if (!files_ok) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false},
                       {"job_id", job_id},
                       {"error", err.isEmpty() ? "Failed to list job files." : err}};
  }

  QStringList downloaded;
  QString exodus_file;
  QString csv_file;
  const QJsonArray files = files_body.value("files").toArray();
  for (const auto& v : files) {
    const QString rel = v.isObject() ? v.toObject().value("path").toString()
                                     : v.toString();
    const QString lower = rel.toLower();
    if (!lower.endsWith(".e") && !lower.endsWith(".exo") &&
        !lower.endsWith(".csv")) {
      continue;
    }
    const QString local_path = QDir(dest_dir).filePath(QFileInfo(rel).fileName());
    QEventLoop loop;
    bool done = false;
    bool dl_ok = false;
    QObject::connect(&client, &SimClient::job_file_downloaded, &loop,
                     [&](bool ok, const QString&, const QString&, const QString&) {
                       done = true;
                       dl_ok = ok;
                       loop.quit();
                     });
    QTimer::singleShot(60000, &loop, &QEventLoop::quit);
    client.download_job_file(job_id, rel, local_path);
    if (!done) loop.exec();
    if (dl_ok) {
      downloaded << local_path;
      if (lower.endsWith(".e") || lower.endsWith(".exo")) exodus_file = local_path;
      if (lower.endsWith(".csv") && !lower.contains("dic")) csv_file = local_path;
    }
  }

  QJsonObject out;
  out.insert("ok", true);
  out.insert("job_id", job_id);
  out.insert("dest_dir", dest_dir);
  out.insert("downloaded_files", QJsonArray::fromStringList(downloaded));
  out.insert("exodus_file", exodus_file);
  out.insert("csv_file", csv_file);

  if (args.value("sync_gui").toBool(true) && !config_.gui_bridge_url.isEmpty() &&
      (!exodus_file.isEmpty() || !csv_file.isEmpty())) {
    QJsonObject br;
    const bool synced = call_gui_bridge(
        QStringLiteral("load_results"),
        QJsonObject{
            {"result_dir", dest_dir},
            {"exodus_file", exodus_file},
            {"csv_file", csv_file},
            {"banner", QString::fromUtf8("MCP 远程结果已载入：%1").arg(job_id)},
        },
        &br);
    out.insert("gui_synced", synced);
  }
  return out;
}

QJsonObject McpServer::tool_extract_test_metrics(const QJsonObject& args,
                                                 bool* is_error) {
  const QString csv_path =
      args.value("csv_path").toString(latest_result_csv_).trimmed();
  const double area_m2 = args.value("cross_section_area_mm2").toDouble(0.0) * 1e-6;
  const double gauge_m = args.value("gauge_length_mm").toDouble(0.0) * 1e-3;
  const MechanicalMetricsResult res =
      VirtualSpecimenService::extract_metrics_from_csv(csv_path, area_m2, gauge_m);
  if (!res.ok && is_error) *is_error = true;
  const QJsonObject json = res.to_json();
  if (res.ok) latest_metrics_json_ = json;
  return json;
}

QJsonObject McpServer::tool_compare_with_experiment_csv(const QJsonObject& args,
                                                        bool* is_error) {
  const QString sim_csv = args.value("simulation_csv_path").toString().trimmed();
  const QString exp_csv = args.value("experiment_csv_path").toString().trimmed();
  const double area_m2 = args.value("cross_section_area_mm2").toDouble(0.0) * 1e-6;
  const double gauge_m = args.value("gauge_length_mm").toDouble(0.0) * 1e-3;
  const ExperimentComparisonResult cmp =
      VirtualSpecimenService::compare_with_experiment_csv(sim_csv, exp_csv,
                                                          area_m2, gauge_m);
  if (!cmp.ok && is_error) *is_error = true;
  const QJsonObject json = cmp.to_json();
  if (cmp.ok) latest_comparison_json_ = json;
  return json;
}

QJsonObject McpServer::tool_capture_viewport_snapshot(const QJsonObject& args,
                                                      bool* is_error) {
  if (config_.gui_bridge_url.trimmed().isEmpty()) {
    if (is_error) *is_error = true;
    return QJsonObject{
        {"ok", false},
        {"error",
         "Live GUI bridge is not configured. Start gmp_ise with --mcp-bridge and pass --gui-bridge http://127.0.0.1:18420."},
    };
  }
  QJsonObject res;
  QString err;
  if (!call_gui_bridge(
          QStringLiteral("capture_viewport"),
          QJsonObject{{"target", args.value("target").toString("viewport")}},
          &res, &err, 8000)) {
    if (is_error) *is_error = true;
    return QJsonObject{{"ok", false}, {"error", err}};
  }
  if (!res.value("ok").toBool(false) && is_error) *is_error = true;
  return res;
}

QJsonObject McpServer::tool_analyze_specimen_identifiability(
    const QJsonObject& args, bool* is_error) {
  IdentifiabilityRequest req;
  req.template_id = args.value("template_id").toString(req.template_id);
  req.material_id = args.value("material_id").toString(req.material_id);
  if (args.value("geometry").isObject()) {
    req.geometry = args.value("geometry").toObject().toVariantMap();
  }
  if (args.contains("max_strain")) req.max_strain = args.value("max_strain").toDouble(req.max_strain);
  if (args.contains("dic_strain_noise")) {
    req.dic_strain_noise = args.value("dic_strain_noise").toDouble(req.dic_strain_noise);
  }
  if (args.contains("load_cell_noise_kn")) {
    req.load_cell_noise_kn = args.value("load_cell_noise_kn").toDouble(req.load_cell_noise_kn);
  }
  const auto res = AdvancedSpecimenEngines::analyze_identifiability(req);
  if (!res.ok && is_error) *is_error = true;
  return res.to_json();
}

QJsonObject McpServer::tool_calibrate_material_from_csv(const QJsonObject& args,
                                                        bool* is_error) {
  CalibrationRequest req;
  req.experiment_csv_path = args.value("experiment_csv_path").toString().trimmed();
  req.initial_material_id = args.value("initial_material_id").toString(req.initial_material_id);
  req.hardening_model = args.value("hardening_model").toString(req.hardening_model);
  req.cross_section_area_mm2 = args.value("cross_section_area_mm2").toDouble(0.0);
  req.gauge_length_mm = args.value("gauge_length_mm").toDouble(0.0);
  req.max_iterations = args.value("max_iterations").toInt(req.max_iterations);
  req.export_moose_femu_dir = args.value("export_moose_femu_dir").toString().trimmed();
  req.mesh_path = args.value("mesh_path").toString(latest_mesh_path_);
  const auto res = AdvancedSpecimenEngines::calibrate_material_from_csv(req);
  if (!res.ok && is_error) *is_error = true;
  const QJsonObject json = res.to_json();
  if (res.ok) latest_calibration_json_ = json;
  return json;
}

QJsonObject McpServer::tool_create_fracture_propagation_simulation(
    const QJsonObject& args, bool* is_error) {
  FracturePropagationConfig cfg;
  cfg.case_name = args.value("case_name").toString(cfg.case_name);
  cfg.template_id = args.value("template_id").toString(cfg.template_id);
  cfg.fracture_model = args.value("fracture_model").toString(cfg.fracture_model);
  cfg.dim = args.value("dim").toInt(cfg.dim);
  if (args.value("geometry").isObject()) {
    cfg.geometry = args.value("geometry").toObject().toVariantMap();
  }
  cfg.material_id = args.value("material_id").toString(cfg.material_id);
  if (args.contains("target_displacement_mm")) {
    cfg.target_displacement = args.value("target_displacement_mm").toDouble() * 1e-3;
  }
  if (args.contains("fracture_energy_gc")) {
    cfg.fracture_energy_gc = args.value("fracture_energy_gc").toDouble(0.0);
  }
  if (args.contains("length_scale_l0")) {
    cfg.length_scale_l0 = args.value("length_scale_l0").toDouble(0.0);
  }
  if (args.contains("interface_strength_mpa")) {
    cfg.interface_strength_mpa = args.value("interface_strength_mpa").toDouble(0.0);
  }
  cfg.workspace_dir = args.value("workspace_dir").toString().trimmed();
  if (cfg.workspace_dir.isEmpty()) {
    cfg.workspace_dir = QDir(config_.default_workspace).filePath(cfg.case_name);
  }
  const auto out =
      AdvancedSpecimenEngines::create_fracture_propagation_simulation(cfg);
  if (!out.ok) {
    if (is_error) *is_error = true;
    return out.to_json();
  }
  latest_mesh_path_ = out.mesh_path;
  latest_input_path_ = out.input_path;
  latest_input_text_ = out.input_text;
  QJsonObject json = out.to_json();
  if (!config_.gui_bridge_url.isEmpty()) {
    QJsonObject br;
    const bool synced = call_gui_bridge(
        QStringLiteral("load_mesh"),
        QJsonObject{{"mesh_path", out.mesh_path},
                    {"banner", QString::fromUtf8("MCP 断裂扩展模型已建立（%1）").arg(out.fracture_model)}},
        &br);
    json.insert("gui_synced", synced);
  }
  return json;
}

QJsonObject McpServer::tool_compute_virtual_allowables(const QJsonObject& args,
                                                       bool* is_error) {
  VirtualAllowablesRequest req;
  req.template_id = args.value("template_id").toString(req.template_id);
  req.material_id = args.value("material_id").toString(req.material_id);
  if (args.value("geometry").isObject()) {
    req.geometry = args.value("geometry").toObject().toVariantMap();
  }
  if (args.contains("yield_cv")) req.yield_cv = args.value("yield_cv").toDouble(req.yield_cv);
  if (args.contains("ultimate_cv")) req.ultimate_cv = args.value("ultimate_cv").toDouble(req.ultimate_cv);
  if (args.contains("geometry_cv")) req.geometry_cv = args.value("geometry_cv").toDouble(req.geometry_cv);
  if (args.contains("design_service_load_kn")) {
    req.design_service_load_kn = args.value("design_service_load_kn").toDouble(0.0);
  }
  if (args.contains("monte_carlo_samples")) {
    req.monte_carlo_samples = args.value("monte_carlo_samples").toInt(req.monte_carlo_samples);
  }
  if (args.contains("equivalent_batch_size")) {
    req.equivalent_batch_size = args.value("equivalent_batch_size").toInt(req.equivalent_batch_size);
  }
  req.export_moose_uq_dir = args.value("export_moose_uq_dir").toString().trimmed();
  const auto res = AdvancedSpecimenEngines::compute_virtual_allowables(req);
  if (!res.ok && is_error) *is_error = true;
  const QJsonObject json = res.to_json();
  if (res.ok) latest_allowables_json_ = json;
  return json;
}

QJsonObject McpServer::tool_interact_live_moose_control(const QJsonObject& args,
                                                        bool* is_error) {
  LiveControlStepRequest req;
  req.base_url = args.value("base_url").toString().trimmed();
  req.port_file = args.value("port_file").toString().trimmed();
  req.action = args.value("action").toString("status");
  for (const auto& v : args.value("postprocessor_names").toArray()) {
    req.postprocessor_names << v.toString();
  }
  if (args.value("controllable_updates").isObject()) {
    req.controllable_updates =
        args.value("controllable_updates").toObject().toVariantMap();
  }
  const auto res = AdvancedSpecimenEngines::interact_live_moose_control(req);
  if (!res.ok && is_error) *is_error = true;
  return res.to_json();
}

QJsonObject McpServer::tool_export_fmu_hsrc_package(const QJsonObject& args,
                                                    bool* is_error) {
  FmuHsrcExportRequest req;
  req.case_name = args.value("case_name").toString(req.case_name);
  req.moose_input_path = args.value("moose_input_path").toString(latest_input_path_);
  req.mesh_path = args.value("mesh_path").toString(latest_mesh_path_);
  req.output_dir = args.value("output_dir").toString().trimmed();
  if (req.output_dir.isEmpty()) {
    req.output_dir = QDir(config_.default_workspace).filePath(req.case_name + "_fmu_hsrc");
  }
  req.moose_executable = args.value("moose_executable").toString(req.moose_executable);
  if (args.contains("communication_step_s")) {
    req.communication_step_s = args.value("communication_step_s").toDouble(req.communication_step_s);
  }
  if (args.contains("hsrc_max_iterations")) {
    req.hsrc_max_iterations = args.value("hsrc_max_iterations").toInt(req.hsrc_max_iterations);
  }
  if (args.contains("hsrc_rms_tolerance")) {
    req.hsrc_rms_tolerance = args.value("hsrc_rms_tolerance").toDouble(req.hsrc_rms_tolerance);
  }
  const auto res = AdvancedSpecimenEngines::export_fmu_hsrc_package(req);
  if (!res.ok && is_error) *is_error = true;
  return res.to_json();
}

QJsonObject McpServer::tool_generate_test_report(const QJsonObject& args,
                                                 bool* is_error) {
  TestReportRequest req;
  req.title = args.value("title").toString(req.title);
  req.customer_name = args.value("customer_name").toString(req.customer_name);
  req.output_html_path = args.value("output_html_path").toString().trimmed();
  if (req.output_html_path.isEmpty()) {
    req.output_html_path =
        QDir(config_.default_workspace).filePath(QStringLiteral("virtual_test_report.html"));
  }
  req.build_summary = latest_build_json_;
  req.estimate_summary = latest_estimate_json_;
  req.metrics_summary = latest_metrics_json_;
  req.comparison_summary = latest_comparison_json_;
  req.calibration_summary = latest_calibration_json_;
  req.allowables_summary = latest_allowables_json_;
  req.compliance_summary = latest_compliance_json_;
  req.hysteresis_summary = latest_hysteresis_json_;
  req.doe_summary = latest_doe_json_;
  req.servo_pid_summary = latest_servo_pid_json_;
  req.yield_locus_summary = latest_yield_locus_json_;
  req.creep_summary = latest_creep_json_;
  req.hydrogen_summary = latest_hydrogen_json_;
  req.hsrc_summary = latest_hsrc_json_;

  if (args.value("include_live_viewport").toBool(true) &&
      !config_.gui_bridge_url.isEmpty()) {
    QJsonObject cap;
    if (call_gui_bridge(QStringLiteral("capture_viewport"),
                        QJsonObject{{"target", "viewport"}}, &cap, nullptr,
                        4000) &&
        cap.value("ok").toBool()) {
      req.viewport_image_base64 = cap.value("image_base64").toString();
    }
  }

  const auto res = AdvancedSpecimenEngines::generate_html_test_report(req);
  if (!res.ok && is_error) *is_error = true;
  return res.to_json();
}

QJsonObject McpServer::tool_control_gui_viewport(const QJsonObject& args,
                                                 bool* is_error) {
  if (config_.gui_bridge_url.trimmed().isEmpty()) {
    if (is_error) *is_error = true;
    return QJsonObject{
        {"ok", false},
        {"error", "No Live GUI Bridge configured (start with --gui-bridge http://127.0.0.1:18420)."}};
  }

  QJsonObject summary{{"ok", true}};

  if (args.contains("odb_file")) {
    QJsonObject opened;
    QString error;
    if (!call_gui_bridge("open_odb", {{"odb_file", args.value("odb_file")}},
                         &opened, &error, 300000) || !opened.value("ok").toBool()) {
      if (is_error) *is_error = true;
      return {{"ok", false}, {"error", opened.value("error").toString(error)}};
    }
    summary.insert("odb", opened);
  }

  // 1. Optional Results Plot / Table dock control
  if (args.contains("show_results_plot")) {
    QJsonObject plot_params;
    plot_params.insert("visible", args.value("show_results_plot").toBool(true));
    plot_params.insert("docked", args.value("docked").toBool(true));
    plot_params.insert("tab", args.value("plot_tab").toString("plot"));
    const QString csv = args.value("csv_path").toString(latest_result_csv_).trimmed();
    if (!csv.isEmpty()) plot_params.insert("csv_path", csv);
    for (const char* k : {"curve_mode", "curve_title", "curve_note",
                          "frame_stiffness_kn_per_mm", "kpis", "banner",
                          "tracking_curve", "overlay_curve", "histogram",
                          "hill48_locus", "vonmises_locus",
                          "creep_curve", "comparison_curve",
                          "ratcheting_curve", "convergence_history",
                          "a_basis", "b_basis", "x_label", "show_actions"}) {
      if (args.contains(QLatin1String(k))) {
        plot_params.insert(QLatin1String(k), args.value(QLatin1String(k)));
      }
    }
    QJsonObject plot_resp;
    QString err;
    if (!call_gui_bridge(QStringLiteral("show_results_plot"), plot_params,
                         &plot_resp, &err, 5000)) {
      if (is_error) *is_error = true;
      return QJsonObject{{"ok", false}, {"error", "show_results_plot failed: " + err}};
    }
    summary.insert("results_plot", plot_resp);
  }

  // 2. Optional timestep playback animation
  if (args.value("play_animation").toBool(false)) {
    QJsonObject st;
    QString err;
    if (!call_gui_bridge(QStringLiteral("get_state"), QJsonObject{}, &st, &err, 4000)) {
      if (is_error) *is_error = true;
      return QJsonObject{{"ok", false}, {"error", "get_state failed: " + err}};
    }
    const bool filtered = st.contains("active_frame_count");
    const int n_steps =
        st.value(filtered ? "active_frame_count" : "time_step_count").toInt(0);
    const int delay_ms = qBound(40, args.value("step_delay_ms").toInt(220), 2000);
    const QString arr = args.value("array").toString("vonmises_stress");
    for (int i = 0; i < n_steps; ++i) {
      QJsonObject step_params{
          {"array", arr},
          {filtered ? "playback_position" : "time_step", i},
          {"log", false},
      };
      if (args.contains("hud")) {
        step_params.insert("hud", QString("%1 (Step %2/%3)")
                                      .arg(args.value("hud").toString())
                                      .arg(i)
                                      .arg(qMax(0, n_steps - 1)));
      }
      QJsonObject step_resp;
      if (!call_gui_bridge(QStringLiteral("set_viewport"), step_params,
                           &step_resp, &err, 4000) ||
          !step_resp.value("ok").toBool()) {
        if (is_error)
          *is_error = true;
        return QJsonObject{{"ok", false},
                           {"animated_steps", i},
                           {"error", "animation set_viewport failed: " + err}};
      }
      QEventLoop wait_loop;
      QTimer::singleShot(delay_ms, &wait_loop, &QEventLoop::quit);
      wait_loop.exec();
    }
    summary.insert("animated_steps", n_steps);
  }

  // 3. Direct viewport / camera / HUD update
  QJsonObject vp_params;
  for (const char* k : {"array", "time_step", "view_preset", "azimuth",
                        "elevation", "zoom", "hud", "subtitle", "banner"}) {
    if (args.contains(QLatin1String(k))) {
      vp_params.insert(QLatin1String(k), args.value(QLatin1String(k)));
    }
  }
  if (!vp_params.isEmpty()) {
    QJsonObject vp_resp;
    QString err;
    if (!call_gui_bridge(QStringLiteral("set_viewport"), vp_params, &vp_resp,
                         &err, 5000)) {
      if (is_error) *is_error = true;
      return QJsonObject{{"ok", false}, {"error", "set_viewport failed: " + err}};
    }
    summary.insert("viewport", vp_resp);
  }

  return summary;
}

QJsonObject McpServer::tool_record_gui_video(const QJsonObject& args,
                                             bool* is_error) {
  if (config_.gui_bridge_url.trimmed().isEmpty()) {
    if (is_error) *is_error = true;
    return QJsonObject{
        {"ok", false},
        {"error", "No Live GUI Bridge configured (start with --gui-bridge http://127.0.0.1:18420)."}};
  }
  const QString action = args.value("action").toString().trimmed().toLower();
  if (action == QLatin1String("start")) {
    QString out_path = args.value("output_path").toString().trimmed();
    if (out_path.isEmpty()) {
      out_path = QDir(config_.default_workspace)
                     .filePath(QStringLiteral("gmp_ise_mcp_recording.mp4"));
    }
    const int fps = qBound(5, args.value("fps").toInt(15), 30);
    QJsonObject resp;
    QString err;
    if (!call_gui_bridge(QStringLiteral("start_recording"),
                         QJsonObject{{"output_path", out_path}, {"fps", fps}},
                         &resp, &err, 8000)) {
      if (is_error) *is_error = true;
      return QJsonObject{{"ok", false}, {"error", err}};
    }
    if (!resp.value("ok").toBool() && is_error) *is_error = true;
    return resp;
  }
  if (action == QLatin1String("stop")) {
    QJsonObject resp;
    QString err;
    if (!call_gui_bridge(QStringLiteral("stop_recording"), QJsonObject{}, &resp,
                         &err, 35000)) {
      if (is_error) *is_error = true;
      return QJsonObject{{"ok", false}, {"error", err}};
    }
    if (!resp.value("ok").toBool() && is_error) *is_error = true;
    return resp;
  }
  if (is_error) *is_error = true;
  return QJsonObject{{"ok", false},
                     {"error", "action must be 'start' or 'stop'"}};
}

QJsonObject McpServer::tool_correct_machine_compliance(const QJsonObject& args,
                                                       bool* is_error) {
  const QString csv_path =
      args.value("csv_path").toString(latest_result_csv_).trimmed();
  const double k_frame = args.value("frame_stiffness_kn_per_mm").toDouble(220.0);
  const QString mode =
      args.value("mode").toString(QStringLiteral("remove_compliance")).trimmed();
  const double area_m2 = args.value("cross_section_area_mm2").toDouble(0.0) * 1e-6;
  const double gauge_m = args.value("gauge_length_mm").toDouble(0.0) * 1e-3;
  const QString out_csv = args.value("output_csv_path").toString().trimmed();

  const auto res = VirtualSpecimenService::correct_machine_compliance(
      csv_path, k_frame, mode, area_m2, gauge_m, out_csv);
  if (!res.ok && is_error) *is_error = true;
  const QJsonObject j = res.to_json();
  if (res.ok) latest_compliance_json_ = j;
  return j;
}

QJsonObject McpServer::tool_run_specimen_doe_sweep(const QJsonObject& args,
                                                   bool* is_error) {
  const QString sweep_param = args.value("sweep_param").toString().trimmed();
  const QJsonArray values = args.value("values").toArray();
  const QString mode =
      args.value("mode").toString(QStringLiteral("analytical")).trimmed().toLower();
  if (sweep_param.isEmpty() || values.size() < 2 || values.size() > 20) {
    if (is_error) *is_error = true;
    return QJsonObject{
        {"ok", false},
        {"error", "sweep_param is required and values must contain 2..20 numbers."}};
  }

  const VirtualTestConfig base_cfg =
      parse_test_config(args, config_.default_workspace);
  const bool sync_gui = args.value("sync_gui").toBool(true);

  QJsonArray points;
  double prev_force = 0.0;
  double prev_ki = 0.0;
  int overload_count = 0;
  double min_force = 1e18, max_force = -1e18;
  double first_val = 0.0, last_val = 0.0;
  double first_force = 0.0, last_force = 0.0;
  double first_ki = 0.0, last_ki = 0.0;

  for (int i = 0; i < values.size(); ++i) {
    const double val = values.at(i).toDouble();
    VirtualTestConfig cfg = base_cfg;
    cfg.case_name = QStringLiteral("%1_doe_%2_%3")
                        .arg(base_cfg.case_name)
                        .arg(sweep_param)
                        .arg(i + 1);
    if (sweep_param == QLatin1String("target_displacement_mm")) {
      cfg.target_displacement = val * 1e-3;
    } else if (sweep_param == QLatin1String("mesh_size")) {
      cfg.mesh_size = val;
      cfg.refined_mesh_size = val * 0.45;
    } else if (sweep_param == QLatin1String("furnace_temp_c")) {
      cfg.furnace_temp_k = val + 273.15;
    } else if (sweep_param == QLatin1String("friction_coefficient")) {
      cfg.friction_coefficient = val;
    } else if (sweep_param == QLatin1String("machine_capacity_kn")) {
      cfg.machine_capacity_kn = val;
    } else if (sweep_param == QLatin1String("yield_strength") ||
               sweep_param == QLatin1String("youngs_modulus")) {
      cfg.material_overrides.insert(sweep_param, val);
    } else {
      cfg.geometry.insert(sweep_param, val);
    }

    QJsonObject pt;
    pt.insert("index", i);
    pt.insert("param_value", val);

    const VirtualSpecimenEstimate est = VirtualSpecimenService::estimate(cfg);
    const bool is_safe = est.safety_status != QLatin1String("overload_risk");
    pt.insert("estimated_peak_load_kn", est.peak_force_kn);
    pt.insert("estimated_yield_load_kn", est.yield_force_kn);
    pt.insert("load_utilization_pct", est.load_utilization_pct);
    pt.insert("safety_status", est.safety_status);
    pt.insert("safe_for_machine", is_safe);
    if (!is_safe) ++overload_count;

    double metric_force = est.peak_force_kn;
    double metric_ki = 0.0;

    if (mode == QLatin1String("moose")) {
      cfg.export_snapshot = false;
      const auto built = VirtualSpecimenService::create_simulation(cfg);
      pt.insert("build_ok", built.ok);
      pt.insert("node_count", built.mesh_outcome.manifest.node_count);
      pt.insert("element_count", built.mesh_outcome.manifest.element_count);
      if (built.ok) {
        bool run_err = false;
        const bool push_now = sync_gui && (i == values.size() - 1);
        const QJsonObject run = tool_run_local_moose_job(
            QJsonObject{{"input_path", built.input_path},
                        {"sync_gui", push_now},
                        {"timeout_seconds", 120}},
            &run_err);
        pt.insert("moose_ok", !run_err && run.value("ok").toBool());
        pt.insert("elapsed_sec", run.value("elapsed_sec").toDouble());
        const QString csv = run.value("csv_file").toString();
        if (!csv.isEmpty()) {
          const auto met = VirtualSpecimenService::extract_metrics_from_csv(csv);
          pt.insert("moose_peak_force_kn", met.peak_force_kn);
          pt.insert("moose_youngs_modulus_gpa", met.youngs_modulus_gpa);
          if (met.has_fracture_metrics) {
            pt.insert("moose_j_integral_kj_m2", met.peak_j_integral_kj_m2);
            pt.insert("moose_ki_mpa_sqrt_m", met.peak_ki_mpa_sqrt_m);
            metric_ki = met.peak_ki_mpa_sqrt_m;
          }
          metric_force = met.peak_force_kn;
        }
      }
    }

    if (i > 0 && std::abs(prev_force) > 1e-6) {
      pt.insert("force_change_pct",
                100.0 * (metric_force - prev_force) / std::abs(prev_force));
    }
    if (i > 0 && std::abs(prev_ki) > 1e-6 && std::abs(metric_ki) > 1e-6) {
      pt.insert("ki_change_pct",
                100.0 * (metric_ki - prev_ki) / std::abs(prev_ki));
    }
    prev_force = metric_force;
    prev_ki = metric_ki;
    min_force = std::min(min_force, metric_force);
    max_force = std::max(max_force, metric_force);
    if (i == 0) {
      first_val = val;
      first_force = metric_force;
      first_ki = metric_ki;
    }
    last_val = val;
    last_force = metric_force;
    last_ki = metric_ki;
    points.append(pt);
  }

  QJsonObject out;
  out.insert("ok", true);
  out.insert("mode", mode);
  out.insert("template_id", base_cfg.template_id);
  out.insert("material_id", base_cfg.material_id);
  out.insert("sweep_param", sweep_param);
  out.insert("point_count", points.size());
  out.insert("overload_count", overload_count);
  out.insert("min_peak_force_kn", min_force);
  out.insert("max_peak_force_kn", max_force);
  const double dv = last_val - first_val;
  if (std::abs(dv) > 1e-12) {
    out.insert("force_sensitivity_kn_per_unit", (last_force - first_force) / dv);
    if (std::abs(last_ki) > 1e-6 || std::abs(first_ki) > 1e-6) {
      out.insert("ki_sensitivity_per_unit", (last_ki - first_ki) / dv);
    }
  }
  if (sweep_param == QLatin1String("mesh_size") && points.size() >= 2) {
    const QJsonObject last_pt = points.last().toObject();
    const double conv_pct =
        std::abs(last_pt.value("force_change_pct").toDouble(0.0));
    out.insert("mesh_convergence_delta_pct", conv_pct);
    out.insert("mesh_converged_under_2pct", conv_pct < 2.0);
  }
  out.insert("points", points);
  latest_doe_json_ = out;
  return out;
}

QJsonObject McpServer::tool_analyze_cyclic_fatigue_hysteresis(
    const QJsonObject& args, bool* is_error) {
  const QString csv_path =
      args.value("csv_path").toString(latest_result_csv_).trimmed();
  const double E_gpa = args.value("youngs_modulus_gpa").toDouble(210.0);
  const double eps_f = args.value("fatigue_ductility_coeff").toDouble(0.45);
  const double c_exp = args.value("fatigue_ductility_exp").toDouble(-0.58);
  const auto res = VirtualSpecimenService::analyze_cyclic_hysteresis(
      csv_path, E_gpa, eps_f, c_exp);
  if (!res.ok && is_error) *is_error = true;
  const QJsonObject j = res.to_json();
  if (res.ok) latest_hysteresis_json_ = j;
  return j;
}

QJsonObject McpServer::tool_recommend_testing_machine(const QJsonObject& args,
                                                      bool* is_error) {
  const VirtualTestConfig cfg =
      parse_test_config(args, config_.default_workspace);
  const double freq_hz = args.value("target_frequency_hz").toDouble(0.0);
  const auto res =
      VirtualSpecimenService::recommend_testing_machine(cfg, freq_hz);
  if (!res.ok && is_error) *is_error = true;
  return res.to_json();
}

QJsonObject McpServer::tool_generate_test_procedure(const QJsonObject& args,
                                                    bool* is_error) {
  const VirtualTestConfig cfg =
      parse_test_config(args, config_.default_workspace);
  const double freq_hz = args.value("target_frequency_hz").toDouble(0.0);
  QString out_dir = args.value("output_dir").toString().trimmed();
  if (out_dir.isEmpty()) {
    out_dir = QDir(config_.default_workspace).filePath(QStringLiteral("procedures"));
  }
  const auto res =
      VirtualSpecimenService::generate_test_procedure(cfg, out_dir, freq_hz);
  if (!res.ok && is_error) *is_error = true;
  return res.to_json();
}

QJsonObject McpServer::tool_simulate_servo_pid_tracking(
    const QJsonObject& args, bool* is_error) {
  ServoPidSimulationRequest req;
  req.specimen_config = parse_test_config(args, config_.default_workspace);
  req.waveform = args.value("waveform").toString(QStringLiteral("sine_lcf"));
  req.frequency_hz = args.value("frequency_hz").toDouble(1.0);
  req.duration_s = args.value("duration_s").toDouble(3.0);
  req.kp = args.value("kp").toDouble(0.0);
  req.ki = args.value("ki").toDouble(0.0);
  req.kd = args.value("kd").toDouble(0.0);
  req.valve_bandwidth_hz = args.value("valve_bandwidth_hz").toDouble(35.0);
  req.max_velocity_mm_s = args.value("max_velocity_mm_s").toDouble(40.0);
  req.frame_stiffness_kn_per_mm =
      args.value("frame_stiffness_kn_per_mm").toDouble(0.0);
  req.output_csv_path = args.value("output_csv_path").toString().trimmed();
  if (req.output_csv_path.isEmpty() && !config_.default_workspace.isEmpty()) {
    req.output_csv_path = QDir(config_.default_workspace)
                              .filePath(QStringLiteral("servo_pid_tracking.csv"));
  }

  const auto res = VirtualSpecimenService::simulate_servo_pid_tracking(req);
  if (!res.ok) {
    if (is_error) *is_error = true;
    return res.to_json();
  }
  QJsonObject out = res.to_json();
  latest_servo_pid_json_ = out;
  if (args.value("sync_gui").toBool(true) && !config_.gui_bridge_url.isEmpty()) {
    QJsonObject plot_resp;
    call_gui_bridge(
        QStringLiteral("show_results_plot"),
        QJsonObject{
            {"visible", true},
            {"docked", true},
            {"curve_mode", "servo_tracking"},
            {"curve_title", QString("中机 %1 电液伺服 PID 闭环跟踪分析").arg(res.machine_model_id)},
            {"tracking_curve", res.tracking_curve},
            {"kpis",
             QJsonArray{
                 QJsonObject{{"label", "RMS 跟踪误差"}, {"value", QString("%1 mm").arg(res.rms_tracking_error_mm, 0, 'f', 4)}, {"accent", "#38bdf8"}},
                 QJsonObject{{"label", "超调 / 相位滞后"}, {"value", QString("%1% / %2°").arg(res.overshoot_pct, 0, 'f', 1).arg(res.phase_lag_deg, 0, 'f', 1)}, {"accent", "#f59e0b"}},
                 QJsonObject{{"label", "伺服阀饱和占比"}, {"value", QString("%1%").arg(res.valve_saturation_pct, 0, 'f', 1)}, {"accent", "#10b981"}},
                 QJsonObject{{"label", "推荐 PID (Kp/Ki)"}, {"value", QString("%1 / %2").arg(res.recommended_kp, 0, 'f', 0).arg(res.recommended_ki, 0, 'f', 0)}, {"accent", "#a78bfa"}},
             }},
            {"curve_note", res.recommendations.isEmpty() ? QStringLiteral("伺服闭环稳定") : res.recommendations.first()},
        },
        &plot_resp);
    out.insert("gui_sync", plot_resp);
  }
  return out;
}

QJsonObject McpServer::tool_auto_calibrate_digital_twin(
    const QJsonObject& args, bool* is_error) {
  AutoTwinCalibrationRequest req;
  req.experiment_csv_path = args.value("experiment_csv_path").toString().trimmed();
  req.template_id =
      args.value("template_id").toString(QStringLiteral("tensile_dogbone")).trimmed();
  req.initial_material_id =
      args.value("initial_material_id").toString(QStringLiteral("steel_45")).trimmed();
  req.hardening_model =
      args.value("hardening_model").toString(QStringLiteral("voce")).trimmed();
  req.cross_section_area_mm2 = args.value("cross_section_area_mm2").toDouble(0.0);
  req.gauge_length_mm = args.value("gauge_length_mm").toDouble(0.0);
  req.yield_cv = args.value("yield_cv").toDouble(0.04);
  req.monte_carlo_samples = args.value("monte_carlo_samples").toInt(1500);
  req.output_dir = args.value("output_dir").toString().trimmed();
  if (req.output_dir.isEmpty() && !config_.default_workspace.isEmpty()) {
    req.output_dir = QDir(config_.default_workspace)
                         .filePath(QStringLiteral("calibrated_twin"));
  }

  const auto res = AdvancedSpecimenEngines::auto_calibrate_digital_twin(req);
  if (!res.ok) {
    if (is_error) *is_error = true;
    return res.to_json();
  }
  latest_calibration_json_ = res.calibration.to_json();
  latest_allowables_json_ = res.allowables.to_json();

  QJsonObject out = res.to_json();
  if (args.value("sync_gui").toBool(true) && !config_.gui_bridge_url.isEmpty()) {
    QJsonObject plot_resp;
    call_gui_bridge(
        QStringLiteral("show_results_plot"),
        QJsonObject{
            {"visible", true},
            {"docked", true},
            {"curve_mode", "exp_overlay"},
            {"curve_title", "数字孪生实测自动反演与虚实对标闭环"},
            {"overlay_curve", res.overlay_curve},
            {"kpis",
             QJsonArray{
                 QJsonObject{{"label", "标定前 RMSE"}, {"value", QString("%1 MPa").arg(res.baseline_rmse_mpa, 0, 'f', 1)}, {"accent", "#f59e0b"}},
                 QJsonObject{{"label", "标定后 RMSE"}, {"value", QString("%1 MPa").arg(res.calibrated_rmse_mpa, 0, 'f', 2)}, {"accent", "#10b981"}},
                 QJsonObject{{"label", "误差降幅 / R²"}, {"value", QString("-%1% / %2").arg(res.rmse_reduction_pct, 0, 'f', 1).arg(res.r_squared, 0, 'f', 4)}, {"accent", "#38bdf8"}},
                 QJsonObject{{"label", "A-Basis 屈服许用"}, {"value", QString("%1 MPa").arg(res.allowables.yield_a_basis_mpa, 0, 'f', 1)}, {"accent", "#a78bfa"}},
             }},
            {"curve_note",
             QString("自动反演完成：E=%1 GPa, Rp0.2=%2 MPa；虚实偏差下降 %3%，并输出批次 A/B-Basis 许用值包络。")
                 .arg(res.calibration.youngs_modulus_gpa, 0, 'f', 1)
                 .arg(res.calibration.yield_strength_mpa, 0, 'f', 1)
                 .arg(res.rmse_reduction_pct, 0, 'f', 1)},
        },
        &plot_resp);
    out.insert("gui_sync", plot_resp);
  }
  return out;
}

QJsonObject McpServer::tool_compute_biaxial_yield_locus(
    const QJsonObject& args, bool* is_error) {
  BiaxialYieldLocusRequest req;
  req.material_id =
      args.value("material_id").toString(QStringLiteral("ss304")).trimmed();
  req.arm_width_mm = args.value("arm_width_mm").toDouble(30.0);
  req.thickness_mm = args.value("thickness_mm").toDouble(3.0);
  req.r0 = args.value("r0").toDouble(1.65);
  req.r45 = args.value("r45").toDouble(1.25);
  req.r90 = args.value("r90").toDouble(1.95);
  req.machine_axis_capacity_kn =
      args.value("machine_axis_capacity_kn").toDouble(100.0);
  req.output_csv_path = args.value("output_csv_path").toString().trimmed();
  if (req.output_csv_path.isEmpty() && !config_.default_workspace.isEmpty()) {
    req.output_csv_path = QDir(config_.default_workspace)
                              .filePath(QStringLiteral("biaxial_yield_locus.csv"));
  }

  const auto res = AdvancedSpecimenEngines::compute_biaxial_yield_locus(req);
  if (!res.ok) {
    if (is_error) *is_error = true;
    return res.to_json();
  }
  QJsonObject out = res.to_json();
  latest_yield_locus_json_ = out;

  if (args.value("sync_gui").toBool(true) && !config_.gui_bridge_url.isEmpty()) {
    QJsonObject plot_resp;
    call_gui_bridge(
        QStringLiteral("show_results_plot"),
        QJsonObject{
            {"visible", true},
            {"docked", true},
            {"curve_mode", "yield_locus"},
            {"curve_title", "ISO 16842 平面双轴屈服面（Hill48 vs. von Mises）"},
            {"hill48_locus", res.hill48_locus},
            {"vonmises_locus", res.vonmises_locus},
            {"kpis",
             QJsonArray{
                 QJsonObject{{"label", "单轴屈服 σ_0"}, {"value", QString("%1 MPa").arg(res.sigma0_mpa, 0, 'f', 1)}, {"accent", "#38bdf8"}},
                 QJsonObject{{"label", "平均厚向异性 r̄"}, {"value", QString::number(res.r_bar, 'f', 2)}, {"accent", "#10b981"}},
                 QJsonObject{{"label", "等双轴强化 σ_b/σ_0"}, {"value", QString::number(res.equibiaxial_ratio, 'f', 3)}, {"accent", "#f59e0b"}},
                 QJsonObject{{"label", "最大单轴需求力"}, {"value", QString("%1 kN").arg(res.max_axis_load_kn, 0, 'f', 1)}, {"accent", "#a78bfa"}},
             }},
            {"curve_note",
             QString("已生成 5 条 ISO 16842 标准双轴加载路径包络，完美适配中机 SDS-100-BIAX 平面双轴系统。")},
        },
        &plot_resp);
    out.insert("gui_sync", plot_resp);
  }
  return out;
}

QJsonObject McpServer::tool_export_sinomach_lims_bundle(
    const QJsonObject& args, bool* is_error) {
  LimsBundleRequest req;
  req.specimen_config = parse_test_config(args, config_.default_workspace);
  req.case_name = args.value("case_name")
                      .toString(req.specimen_config.case_name)
                      .trimmed();
  if (args.contains("customer_name")) {
    req.customer_name = args.value("customer_name").toString();
  }
  req.target_frequency_hz = args.value("target_frequency_hz").toDouble(1.0);
  req.output_dir = args.value("output_dir").toString().trimmed();
  if (req.output_dir.isEmpty() && !config_.default_workspace.isEmpty()) {
    req.output_dir = QDir(config_.default_workspace)
                         .filePath(QStringLiteral("lims_bundle_") + req.case_name);
  }
  req.build_summary = latest_build_json_;
  req.estimate_summary = latest_estimate_json_;
  req.metrics_summary = latest_metrics_json_;
  req.comparison_summary = latest_comparison_json_;
  req.calibration_summary = latest_calibration_json_;
  req.allowables_summary = latest_allowables_json_;
  req.compliance_summary = latest_compliance_json_;
  req.hysteresis_summary = latest_hysteresis_json_;
  req.doe_summary = latest_doe_json_;
  req.servo_pid_summary = latest_servo_pid_json_;
  req.yield_locus_summary = latest_yield_locus_json_;
  req.creep_summary = latest_creep_json_;
  req.hydrogen_summary = latest_hydrogen_json_;
  req.hsrc_summary = latest_hsrc_json_;

  if (args.value("include_live_viewport").toBool(true) &&
      !config_.gui_bridge_url.isEmpty()) {
    QJsonObject cap;
    if (call_gui_bridge(QStringLiteral("capture_viewport"),
                        QJsonObject{{"target", "viewport"}}, &cap, nullptr,
                        4000) &&
        cap.value("ok").toBool()) {
      req.viewport_image_base64 = cap.value("image_base64").toString();
    }
  }

  const auto res = AdvancedSpecimenEngines::export_sinomach_lims_bundle(req);
  if (!res.ok && is_error) *is_error = true;
  return res.to_json();
}

QJsonObject McpServer::tool_simulate_creep_rupture(const QJsonObject& args,
                                                   bool* is_error) {
  CreepRuptureRequest req;
  req.material_id =
      args.value("material_id").toString(QStringLiteral("inconel_718")).trimmed();
  req.temperature_c = args.value("temperature_c").toDouble(650.0);
  req.applied_stress_mpa = args.value("applied_stress_mpa").toDouble(520.0);
  req.duration_hours = args.value("duration_hours").toDouble(0.0);
  req.output_csv_path = args.value("output_csv_path").toString().trimmed();
  if (req.output_csv_path.isEmpty() && !config_.default_workspace.isEmpty()) {
    req.output_csv_path =
        QDir(config_.default_workspace).filePath(QStringLiteral("creep_rupture.csv"));
  }
  const auto res = AdvancedSpecimenEngines::simulate_creep_rupture(req);
  if (!res.ok) {
    if (is_error) *is_error = true;
    return res.to_json();
  }
  QJsonObject out = res.to_json();
  latest_creep_json_ = out;
  if (args.value("sync_gui").toBool(true) && !config_.gui_bridge_url.isEmpty()) {
    QJsonObject plot_resp;
    call_gui_bridge(
        QStringLiteral("show_results_plot"),
        QJsonObject{
            {"visible", true},
            {"docked", true},
            {"curve_mode", "creep_curve"},
            {"curve_title", QString("GB/T 2039 高温持久蠕变三阶段曲线 (%1 @ %2°C)").arg(res.material_id).arg(res.temperature_c, 0, 'f', 0)},
            {"creep_curve", res.creep_curve},
            {"kpis",
             QJsonArray{
                 QJsonObject{{"label", "持久断裂寿命 t_r"}, {"value", QString("%1 h").arg(res.rupture_time_hr, 0, 'f', 1)}, {"accent", "#f97316"}},
                 QJsonObject{{"label", "Larson-Miller P"}, {"value", QString::number(res.larson_miller_p, 'f', 2)}, {"accent", "#38bdf8"}},
                 QJsonObject{{"label", "1万小时许用应力"}, {"value", QString("%1 MPa").arg(res.allowable_stress_10kh_mpa, 0, 'f', 1)}, {"accent", "#10b981"}},
                 QJsonObject{{"label", "第三阶段起裂"}, {"value", QString("%1 h").arg(res.tertiary_onset_hr, 0, 'f', 1)}, {"accent", "#f43f5e"}},
             }},
            {"curve_note", "匹配主机：" + res.recommended_machine},
        },
        &plot_resp);
    out.insert("gui_sync", plot_resp);
  }
  return out;
}

QJsonObject McpServer::tool_simulate_hydrogen_embrittlement(
    const QJsonObject& args, bool* is_error) {
  HydrogenSsrtRequest req;
  req.material_id =
      args.value("material_id").toString(QStringLiteral("steel_45")).trimmed();
  req.hydrogen_pressure_mpa = args.value("hydrogen_pressure_mpa").toDouble(35.0);
  req.temperature_c = args.value("temperature_c").toDouble(25.0);
  req.strain_rate_per_s = args.value("strain_rate_per_s").toDouble(1e-5);
  req.output_csv_path = args.value("output_csv_path").toString().trimmed();
  if (req.output_csv_path.isEmpty() && !config_.default_workspace.isEmpty()) {
    req.output_csv_path =
        QDir(config_.default_workspace).filePath(QStringLiteral("hydrogen_ssrt.csv"));
  }
  const auto res = AdvancedSpecimenEngines::simulate_hydrogen_embrittlement(req);
  if (!res.ok) {
    if (is_error) *is_error = true;
    return res.to_json();
  }
  QJsonObject out = res.to_json();
  latest_hydrogen_json_ = out;
  if (args.value("sync_gui").toBool(true) && !config_.gui_bridge_url.isEmpty()) {
    QJsonObject plot_resp;
    call_gui_bridge(
        QStringLiteral("show_results_plot"),
        QJsonObject{
            {"visible", true},
            {"docked", true},
            {"curve_mode", "ssrt_hydrogen"},
            {"curve_title", QString("GB/T 34542 临氢慢应变速率拉伸（%1 MPa H₂ 氢脆评估）").arg(res.hydrogen_pressure_mpa, 0, 'f', 0)},
            {"comparison_curve", res.comparison_curve},
            {"kpis",
             QJsonArray{
                 QJsonObject{{"label", "伸长率氢脆指数 HEI"}, {"value", QString("%1%").arg(res.hei_elongation_pct, 0, 'f', 1)}, {"accent", "#f43f5e"}},
                 QJsonObject{{"label", "晶格氢浓度 C_H"}, {"value", QString("%1 ppm").arg(res.lattice_hydrogen_ppm, 0, 'f', 2)}, {"accent", "#f59e0b"}},
                 QJsonObject{{"label", "空气→临氢伸长率"}, {"value", QString("%1% → %2%").arg(res.air_elongation_pct, 0, 'f', 1).arg(res.h2_elongation_pct, 0, 'f', 1)}, {"accent", "#38bdf8"}},
                 QJsonObject{{"label", "氢脆敏感等级"}, {"value", res.risk_grade.toUpper()}, {"accent", "#a78bfa"}},
             }},
            {"curve_note", "匹配主机：" + res.recommended_machine},
        },
        &plot_resp);
    out.insert("gui_sync", plot_resp);
  }
  return out;
}

QJsonObject McpServer::tool_simulate_chaboche_ratcheting(
    const QJsonObject& args, bool* is_error) {
  ChabocheRatchetingRequest req;
  req.material_id =
      args.value("material_id").toString(QStringLiteral("ss304")).trimmed();
  req.mean_stress_mpa = args.value("mean_stress_mpa").toDouble(95.0);
  req.stress_amplitude_mpa = args.value("stress_amplitude_mpa").toDouble(235.0);
  req.num_cycles = args.value("num_cycles").toInt(8);
  req.output_csv_path = args.value("output_csv_path").toString().trimmed();
  if (req.output_csv_path.isEmpty() && !config_.default_workspace.isEmpty()) {
    req.output_csv_path = QDir(config_.default_workspace)
                              .filePath(QStringLiteral("chaboche_ratcheting.csv"));
  }
  const auto res = AdvancedSpecimenEngines::simulate_chaboche_ratcheting(req);
  if (!res.ok) {
    if (is_error) *is_error = true;
    return res.to_json();
  }
  QJsonObject out = res.to_json();
  if (args.value("sync_gui").toBool(true) && !config_.gui_bridge_url.isEmpty()) {
    QJsonObject plot_resp;
    call_gui_bridge(
        QStringLiteral("show_results_plot"),
        QJsonObject{
            {"visible", true},
            {"docked", true},
            {"curve_mode", "chaboche_ratchet"},
            {"curve_title", "Chaboche 三背应力循环随动硬化与棘轮漂移"},
            {"ratcheting_curve", res.ratcheting_curve},
            {"kpis",
             QJsonArray{
                 QJsonObject{{"label", "累计棘轮应变"}, {"value", QString("+%1%").arg(res.total_ratcheting_strain_pct, 0, 'f', 2)}, {"accent", "#f59e0b"}},
                 QJsonObject{{"label", "稳态棘轮速率"}, {"value", QString("%1%/周").arg(res.steady_ratcheting_rate_pct_per_cycle, 0, 'f', 3)}, {"accent", "#38bdf8"}},
                 QJsonObject{{"label", "单周滞回能"}, {"value", QString("%1 mJ/mm³").arg(res.mean_hysteresis_energy_mj_per_mm3, 0, 'f', 2)}, {"accent", "#10b981"}},
                 QJsonObject{{"label", "安定机制"}, {"value", res.shakedown_regime}, {"accent", "#a78bfa"}},
             }},
            {"curve_note", "精准复现 Bauschinger 软化与非对称应力循环下的棘轮漂移演化。"},
        },
        &plot_resp);
    out.insert("gui_sync", plot_resp);
  }
  return out;
}

QJsonObject McpServer::tool_update_bayesian_allowables_active_learning(
    const QJsonObject& args, bool* is_error) {
  BayesianActiveLearningRequest req;
  req.material_id =
      args.value("material_id").toString(QStringLiteral("ti6al4v")).trimmed();
  req.prior_yield_mean_mpa = args.value("prior_yield_mean_mpa").toDouble(0.0);
  req.prior_yield_std_mpa = args.value("prior_yield_std_mpa").toDouble(0.0);
  req.observed_batches = args.value("observed_batches").toArray();
  req.target_ci_half_width_mpa =
      args.value("target_ci_half_width_mpa").toDouble(15.0);
  const auto res =
      AdvancedSpecimenEngines::update_bayesian_allowables_active_learning(req);
  if (!res.ok && is_error) *is_error = true;
  return res.to_json();
}

QJsonObject McpServer::tool_run_hsrc_hybrid_iteration(
    const QJsonObject& args, bool* is_error) {
  HsrcHybridIterationRequest req;
  req.case_name = args.value("case_name").toString(req.case_name);
  req.template_id = args.value("template_id").toString(req.template_id);
  req.material_id = args.value("material_id").toString(req.material_id);
  req.max_iterations = args.value("max_iterations").toInt(8);
  req.rms_tolerance_pct = args.value("rms_tolerance_pct").toDouble(1.5);
  req.actuator_lag_ms = args.value("actuator_lag_ms").toDouble(18.0);
  req.enable_mac_compensator = args.value("enable_mac_compensator").toBool(true);
  req.output_csv_path = args.value("output_csv_path").toString().trimmed();
  if (req.output_csv_path.isEmpty() && !config_.default_workspace.isEmpty()) {
    req.output_csv_path = QDir(config_.default_workspace)
                              .filePath(QStringLiteral("hsrc_hybrid_interface.csv"));
  }
  const auto res = AdvancedSpecimenEngines::run_hsrc_hybrid_iteration(req);
  if (!res.ok) {
    if (is_error) *is_error = true;
    return res.to_json();
  }
  QJsonObject out = res.to_json();
  latest_hsrc_json_ = out;
  if (args.value("sync_gui").toBool(true) && !config_.gui_bridge_url.isEmpty()) {
    QJsonObject plot_resp;
    call_gui_bridge(
        QStringLiteral("show_results_plot"),
        QJsonObject{
            {"visible", true},
            {"docked", true},
            {"curve_mode", "hsrc_convergence"},
            {"curve_title", "HSRC 离线迭代混合试验 + MAC 前馈逆补偿收敛"},
            {"convergence_history", res.convergence_history},
            {"kpis",
             QJsonArray{
                 QJsonObject{{"label", "首轮界面 RMS 误差"}, {"value", QString("%1%").arg(res.initial_rms_error_pct, 0, 'f', 2)}, {"accent", "#f59e0b"}},
                 QJsonObject{{"label", "收敛后 RMS 误差"}, {"value", QString("%1%").arg(res.final_rms_error_pct, 0, 'f', 2)}, {"accent", "#10b981"}},
                 QJsonObject{{"label", "误差降幅 / 轮次"}, {"value", QString("-%1% / %2轮").arg(res.error_reduction_pct, 0, 'f', 1).arg(res.iterations_run)}, {"accent", "#38bdf8"}},
                 QJsonObject{{"label", "混合峰值界面力"}, {"value", QString("%1 kN").arg(res.peak_force_kn, 0, 'f', 1)}, {"accent", "#a78bfa"}},
             }},
            {"curve_note", "MAC 逆补偿器将作动器滞后与交叉耦合误差收敛至 1.5% 容限以内。"},
        },
        &plot_resp);
    out.insert("gui_sync", plot_resp);
  }
  return out;
}

bool McpServer::probe_gui_bridge(QJsonObject* health) {
  if (config_.gui_bridge_url.trimmed().isEmpty()) return false;
  QNetworkAccessManager nam;
  nam.setTransferTimeout(1500);
  QUrl url(config_.gui_bridge_url);
  url.setPath(QStringLiteral("/health"));
  QNetworkRequest req(url);
  if (!config_.gui_bridge_token.isEmpty()) {
    req.setRawHeader("Authorization",
                     ("Bearer " + config_.gui_bridge_token).toUtf8());
  }
  QNetworkReply* reply = nam.get(req);
  QEventLoop loop;
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  QTimer::singleShot(2000, &loop, &QEventLoop::quit);
  loop.exec();
  const bool ok = reply->isFinished() && reply->error() == QNetworkReply::NoError;
  if (ok && health) {
    *health = QJsonDocument::fromJson(reply->readAll()).object();
  }
  reply->deleteLater();
  return ok;
}

bool McpServer::call_gui_bridge(const QString& method,
                                const QJsonObject& params,
                                QJsonObject* result, QString* error,
                                int timeout_ms) {
  if (config_.gui_bridge_url.trimmed().isEmpty()) {
    if (error) *error = QStringLiteral("gui_bridge_url is empty");
    return false;
  }
  QNetworkAccessManager nam;
  nam.setTransferTimeout(timeout_ms);
  QUrl url(config_.gui_bridge_url);
  url.setPath(QStringLiteral("/rpc"));
  QNetworkRequest req(url);
  req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
  if (!config_.gui_bridge_token.isEmpty()) {
    req.setRawHeader("Authorization",
                     ("Bearer " + config_.gui_bridge_token).toUtf8());
  }
  const QJsonObject payload{{"method", method}, {"params", params}};
  QNetworkReply* reply =
      nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
  QEventLoop loop;
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  QTimer::singleShot(timeout_ms + 500, &loop, &QEventLoop::quit);
  loop.exec();
  if (!reply->isFinished() || reply->error() != QNetworkReply::NoError) {
    if (error) {
      *error = reply->isFinished() ? reply->errorString()
                                   : QStringLiteral("GUI bridge timeout");
    }
    reply->deleteLater();
    return false;
  }
  const QByteArray raw = reply->readAll();
  reply->deleteLater();
  const QJsonDocument doc = QJsonDocument::fromJson(raw);
  if (!doc.isObject()) {
    if (error) *error = QStringLiteral("Invalid JSON from GUI bridge");
    return false;
  }
  if (result) *result = doc.object();
  return true;
}

bool McpServer::start_http(const QString& host, quint16 port, QString* error) {
  if (!http_server_) {
    http_server_ = new QTcpServer(this);
    connect(http_server_, &QTcpServer::newConnection, this,
            &McpServer::on_http_connection);
  }
  QHostAddress addr(host);
  if (addr.isNull()) addr = QHostAddress::LocalHost;
  if (!http_server_->listen(addr, port)) {
    if (error) *error = http_server_->errorString();
    return false;
  }
  return true;
}

quint16 McpServer::http_port() const {
  return http_server_ ? http_server_->serverPort() : 0;
}

void McpServer::on_http_connection() {
  while (http_server_->hasPendingConnections()) {
    QTcpSocket* socket = http_server_->nextPendingConnection();
    auto* buffer = new QByteArray();
    connect(socket, &QTcpSocket::disconnected, socket, [socket, buffer]() {
      delete buffer;
      socket->deleteLater();
    });
    connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer]() {
      buffer->append(socket->readAll());
      const int header_end = buffer->indexOf("\r\n\r\n");
      if (header_end < 0) return;
      const QByteArray head = buffer->left(header_end);
      int content_length = 0;
      for (const QByteArray& line : head.split('\n')) {
        const QByteArray trimmed = line.trimmed();
        if (trimmed.toLower().startsWith("content-length:")) {
          content_length = trimmed.mid(15).trimmed().toInt();
        }
      }
      if (buffer->size() < header_end + 4 + content_length) return;
      socket->setProperty("_raw_request", *buffer);
      process_http_socket(socket);
    });
  }
}

void McpServer::process_http_socket(QTcpSocket* socket) {
  const QByteArray raw = socket->property("_raw_request").toByteArray();
  const int header_end = raw.indexOf("\r\n\r\n");
  const QList<QByteArray> header_lines = raw.left(header_end).split('\n');
  const QByteArray body = raw.mid(header_end + 4);

  if (header_lines.isEmpty()) {
    write_http_response(socket, 400, "Bad Request", "application/json",
                        R"({"error":"Empty HTTP request"})");
    return;
  }
  const QList<QByteArray> req_parts = header_lines.first().trimmed().split(' ');
  const QByteArray method = req_parts.value(0);
  const QByteArray path = req_parts.value(1);

  if (method == "OPTIONS") {
    write_http_response(socket, 204, "No Content", "text/plain", QByteArray(),
                        session_id_);
    return;
  }

  // 可选 Bearer Token 校验
  if (!config_.http_auth_token.isEmpty() && path != "/healthz") {
    QByteArray auth_hdr;
    for (int i = 1; i < header_lines.size(); ++i) {
      const QByteArray line = header_lines[i].trimmed();
      if (line.toLower().startsWith("authorization:")) {
        auth_hdr = line.mid(14).trimmed();
        break;
      }
    }
    if (auth_hdr != ("Bearer " + config_.http_auth_token).toUtf8()) {
      write_http_response(socket, 401, "Unauthorized", "application/json",
                          R"({"error":"Unauthorized"})");
      return;
    }
  }

  if (method == "GET" && path == "/healthz") {
    const QJsonObject health{
        {"status", "ok"},
        {"server", "hcGmsh-virtual-specimen-mcp"},
        {"session_id", session_id_},
        {"gui_bridge_online", probe_gui_bridge()},
    };
    write_http_response(socket, 200, "OK", "application/json",
                        QJsonDocument(health).toJson(QJsonDocument::Compact),
                        session_id_);
    return;
  }

  if (method == "GET" && (path == "/mcp" || path == "/")) {
    // MCP Streamable HTTP 2025-03-26: return 405 when server-initiated SSE stream
    // is not offered on GET /mcp (returning 404 triggers client session-lost reconnect loops).
    write_http_response(socket, 405, "Method Not Allowed", "application/json",
                        R"({"error":"GET SSE stream not supported; use POST /mcp."})",
                        session_id_);
    return;
  }

  if (method == "DELETE" && (path == "/mcp" || path == "/")) {
    write_http_response(socket, 200, "OK", "application/json",
                        R"({"ok":true})", session_id_);
    return;
  }

  if (method == "POST" && (path == "/mcp" || path == "/")) {
    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
      const QJsonObject err =
          jsonrpc_error(QJsonValue(), -32700,
                        QStringLiteral("Parse error: %1").arg(perr.errorString()));
      write_http_response(socket, 400, "Bad Request", "application/json",
                          QJsonDocument(err).toJson(QJsonDocument::Compact),
                          session_id_);
      return;
    }
    bool has_resp = false;
    const QJsonObject resp = handle_request(doc.object(), &has_resp);
    if (!has_resp) {
      write_http_response(socket, 202, "Accepted", "application/json",
                          QByteArray(), session_id_);
      return;
    }
    write_http_response(socket, 200, "OK", "application/json",
                        QJsonDocument(resp).toJson(QJsonDocument::Compact),
                        session_id_);
    return;
  }

  write_http_response(socket, 404, "Not Found", "application/json",
                      R"({"error":"Not found. Use POST /mcp or GET /healthz."})");
}

}  // namespace gmp

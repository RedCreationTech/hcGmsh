#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>

#include <cmath>
#include <iostream>

#include "gmp/AdvancedSpecimenEngines.h"
#include "gmp/McpBridgeServer.h"
#include "gmp/McpServer.h"
#include "gmp/ProjectDocument.h"
#include "gmp/ProjectStore.h"
#include "gmp/SpecimenMeshBuilder.h"
#include "gmp/VirtualSpecimenService.h"

namespace {

int g_failures = 0;

void check(bool cond, const QString& msg) {
  if (!cond) {
    ++g_failures;
    std::cerr << "[FAIL] " << msg.toStdString() << std::endl;
  } else {
    std::cout << "[PASS] " << msg.toStdString() << std::endl;
  }
}

QJsonObject post_json(const QString& url_str, const QJsonObject& body,
                      const QString& token = QString(),
                      int* status_out = nullptr) {
  QNetworkAccessManager nam;
  QNetworkRequest req{QUrl(url_str)};
  req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
  if (!token.isEmpty()) {
    req.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
  }
  QNetworkReply* reply =
      nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
  QEventLoop loop;
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  QTimer::singleShot(15000, &loop, &QEventLoop::quit);
  loop.exec();
  if (status_out) {
    *status_out =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  }
  const QByteArray raw = reply->readAll();
  reply->deleteLater();
  return QJsonDocument::fromJson(raw).object();
}

void write_synthetic_tensile_csv(const QString& path, double scale_force) {
  QFile f(path);
  check(f.open(QIODevice::WriteOnly | QIODevice::Text),
        "Open synthetic CSV for writing: " + path);
  QTextStream s(&f);
  s << "time,crosshead_disp,extensometer_strain,load_cell_force,engineering_stress_MPa\n";
  // A0 = 50 mm^2 = 5e-5 m^2, L0 = 50 mm = 0.05 m, E = 210 GPa, sy = 355 MPa, H = 1.8 GPa
  const double A0 = 5e-5;
  const double L0 = 0.05;
  const double E = 210e9;
  const double sy = 355e6;
  const double H = 1.8e9;
  const double eps_y = sy / E;
  for (int i = 0; i <= 80; ++i) {
    const double t = 0.125 * i;
    const double eps = (i <= 20) ? (0.00015 * i) : (0.003 + 0.0012 * (i - 20));
    const double disp = eps * L0;
    double stress = (eps <= eps_y) ? (E * eps) : (sy + H * (eps - eps_y));
    stress *= scale_force;
    const double force = stress * A0;
    s << t << "," << disp << "," << eps << "," << force << "," << (stress / 1e6)
      << "\n";
  }
}

void write_synthetic_ct_csv(const QString& path) {
  QFile f(path);
  check(f.open(QIODevice::WriteOnly | QIODevice::Text),
        "Open synthetic CT CSV for writing");
  QTextStream s(&f);
  s << "time,crosshead_disp,load_cell_force,J_1,K_I_1\n";
  for (int i = 0; i <= 10; ++i) {
    s << i << "," << (0.0001 * i) << "," << (2500.0 * i) << ","
      << (1500.0 * i) << "," << (3.2e6 * i) << "\n";
  }
}

}  // namespace

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);

  // 1. 模板与材料库完整性
  const auto templates = gmp::SpecimenMeshBuilder::templates();
  check(templates.size() == 7, "All 7 specimen templates registered");
  const auto materials = gmp::VirtualSpecimenService::material_presets();
  check(materials.size() == 6, "All 6 material presets registered");

  // 2. 秒级解析预检 + 防过载校核
  {
    gmp::VirtualTestConfig cfg;
    cfg.template_id = "tensile_dogbone";
    cfg.material_id = "steel_45";
    cfg.machine_capacity_kn = 100.0;
    const auto est = gmp::VirtualSpecimenService::estimate(cfg);
    check(est.ok, "Dogbone fast precheck ok");
    check(est.yield_force_kn > 15.0 && est.yield_force_kn < 22.0,
          "45# steel 12.5x4mm yield force ~17.75 kN");
    check(est.peak_force_kn > 25.0 && est.peak_force_kn < 35.0,
          "45# steel 12.5x4mm peak force ~30 kN");
    check(est.safety_status == "safe", "100 kN frame rated safe for 30 kN peak");
    check(est.preview_curve.size() == 25, "25-point analytical preview curve");

    // 过载拦截测试：TC4 钛合金上 10 kN 小量程试验机
    cfg.material_id = "ti6al4v";
    cfg.machine_capacity_kn = 10.0;
    const auto ov = gmp::VirtualSpecimenService::estimate(cfg);
    check(ov.ok && ov.safety_status == "overload_risk",
          "Overload guard flags TC4 specimen on 10 kN machine");
    check(!ov.warnings.isEmpty(), "Overload guard produces Chinese warning");
  }
  {
    gmp::VirtualTestConfig cfg;
    cfg.template_id = "ct_fracture";
    cfg.dim = 2;
    cfg.material_id = "al_6061_t6";
    const auto est = gmp::VirtualSpecimenService::estimate(cfg);
    check(est.ok && est.ct_shape_factor > 9.0 && est.ct_shape_factor < 10.2,
          "CT ASTM E399 f(a/W=0.5) ~ 9.66");
    check(est.ct_estimated_fq_kn > 10.0 && est.ct_estimated_fq_kn < 25.0,
          "CT 6061-T6 estimated F_Q reasonable");
  }
  {
    gmp::VirtualTestConfig cfg;
    cfg.template_id = "tmf_high_temp";
    cfg.material_id = "inconel_718";
    cfg.furnace_temp_k = 873.15;
    const auto est = gmp::VirtualSpecimenService::estimate(cfg);
    check(est.ok && est.thermal_strain_pct > 0.7 && est.thermal_strain_pct < 1.0,
          "TMF GH4169 600C thermal strain ~0.86%");
  }

  // 3. 5 类试样真实 Gmsh OpenCASCADE 网格 + MOOSE .i + .gmp.yaml + Snapshot v2
  const QString gmsh_bin = gmp::SpecimenMeshBuilder::find_gmsh_executable();
  check(!gmsh_bin.isEmpty(), "System gmsh executable found: " + gmsh_bin);

  QTemporaryDir temp_root;
  check(temp_root.isValid(), "Temporary test workspace created");

  struct CaseSpec {
    QString id;
    QString case_name;
    int dim;
    QString material;
    QString loading_mode;
    QVariantMap geometry;
    QStringList required_groups;
    QStringList required_input_tokens;
    bool web_server = false;
  };
  const QList<CaseSpec> cases = {
      {
          "tensile_dogbone",
          "demo_tensile_flat_3d",
          3,
          "steel_45",
          "pid_strain_control",
          {{"geometry_mode", "flat"}},
          {"specimen", "grip_bottom", "grip_top"},
          {"extra_tag_vectors = 'ref'", "volumetric_locking_correction = true",
           "IsotropicPlasticityStressUpdate", "PIDTransientControl",
           "WebServerControl", "load_cell_force", "extensometer_strain",
           "virtual_dic_profile"},
          true,
      },
      {
          "tensile_dogbone",
          "demo_tensile_round_3d",
          3,
          "steel_q235",
          "cyclic_lcf",
          {{"geometry_mode", "round"}, {"gauge_diameter", 0.010}},
          {"specimen", "grip_bottom", "grip_top"},
          {"sin(", "load_cell_force", "extensometer_strain"},
          false,
      },
      {
          "ct_fracture",
          "demo_ct_2d",
          2,
          "al_6061_t6",
          "displacement_ramp",
          {},
          {"specimen", "pin_top", "pin_bottom", "crack_front", "back_face"},
          {"[DomainIntegral]", "JIntegral", "InteractionIntegralKI",
           "boundary = crack_front"},
          false,
      },
      {
          "compression_cylinder",
          "demo_compression_platens_3d",
          3,
          "steel_45",
          "displacement_ramp",
          {{"include_platens", true}},
          {"specimen", "platen_bottom", "platen_top", "specimen_top",
           "specimen_bottom", "platen_top_contact", "platen_bottom_contact",
           "base_fixed", "top_loading"},
          {"[Contact]", "model = coulomb", "formulation = mortar",
           "patch_update_strategy = iteration"},
          false,
      },
      {
          "mt20_notched_plate",
          "demo_mt20_plate_3d",
          3,
          "ss304",
          "displacement_ramp",
          {{"variant", "double_notch_hole"}},
          {"specimen", "grip_bottom", "grip_top", "dic_roi_surface"},
          {"virtual_dic_profile", "IsotropicPlasticityStressUpdate"},
          false,
      },
      {
          "tmf_high_temp",
          "demo_tmf_gh4169_3d",
          3,
          "inconel_718",
          "cyclic_lcf",
          {},
          {"specimen", "grip_bottom", "grip_top", "furnace_surface"},
          {"HeatConduction", "ComputeThermalExpansionEigenstrain",
           "automatic_eigenstrain_names = true", "furnace_heating"},
          false,
      },
  };

  for (const auto& c : cases) {
    gmp::VirtualTestConfig cfg;
    cfg.case_name = c.case_name;
    cfg.template_id = c.id;
    cfg.dim = c.dim;
    cfg.material_id = c.material;
    cfg.loading_mode = c.loading_mode;
    cfg.geometry = c.geometry;
    cfg.tmf_phase = "out_of_phase";
    cfg.enable_web_server_control = c.web_server;
    cfg.workspace_dir = temp_root.filePath(c.case_name);
    cfg.export_snapshot = true;

    const auto out = gmp::VirtualSpecimenService::create_simulation(cfg);
    check(out.ok, "Build specimen simulation: " + c.case_name +
                      (out.ok ? QString() : " -> " + out.error));
    if (!out.ok) continue;

    check(QFileInfo::exists(out.mesh_path) && out.mesh_outcome.manifest.node_count > 10,
          c.case_name + " mesh generated (" +
              QString::number(out.mesh_outcome.manifest.node_count) + " nodes)");
    for (const QString& grp : c.required_groups) {
      check(out.mesh_outcome.manifest.has_group(grp),
            c.case_name + " has physical group '" + grp + "'");
    }
    for (const QString& tok : c.required_input_tokens) {
      check(out.input_text.contains(tok),
            c.case_name + " MOOSE .i contains: " + tok);
    }
    check(!out.snapshot_dir.isEmpty() &&
              QFileInfo::exists(QDir(out.snapshot_dir).filePath("manifest.json")),
          c.case_name + " Snapshot v2 manifest.json exported");

    // 验证 .gmp.yaml 可经 ProjectStore 完整回读为 ProjectDocument
    gmp::ProjectStore store;
    gmp::ProjectData reloaded;
    gmp::core::ProjectDocument doc;
    QString load_err;
    check(store.load_file(out.project_path, &reloaded, &load_err, &doc),
          c.case_name + " .gmp.yaml reloads cleanly into ProjectDocument");
    check(doc.count() >= 5, c.case_name + " ProjectDocument populated");
  }

  // 4. 虚拟传感器 CSV 力学指标提取 & 实测对比
  {
    const QString sim_csv = temp_root.filePath("sim_tensile.csv");
    const QString exp_csv = temp_root.filePath("exp_tensile.csv");
    write_synthetic_tensile_csv(sim_csv, 1.00);
    write_synthetic_tensile_csv(exp_csv, 0.97);

    const auto m = gmp::VirtualSpecimenService::extract_metrics_from_csv(sim_csv);
    check(m.ok, "Extract tensile metrics ok");
    check(std::abs(m.youngs_modulus_gpa - 210.0) < 10.0,
          "Extracted E ~ 210 GPa (got " + QString::number(m.youngs_modulus_gpa) + ")");
    check(std::abs(m.yield_strength_rp02_mpa - 358.0) < 12.0,
          "Extracted Rp0.2 ~ 358 MPa (got " +
              QString::number(m.yield_strength_rp02_mpa) + ")");

    const auto cmp =
        gmp::VirtualSpecimenService::compare_with_experiment_csv(sim_csv, exp_csv);
    check(cmp.ok, "Compare simulation vs experiment CSV ok");
    check(std::abs(cmp.peak_load_error_pct - 3.09) < 0.5,
          "Peak load error ~ +3.09% (got " +
              QString::number(cmp.peak_load_error_pct) + "%)");
    check(cmp.curve_nrmse_pct > 1.0 && cmp.curve_nrmse_pct < 5.0,
          "Curve NRMSE reasonable (" + QString::number(cmp.curve_nrmse_pct) + "%)");

    const QString ct_csv = temp_root.filePath("sim_ct.csv");
    write_synthetic_ct_csv(ct_csv);
    const auto ct_m = gmp::VirtualSpecimenService::extract_metrics_from_csv(ct_csv);
    check(ct_m.ok && ct_m.has_fracture_metrics && ct_m.peak_j_integral_kj_m2 > 14.0 &&
              ct_m.peak_ki_mpa_sqrt_m > 30.0,
          "Extract CT fracture J & K_I metrics ok");
  }

  // 5. MCP JSON-RPC 2.0 + Streamable HTTP + Live GUI Bridge 端到端闭环测试
  {
    gmp::McpBridgeServer bridge;
    QString bridge_loaded_project;
    bridge.set_auth_token("demo-bridge-secret");
    bridge.set_handler([&](const QString& method, const QJsonObject& params) {
      if (method == "load_project") {
        bridge_loaded_project = params.value("project_path").toString();
        return QJsonObject{{"ok", true}, {"project_path", bridge_loaded_project}};
      }
      if (method == "capture_viewport") {
        return QJsonObject{
            {"ok", true},
            {"target", params.value("target").toString("viewport")},
            {"width", 640},
            {"height", 480},
            {"image_base64", "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII="},
        };
      }
      return QJsonObject{{"ok", true}};
    });
    QString bridge_err;
    check(bridge.start(0, &bridge_err), "McpBridgeServer started on ephemeral port");

    gmp::McpServerConfig mcp_cfg;
    mcp_cfg.default_workspace = temp_root.filePath("mcp_http_ws");
    mcp_cfg.gui_bridge_url =
        QString("http://127.0.0.1:%1").arg(bridge.port());
    mcp_cfg.gui_bridge_token = "demo-bridge-secret";
    mcp_cfg.http_auth_token = "mcp-demo-token";

    gmp::McpServer mcp(mcp_cfg);
    QString http_err;
    check(mcp.start_http("127.0.0.1", 0, &http_err),
          "McpServer Streamable HTTP started on ephemeral port");
    const QString mcp_url =
        QString("http://127.0.0.1:%1/mcp").arg(mcp.http_port());

    // 未带 Token 被 401 拒绝
    int status = 0;
    post_json(mcp_url, QJsonObject{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "ping"}},
              QString(), &status);
    check(status == 401, "Streamable HTTP enforces Bearer auth (401 without token)");

    // initialize
    const QJsonObject init_resp = post_json(
        mcp_url,
        QJsonObject{
            {"jsonrpc", "2.0"},
            {"id", 1},
            {"method", "initialize"},
            {"params", QJsonObject{{"protocolVersion", "2025-03-26"}}},
        },
        "mcp-demo-token", &status);
    check(status == 200 &&
              init_resp.value("result").toObject().value("serverInfo").toObject().value("name") ==
                  "hcGmsh-virtual-specimen-mcp",
          "MCP initialize over Streamable HTTP ok");

    // tools/list
    const QJsonObject list_resp = post_json(
        mcp_url,
        QJsonObject{{"jsonrpc", "2.0"}, {"id", 2}, {"method", "tools/list"}},
        "mcp-demo-token", &status);
    check(list_resp.value("result").toObject().value("tools").toArray().size() == 39,
          "MCP tools/list exposes all 39 tools");

    // submit_remote_job 安全闸门（未传 confirm_submit=true 必须拒绝）
    const QJsonObject guard_resp = post_json(
        mcp_url,
        QJsonObject{
            {"jsonrpc", "2.0"},
            {"id", 3},
            {"method", "tools/call"},
            {"params",
             QJsonObject{{"name", "submit_remote_job"},
                         {"arguments", QJsonObject{{"confirm_submit", false}}}}},
        },
        "mcp-demo-token", &status);
    check(guard_resp.value("result").toObject().value("isError").toBool() == true,
          "submit_remote_job safety guard rejects confirm_submit=false");

    // create_specimen_simulation -> 自动通过 Live GUI Bridge 联动！
    const QJsonObject create_resp = post_json(
        mcp_url,
        QJsonObject{
            {"jsonrpc", "2.0"},
            {"id", 4},
            {"method", "tools/call"},
            {"params",
             QJsonObject{
                 {"name", "create_specimen_simulation"},
                 {"arguments",
                  QJsonObject{
                      {"case_name", "live_demo_tensile"},
                      {"template_id", "tensile_dogbone"},
                      {"dim", 2},
                      {"material_id", "steel_45"},
                      {"target_displacement_mm", 4.0},
                      {"machine_capacity_kn", 100.0},
                  }},
             }},
        },
        "mcp-demo-token", &status);
    const QJsonObject create_result = create_resp.value("result").toObject();
    check(!create_result.value("isError").toBool(true),
          "MCP create_specimen_simulation succeeded over HTTP");
    const QString text_json =
        create_result.value("content").toArray().first().toObject().value("text").toString();
    const QJsonObject payload = QJsonDocument::fromJson(text_json.toUtf8()).object();
    check(payload.value("gui_synced").toBool() == true,
          "MCP create_specimen_simulation synced live to GUI bridge");
    check(!bridge_loaded_project.isEmpty() &&
              QFileInfo::exists(bridge_loaded_project),
          "GUI bridge received real .gmp.yaml project path");

    // capture_viewport_snapshot -> 返回 MCP image/png 内容块！
    const QJsonObject cap_resp = post_json(
        mcp_url,
        QJsonObject{
            {"jsonrpc", "2.0"},
            {"id", 5},
            {"method", "tools/call"},
            {"params",
             QJsonObject{{"name", "capture_viewport_snapshot"},
                         {"arguments", QJsonObject{{"target", "viewport"}}}}},
        },
        "mcp-demo-token", &status);
    const QJsonArray cap_content =
        cap_resp.value("result").toObject().value("content").toArray();
    check(cap_content.size() == 2 &&
              cap_content.at(1).toObject().value("type").toString() == "image" &&
              cap_content.at(1).toObject().value("mimeType").toString() == "image/png",
          "MCP capture_viewport_snapshot returns image/png block");

    // 6. Phase 2–4 高级工具全链路测试（MT2.0 / 断裂扩展 / 虚拟许用值 / WebServerControl / FMI-HSRC / HTML 报告）
    auto call_mcp_tool = [&](int id, const QString& tool_name,
                             const QJsonObject& tool_args, bool* err_out = nullptr) {
      const QJsonObject r = post_json(
          mcp_url,
          QJsonObject{
              {"jsonrpc", "2.0"},
              {"id", id},
              {"method", "tools/call"},
              {"params", QJsonObject{{"name", tool_name}, {"arguments", tool_args}}},
          },
          "mcp-demo-token", &status);
      const QJsonObject res_obj = r.value("result").toObject();
      if (err_out) *err_out = res_obj.value("isError").toBool(true);
      const QString txt = res_obj.value("content").toArray().first().toObject().value("text").toString();
      return QJsonDocument::fromJson(txt.toUtf8()).object();
    };

    // 6A. MT2.0 可辨识度诊断：验证异形试样 D-optimality 显著高于传统单轴狗骨
    bool err = false;
    const QJsonObject id_dogbone = call_mcp_tool(
        10, "analyze_specimen_identifiability",
        QJsonObject{{"template_id", "tensile_dogbone"}, {"material_id", "ss304"}}, &err);
    const QJsonObject id_mt20 = call_mcp_tool(
        11, "analyze_specimen_identifiability",
        QJsonObject{{"template_id", "mt20_notched_plate"}, {"material_id", "ss304"}}, &err);
    check(!err && id_dogbone.value("ok").toBool() && id_mt20.value("ok").toBool(),
          "MT2.0 identifiability diagnostic ok for dogbone & notched plate");
    check(id_mt20.value("d_optimality_score").toDouble() >
              id_dogbone.value("d_optimality_score").toDouble(),
          "MT2.0 notched plate achieves higher D-optimality than uniaxial dogbone");

    // 6B. MT2.0 Voce 本构 LM 标定 + MOOSE Optimization 伴随反演作业导出
    const QString voce_csv = temp_root.filePath("voce_exp.csv");
    {
      QFile f(voce_csv);
      check(f.open(QIODevice::WriteOnly | QIODevice::Text), "Write Voce experiment CSV");
      QTextStream s(&f);
      s << "extensometer_strain,engineering_stress_MPa\n";
      // Ground truth: E = 195 GPa, sy = 250 MPa, Q = 320 MPa, b = 18
      for (int i = 1; i <= 50; ++i) {
        const double eps = (i <= 10) ? (0.00015 * i) : (0.0015 + 0.002 * (i - 10));
        const double ey = 250.0 / 195000.0;
        const double sig = (eps <= ey) ? (195000.0 * eps)
                                       : (250.0 + 320.0 * (1.0 - std::exp(-18.0 * (eps - ey))));
        s << eps << "," << sig << "\n";
      }
    }
    const QString femu_dir = temp_root.filePath("moose_dic_femu");
    const QJsonObject cal_res = call_mcp_tool(
        12, "calibrate_material_from_csv",
        QJsonObject{
            {"experiment_csv_path", voce_csv},
            {"initial_material_id", "steel_45"},
            {"hardening_model", "voce"},
            {"export_moose_femu_dir", femu_dir},
        },
        &err);
    check(!err && cal_res.value("ok").toBool(), "LM Voce calibration succeeded");
    check(cal_res.value("r_squared").toDouble() > 0.995 &&
              std::abs(cal_res.value("yield_strength_mpa").toDouble() - 250.0) < 10.0,
          "LM Voce recovered ground-truth sy~250 MPa (R2=" +
              QString::number(cal_res.value("r_squared").toDouble()) + ")");
    check(QFileInfo::exists(QDir(femu_dir).filePath("dic_femu_main.i")),
          "MOOSE Optimization adjoint DIC-FEMU package exported");

    // 6C. 高级断裂扩展（相场 vinewtonrsls + 内聚力 CohesiveZone）
    const QJsonObject pf_res = call_mcp_tool(
        13, "create_fracture_propagation_simulation",
        QJsonObject{
            {"case_name", "ct_phase_field"},
            {"template_id", "ct_fracture"},
            {"fracture_model", "phase_field"},
            {"dim", 2},
            {"material_id", "al_6061_t6"},
            {"target_displacement_mm", 2.0},
        },
        &err);
    check(!err && pf_res.value("ok").toBool() &&
              pf_res.value("computed_gc_j_m2").toDouble() > 8000.0,
          "Phase-Field CT fracture simulation built with Griffith G_c");
    const QJsonObject czm_res = call_mcp_tool(
        14, "create_fracture_propagation_simulation",
        QJsonObject{
            {"case_name", "dogbone_czm"},
            {"template_id", "tensile_dogbone"},
            {"fracture_model", "cohesive_zone"},
            {"dim", 2},
            {"material_id", "steel_45"},
        },
        &err);
    check(!err && czm_res.value("ok").toBool() &&
              QFileInfo::exists(czm_res.value("input_path").toString()),
          "CohesiveZone debonding simulation built");

    // 6D. 贝叶斯/蒙特卡洛虚拟许用值（A-basis < B-basis < Mean）+ MOOSE AffineInvariantDES 导出
    const QString uq_dir = temp_root.filePath("moose_uq_allowables");
    const QJsonObject allow_res = call_mcp_tool(
        15, "compute_virtual_allowables",
        QJsonObject{
            {"template_id", "tensile_dogbone"},
            {"material_id", "ti6al4v"},
            {"design_service_load_kn", 35.0},
            {"monte_carlo_samples", 1500},
            {"export_moose_uq_dir", uq_dir},
        },
        &err);
    check(!err && allow_res.value("ok").toBool(), "Virtual Allowables computed");
    check(allow_res.value("peak_force_a_basis_kn").toDouble() <
              allow_res.value("peak_force_b_basis_kn").toDouble() &&
          allow_res.value("peak_force_b_basis_kn").toDouble() <
              allow_res.value("peak_force_mean_kn").toDouble(),
          "Virtual Allowables satisfy A-basis < B-basis < Mean");
    check(QFileInfo::exists(QDir(uq_dir).filePath("virtual_allowables_mcmc.i")),
          "MOOSE AffineInvariantDES MCMC UQ package exported");

    // 6E. Mock MOOSE WebServerControl REST 接口在线交互验证
    QTcpServer mock_moose;
    double live_scale_factor = 1.0;
    bool continued_called = false;
    QObject::connect(&mock_moose, &QTcpServer::newConnection, &mock_moose, [&]() {
      while (mock_moose.hasPendingConnections()) {
        QTcpSocket* sock = mock_moose.nextPendingConnection();
        QObject::connect(sock, &QTcpSocket::readyRead, sock, [&, sock]() {
          const QByteArray raw = sock->readAll();
          const int sep = raw.indexOf("\r\n\r\n");
          const QByteArray head = sep >= 0 ? raw.left(sep) : raw;
          const QByteArray body = sep >= 0 ? raw.mid(sep + 4) : QByteArray();
          const QByteArray path = head.split('\n').first().split(' ').value(1);
          QJsonObject resp;
          if (path == "/waiting") {
            resp = QJsonObject{{"waiting", true}, {"execute_on_flag", "TIMESTEP_END"}};
          } else if (path == "/get/postprocessor") {
            const QString pname = QJsonDocument::fromJson(body).object().value("name").toString();
            resp = QJsonObject{{"value", pname == "load_cell_force" ? 18450.5 : 0.0125}};
          } else if (path == "/set/controllable") {
            live_scale_factor = QJsonDocument::fromJson(body).object().value("value").toDouble();
            resp = QJsonObject{{"ok", true}};
          } else if (path == "/continue") {
            continued_called = true;
            resp = QJsonObject{{"continued", true}};
          }
          const QByteArray payload_bytes = QJsonDocument(resp).toJson(QJsonDocument::Compact);
          sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                      QByteArray::number(payload_bytes.size()) + "\r\nConnection: close\r\n\r\n" +
                      payload_bytes);
          sock->flush();
          sock->disconnectFromHost();
        });
      }
    });
    check(mock_moose.listen(QHostAddress::LocalHost, 0), "Mock MOOSE WebServerControl started");
    const QString port_file = temp_root.filePath("web_server_port.txt");
    {
      QFile pf(port_file);
      check(pf.open(QIODevice::WriteOnly | QIODevice::Text), "Write port_file");
      pf.write(QByteArray::number(mock_moose.serverPort()));
    }
    const QJsonObject live_pp = call_mcp_tool(
        16, "interact_live_moose_control",
        QJsonObject{
            {"port_file", port_file},
            {"action", "get_postprocessors"},
            {"postprocessor_names", QJsonArray{"load_cell_force", "extensometer_strain"}},
        },
        &err);
    check(!err && live_pp.value("waiting").toBool() &&
              live_pp.value("postprocessors").toObject().value("load_cell_force").toDouble() > 18000.0,
          "Live WebServerControl read virtual Load Cell & Extensometer via port_file");
    const QJsonObject live_set = call_mcp_tool(
        17, "interact_live_moose_control",
        QJsonObject{
            {"port_file", port_file},
            {"action", "set_and_continue"},
            {"controllable_updates", QJsonObject{{"Functions/load_waveform/scale_factor", 0.5}}},
        },
        &err);
    check(!err && live_set.value("ok").toBool() &&
              std::abs(live_scale_factor - 0.5) < 1e-6 && continued_called,
          "Live WebServerControl updated controllable & stepped MOOSE forward");

    // 6F. FMI 2.0 (MOOSEFMU) + HSRC 离线迭代混合试验包导出
    const QString fmu_dir = temp_root.filePath("fmu_hsrc_pkg");
    const QJsonObject fmu_res = call_mcp_tool(
        18, "export_fmu_hsrc_package",
        QJsonObject{{"case_name", "sinomach_rig"}, {"output_dir", fmu_dir}}, &err);
    check(!err && fmu_res.value("ok").toBool() &&
              QFileInfo::exists(fmu_res.value("fmu_script_path").toString()) &&
              QFileInfo::exists(fmu_res.value("hsrc_driver_path").toString()),
          "FMI 2.0 (Moose2FMU) + HSRC hybrid driver package exported");

    // 6G. 中机试验客户级 HTML/SVG 交互式报告生成（自动聚合会话内全部结果 + 嵌入 3D 视口图）
    const QString report_html = temp_root.filePath("sinomach_demo_report.html");
    const QJsonObject rep_res = call_mcp_tool(
        19, "generate_test_report",
        QJsonObject{
            {"title", "中机试验 45# 钢与 TC4 虚拟试样仿真演示报告"},
            {"customer_name", "中机试验装备股份有限公司"},
            {"output_html_path", report_html},
            {"include_live_viewport", true},
        },
        &err);
    check(!err && rep_res.value("ok").toBool() && QFileInfo::exists(report_html),
          "Customer HTML/SVG report generated");
    QFile rf(report_html);
    check(rf.open(QIODevice::ReadOnly | QIODevice::Text), "Open HTML report");
    const QString html_content = QString::fromUtf8(rf.readAll());
    check(html_content.contains("<svg") &&
              html_content.contains("data:image/png;base64,") &&
              html_content.contains("B-basis"),
          "HTML report embeds inline SVG charts, B-basis histogram, and 3D viewport PNG");

    // 6H. Phase 5: 试验机机架柔度补偿 (Load-Frame Compliance Correction)
    const QString comp_csv = temp_root.filePath("compliance_sim_crosshead.csv");
    const QJsonObject sim_comp = call_mcp_tool(
        20, "correct_machine_compliance",
        QJsonObject{
            {"csv_path", temp_root.filePath("sim_tensile.csv")},
            {"frame_stiffness_kn_per_mm", 200.0},
            {"mode", "simulate_crosshead"},
            {"output_csv_path", comp_csv},
        },
        &err);
    check(!err && sim_comp.value("ok").toBool() &&
              sim_comp.value("apparent_modulus_gpa").toDouble() <
                  sim_comp.value("corrected_modulus_gpa").toDouble() &&
              sim_comp.value("modulus_error_pct").toDouble() < -5.0 &&
              QFileInfo::exists(comp_csv),
          "Load-frame compliance simulation lowers apparent modulus and exports CSV");

    // 6I. Phase 5: 参数化 DOE 扫描 (run_specimen_doe_sweep)
    const QJsonObject doe_res = call_mcp_tool(
        21, "run_specimen_doe_sweep",
        QJsonObject{
            {"template_id", "tensile_dogbone"},
            {"material_id", "steel_45"},
            {"dim", 2},
            {"sweep_param", "thickness"},
            {"values", QJsonArray{0.004, 0.006, 0.008}},
            {"mode", "analytical"},
            {"machine_capacity_kn", 100.0},
        },
        &err);
    check(!err && doe_res.value("ok").toBool() &&
              doe_res.value("point_count").toInt() == 3 &&
              doe_res.value("max_peak_force_kn").toDouble() >
                  doe_res.value("min_peak_force_kn").toDouble() * 1.5 &&
              doe_res.value("force_sensitivity_kn_per_unit").toDouble() > 0.0,
          "Parametric DOE sweep computes monotonic load envelope & sensitivity");

    // 6J. Phase 5: GUI 视口编排与录制工具（接入测试内 Mock GUI Bridge 验证）
    const QJsonObject vp_res = call_mcp_tool(
        22, "control_gui_viewport",
        QJsonObject{
            {"array", "vonmises_stress"},
            {"time_step", 2},
            {"azimuth", 15.0},
            {"hud", "MCP Live HUD Test"},
            {"show_results_plot", true},
            {"plot_tab", "plot"},
        },
        &err);
    check(!err && vp_res.value("ok").toBool(),
          "control_gui_viewport forwards viewport & plot commands to GUI bridge");

    // 6K. Phase 6: 低周疲劳循环滞回环能量耗散与 Coffin-Manson 寿命分析
    const QString lcf_csv = temp_root.filePath("synthetic_lcf_loop.csv");
    {
      QFile lf(lcf_csv);
      check(lf.open(QIODevice::WriteOnly | QIODevice::Text), "Write synthetic LCF CSV");
      QTextStream ts(&lf);
      ts << "time,crosshead_disp,extensometer_strain,load_cell_force,engineering_stress_MPa\n";
      const int M = 40;
      for (int k = 0; k <= M; ++k) {
        const double th = 2.0 * 3.141592653589793 * static_cast<double>(k) / M;
        const double eps = 0.008 * std::sin(th);
        const double sig = 420.0 * std::sin(th + 0.45);  // Phase lag -> finite hysteresis loop
        const double force_n = sig * 50.0;               // 50 mm^2 area -> N
        ts << k * 0.25 << "," << (eps * 0.05) << "," << eps << "," << force_n
           << "," << sig << "\n";
      }
    }
    const QJsonObject lcf_res = call_mcp_tool(
        23, "analyze_cyclic_fatigue_hysteresis",
        QJsonObject{{"csv_path", lcf_csv}, {"youngs_modulus_gpa", 210.0}},
        &err);
    check(!err && lcf_res.value("ok").toBool() &&
              lcf_res.value("hysteresis_energy_mj_per_mm3").toDouble() > 1.0 &&
              lcf_res.value("plastic_strain_amplitude_pct").toDouble() > 0.3 &&
              lcf_res.value("coffin_manson_estimated_cycles_nf").toDouble() > 10.0 &&
              lcf_res.value("coffin_manson_estimated_cycles_nf").toDouble() < 1e6,
          "Cyclic LCF hysteresis analyzer extracts loop energy & Coffin-Manson life");

    // 6L. Phase 7: 聚合报告自动嵌入柔度补偿 SVG + 滞回环 SVG + DOE 扫描 SVG
    const QString full_report_html = temp_root.filePath("sinomach_phase7_full_report.html");
    const QJsonObject rep2 = call_mcp_tool(
        24, "generate_test_report",
        QJsonObject{
            {"title", "中机试验全流程多物理场综合工程报告 (Phase 7)"},
            {"customer_name", "中机试验装备股份有限公司"},
            {"output_html_path", full_report_html},
            {"include_live_viewport", true},
        },
        &err);
    check(!err && rep2.value("ok").toBool() && QFileInfo::exists(full_report_html),
          "Phase 7 enriched HTML/SVG executive report generated");
    QFile rf2(full_report_html);
    check(rf2.open(QIODevice::ReadOnly | QIODevice::Text), "Open Phase 7 HTML report");
    const QString html2 = QString::fromUtf8(rf2.readAll());
    check(html2.contains("Load-Frame Compliance Correction") &&
              html2.contains("LCF Cyclic Hysteresis Loop") &&
              html2.contains("DOE Sweep:"),
          "Phase 7 HTML report embeds Compliance, LCF Hysteresis, and DOE inline SVGs");

    // 6M. Phase 8: 中机试验主机智能选型 (recommend_testing_machine)
    const QJsonObject rec_tmf = call_mcp_tool(
        25, "recommend_testing_machine",
        QJsonObject{
            {"template_id", "tmf_high_temp"},
            {"material_id", "inconel_718"},
            {"furnace_temp_c", 650.0},
            {"target_displacement_mm", 0.25},
        },
        &err);
    check(!err && rec_tmf.value("ok").toBool() &&
              rec_tmf.value("recommended_model_id").toString() == "RDL-100-HT" &&
              rec_tmf.value("candidates").toArray().size() == 10,
          "recommend_testing_machine picks RDL-100-HT for 650C Inconel 718 TMF");

    const QJsonObject rec_ct = call_mcp_tool(
        26, "recommend_testing_machine",
        QJsonObject{
            {"template_id", "ct_fracture"},
            {"material_id", "al_6061_t6"},
            {"target_frequency_hz", 10.0},
        },
        &err);
    check(!err && rec_ct.value("ok").toBool() &&
              rec_ct.value("recommended_model_id").toString().startsWith("SDS-") &&
              rec_ct.value("recommended_extensometer").toString().contains("COD"),
          "recommend_testing_machine picks SDS servo-hydraulic + COD clip gauge for CT");

    // 6N. Phase 8: 国标/ASTM 标准试验规程与控制器波形导出 (generate_test_procedure)
    const QString proc_dir = temp_root.filePath("procedures");
    const QJsonObject proc_res = call_mcp_tool(
        27, "generate_test_procedure",
        QJsonObject{
            {"case_name", "sinomach_gbt228_demo"},
            {"template_id", "tensile_dogbone"},
            {"material_id", "steel_45"},
            {"target_displacement_mm", 0.4},
            {"output_dir", proc_dir},
        },
        &err);
    check(!err && proc_res.value("ok").toBool() &&
              proc_res.value("standard_ref").toString().contains("GB/T 228.1") &&
              QFileInfo::exists(proc_res.value("procedure_md_path").toString()) &&
              QFileInfo::exists(proc_res.value("waveform_csv_path").toString()) &&
              QFileInfo::exists(proc_res.value("procedure_json_path").toString()) &&
              proc_res.value("waveform_points").toInt() == 41,
          "generate_test_procedure exports GB/T 228.1 SOP, JSON protocol, and 41-pt actuator waveform");

    // 6O. Phase 9: SENB 三点弯曲断裂试样 (第 6 模板) 全链路建模、DomainIntegral 与选型验证
    const QJsonObject senb_sim = call_mcp_tool(
        28, "create_specimen_simulation",
        QJsonObject{
            {"template_id", "senb_bending"},
            {"material_id", "al_6061_t6"},
            {"dim", 2},
            {"case_name", "demo_senb_e1820_2d"},
            {"target_displacement_mm", 0.35},
            {"num_steps", 6},
            {"sync_gui", false},
        },
        &err);
    check(!err && senb_sim.value("ok").toBool() &&
              senb_sim.value("node_count").toInt() > 50,
          "SENB 3-point bending specimen mesh & simulation built cleanly");
    const QJsonObject senb_rec = call_mcp_tool(
        29, "recommend_testing_machine",
        QJsonObject{
            {"template_id", "senb_bending"},
            {"material_id", "al_6061_t6"},
            {"target_frequency_hz", 8.0},
        },
        &err);
    check(!err && senb_rec.value("ok").toBool() &&
              senb_rec.value("recommended_grip").toString().contains("三点弯曲"),
          "SENB recommender selects 3-point bend roller fixture + COD clip gauge");

    // 6P. Phase 11: ISO 16842 十字双轴拉伸试样 (第 7 模板) 建模、四臂加载、SDS-100-BIAX 选型与规程
    const QJsonObject biax_sim = call_mcp_tool(
        30, "create_specimen_simulation",
        QJsonObject{
            {"template_id", "cruciform_biaxial"},
            {"material_id", "ss304"},
            {"dim", 2},
            {"case_name", "demo_cruciform_iso16842"},
            {"target_displacement_mm", 0.50},
            {"num_steps", 6},
            {"geometry", QJsonObject{{"biaxial_ratio", 0.8}}},
            {"sync_gui", false},
        },
        &err);
    check(!err && biax_sim.value("ok").toBool() &&
              biax_sim.value("node_count").toInt() > 60,
          "Cruciform biaxial specimen (ISO 16842) mesh & simulation built cleanly");
    const QJsonObject biax_rec = call_mcp_tool(
        31, "recommend_testing_machine",
        QJsonObject{
            {"template_id", "cruciform_biaxial"},
            {"material_id", "ss304"},
            {"target_displacement_mm", 0.50},
        },
        &err);
    check(!err && biax_rec.value("ok").toBool() &&
              biax_rec.value("recommended_model_id").toString() == "SDS-100-BIAX",
          "Cruciform biaxial recommends SINOMACH SDS-100-BIAX 4-actuator rig");
    const QJsonObject biax_sop = call_mcp_tool(
        32, "generate_test_procedure",
        QJsonObject{
            {"case_name", "iso16842_biaxial"},
            {"template_id", "cruciform_biaxial"},
            {"material_id", "ss304"},
            {"output_dir", proc_dir},
        },
        &err);
    check(!err && biax_sop.value("ok").toBool() &&
              biax_sop.value("standard_ref").toString().contains("ISO 16842"),
          "Cruciform biaxial exports ISO 16842 test procedure");

    // 6Q. Phase 11: 电液伺服 PID 闭环跟踪与作动器速率饱和仿真
    const QJsonObject pid_ok = call_mcp_tool(
        33, "simulate_servo_pid_tracking",
        QJsonObject{
            {"template_id", "tensile_dogbone"},
            {"material_id", "steel_45"},
            {"target_displacement_mm", 0.6},
            {"waveform", "sine_lcf"},
            {"frequency_hz", 1.0},
            {"duration_s", 2.0},
            {"sync_gui", false},
        },
        &err);
    check(!err && pid_ok.value("ok").toBool() &&
              pid_ok.value("rms_tracking_error_mm").toDouble() < 0.15 &&
              pid_ok.value("recommended_kp").toDouble() > 10.0 &&
              QFileInfo::exists(pid_ok.value("output_csv_path").toString()),
          "Servo PID closed-loop tracking simulation stable with CSV output");
    const QJsonObject pid_sat = call_mcp_tool(
        34, "simulate_servo_pid_tracking",
        QJsonObject{
            {"template_id", "tensile_dogbone"},
            {"material_id", "steel_45"},
            {"target_displacement_mm", 5.0},
            {"waveform", "sine_lcf"},
            {"frequency_hz", 8.0},
            {"duration_s", 1.0},
            {"max_velocity_mm_s", 25.0},
            {"sync_gui", false},
        },
        &err);
    check(!err && pid_sat.value("ok").toBool() &&
              pid_sat.value("stability_status").toString() == "saturated" &&
              pid_sat.value("valve_saturation_pct").toDouble() > 20.0,
          "Servo PID simulator detects actuator valve flow saturation at high freq");

    // 6R. Phase 11: 端到端数字孪生实测自动标定闭环 (auto_calibrate_digital_twin)
    const QString twin_dir = temp_root.filePath("auto_calibrated_twin");
    const QJsonObject twin_res = call_mcp_tool(
        35, "auto_calibrate_digital_twin",
        QJsonObject{
            {"experiment_csv_path", voce_csv},
            {"template_id", "tensile_dogbone"},
            {"initial_material_id", "steel_45"},
            {"hardening_model", "voce"},
            {"output_dir", twin_dir},
            {"sync_gui", false},
        },
        &err);
    check(!err && twin_res.value("ok").toBool() &&
              twin_res.value("calibrated_rmse_mpa").toDouble() <
                  twin_res.value("baseline_rmse_mpa").toDouble() &&
              twin_res.value("rmse_reduction_pct").toDouble() > 50.0 &&
              twin_res.value("r_squared").toDouble() > 0.995 &&
              QFileInfo::exists(twin_res.value("comparison_csv_path").toString()) &&
              QFileInfo::exists(twin_res.value("calibrated_card_json_path").toString()),
          "Auto digital twin calibration cuts RMSE >50% & exports calibrated material card");

    // 6S. Phase 12: ISO 16842 平面双轴屈服面分析 (Hill48 vs. von Mises)
    const QJsonObject yl_res = call_mcp_tool(
        36, "compute_biaxial_yield_locus",
        QJsonObject{
            {"material_id", "ss304"},
            {"r0", 1.8},
            {"r45", 1.3},
            {"r90", 2.0},
            {"sync_gui", false},
        },
        &err);
    check(!err && yl_res.value("ok").toBool() &&
              yl_res.value("equibiaxial_ratio").toDouble() > 1.15 &&
              yl_res.value("hill48_locus").toArray().size() == 73 &&
              yl_res.value("test_paths").toArray().size() == 5 &&
              QFileInfo::exists(yl_res.value("output_csv_path").toString()),
          "Hill48 biaxial yield locus captures texture strengthening & 5 ISO 16842 paths");

    // 6T. Phase 12: 中机试验 LIMS 一体化白标交付包 (含 8-SVG 报告、SHA-256 清单与零 MOOSE 审计)
    const QString lims_dir = temp_root.filePath("sinomach_lims_delivery");
    const QJsonObject lims_res = call_mcp_tool(
        37, "export_sinomach_lims_bundle",
        QJsonObject{
            {"case_name", "sinomach_biaxial_demo"},
            {"template_id", "cruciform_biaxial"},
            {"material_id", "ss304"},
            {"output_dir", lims_dir},
            {"include_live_viewport", false},
        },
        &err);
    check(!err && lims_res.value("ok").toBool() &&
              lims_res.value("file_count").toInt() >= 6 &&
              QFileInfo::exists(lims_res.value("manifest_json_path").toString()) &&
              QFileInfo::exists(lims_res.value("report_html_path").toString()) &&
              QFileInfo::exists(lims_res.value("servo_pid_json_path").toString()),
          "SINOMACH LIMS delivery bundle exports manifest, SOP, waveform, PID, card & report");
    QFile rf3(lims_res.value("report_html_path").toString());
    check(rf3.open(QIODevice::ReadOnly | QIODevice::Text), "Open Phase 12 8-SVG HTML report");
    const QString html3 = QString::fromUtf8(rf3.readAll());
    check(html3.contains("Servo PID Closed-Loop Tracking") &&
              html3.contains("ISO 16842 Biaxial Yield Locus"),
          "Phase 12 executive report embeds Servo PID & Biaxial Yield Locus SVGs");
    QFile mf3(lims_res.value("manifest_json_path").toString());
    check(mf3.open(QIODevice::ReadOnly | QIODevice::Text), "Open LIMS manifest JSON");
    const QString manifest_txt = QString::fromUtf8(mf3.readAll());
    check(!manifest_txt.contains("moose", Qt::CaseInsensitive) &&
              !html3.contains("MOOSE"),
          "Phase 12 LIMS manifest & executive report pass strict white-label check");

    // 6U. Phase 13: 高温持久蠕变 (GB/T 2039 / Larson-Miller)
    const QJsonObject creep_res = call_mcp_tool(
        38, "simulate_creep_rupture",
        QJsonObject{
            {"material_id", "inconel_718"},
            {"temperature_c", 650.0},
            {"applied_stress_mpa", 520.0},
            {"sync_gui", false},
        },
        &err);
    check(!err && creep_res.value("ok").toBool() &&
              creep_res.value("rupture_time_hr").toDouble() > 50.0 &&
              creep_res.value("larson_miller_p").toDouble() > 15.0 &&
              creep_res.value("allowable_stress_10kh_mpa").toDouble() > 100.0 &&
              QFileInfo::exists(creep_res.value("output_csv_path").toString()),
          "Creep rupture engine computes 3-stage curve & Larson-Miller extrapolation");

    // 6V. Phase 13: 临氢 SSRT 氢脆敏感评估 (GB/T 34542)
    const QJsonObject h2_res = call_mcp_tool(
        39, "simulate_hydrogen_embrittlement",
        QJsonObject{
            {"material_id", "steel_45"},
            {"hydrogen_pressure_mpa", 35.0},
            {"strain_rate_per_s", 1e-5},
            {"sync_gui", false},
        },
        &err);
    check(!err && h2_res.value("ok").toBool() &&
              h2_res.value("hei_elongation_pct").toDouble() > 20.0 &&
              h2_res.value("h2_elongation_pct").toDouble() <
                  h2_res.value("air_elongation_pct").toDouble() &&
              QFileInfo::exists(h2_res.value("output_csv_path").toString()),
          "Hydrogen SSRT quantifies HEI elongation loss & matches SSRT-50-H2");

    // 6W. Phase 13: Chaboche 三背应力循环棘轮漂移
    const QJsonObject chab_res = call_mcp_tool(
        40, "simulate_chaboche_ratcheting",
        QJsonObject{
            {"material_id", "ss304"},
            {"mean_stress_mpa", 95.0},
            {"stress_amplitude_mpa", 235.0},
            {"num_cycles", 8},
            {"sync_gui", false},
        },
        &err);
    check(!err && chab_res.value("ok").toBool() &&
              chab_res.value("total_ratcheting_strain_pct").toDouble() > 0.05 &&
              chab_res.value("cycle_summary").toArray().size() == 8,
          "Chaboche 3-backstress kinematic hardening captures asymmetric ratcheting");

    // 6X. Phase 13: 多批次贝叶斯后验更新与主动学习补测推荐
    const QJsonObject bal_res = call_mcp_tool(
        41, "update_bayesian_allowables_active_learning",
        QJsonObject{
            {"material_id", "ti6al4v"},
            {"observed_batches",
             QJsonArray{
                 QJsonObject{{"batch_id", "B1"}, {"yield_mpa", 888.0}, {"temp_c", 25.0}},
                 QJsonObject{{"batch_id", "B2"}, {"yield_mpa", 879.0}, {"temp_c", 25.0}},
                 QJsonObject{{"batch_id", "B3"}, {"yield_mpa", 894.0}, {"temp_c", 25.0}},
                 QJsonObject{{"batch_id", "B4"}, {"yield_mpa", 884.0}, {"temp_c", 25.0}},
                 QJsonObject{{"batch_id", "B5"}, {"yield_mpa", 891.0}, {"temp_c", 25.0}},
             }},
        },
        &err);
    check(!err && bal_res.value("ok").toBool() &&
              bal_res.value("posterior_a_basis_mpa").toDouble() >
                  bal_res.value("prior_a_basis_mpa").toDouble() &&
              bal_res.value("candidate_experiments").toArray().size() == 4,
          "Bayesian active learning narrows CI, raises A-basis & ranks next test");

    // 6Y. Phase 14: HSRC 离线迭代混合试验闭环 + MAC 前馈逆补偿器 + 11-SVG 报告
    const QJsonObject hsrc_res = call_mcp_tool(
        42, "run_hsrc_hybrid_iteration",
        QJsonObject{
            {"case_name", "sinomach_hsrc_demo"},
            {"template_id", "tensile_dogbone"},
            {"material_id", "steel_45"},
            {"max_iterations", 8},
            {"rms_tolerance_pct", 1.5},
            {"enable_mac_compensator", true},
            {"sync_gui", false},
        },
        &err);
    check(!err && hsrc_res.value("ok").toBool() &&
              hsrc_res.value("converged").toBool() &&
              hsrc_res.value("final_rms_error_pct").toDouble() < 1.5 &&
              hsrc_res.value("error_reduction_pct").toDouble() > 70.0,
          "HSRC hybrid iteration with MAC feedforward converges <1.5% RMS error");

    const QString full11_html = temp_root.filePath("sinomach_phase14_11svg_report.html");
    const QJsonObject rep11 = call_mcp_tool(
        43, "generate_test_report",
        QJsonObject{
            {"title", "中机试验全栈数字孪生综合报告 (11 SVG)"},
            {"output_html_path", full11_html},
            {"include_live_viewport", false},
        },
        &err);
    QFile rf11(full11_html);
    check(!err && rep11.value("ok").toBool() && rf11.open(QIODevice::ReadOnly | QIODevice::Text),
          "Phase 14 11-SVG executive report generated");
    const QString html11 = QString::fromUtf8(rf11.readAll());
    check(html11.contains("High-Temperature Creep Rupture Curve") &&
              html11.contains("Hydrogen Embrittlement SSRT") &&
              html11.contains("HSRC + MAC Feedforward Hybrid Convergence") &&
              !html11.contains("MOOSE"),
          "Phase 14 report embeds Creep, Hydrogen SSRT & HSRC SVGs with zero MOOSE");
  }

  if (g_failures > 0) {
    std::cerr << "\nTOTAL FAILURES: " << g_failures << std::endl;
    return 1;
  }
  std::cout << "\nALL MCP VIRTUAL SPECIMEN TESTS PASSED!" << std::endl;
  return 0;
}

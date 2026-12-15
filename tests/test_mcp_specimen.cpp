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
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>

#include <cmath>
#include <iostream>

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
  check(templates.size() == 5, "All 5 specimen templates registered");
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
    check(list_resp.value("result").toObject().value("tools").toArray().size() == 15,
          "MCP tools/list exposes all 15 tools");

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
  }

  if (g_failures > 0) {
    std::cerr << "\nTOTAL FAILURES: " << g_failures << std::endl;
    return 1;
  }
  std::cout << "\nALL MCP VIRTUAL SPECIMEN TESTS PASSED!" << std::endl;
  return 0;
}

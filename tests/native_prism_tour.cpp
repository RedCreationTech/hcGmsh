#include <QLabel>
#include <QTabWidget>
#include "gmp/MainWindow.h"
#include "gmp/FloatingPropertyForm.h"
#include "gmp/McpBridgeServer.h"
#include "gmp/MoosePanel.h"
#include "gmp/PropertyEditor.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QTreeWidget>
#include <stdexcept>

namespace gmp {

void MainWindow::run_native_prism_contract() {
  auto check = [](bool ok, const QString& error) {
    if (!ok) throw std::runtime_error(error.toStdString());
  };
  auto flush = [] {
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->processEvents();
  };
  action_new_->trigger();
  project_path_ = QDir(qEnvironmentVariable("GMP_SCREENSHOT_DIR")).filePath("M2 prism.gmp.yaml");
  check(save_project(project_path_), "Save empty project failed");
  McpBridgeServer bridge;
  bridge.set_handler([this](const QString& method, const QJsonObject& params) {
    return handle_mcp_bridge_rpc(method, params);
  });
  const QString token = core::ObjectId::generate().toString();
  bridge.set_auth_token(token);
  check(bridge.start(0), "Cannot start isolated bridge");
  QProcess server;
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("GMP_MCP_BRIDGE_TOKEN", token);
  server.setProcessEnvironment(env);
  server.start(QCoreApplication::applicationDirPath() + "/gmp_mcp",
               {"--gui-bridge", QString("http://127.0.0.1:%1").arg(bridge.port())});
  check(server.waitForStarted(), "Could not start gmp_mcp");
  int sequence = 0;
  auto rpc = [&](QString method, QJsonObject params) {
    QJsonObject request{{"id", ++sequence}, {"jsonrpc", "2.0"}, {"method", method}, {"params", params}};
    server.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + "\n");
    QElapsedTimer time;
    time.start();
    while (!server.canReadLine() && time.elapsed() < 30000 && server.state() == QProcess::Running)
      qApp->processEvents(QEventLoop::AllEvents, 10);
    auto response = QJsonDocument::fromJson(server.readLine()).object();
    check(response["id"] == sequence && response.contains("result"), "stdio RPC failed: " + method);
    return response["result"].toObject();
  };
  rpc("initialize", {{"protocolVersion", "2024-11-05"}});
  auto tools = rpc("tools/list", {})["tools"].toArray();
  check(tools.size() == 45, "Stale gmp_mcp binary");
  auto call = [&](QString name, QJsonObject args, QString expected = {}) {
    auto result = rpc("tools/call", {{"name", name}, {"arguments", args}});
    const auto raw = result["content"].toArray().first().toObject()["text"].toString();
    auto data = QJsonDocument::fromJson(raw.toUtf8()).object();
    check(expected.isEmpty() ? data["ok"].toBool() : data["code"] == expected, name + ": " + raw);
    return data;
  };
  allow_model_writes_->setChecked(true);
  auto state = call("cae_session_get", {});
  check(state["capabilities"].toArray().size() == 6 && state["write_enabled"].toBool(), "Missing M2 tools");
  QJsonObject scope{{"project_uuid", state["project_uuid"]}, {"session_id", state["session_id"]}};
  auto write = [&](QString tool, QJsonObject extra, QString expected = {}) {
    for (const auto& key : scope.keys()) extra.insert(key, scope.value(key));
    extra.insert("expected_revision", call("cae_session_get", {})["model_revision"]);
    extra.insert("request_id", QString::number(sequence));
    return call(tool, extra, expected);
  };
  auto input = [&](QString action, QString expected = {}) {
    return write("cae_input", {{"action", action}}, expected);
  };
  auto created = write("cae_thermal_prism", {});
  auto ids = created["aliases"].toObject();
  check(ids.size() == 21 && child_count("Materials") == 3 && child_count("Selections") == 5,
        "Native objects missing");
  write("cae_thermal_prism", {}, "PROJECT_NOT_EMPTY");
  input("validate", "INPUT_INVALID");
  write("cae_mesh_generate", {});
  const auto hash = mesh_snapshot_.mesh_sha256;
  check(mesh_snapshot_.groups.size() == 5 && mesh_snapshot_.mesh_dim == 3 && hash.size() == 64, "Missing mesh groups");
  for (const auto& group : mesh_snapshot_.groups)
    check(group.is_valid() && group.dim == (group.name == "concrete" ? 3 : 2), group.name);
  qInfo("M2 mesh %d nodes, %d elements, %s", mesh_snapshot_.node_count, mesh_snapshot_.element_count, qPrintable(hash));
  input("validate");
  const auto preview = input("preview")["input_text"].toString().trimmed();
  const auto r20 = input("generate");
  check(preview == r20["input_text"].toString().trimmed() && preview.contains("313.15"), "Preview mismatch");
  check(input("generate")["input_case"] == r20["input_case"] && child_count("Input Cases") == 1,
        "Duplicate or unstable input registration");
  QFile mesh(mesh_snapshot_.mesh_path);
  check(mesh.open(QIODevice::ReadOnly), "Missing bar.msh");
  const QByteArray original = mesh.readAll();
  mesh.close();
  auto write_mesh = [&](const QByteArray& bytes) {
    check(mesh.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
          mesh.write(bytes) == bytes.size(), "Mesh fixture write failed");
    mesh.close();
  };
  auto swapped = original;
  swapped.replace("\"left\"", "\"swap\"").replace("\"right\"", "\"left\"").replace("\"swap\"", "\"right\"");
  check(swapped != original && original.contains("2.2 0 8"), "Expected ASCII physical names");
  write_mesh(swapped);
  check(input("generate", "INPUT_INVALID")["error"].toString().contains("fingerprint"),
        "Swapped groups were not blocked");
  write_mesh(original);
  auto edit = [&](const QString& path, QString control, QString value, bool accept) {
    auto* root = find_root_item(path.section('/',0,0));
    QTreeWidgetItem* item = nullptr;
    for (int i = 0; i < root->childCount(); ++i)
      if (root->child(i)->text(0) == path.section('/',1)) item = root->child(i);
    check(item != nullptr, "Missing " + path);
    model_tree_->setCurrentItem(item);
    model_tree_->itemDoubleClicked(item, 0);
    flush();
    auto* form = floating_property_form_;
    check(form && form->isVisible(), "No property form for " + path);
    auto* tabs = form->findChild<QTabWidget*>("propertyEditorTabs");
    check(tabs != nullptr, "Missing tabs " + path);
    tabs->setCurrentIndex(1);
    auto* quick = form->findChild<QWidget*>("propertyQuickParametersBox");
    check(quick && quick->isVisible(), "Missing quick parameters " + path);
    if (!control.isEmpty()) {
      auto* field = form->findChild<QLineEdit*>(control);
      check(field && field->isVisible(), "No visible " + control + " for " + path);
      if (control == "temperatureRiseK") check(field->text().toDouble() == 20, "Bad derived temperature");
      field->setText(value);
      if (control == "temperatureRiseK")
        check(form->findChild<QLineEdit*>("variableInitial")->text().toDouble() == 323.15, "Bad absolute temperature");
    }
    if (accept) form->findChild<QPushButton*>("propertyFormOk")->click();
    else form->reject();
    flush();
    check(!floating_property_form_, "Form did not close: " + path);
  };
  const auto before = call("cae_model_read", scope);
  edit("Variables/T", "temperatureRiseK", "30", false);
  for (const auto& path : ids.keys()) {
    if (!path.startsWith("Assembly/") && !path.startsWith("Selections/") && path != "Variables/T")
      edit(path, {}, {}, false);
  }
  check(before["objects"] == call("cae_model_read", scope)["objects"], "Cancelled edit changed model");
  edit("Variables/T", "temperatureRiseK", "30", true);
  action_sync_->trigger();
  QString expected = preview;
  expected.replace("313.15", "323.15");
  check(moose_panel_->input_text().trimmed() == expected && mesh_snapshot_.mesh_sha256 == hash,
        "Manual R30 changed more than temperature");
  auto patch = [&](QString name, QString key, QString value) {
    QJsonObject op{{"op", "update"}, {"object_id", ids[name]}, {"set", QJsonObject{{key, value}}}};
    write("cae_model_apply", {{"operations", QJsonArray{op}}});
  };
  patch("Variables/T", "initial_condition", "313.15");
  check(input("generate")["input_text"].toString().trimmed() == preview, "R20 not reproducible");
  patch("Variables/T", "initial_condition", "323.15");
  check(input("generate")["input_text"].toString().trimmed() == expected &&
        mesh_snapshot_.mesh_sha256 == hash, "MCP R30 differs from manual");
  patch("BC/left_x", "boundary", "right");
  input("generate", "INPUT_INVALID");
  patch("BC/left_x", "boundary", "left");
  edit("Parts/bar", "prismLength", "1.2", true);
  input("generate", "INPUT_INVALID");
  action_mesh_->trigger();
  check(mesh_snapshot_.mesh_sha256 != hash, "Manual remesh failed");
  input("generate");
  check(child_count("Mesh") == 1 && child_count("Input Cases") == 1 && !child_count("Jobs"),
        "Repeated mesh or input created spurious objects");
  check(save_project(project_path_) && load_project(project_path_), "Cannot save and reopen native prism");
  check(preview_input().errors.isEmpty() && child_count("Materials") == 3 &&
        child_count("Input Cases") == 1, "Reopened prism failed validation: " + preview_input().errors.join(", "));
  const auto old_path = mesh_snapshot_.mesh_path;
  action_new_->trigger();
  project_path_ = QDir(qEnvironmentVariable("GMP_SCREENSHOT_DIR")).filePath("Manual prism.gmp.yaml");
  check(save_project(project_path_), "Cannot create second project");
  auto* create = findChild<QAction*>("thermalPrismAction");
  check(create && !allow_model_writes_->isChecked(), "Manual entry point or permission reset missing");
  create->trigger();
  check(child_count("Materials") == 3 && child_count("BC") == 3, "Manual creation incomplete");
  action_mesh_->trigger();
  action_sync_->trigger();
  auto manual = moose_panel_->input_text().trimmed();
  manual.replace(mesh_snapshot_.mesh_path, old_path);
  check(manual == preview, "Manual and MCP models did not produce equivalent R20 inputs");
  check(save_project(project_path_), "Cannot save manual project");
  check(!workflow_status_label_->text().contains("缺失") &&
        !workflow_status_label_->text().contains("missing"), "Misleading load/job status");
  server.closeWriteChannel();
  check(server.waitForFinished(), "stdio server did not exit");
  qInfo("M2 native prism contract passed: stdio MCP, Gmsh, manual forms, R20/R30, remesh, reopen.");
}
}  // namespace gmp
